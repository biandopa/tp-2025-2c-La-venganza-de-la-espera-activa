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

void liberar_lista_instrucciones(t_list* instrucciones) {
    if (instrucciones == NULL) {
        return;
    }
    
    // Liberar cada instrucción individual
    for (int i = 0; i < list_size(instrucciones); i++) {
        void* instruccion = list_get(instrucciones, i);
        if (instruccion != NULL) {
            free(instruccion);
        }
    }
    
    // Destruir la lista
    list_destroy(instrucciones);
}

int ejecutar_query(t_worker_estado* estado, int query_id, int pc, const char* path_query) {
    if (estado == NULL || path_query == NULL) {
        return -1;
    }

    // Leer archivo de query
    t_list* instrucciones = leer_archivo_query(path_query, estado->logger);
    if (instrucciones == NULL) {
        log_error(estado->logger, "Error al leer archivo de query: %s", path_query);
        return -1;
    }

    // Ejecutar instrucciones desde el PC indicado
    int total_instrucciones = list_size(instrucciones);
    for (int i = pc; i < total_instrucciones; i++) {
        char* instruccion = list_get(instrucciones, i);
        if (instruccion == NULL) {
            continue;
        }

        log_debug(estado->logger, "Ejecutando instrucción %d: %s", i + 1, instruccion);

        // Ejecutar la instrucción
        if (ejecutar_instruccion(estado, instruccion) != 0) {
            log_error(estado->logger, "Error al ejecutar instrucción: %s", instruccion);
            liberar_lista_instrucciones(instrucciones);
            return -1;
        }

        // Aplicar retardo de memoria (en milisegundos)
        usleep(estado->retardo_memoria * 1000);
    }

    // Liberar lista de instrucciones
    liberar_lista_instrucciones(instrucciones);

    log_debug(estado->logger, "## Query %d: Finalizada exitosamente", query_id);
    return 0;
}

t_list* leer_archivo_query(const char* path_query, t_log* logger) {
    if (path_query == NULL || logger == NULL) {
        return NULL;
    }

    FILE* archivo = fopen(path_query, "r");
    if (archivo == NULL) {
        log_error(logger, "Error al abrir archivo de query: %s", path_query);
        return NULL;
    }

    t_list* instrucciones = list_create();
    char linea[512];
    int numero_linea = 0;

    while (fgets(linea, sizeof(linea), archivo) != NULL) {
        numero_linea++;
        
        // Eliminar salto de línea
        linea[strcspn(linea, "\r\n")] = '\0';
        
        // Saltar líneas vacías
        if (strlen(linea) == 0) {
            continue;
        }

        // Saltar comentarios (líneas que empiezan con #)
        if (linea[0] == '#') {
            continue;
        }

        // Crear copia de la línea para almacenar en la lista
        char* instruccion = malloc(strlen(linea) + 1);
        if (instruccion == NULL) {
            log_error(logger, "Error al asignar memoria para instrucción en línea %d", numero_linea);
            liberar_lista_instrucciones(instrucciones);
            fclose(archivo);
            return NULL;
        }
        strcpy(instruccion, linea);
        list_add(instrucciones, instruccion);
    }

    fclose(archivo);
    return instrucciones;
}

int ejecutar_instruccion(t_worker_estado* estado, const char* instruccion) {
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
        return ejecutar_create(estado, instruccion);
    case CMD_TRUNCATE:
        return ejecutar_truncate(estado, instruccion);
    case CMD_WRITE:
        return ejecutar_write(estado, instruccion);
    case CMD_READ:
        return ejecutar_read(estado, instruccion);
    case CMD_TAG:
        return ejecutar_tag(estado, instruccion);
    case CMD_COMMIT:
        return ejecutar_commit(estado, instruccion);
    case CMD_FLUSH:
        return ejecutar_flush(estado, instruccion);
    case CMD_DELETE:
        return ejecutar_delete(estado, instruccion);
    case CMD_END:
        return ejecutar_end(estado, instruccion);
    default:
        log_error(estado->logger, "Comando no reconocido: %s", comando);
        return -1;
    }
}

// Implementaciones de cada instrucción
int ejecutar_create(t_worker_estado* estado, const char* instruccion) {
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
        .nombre_archivo = nombre_archivo,
        .tag = tag
    };

    const int resultado = ejecutar_operacion_en_storage(estado->conexion_storage, OP_CREATE, &params, estado->logger, "CREATE");
    
    return resultado;
}

