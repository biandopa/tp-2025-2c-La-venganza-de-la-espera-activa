#include "../include/query_interpreter.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <commons/log.h>
#include <commons/collections/list.h>
#include "../include/conexion_master.h"
#include "../include/memoria.h"
#include "../include/operaciones.h"

comando_t obtener_comando(const char* comando)
{
    if (strcmp(comando, "CREATE") == 0) return CMD_CREATE;
    if (strcmp(comando, "TRUNCATE") == 0) return CMD_TRUNCATE;
    if (strcmp(comando, "WRITE") == 0) return CMD_WRITE;
    if (strcmp(comando, "READ") == 0) return CMD_READ;
    if (strcmp(comando, "TAG") == 0) return CMD_TAG;
    if (strcmp(comando, "COMMIT") == 0) return CMD_COMMIT;
    if (strcmp(comando, "FLUSH") == 0) return CMD_FLUSH;
    if (strcmp(comando, "DELETE") == 0) return CMD_DELETE;
    if (strcmp(comando, "END") == 0) return CMD_END;
    return CMD_UNKNOWN;
}

// Función auxiliar para verificar si una tabla tiene al menos una página modificada
static bool tabla_tiene_paginas_modificadas(t_tabla_paginas* tabla)
{
    if (tabla == NULL || tabla->paginas == NULL)
    {
        return false;
    }

    for (int i = 0; i < list_size(tabla->paginas); i++)
    {
        t_entrada_pagina* entrada = list_get(tabla->paginas, i);
        if (entrada != NULL && entrada->bit_modificado)
        {
            return true;
        }
    }

    return false;
}

int flush_todos_archivos_modificados(t_worker_estado* estado, const int query_id)
{
    if (estado == NULL || estado->memoria_interna == NULL)
    {
        return -1;
    }

    t_memoria_interna* memoria = estado->memoria_interna;
    if (memoria->tabla_de_paginas == NULL)
    {
        return 0; // No hay tablas de páginas, nada que hacer
    }

    // Obtener todos los file_tags (keys del diccionario)
    t_list* file_tags_list = dictionary_keys(memoria->tabla_de_paginas);
    if (file_tags_list == NULL || list_is_empty(file_tags_list))
    {
        if (file_tags_list != NULL)
        {
            list_destroy(file_tags_list);
        }
        return 0; // Diccionario vacío
    }

    int errores = 0;

    // Iterar sobre cada file_tag
    for (int i = 0; i < list_size(file_tags_list); i++)
    {
        char* file_tag = list_get(file_tags_list, i);
        t_tabla_paginas* tabla = dictionary_get(memoria->tabla_de_paginas, file_tag);

        // Verificar si la tabla tiene páginas modificadas
        if (tabla_tiene_paginas_modificadas(tabla))
        {
            log_debug(estado->logger, "## Query %d: Ejecutando FLUSH implícito para %s",
                      query_id, file_tag);

            // Construir instrucción FLUSH
            char instruccion_flush[256];
            snprintf(instruccion_flush, sizeof(instruccion_flush), "FLUSH %s", file_tag);

            // Ejecutar FLUSH (esto marcará todas las páginas como no modificadas)
            if (ejecutar_flush(estado, instruccion_flush, query_id) != 0)
            {
                log_error(estado->logger, "Error al ejecutar FLUSH implícito para %s", file_tag);
                errores++;
            }
        }
    }

    // Liberar la lista de keys
    list_destroy(file_tags_list);

    return errores > 0 ? -1 : 0; // Retornar -1 si hubo errores, 0 si no hubo errores
}

