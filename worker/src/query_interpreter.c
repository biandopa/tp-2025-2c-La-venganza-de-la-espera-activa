#include "../include/query_interpreter.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <commons/log.h>
#include "../include/memoria.h"
#include "../include/operaciones.h"

comando_t obtener_comando(const char* comando) {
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

int ejecutar_query(t_worker_estado* estado, t_query_worker* query, char** instrucciones) {
    // Validaciones de parámetros
    if (estado == NULL || query == NULL) {
        return -1;
    }
    
    if (instrucciones == NULL) {
        log_error(estado->logger, "Array de instrucciones es NULL");
        return -1;
    }
    
    if (query->pc < 0) {
        log_error(estado->logger, "PC inicial inválido: %d", query->pc);
        return -1;
    }
    
    // Verificar que hay al menos una instrucción en la posición inicial
    if (instrucciones[query->pc] == NULL) {
        log_error(estado->logger, "No hay instrucciones para ejecutar desde PC %d", query->pc);
        return -1;
    }
    
    // Ejecutar instrucciones desde el PC actual
    while (instrucciones[query->pc] != NULL) {        
        const char* instruccion_actual = instrucciones[query->pc];
        
        // Log obligatorio - Fetch Instrucción
        // Remover salto de línea al final si existe
        char instruccion_limpia[512];
        strncpy(instruccion_limpia, instruccion_actual, sizeof(instruccion_limpia) - 1);
        instruccion_limpia[sizeof(instruccion_limpia) - 1] = '\0';
        
        // Quitar salto de línea al final (puede ser \n o \r\n)
        size_t len = strlen(instruccion_limpia);
        while (len > 0 && (instruccion_limpia[len-1] == '\n' || instruccion_limpia[len-1] == '\r')) {
            instruccion_limpia[len-1] = '\0';
            len--;
        }
        
        log_info(estado->logger, "## Query %d: FETCH - Program Counter: %d - %s", 
                 query->pid, query->pc, instruccion_limpia);
        
        // Ejecutar instrucción LIMPIA (sin \r\n al final)
        if (ejecutar_instruccion(estado, instruccion_limpia, query->pid) != 0) {
            log_error(estado->logger, "## Query %d: Error al ejecutar instrucción %d: %s", 
                     query->pid, query->pc, instruccion_limpia);
            return -1;
        }
        
        // Log obligatorio - Instrucción realizada
        log_info(estado->logger, "## Query %d: - Instrucción realizada: %s", 
                 query->pid, instruccion_limpia);
        
        // Incrementar PC después de ejecutar exitosamente
        query->pc++;
                
        // TODO: Verificar interrupciones después de cada instrucción
    }

    log_debug(estado->logger, "## Query %d: Finalizada exitosamente", query->pid);
    return 0;
}

int ejecutar_instruccion(t_worker_estado* estado, const char* instruccion, const int query_id) {
    if (estado == NULL || instruccion == NULL) {
        return -1;
    }

    // Crear copia para tokenizar
    char instruccion_copia[512];
    strncpy(instruccion_copia, instruccion, sizeof(instruccion_copia) - 1);
    instruccion_copia[sizeof(instruccion_copia) - 1] = '\0';

    // Obtener comando
    char* comando = strtok(instruccion_copia, " ");
    if (comando == NULL) {
        log_error(estado->logger, "Instrucción vacía");
        return -1;
    }

    // Ejecutar según el comando
    switch (obtener_comando(comando)) {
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
int ejecutar_create(t_worker_estado* estado, const char* instruccion, const int query_id) {
    char instruccion_copia[512];
    strncpy(instruccion_copia, instruccion, sizeof(instruccion_copia) - 1);
    instruccion_copia[sizeof(instruccion_copia) - 1] = '\0';

    // Tokenizar la copia: saltar el comando y obtener file:tag
    strtok(instruccion_copia, " ");
    const char* file_tag = strtok(NULL, " ");
    
    if (file_tag == NULL) {
        log_error(estado->logger, "CREATE: Falta parámetro file:tag");
        return -1;
    }

    // Parsear file:tag
    char file_tag_copia[256];
    strncpy(file_tag_copia, file_tag, sizeof(file_tag_copia) - 1);
    file_tag_copia[sizeof(file_tag_copia) - 1] = '\0';
    
    char* nombre_archivo = strtok(file_tag_copia, ":");
    char* tag = strtok(NULL, ":");
    
    if (nombre_archivo == NULL || tag == NULL) {
        log_error(estado->logger, "CREATE: Formato incorrecto, debe ser file:tag");
        return -1;
    }

    // Construir parámetros y ejecutar operación
    parametros_operacion_t params = {
        .query_id = query_id,
        .nombre_archivo = nombre_archivo,
        .tag = tag
    };

    const int resultado = ejecutar_operacion_en_storage(estado->conexion_storage, OP_CREATE, &params, estado->logger, "CREATE");
    
    return resultado;
}

int ejecutar_truncate(t_worker_estado* estado, const char* instruccion, const int query_id) {
    char instruccion_copia[512];
    strncpy(instruccion_copia, instruccion, sizeof(instruccion_copia) - 1);
    instruccion_copia[sizeof(instruccion_copia) - 1] = '\0';

    // Tokenizar la copia: saltar el comando
    strtok(instruccion_copia, " ");
    const char* file_tag = strtok(NULL, " ");
    const char* tam_str = strtok(NULL, " ");
    
    if (file_tag == NULL || tam_str == NULL) {
        log_error(estado->logger, "TRUNCATE: Faltan parámetros file:tag tamaño");
        return -1;
    }

    // Parsear file:tag
    char file_tag_copia[256];
    strncpy(file_tag_copia, file_tag, sizeof(file_tag_copia) - 1);
    file_tag_copia[sizeof(file_tag_copia) - 1] = '\0';
    
    char* nombre_archivo = strtok(file_tag_copia, ":");
    char* tag = strtok(NULL, ":");
    
    if (nombre_archivo == NULL || tag == NULL) {
        log_error(estado->logger, "TRUNCATE: Formato incorrecto, debe ser file:tag");
        return -1;
    }

    int tamanio = atoi(tam_str);

    // Construir parámetros y ejecutar operación
    parametros_operacion_t params = {
        .query_id = query_id,
        .nombre_archivo = nombre_archivo,
        .tag = tag,
        .tamanio = tamanio
    };

    const int resultado = ejecutar_operacion_en_storage(estado->conexion_storage, OP_TRUNCATE, &params, estado->logger, "TRUNCATE");
    
    return resultado;
}

int ejecutar_write(t_worker_estado* estado, const char* instruccion, const int query_id) {
    char instruccion_copia[512];
    strncpy(instruccion_copia, instruccion, sizeof(instruccion_copia) - 1);
    instruccion_copia[sizeof(instruccion_copia) - 1] = '\0';

    // Tokenizar la copia: saltar el comando
    strtok(instruccion_copia, " ");
    char* file_tag = strtok(NULL, " ");
    const char* direccion_str = strtok(NULL, " ");
    char* contenido = strtok(NULL, ""); // Resto del mensaje

    // Parsear file:tag
    char file_tag_copia[256];
    strncpy(file_tag_copia, file_tag, sizeof(file_tag_copia) - 1);
    file_tag_copia[sizeof(file_tag_copia) - 1] = '\0';
    
    char* nombre_archivo = strtok(file_tag_copia, ":");
    char* tag = strtok(NULL, ":");    char* tag_origen = strtok(NULL, ":");
    
    if (file_tag == NULL || direccion_str == NULL || contenido == NULL) {
        log_error(estado->logger, "WRITE: Faltan parámetros file:tag dirección contenido");
        return -1;
    }

    const int direccion = atoi(direccion_str);
    
    // TODO: Verificar si tenemos todas las páginas necesarias en memoria interna
    // Si faltan páginas:
    //   1. Calcular qué páginas necesitamos para escribir en [direccion, direccion + strlen(contenido)]
    //   2. Verificar cuáles NO están en memoria usando tabla de páginas
    //   3. Solicitar páginas faltantes al Storage con READ
    //   4. Cargar páginas recibidas en memoria interna
    
    // Escribir en memoria interna
    t_memoria_interna* memoria = estado->memoria_interna;
    /*if (escribir_en_memoria(memoria, file_tag, direccion, contenido, strlen(contenido), query_id, estado->logger) != 0) {
        log_error(estado->logger, "Error al escribir en memoria interna");
        return -1;
    }*/


    //traer el tamanio de pagina
    int  tamanio =  strlen(contenido);
    int pagina_inicial = direccion / memoria->tam_pagina;
    int pagina_final = (direccion + tamanio - 1) / memoria->tam_pagina;
    int cantidad_paginas = (pagina_final - pagina_inicial) + 1;
    char buffer[512];


    for (int i = 0; i < cantidad_paginas; i++) {

        if( paginas_presentes_en_tabla(memoria, file_tag, pagina_inicial)){ 

            if (escribir_en_memoria(memoria, file_tag, pagina_inicial, buffer, query_id, estado->logger) != 0) {
                log_error(estado->logger, "Error al leer de memoria interna");
                return -1;
            }

        }else{
            //PARTE DEL ELSE
            // Construir parámetros y ejecutar operación
            parametros_operacion_t params = {
                .query_id = query_id,
                .nombre_archivo = nombre_archivo,
                .tag = tag_origen,
                .direccion_base = direccion,
                .tamanio = 10
            };
        
            const int resultado = ejecutar_operacion_en_storage(estado->conexion_storage, OP_WRITE, &params, estado->logger, "WRITE");
            //cargarla en memoria interna aca
            //cargar_escritura_en_memoria()
        }
        pagina_inicial ++;
    }

    log_debug(estado->logger, "WRITE ejecutado: %s en dirección %d -> [%s]", file_tag, direccion, contenido);
    return 0;
}

int ejecutar_read(t_worker_estado* estado, const char* instruccion, const int query_id) {
    char instruccion_copia[512];
    strncpy(instruccion_copia, instruccion, sizeof(instruccion_copia) - 1);
    instruccion_copia[sizeof(instruccion_copia) - 1] = '\0';

    // Tokenizar la copia: saltar el comando
    strtok(instruccion_copia, " ");
    char* file_tag = strtok(NULL, " ");
    const char* direccion_str = strtok(NULL, " ");
    const char* tam_str = strtok(NULL, " ");
    
    if (file_tag == NULL || direccion_str == NULL || tam_str == NULL) {
        log_error(estado->logger, "READ: Faltan parámetros file:tag dirección tamaño");
        return -1;
    }

    const int direccion = atoi(direccion_str);
    const int tamanio = atoi(tam_str);
    // Parsear file:tag
    char file_tag_copia[256];
    strncpy(file_tag_copia, file_tag, sizeof(file_tag_copia) - 1);
    file_tag_copia[sizeof(file_tag_copia) - 1] = '\0';
    
    char* nombre_archivo = strtok(file_tag_copia, ":");
    char* tag = strtok(NULL, ":");    char* tag_origen = strtok(NULL, ":");
    
    // TODO: Verificar si tenemos todas las páginas necesarias en memoria interna
    // Si faltan páginas:
    //   1. Calcular qué páginas necesitamos (direccion / tam_pagina hasta (direccion + tamanio) / tam_pagina)
    //   2. Verificar cuáles NO están en memoria usando tabla de páginas
    //   3. Solicitar páginas faltantes al Storage con READ
    //   4. Cargar páginas recibidas en memoria interna

    // FOR PARA VER SI CADA PAGINA ESTA O NO EN MEMORIA


    // Leer de memoria interna
    t_memoria_interna* memoria = estado->memoria_interna;
    //traer el tamanio de pagina
    int pagina_inicial = direccion / memoria->tam_pagina;
    int pagina_final = (direccion + tamanio - 1) / memoria->tam_pagina;
    int cantidad_paginas = (pagina_final - pagina_inicial) + 1;

    char buffer[512];
    /*if (leer_de_memoria(memoria, file_tag, direccion, buffer, tamanio, query_id, estado->logger) != 0) {
        log_error(estado->logger, "Error al leer de memoria interna");
        return -1;
    }*/

    for (int i = 0; i < cantidad_paginas; i++) {

        if( paginas_presentes_en_tabla(memoria, file_tag, pagina_inicial)){ 

            if (leer_de_memoria(memoria, file_tag, pagina_inicial, buffer, tamanio,query_id, estado->logger) != 0) {
                log_error(estado->logger, "Error al leer de memoria interna");
                return -1;
            }

        }else{
            //PARTE DEL ELSE
            // Construir parámetros y ejecutar operación
            parametros_operacion_t params = {
                .query_id = query_id,
                .nombre_archivo = nombre_archivo,
                .tag = tag_origen,
                .direccion_base = direccion,
                .tamanio = tamanio
            };
        
            const int resultado = ejecutar_operacion_en_storage(estado->conexion_storage, OP_READ, &params, estado->logger, "READ");
            //cargarla en memoria interna aca
            //cargar_lectura_en_memoria()
        }
        pagina_inicial ++;
    }


    log_debug(estado->logger, "READ ejecutado: %s desde dirección %d tamaño %d -> [%.*s]", 
             file_tag, direccion, tamanio, tamanio, buffer);

    // TODO: Enviar resultado al Master
    // El enunciado especifica: "deberá enviar dicha información al módulo Master"
    // Opciones:
    //   1. Usar la conexión master para enviar un mensaje con el contenido leído
    //   2. Agregar el contenido a una estructura de respuesta que se envía al finalizar la query
    //
    // Por ahora, el resultado se envía implícitamente en el mensaje de finalización al Master
    // pero debería implementarse un mecanismo explícito para enviar resultados parciales
    
    return 0;
}

int ejecutar_tag(t_worker_estado* estado, const char* instruccion, const int query_id) {
    char instruccion_copia[512];
    strncpy(instruccion_copia, instruccion, sizeof(instruccion_copia) - 1);
    instruccion_copia[sizeof(instruccion_copia) - 1] = '\0';

    // Tokenizar la copia: saltar el comando
    strtok(instruccion_copia, " ");
    const char* file_origen = strtok(NULL, " ");
    const char* file_destino = strtok(NULL, " ");
    
    if (file_origen == NULL || file_destino == NULL) {
        log_error(estado->logger, "TAG: Faltan parámetros file_origen:tag file_destino:tag");
        return -1;
    }

    // Parsear file_origen:tag
    char origen_copia[256];
    strncpy(origen_copia, file_origen, sizeof(origen_copia) - 1);
    origen_copia[sizeof(origen_copia) - 1] = '\0';
    
    char* nombre_origen = strtok(origen_copia, ":");
    char* tag_origen = strtok(NULL, ":");
    
    if (nombre_origen == NULL || tag_origen == NULL) {
        log_error(estado->logger, "TAG: Formato incorrecto en origen, debe ser file:tag");
        return -1;
    }

    // Parsear file_destino:tag
    char destino_copia[256];
    strncpy(destino_copia, file_destino, sizeof(destino_copia) - 1);
    destino_copia[sizeof(destino_copia) - 1] = '\0';
    
    char* nombre_destino = strtok(destino_copia, ":");
    char* tag_destino = strtok(NULL, ":");
    
    if (nombre_destino == NULL || tag_destino == NULL) {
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

    const int resultado = ejecutar_operacion_en_storage(estado->conexion_storage, OP_TAG, &params, estado->logger, "TAG");
    
    return resultado;
}

int ejecutar_commit(t_worker_estado* estado, const char* instruccion, const int query_id) {
    char instruccion_copia[512];
    strncpy(instruccion_copia, instruccion, sizeof(instruccion_copia) - 1);
    instruccion_copia[sizeof(instruccion_copia) - 1] = '\0';

    // Tokenizar la copia: saltar el comando
    strtok(instruccion_copia, " ");
    char* file_tag = strtok(NULL, " ");
    
    if (file_tag == NULL) {
        log_error(estado->logger, "COMMIT: Falta parámetro file:tag");
        return -1;
    }

    // Ejecutar FLUSH implícito antes del COMMIT
    char flush_instruccion[256];
    snprintf(flush_instruccion, sizeof(flush_instruccion), "FLUSH %s", file_tag);
    if (ejecutar_flush(estado, flush_instruccion, query_id) != 0) {
        log_error(estado->logger, "Error en FLUSH implícito antes de COMMIT");
        return -1;
    }

    // Parsear file:tag
    char file_tag_copia[256];
    strncpy(file_tag_copia, file_tag, sizeof(file_tag_copia) - 1);
    file_tag_copia[sizeof(file_tag_copia) - 1] = '\0';
    
    char* nombre_archivo = strtok(file_tag_copia, ":");
    char* tag = strtok(NULL, ":");
    
    if (nombre_archivo == NULL || tag == NULL) {
        log_error(estado->logger, "COMMIT: Formato incorrecto, debe ser file:tag");
        return -1;
    }

    // Construir parámetros y ejecutar operación
    const parametros_operacion_t params = {
        .query_id = query_id,
        .nombre_archivo = nombre_archivo,
        .tag = tag
    };

    const int resultado = ejecutar_operacion_en_storage(estado->conexion_storage, OP_COMMIT, &params, estado->logger, "COMMIT");
    
    return resultado;
}

int ejecutar_flush(t_worker_estado* estado, const char* instruccion, const int query_id) {
    char instruccion_copia[512];
    strncpy(instruccion_copia, instruccion, sizeof(instruccion_copia) - 1);
    instruccion_copia[sizeof(instruccion_copia) - 1] = '\0';

    // Tokenizar la copia: saltar el comando
    strtok(instruccion_copia, " ");
    const char* file_tag = strtok(NULL, " ");
    
    if (file_tag == NULL) {
        log_error(estado->logger, "FLUSH: Falta parámetro file:tag");
        return -1;
    }

    // Parsear file:tag
    char file_tag_copia[256];
    strncpy(file_tag_copia, file_tag, sizeof(file_tag_copia) - 1);
    file_tag_copia[sizeof(file_tag_copia) - 1] = '\0';
    
    char* nombre_archivo = strtok(file_tag_copia, ":");
    char* tag = strtok(NULL, ":");
    
    if (nombre_archivo == NULL || tag == NULL) {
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
    t_list* modificadas = paginas_modificadas_por_file(memoria, file_tag);
    if (modificadas == NULL) {
        log_error(estado->logger, "FLUSH: error al obtener páginas modificadas para %s", file_tag);
        return -1;
    }

    int tam_pagina = memoria->tam_pagina;
    int resultado_global = 0;

    // Lee el contenido de cada página modificada y envía WRITE al Storage
    for (int i = 0; i < list_size(modificadas); i++) {
        t_entrada_pagina* entrada = list_get(modificadas, i);
        if (entrada == NULL) continue;

        // Calcular dirección lógica de la página (en bytes)
        int direccion_pagina = entrada->numero_pagina * tam_pagina;

        // Leer contenido desde memoria física
        void* origen = memoria->memoria + (entrada->bloque * tam_pagina);
        char* contenido = malloc(tam_pagina);
        if (contenido == NULL) {
            log_error(estado->logger, "FLUSH: falla alloc contenido para página %d", entrada->numero_pagina);
            resultado_global = -1;
            break;
        }
        memcpy(contenido, origen, tam_pagina);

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

        int r = ejecutar_operacion_en_storage(estado->conexion_storage, OP_WRITE, &params_write, estado->logger, "FLUSH_WRITE");
        free(contenido);

        if (r != 0) {
            log_error(estado->logger, "FLUSH: Error al escribir página %d en Storage", entrada->numero_pagina);
            resultado_global = -1;
            break;
        }

        // Marcar como no modificada
        entrada->bit_modificado = false;
    }

    // Liberar la lista devuelta por paginas_modificadas_por_file
    list_destroy(modificadas);

    if (resultado_global != 0) {
        return -1;
    }

    // Finalmente notificar al Storage con un OP_FLUSH para confirmar
    parametros_operacion_t params = {
        .query_id = query_id,
        .nombre_archivo = nombre_archivo,
        .tag = tag
    };

    const int resultado = ejecutar_operacion_en_storage(estado->conexion_storage, OP_FLUSH, &params, estado->logger, "FLUSH");
    return resultado;
}

int ejecutar_delete(t_worker_estado* estado, const char* instruccion, const int query_id) {
    char instruccion_copia[512];
    strncpy(instruccion_copia, instruccion, sizeof(instruccion_copia) - 1);
    instruccion_copia[sizeof(instruccion_copia) - 1] = '\0';

    // Tokenizar la copia: saltar el comando
    strtok(instruccion_copia, " ");
    const char* file_tag = strtok(NULL, " ");
    
    if (file_tag == NULL) {
        log_error(estado->logger, "DELETE: Falta parámetro file:tag");
        return -1;
    }

    // Parsear file:tag
    char file_tag_copia[256];
    strncpy(file_tag_copia, file_tag, sizeof(file_tag_copia) - 1);
    file_tag_copia[sizeof(file_tag_copia) - 1] = '\0';
    
    char* nombre_archivo = strtok(file_tag_copia, ":");
    char* tag = strtok(NULL, ":");
    
    if (nombre_archivo == NULL || tag == NULL) {
        log_error(estado->logger, "DELETE: Formato incorrecto, debe ser file:tag");
        return -1;
    }

    // Construir parámetros y ejecutar operación
    parametros_operacion_t params = {
        .query_id = query_id,
        .nombre_archivo = nombre_archivo,
        .tag = tag
    };

    const int resultado = ejecutar_operacion_en_storage(estado->conexion_storage, OP_DELETE, &params, estado->logger, "DELETE");
    
    return resultado;
}

int ejecutar_end(t_worker_estado* estado, const char* instruccion, const int query_id) {
    // TODO: Ejecutar FLUSH implícito para TODOS los archivos modificados
    // El enunciado especifica: "Esta instrucción deberá ser ejecutada implícitamente...
    // Previo a realizar el desalojo de la Query del Worker (para todos los File:Tag eventualmente modificados)"
    // Implementación requerida:
    //   1. Recorrer la tabla de páginas de memoria interna
    //   2. Identificar todos los File:Tag únicos que tienen páginas modificadas
    //   3. Ejecutar FLUSH para cada uno de esos File:Tag
    
    // La notificación al Master ya se maneja en main.c después de ejecutar todas las instrucciones
    // enviando un mensaje de resultado con estado "OK"
    
    log_debug(estado->logger, "END ejecutado: Query finalizada");
    return 0;
}