int ejecutar_truncate(t_worker_estado* estado, const char* instruccion) {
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
        .nombre_archivo = nombre_archivo,
        .tag = tag,
        .tamanio = tamanio
    };

    const int resultado = ejecutar_operacion_en_storage(estado->conexion_storage, OP_TRUNCATE, &params, estado->logger, "TRUNCATE");
    
    return resultado;
}

int ejecutar_write(t_worker_estado* estado, const char* instruccion) {
    char instruccion_copia[512];
    strncpy(instruccion_copia, instruccion, sizeof(instruccion_copia) - 1);
    instruccion_copia[sizeof(instruccion_copia) - 1] = '\0';

    // Tokenizar la copia: saltar el comando
    strtok(instruccion_copia, " ");
    char* file_tag = strtok(NULL, " ");
    const char* direccion_str = strtok(NULL, " ");
    char* contenido = strtok(NULL, ""); // Resto del mensaje
    
    if (file_tag == NULL || direccion_str == NULL || contenido == NULL) {
        log_error(estado->logger, "WRITE: Faltan parámetros file:tag dirección contenido");
        return -1;
    }

    const int direccion = atoi(direccion_str);
    
    // Escribir en memoria interna
    t_memoria_interna* memoria = estado->memoria_interna;
    if (escribir_en_memoria(memoria, file_tag, direccion, contenido, strlen(contenido), estado->logger) != 0) {
        log_error(estado->logger, "Error al escribir en memoria interna");
        return -1;
    }

    log_debug(estado->logger, "WRITE ejecutado: %s en dirección %d -> %s", file_tag, direccion, contenido);
    return 0;
}

int ejecutar_read(t_worker_estado* estado, const char* instruccion) {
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
    int tamanio = atoi(tam_str);
    
    // Leer de memoria interna
    t_memoria_interna* memoria = estado->memoria_interna;
    char buffer[512];
    if (leer_de_memoria(memoria, file_tag, direccion, buffer, tamanio, estado->logger) != 0) {
        log_error(estado->logger, "Error al leer de memoria interna");
        return -1;
    }

    // TODO: Implementar envío de resultado al Master
    // char mensaje[512];
    // snprintf(mensaje, sizeof(mensaje), "READ_RESULT|%s|%d|%d|%s", file_tag, direccion, tamanio, buffer);
    // enviar_al_master(estado->conexion_master, mensaje, estado->logger);
    
    log_debug(estado->logger, "READ ejecutado: %s desde dirección %d tamaño %d -> %s", file_tag, direccion, tamanio, buffer);
    return 0;
}

int ejecutar_tag(t_worker_estado* estado, const char* instruccion) {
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
        .nombre_archivo = nombre_origen,
        .tag = tag_origen,
        .nombre_destino = nombre_destino,
        .tag_destino = tag_destino
    };

    const int resultado = ejecutar_operacion_en_storage(estado->conexion_storage, OP_TAG, &params, estado->logger, "TAG");
    
    return resultado;
}

int ejecutar_commit(t_worker_estado* estado, const char* instruccion) {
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
    if (ejecutar_flush(estado, flush_instruccion) != 0) {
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
        .nombre_archivo = nombre_archivo,
        .tag = tag
    };

    const int resultado = ejecutar_operacion_en_storage(estado->conexion_storage, OP_COMMIT, &params, estado->logger, "COMMIT");
    
    return resultado;
}

int ejecutar_flush(t_worker_estado* estado, const char* instruccion) {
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

    // Construir parámetros y ejecutar operación
    parametros_operacion_t params = {
        .nombre_archivo = nombre_archivo,
        .tag = tag
    };

    const int resultado = ejecutar_operacion_en_storage(estado->conexion_storage, OP_FLUSH, &params, estado->logger, "FLUSH");
    
    return resultado;
}

int ejecutar_delete(t_worker_estado* estado, const char* instruccion) {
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
        .nombre_archivo = nombre_archivo,
        .tag = tag
    };

    const int resultado = ejecutar_operacion_en_storage(estado->conexion_storage, OP_DELETE, &params, estado->logger, "DELETE");
    
    return resultado;
}

int ejecutar_end(t_worker_estado* estado, const char* instruccion) {
    // Ejecutar FLUSH implícito para todos los archivos modificados
    // TODO: Implementar flush de todos los archivos modificados
    
    // Enviar mensaje de finalización al Master
    // TODO: Implementar envío de END al Master
    
    log_debug(estado->logger, "END ejecutado: Query finalizada");
    return 0;
}