int ejecutar_query(t_worker_estado* estado, t_query_worker* query, char** instrucciones)
{
    // Validaciones de parámetros
    if (estado == NULL || query == NULL)
    {
        return -1;
    }

    if (instrucciones == NULL)
    {
        log_error(estado->logger, "Array de instrucciones es NULL");
        return -1;
    }

    if (query->pc < 0)
    {
        log_error(estado->logger, "PC inicial inválido: %d", query->pc);
        return -1;
    }

    // Verificar que hay al menos una instrucción en la posición inicial
    if (instrucciones[query->pc] == NULL)
    {
        log_error(estado->logger, "No hay instrucciones para ejecutar desde PC %d", query->pc);
        return -1;
    }

    // Ejecutar instrucciones desde el PC actual
    while (instrucciones[query->pc] != NULL)
    {
        const char* instruccion_actual = instrucciones[query->pc];

        // Log obligatorio - Fetch Instrucción
        // Remover salto de línea al final si existe
        char instruccion_limpia[512];
        strncpy(instruccion_limpia, instruccion_actual, sizeof(instruccion_limpia) - 1);
        instruccion_limpia[sizeof(instruccion_limpia) - 1] = '\0';

        // Quitar salto de línea al final (puede ser \n o \r\n)
        size_t len = strlen(instruccion_limpia);
        while (len > 0 && (instruccion_limpia[len - 1] == '\n' || instruccion_limpia[len - 1] == '\r'))
        {
            instruccion_limpia[len - 1] = '\0';
            len--;
        }

        log_info(estado->logger, "## Query %d: FETCH - Program Counter: %d - %s",
                 query->pid, query->pc, instruccion_limpia);

        // Ejecutar instrucción LIMPIA (sin \r\n al final)
        if (ejecutar_instruccion(estado, instruccion_limpia, query->pid) != 0)
        {
            log_error(estado->logger, "## Query %d: Error al ejecutar instrucción %d: %s",
                      query->pid, query->pc, instruccion_limpia);
            return -1;
        }

        // Log obligatorio - Instrucción realizada
        log_info(estado->logger, "## Query %d: - Instrucción realizada: %s",
                 query->pid, instruccion_limpia);

        // Incrementar PC después de ejecutar exitosamente
        query->pc++;

        // Verificar si la query fue interrumpida (por desalojo o desconexión)
        pthread_mutex_lock(&query->mutex_interrupcion);
        int interrumpida = query->interrumpida;
        pthread_mutex_unlock(&query->mutex_interrupcion);

        if (interrumpida)
        {
            log_info(estado->logger, "## Query %d: Desalojada por pedido del Master", query->pid);
            return -2; // Código especial para interrupción
        }
    }

    log_debug(estado->logger, "## Query %d: Finalizada exitosamente", query->pid);
    return 0;
}

int ejecutar_instruccion(t_worker_estado* estado, const char* instruccion, const int query_id)
{
    if (estado == NULL || instruccion == NULL)
    {
        return -1;
    }

    // Crear copia para tokenizar
    char instruccion_copia[512];
    strncpy(instruccion_copia, instruccion, sizeof(instruccion_copia) - 1);
    instruccion_copia[sizeof(instruccion_copia) - 1] = '\0';

    // Obtener comando
    char* comando = strtok(instruccion_copia, " ");
    if (comando == NULL)
    {
        log_error(estado->logger, "Instrucción vacía");
        return -1;
    }

    // Ejecutar según el comando
    switch (obtener_comando(comando))
    {
    case CMD_CREATE:
        return ejecutar_create(estado, instruccion, query_id);
    case CMD_TRUNCATE:
        return ejecutar_truncate(estado, instruccion, query_id);
    case CMD_WRITE:
        return ejecutar_write(estado, instruccion, query_id);
    case CMD_READ:
        return ejecutar_read(estado, instruccion, query_id);
    case CMD_TAG:
        return ejecutar_tag(estado, instruccion, query_id);
    case CMD_COMMIT:
        return ejecutar_commit(estado, instruccion, query_id);
    case CMD_FLUSH:
        return ejecutar_flush(estado, instruccion, query_id);
    case CMD_DELETE:
        return ejecutar_delete(estado, instruccion, query_id);
    case CMD_END:
        return ejecutar_end(estado, instruccion, query_id);
    default:
        log_error(estado->logger, "Comando no reconocido: %s", comando);
        return -1;
    }
}

// Implementaciones de cada instrucción
int ejecutar_create(t_worker_estado* estado, const char* instruccion, const int query_id)
{
    char instruccion_copia[512];
    strncpy(instruccion_copia, instruccion, sizeof(instruccion_copia) - 1);
    instruccion_copia[sizeof(instruccion_copia) - 1] = '\0';

    // Tokenizar la copia: saltar el comando y obtener file:tag
    strtok(instruccion_copia, " ");
    const char* file_tag = strtok(NULL, " ");

    if (file_tag == NULL)
    {
        log_error(estado->logger, "CREATE: Falta parámetro file:tag");
        return -1;
    }

    // Parsear file:tag
    char file_tag_copia[256];
    strncpy(file_tag_copia, file_tag, sizeof(file_tag_copia) - 1);
    file_tag_copia[sizeof(file_tag_copia) - 1] = '\0';

    char* nombre_archivo = strtok(file_tag_copia, ":");
    char* tag = strtok(NULL, ":");

    if (nombre_archivo == NULL || tag == NULL)
    {
        log_error(estado->logger, "CREATE: Formato incorrecto, debe ser file:tag");
        return -1;
    }

    // Construir parámetros y ejecutar operación
    parametros_operacion_t params = {
        .query_id = query_id,
        .nombre_archivo = nombre_archivo,
        .tag = tag
    };

    const int resultado = ejecutar_operacion_en_storage(estado->conexion_storage, OP_CREATE, &params, estado->logger,
                                                        "CREATE",
                                                        estado->ultimo_error, sizeof(estado->ultimo_error), NULL, 0);

    return resultado;
}

int ejecutar_truncate(t_worker_estado* estado, const char* instruccion, const int query_id)
{
    char instruccion_copia[512];
    strncpy(instruccion_copia, instruccion, sizeof(instruccion_copia) - 1);
    instruccion_copia[sizeof(instruccion_copia) - 1] = '\0';

    // Tokenizar la copia: saltar el comando
    strtok(instruccion_copia, " ");
    const char* file_tag = strtok(NULL, " ");
    const char* tam_str = strtok(NULL, " ");

    if (file_tag == NULL || tam_str == NULL)
    {
        log_error(estado->logger, "TRUNCATE: Faltan parámetros file:tag tamaño");
        return -1;
    }

    // Parsear file:tag
    char file_tag_copia[256];
    strncpy(file_tag_copia, file_tag, sizeof(file_tag_copia) - 1);
    file_tag_copia[sizeof(file_tag_copia) - 1] = '\0';

    char* nombre_archivo = strtok(file_tag_copia, ":");
    char* tag = strtok(NULL, ":");

    if (nombre_archivo == NULL || tag == NULL)
    {
        log_error(estado->logger, "TRUNCATE: Formato incorrecto, debe ser file:tag");
        return -1;
    }

    int tamanio = atoi(tam_str);

    // Validación: El tamaño debe ser múltiplo del tamaño de bloque
    if (tamanio % estado->memoria_interna->tam_pagina != 0)
    {
        log_error(estado->logger, "TRUNCATE: El tamaño (%d) debe ser múltiplo del tamaño de bloque (%d)",
                  tamanio, estado->memoria_interna->tam_pagina);
        return -1;
    }

    // Construir parámetros y ejecutar operación
    parametros_operacion_t params = {
        .query_id = query_id,
        .nombre_archivo = nombre_archivo,
        .tag = tag,
        .tamanio = tamanio
    };

    const int resultado = ejecutar_operacion_en_storage(estado->conexion_storage, OP_TRUNCATE, &params, estado->logger,
                                                        "TRUNCATE",
                                                        estado->ultimo_error, sizeof(estado->ultimo_error), NULL, 0);

    return resultado;
}

int ejecutar_write(t_worker_estado* estado, const char* instruccion, const int query_id)
{
    char instruccion_copia[512];
    strncpy(instruccion_copia, instruccion, sizeof(instruccion_copia) - 1);
    instruccion_copia[sizeof(instruccion_copia) - 1] = '\0';

    // Tokenizar la copia: saltar el comando
    strtok(instruccion_copia, " ");
    char* file_tag = strtok(NULL, " ");
    const char* direccion_str = strtok(NULL, " ");
    char* contenido = strtok(NULL, ""); // Resto del mensaje

    if (file_tag == NULL || direccion_str == NULL || contenido == NULL)
    {
        log_error(estado->logger, "WRITE: Faltan parámetros file:tag dirección contenido");
        return -1;
    }

    // Parsear file:tag
    char file_tag_copia[256];
    strncpy(file_tag_copia, file_tag, sizeof(file_tag_copia) - 1);
    file_tag_copia[sizeof(file_tag_copia) - 1] = '\0';

    char* nombre_archivo = strtok(file_tag_copia, ":");
    char* tag = strtok(NULL, ":");

    if (nombre_archivo == NULL || tag == NULL)
    {
        log_error(estado->logger, "WRITE: Formato incorrecto, debe ser file:tag");
        return -1;
    }

    const int direccion_base = atoi(direccion_str);
    const int tamanio_contenido = strlen(contenido);
    t_memoria_interna* memoria = estado->memoria_interna;

    // Escribir el contenido en la memoria interna (puede cruzar páginas).
    // Antes de cada acceso nos aseguramos de que la página actual esté cargada.
    int bytes_escritos_total = 0;
    int direccion_actual = direccion_base;
    const char* contenido_ptr = contenido;

    while (bytes_escritos_total < tamanio_contenido)
    {
        // Asegurar que la página correspondiente a direccion_actual esté en memoria
        int pagina_actual = direccion_actual / memoria->tam_pagina;
        if (!paginas_presentes_en_tabla(memoria, file_tag, pagina_actual))
        {
            // Log obligatorio - Bloque faltante en Memoria
            log_info(estado->logger, "Query %d: - Memoria Miss - File: %s - Tag: %s - Pagina: %d",
                     query_id, nombre_archivo, tag, pagina_actual);

            // Solicitar página al Storage con READ
            parametros_operacion_t params = {
                .query_id = query_id,
                .nombre_archivo = nombre_archivo,
                .tag = tag,
                .direccion_base = pagina_actual * memoria->tam_pagina,
                .tamanio = memoria->tam_pagina
            };

            // +1 para permitir el terminador '\0' que agrega el Storage en OP_READ
            char datos_storage[memoria->tam_pagina + 1];
            memset(datos_storage, 0, sizeof(datos_storage));

            if (ejecutar_operacion_en_storage(estado->conexion_storage, OP_READ, &params, estado->logger, "READ",
                                              estado->ultimo_error, sizeof(estado->ultimo_error),
                                              datos_storage, sizeof(datos_storage)) != 0)
            {
                log_error(estado->logger, "Error al solicitar página %d al Storage: %s", pagina_actual,
                          estado->ultimo_error);
                return -1;
            }

            // Cargar la página en memoria interna
            if (cargar_lectura_en_memoria(memoria, file_tag, pagina_actual, datos_storage,
                                          query_id, estado->logger, datos_storage, estado->conexion_storage) != 0)
            {
                log_error(estado->logger, "Error al cargar página %d en memoria", pagina_actual);
                return -1;
            }
        }

        // Aplicar retardo de memoria antes de la escritura
        if (estado->retardo_memoria > 0)
        {
            usleep(estado->retardo_memoria * 1000);
        }

        int bytes_escritos = escribir_en_memoria(memoria, file_tag, direccion_actual,
                                                 contenido_ptr, query_id, estado->logger);

        if (bytes_escritos <= 0)
        {
            log_error(estado->logger, "Error al escribir en memoria interna en dirección %d", direccion_actual);
            return -1;
        }

        bytes_escritos_total += bytes_escritos;
        direccion_actual += bytes_escritos;
        contenido_ptr += bytes_escritos;
    }

    log_debug(estado->logger, "WRITE ejecutado: %s en dirección %d -> [%.*s]",
              file_tag, direccion_base, tamanio_contenido, contenido);
    return 0;
}

int ejecutar_read(t_worker_estado* estado, const char* instruccion, const int query_id)
{
    char instruccion_copia[512];
    strncpy(instruccion_copia, instruccion, sizeof(instruccion_copia) - 1);
    instruccion_copia[sizeof(instruccion_copia) - 1] = '\0';

    // Tokenizar la copia: saltar el comando
    strtok(instruccion_copia, " ");
    char* file_tag = strtok(NULL, " ");
    const char* direccion_str = strtok(NULL, " ");
    const char* tam_str = strtok(NULL, " ");

    if (file_tag == NULL || direccion_str == NULL || tam_str == NULL)
    {
        log_error(estado->logger, "READ: Faltan parámetros file:tag dirección tamaño");
        return -1;
    }

    const int direccion_base = atoi(direccion_str);
    const int tamanio_solicitado = atoi(tam_str);

    // Parsear file:tag
    char file_tag_copia[256];
    strncpy(file_tag_copia, file_tag, sizeof(file_tag_copia) - 1);
    file_tag_copia[sizeof(file_tag_copia) - 1] = '\0';

    char* nombre_archivo = strtok(file_tag_copia, ":");
    char* tag = strtok(NULL, ":");

    if (nombre_archivo == NULL || tag == NULL)
    {
        log_error(estado->logger, "READ: Formato incorrecto, debe ser file:tag");
        return -1;
    }

    // Leer de memoria interna
    t_memoria_interna* memoria = estado->memoria_interna;

    // Leer el contenido de la memoria interna (puede cruzar páginas).
    // Antes de cada acceso nos aseguramos de que la página actual esté cargada.
    char buffer_completo[512];
    memset(buffer_completo, 0, sizeof(buffer_completo));

    int bytes_leidos_total = 0;
    int direccion_actual = direccion_base;
    char* buffer_ptr = buffer_completo;

    while (bytes_leidos_total < tamanio_solicitado && bytes_leidos_total < (int)sizeof(buffer_completo) - 1)
    {
        int bytes_restantes = tamanio_solicitado - bytes_leidos_total;
        int espacio_buffer = sizeof(buffer_completo) - 1 - bytes_leidos_total;
        int bytes_a_leer = (bytes_restantes < espacio_buffer) ? bytes_restantes : espacio_buffer;

        // Asegurar que la página correspondiente a direccion_actual esté en memoria
        int pagina_actual = direccion_actual / memoria->tam_pagina;
        if (!paginas_presentes_en_tabla(memoria, file_tag, pagina_actual))
        {
            // Log obligatorio - Bloque faltante en Memoria
            log_info(estado->logger, "Query %d: - Memoria Miss - File: %s - Tag: %s - Pagina: %d",
                     query_id, nombre_archivo, tag, pagina_actual);

            // Solicitar página al Storage con READ
            parametros_operacion_t params = {
                .query_id = query_id,
                .nombre_archivo = nombre_archivo,
                .tag = tag,
                .direccion_base = pagina_actual * memoria->tam_pagina,
                .tamanio = memoria->tam_pagina
            };

            // +1 para permitir el terminador '\0' que agrega el Storage en OP_READ
            char datos_storage[memoria->tam_pagina + 1];
            memset(datos_storage, 0, sizeof(datos_storage));

            if (ejecutar_operacion_en_storage(estado->conexion_storage, OP_READ, &params, estado->logger, "READ",
                                              estado->ultimo_error, sizeof(estado->ultimo_error),
                                              datos_storage, sizeof(datos_storage)) != 0)
            {
                log_error(estado->logger, "Error al solicitar página %d al Storage: %s", pagina_actual,
                          estado->ultimo_error);
                return -1;
            }

            // Cargar la página en memoria interna
            if (cargar_lectura_en_memoria(memoria, file_tag, pagina_actual, datos_storage,
                                          query_id, estado->logger, datos_storage, estado->conexion_storage) != 0)
            {
                log_error(estado->logger, "Error al cargar página %d en memoria", pagina_actual);
                return -1;
            }
        }

        // Aplicar retardo de memoria antes de cada acceso
        if (estado->retardo_memoria > 0)
        {
            usleep(estado->retardo_memoria * 1000);
        }

        int bytes_leidos = leer_de_memoria(memoria, file_tag, direccion_actual,
                                           buffer_ptr, bytes_a_leer, query_id, estado->logger);

        if (bytes_leidos <= 0)
        {
            log_error(estado->logger, "Error al leer de memoria interna en dirección %d", direccion_actual);
            return -1;
        }

        bytes_leidos_total += bytes_leidos;
        direccion_actual += bytes_leidos;
        buffer_ptr += bytes_leidos;
    }

    log_debug(estado->logger, "READ ejecutado: %s desde dirección %d tamaño %d -> [%.*s]",
              file_tag, direccion_base, tamanio_solicitado, bytes_leidos_total, buffer_completo);

    // Enviar resultado al Master
    t_mensaje_resultado_worker resultado = {
        .query_id = query_id,
    };
    strncpy(resultado.estado, "OK", sizeof(resultado.estado) - 1);
    resultado.estado[sizeof(resultado.estado) - 1] = '\0';

    // Formato: "file:tag|contenido" para que el Master pueda separar el archivo del contenido.
    // IMPORTANTE: no usar directamente "%.*s" con buffer_completo porque podría contener bytes '\0'
    // intermedios (relleno de página), lo que cortaría el string antes de tiempo.
    // Armamos el resultado manualmente, copiando exactamente bytes_leidos_total bytes.
    int offset = snprintf(resultado.resultado, sizeof(resultado.resultado), "%s|", file_tag);
    if (offset < 0) offset = 0;
    if (offset >= (int)sizeof(resultado.resultado))
    {
        // No hay espacio para contenido, devolvemos solo el file:tag
        resultado.resultado[sizeof(resultado.resultado) - 1] = '\0';
    }
    else
    {
        int max_copiables = (int)sizeof(resultado.resultado) - 1 - offset;
        int a_copiar = (bytes_leidos_total < max_copiables) ? bytes_leidos_total : max_copiables;

        for (int i = 0; i < a_copiar; i++)
        {
            char c = buffer_completo[i];
            // Si hubiera algún '\0' dentro de la página/leído, lo reemplazamos por '0'
            // para que el contenido resultante sea visible en los logs y no corte el string.
            if (c == '\0') c = '0';
            resultado.resultado[offset + i] = c;
        }
        resultado.resultado[offset + a_copiar] = '\0';
    }

    // Enviar el resultado al Master
    if (enviar_resultado_a_master(estado->conexion_master, &resultado, estado->logger) != 0)
    {
        log_error(estado->logger, "Error al enviar resultado de READ al Master");
        return -1;
    }

    return 0;
}

int ejecutar_tag(t_worker_estado* estado, const char* instruccion, const int query_id)
{
    char instruccion_copia[512];
    strncpy(instruccion_copia, instruccion, sizeof(instruccion_copia) - 1);
    instruccion_copia[sizeof(instruccion_copia) - 1] = '\0';

    // Tokenizar la copia: saltar el comando
    strtok(instruccion_copia, " ");
    const char* file_origen = strtok(NULL, " ");
    const char* file_destino = strtok(NULL, " ");

    if (file_origen == NULL || file_destino == NULL)
    {
        log_error(estado->logger, "TAG: Faltan parámetros file_origen:tag file_destino:tag");
        return -1;
    }

    // Parsear file_origen:tag
    char origen_copia[256];
    strncpy(origen_copia, file_origen, sizeof(origen_copia) - 1);
    origen_copia[sizeof(origen_copia) - 1] = '\0';

    char* nombre_origen = strtok(origen_copia, ":");
    char* tag_origen = strtok(NULL, ":");

    if (nombre_origen == NULL || tag_origen == NULL)
    {
        log_error(estado->logger, "TAG: Formato incorrecto en origen, debe ser file:tag");
        return -1;
    }

    // Parsear file_destino:tag
    char destino_copia[256];
    strncpy(destino_copia, file_destino, sizeof(destino_copia) - 1);
    destino_copia[sizeof(destino_copia) - 1] = '\0';

    char* nombre_destino = strtok(destino_copia, ":");
    char* tag_destino = strtok(NULL, ":");

    if (nombre_destino == NULL || tag_destino == NULL)
    {
        log_error(estado->logger, "TAG: Formato incorrecto en destino, debe ser file:tag");
        return -1;
    }

    // Construir parámetros y ejecutar operación
    parametros_operacion_t params = {
        .query_id = query_id,
        .nombre_archivo = nombre_origen,
        .tag = tag_origen,
        .nombre_destino = nombre_destino,
        .tag_destino = tag_destino
    };

    const int resultado = ejecutar_operacion_en_storage(estado->conexion_storage, OP_TAG, &params, estado->logger,
                                                        "TAG",
                                                        estado->ultimo_error, sizeof(estado->ultimo_error), NULL, 0);

    return resultado;
}

int ejecutar_commit(t_worker_estado* estado, const char* instruccion, const int query_id)
{
    char instruccion_copia[512];
    strncpy(instruccion_copia, instruccion, sizeof(instruccion_copia) - 1);
    instruccion_copia[sizeof(instruccion_copia) - 1] = '\0';

    // Tokenizar la copia: saltar el comando
    strtok(instruccion_copia, " ");
    char* file_tag = strtok(NULL, " ");

    if (file_tag == NULL)
    {
        log_error(estado->logger, "COMMIT: Falta parámetro file:tag");
        return -1;
    }

    // Ejecutar FLUSH implícito antes del COMMIT
    char flush_instruccion[256];
    snprintf(flush_instruccion, sizeof(flush_instruccion), "FLUSH %s", file_tag);
    if (ejecutar_flush(estado, flush_instruccion, query_id) != 0)
    {
        log_error(estado->logger, "Error en FLUSH implícito antes de COMMIT");
        return -1;
    }

    // Parsear file:tag
    char file_tag_copia[256];
    strncpy(file_tag_copia, file_tag, sizeof(file_tag_copia) - 1);
    file_tag_copia[sizeof(file_tag_copia) - 1] = '\0';

    char* nombre_archivo = strtok(file_tag_copia, ":");
    char* tag = strtok(NULL, ":");

    if (nombre_archivo == NULL || tag == NULL)
    {
        log_error(estado->logger, "COMMIT: Formato incorrecto, debe ser file:tag");
        return -1;
    }

    // Construir parámetros y ejecutar operación
    const parametros_operacion_t params = {
        .query_id = query_id,
        .nombre_archivo = nombre_archivo,
        .tag = tag
    };

    const int resultado = ejecutar_operacion_en_storage(estado->conexion_storage, OP_COMMIT, &params, estado->logger,
                                                        "COMMIT",
                                                        estado->ultimo_error, sizeof(estado->ultimo_error), NULL, 0);

    return resultado;
}

int ejecutar_flush(t_worker_estado* estado, const char* instruccion, const int query_id)
{
    char instruccion_copia[512];
    strncpy(instruccion_copia, instruccion, sizeof(instruccion_copia) - 1);
    instruccion_copia[sizeof(instruccion_copia) - 1] = '\0';

    // Tokenizar la copia: saltar el comando
    strtok(instruccion_copia, " ");
    const char* file_tag = strtok(NULL, " ");

    if (file_tag == NULL)
    {
        log_error(estado->logger, "FLUSH: Falta parámetro file:tag");
        return -1;
    }

    // Parsear file:tag
    char file_tag_copia[256];
    strncpy(file_tag_copia, file_tag, sizeof(file_tag_copia) - 1);
    file_tag_copia[sizeof(file_tag_copia) - 1] = '\0';

    char* nombre_archivo = strtok(file_tag_copia, ":");
    char* tag = strtok(NULL, ":");

    if (nombre_archivo == NULL || tag == NULL)
    {
        log_error(estado->logger, "FLUSH: Formato incorrecto, debe ser file:tag");
        return -1;
    }

    // TODO: Sincronizar memoria interna con Storage
    // El enunciado dice: "Persistirá todas las modificaciones realizadas en Memoria Interna"
    // Implementación requerida:
    //   1. Buscar en memoria interna todas las páginas MODIFICADAS del File:Tag
    //   2. Para cada página modificada:
    //      a. Leer contenido de la página desde memoria interna
    //      b. Enviar al Storage: WRITE file:tag direccion_pagina contenido
    //   3. Marcar todas las páginas como NO modificadas (clear dirty bit)
    //   4. Finalmente enviar FLUSH al Storage para confirmar
    // Buscar páginas modificadas en memoria interna
    t_memoria_interna* memoria = estado->memoria_interna;
    t_list* modificadas = paginas_modificadas_por_file(memoria, file_tag, estado->logger);
    if (modificadas == NULL)
    {
        log_error(estado->logger, "FLUSH: error al obtener páginas modificadas para %s", file_tag);
        return -1;
    }

    int tam_pagina = memoria->tam_pagina;
    int resultado_global = 0;
    bool flush_rechazado_por_commited = false;

    // Lee el contenido de cada página modificada y envía WRITE al Storage
    // IMPORTANTE: NO marcamos bit_modificado aquí, solo después del FLUSH exitoso
    for (int i = 0; i < list_size(modificadas); i++)
    {
        t_entrada_pagina* entrada = list_get(modificadas, i);
        if (entrada == NULL) continue;

        // Calcular dirección lógica de la página (en bytes)
        int direccion_pagina = entrada->numero_pagina * tam_pagina;

        // Leer contenido desde memoria física
        void* origen = memoria->memoria + (entrada->bloque * tam_pagina);
        // Asignar tam_pagina + 1 para agregar null terminator
        char* contenido = malloc(tam_pagina + 1);
        if (contenido == NULL)
        {
            log_error(estado->logger, "FLUSH: falla alloc contenido para página %d", entrada->numero_pagina);
            resultado_global = -1;
            break;
        }
        memcpy(contenido, origen, tam_pagina);
        contenido[tam_pagina] = '\0'; // Agregar null terminator

        // Construir parámetros para WRITE al Storage
        parametros_operacion_t params_write = {
            .query_id = query_id,
            .nombre_archivo = nombre_archivo,
            .tag = tag,
            .direccion_base = direccion_pagina,
            .tamanio = tam_pagina,
            .contenido = contenido
        };

        log_debug(estado->logger, "FLUSH: Query %d: Escribiendo página %d (bloque %d) al Storage, direccion %d",
                  query_id, entrada->numero_pagina, entrada->bloque, direccion_pagina);

        int r = ejecutar_operacion_en_storage(estado->conexion_storage, OP_WRITE, &params_write, estado->logger,
                                              "FLUSH_WRITE", estado->ultimo_error, sizeof(estado->ultimo_error), NULL,
                                              0);
        free(contenido);

        if (r != 0)
        {
            log_error(estado->logger, "FLUSH: Error al escribir página %d en Storage", entrada->numero_pagina);

            // Si el Storage rechazó la escritura porque el File:Tag está COMMITED,
            // marcamos las páginas como no modificadas para no reintentar el FLUSH
            // implícito una y otra vez sobre el mismo File:Tag.
            if (strcmp(estado->ultimo_error,
                       "ERROR: Escritura no permitida - File:Tag en estado COMMITED") == 0)
            {
                flush_rechazado_por_commited = true;
            }

            resultado_global = -1;
            break;
        }
    }

    if (resultado_global != 0)
    {
        // Si el error fue por File:Tag en estado COMMITED, consideramos que las
        // modificaciones ya fueron "intentadas enviar" y evitamos reintentar el FLUSH
        // en futuros desalojos o END: limpiamos los bits de modificado.
        if (flush_rechazado_por_commited)
        {
            for (int i = 0; i < list_size(modificadas); i++)
            {
                t_entrada_pagina* entrada = list_get(modificadas, i);
                if (entrada != NULL)
                {
                    entrada->bit_modificado = false;
                }
            }
            log_debug(estado->logger,
                      "Páginas de %s marcadas como no modificadas tras FLUSH rechazado por COMMITED",
                      file_tag);
        }

        list_destroy(modificadas);
        return -1;
    }

    // Finalmente notificar al Storage con un OP_FLUSH para confirmar
    parametros_operacion_t params = {
        .query_id = query_id,
        .nombre_archivo = nombre_archivo,
        .tag = tag
    };

    const int resultado = ejecutar_operacion_en_storage(estado->conexion_storage, OP_FLUSH, &params, estado->logger,
                                                        "FLUSH",
                                                        estado->ultimo_error, sizeof(estado->ultimo_error), NULL, 0);

    // Solo si FLUSH fue exitoso, marcar páginas como no modificadas
    if (resultado == 0)
    {
        for (int i = 0; i < list_size(modificadas); i++)
        {
            t_entrada_pagina* entrada = list_get(modificadas, i);
            if (entrada != NULL)
            {
                entrada->bit_modificado = false;
            }
        }
        log_debug(estado->logger, "Páginas de %s marcadas como no modificadas después de FLUSH exitoso", file_tag);
    }

    // Liberar la lista devuelta por paginas_modificadas_por_file
    list_destroy(modificadas);

    return resultado;
}

int ejecutar_delete(t_worker_estado* estado, const char* instruccion, const int query_id)
{
    char instruccion_copia[512];
    strncpy(instruccion_copia, instruccion, sizeof(instruccion_copia) - 1);
    instruccion_copia[sizeof(instruccion_copia) - 1] = '\0';

    // Tokenizar la copia: saltar el comando
    strtok(instruccion_copia, " ");
    const char* file_tag = strtok(NULL, " ");

    if (file_tag == NULL)
    {
        log_error(estado->logger, "DELETE: Falta parámetro file:tag");
        return -1;
    }

    // Parsear file:tag
    char file_tag_copia[256];
    strncpy(file_tag_copia, file_tag, sizeof(file_tag_copia) - 1);
    file_tag_copia[sizeof(file_tag_copia) - 1] = '\0';

    char* nombre_archivo = strtok(file_tag_copia, ":");
    char* tag = strtok(NULL, ":");

    if (nombre_archivo == NULL || tag == NULL)
    {
        log_error(estado->logger, "DELETE: Formato incorrecto, debe ser file:tag");
        return -1;
    }

    // Construir parámetros y ejecutar operación
    parametros_operacion_t params = {
        .query_id = query_id,
        .nombre_archivo = nombre_archivo,
        .tag = tag
    };

    const int resultado = ejecutar_operacion_en_storage(estado->conexion_storage, OP_DELETE, &params, estado->logger,
                                                        "DELETE",
                                                        estado->ultimo_error, sizeof(estado->ultimo_error), NULL, 0);

    return resultado;
}

int ejecutar_end(t_worker_estado* estado, const char* instruccion, const int query_id)
{
    // Ejecutar FLUSH implícito para TODOS los archivos modificados
    log_debug(estado->logger, "## Query %d: Ejecutando FLUSH implícito antes de END", query_id);
    if (flush_todos_archivos_modificados(estado, query_id) != 0)
    {
        log_warning(estado->logger, "## Query %d: Errores al ejecutar FLUSH implícito durante END", query_id);
        // No retornar error, continuar con END
    }

    // Enviar mensaje de finalización al Master con estado END
    t_mensaje_resultado_worker resultado = {
        .query_id = query_id,
    };
    strncpy(resultado.estado, "END", sizeof(resultado.estado) - 1);
    resultado.estado[sizeof(resultado.estado) - 1] = '\0';
    snprintf(resultado.resultado, sizeof(resultado.resultado), "Query finalizada exitosamente");

    // Enviar el resultado al Master
    if (enviar_resultado_a_master(estado->conexion_master, &resultado, estado->logger) != 0)
    {
        log_error(estado->logger, "Error al enviar mensaje END al Master");
        return -1;
    }

    log_debug(estado->logger, "END ejecutado: Query finalizada");
    return 0;
}
