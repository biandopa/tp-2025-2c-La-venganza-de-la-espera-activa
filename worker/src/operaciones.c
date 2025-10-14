#include "../include/operaciones.h"
#include "../include/conexion_storage.h"
#include "../../utils/include/conexiones.h"
#include <stdio.h>
#include <string.h>

int construir_operacion(tipo_operacion_t tipo, const parametros_operacion_t* params,
                        char* buffer, const size_t buffer_size) {
    if (buffer == NULL || params == NULL) {
        return -1;
    }

    switch (tipo) {
        case OP_CREATE:
            snprintf(buffer, buffer_size, "QUERY_ID %d CREATE %s:%s", params->query_id, params->nombre_archivo, params->tag);
            break;
        
        case OP_TRUNCATE:
            snprintf(buffer, buffer_size, "QUERY_ID %d TRUNCATE %s:%s %d", params->query_id, params->nombre_archivo, params->tag, params->tamanio);
            break;
        
        case OP_WRITE:
            snprintf(buffer, buffer_size, "QUERY_ID %d WRITE %s:%s %d %s", params->query_id, params->nombre_archivo, params->tag, 
                     params->direccion_base, params->contenido);
            break;
        
        case OP_READ:
            snprintf(buffer, buffer_size, "QUERY_ID %d READ %s:%s %d %d", params->query_id, params->nombre_archivo, params->tag, 
                     params->direccion_base, params->tamanio);
            break;
        
        case OP_COMMIT:
            snprintf(buffer, buffer_size, "QUERY_ID %d COMMIT %s:%s", params->query_id, params->nombre_archivo, params->tag);
            break;
        
        case OP_DELETE:
            snprintf(buffer, buffer_size, "QUERY_ID %d DELETE %s:%s", params->query_id, params->nombre_archivo, params->tag);
            break;
        
        case OP_TAG:
            snprintf(buffer, buffer_size, "QUERY_ID %d TAG %s:%s %s:%s", params->query_id, params->nombre_archivo, params->tag,
                    params->nombre_destino, params->tag_destino);
            break;
        
        case OP_FLUSH:
            snprintf(buffer, buffer_size, "QUERY_ID %d FLUSH %s:%s", params->query_id, params->nombre_archivo, params->tag);
            break;
        
        default:
            return -1;
    }

    return 0;
}

int ejecutar_operacion_en_storage(t_conexion_storage* conexion_storage, tipo_operacion_t tipo,
                                  const parametros_operacion_t* params, t_log* logger,
                                  const char* nombre_operacion) {
    if (conexion_storage == NULL || params == NULL || logger == NULL || nombre_operacion == NULL) {
        log_error(logger, "ejecutar_operacion_en_storage: Parámetros NULL");
        return -1;
    }

    // Construir la operación como string
    char operacion[512];
    if (construir_operacion(tipo, params, operacion, sizeof(operacion)) != 0) {
        log_error(logger, "Error al construir operación %s", nombre_operacion);
        return -1;
    }

    log_debug(logger, "Enviando operación %s al Storage: %s", nombre_operacion, operacion);

    // Serializar como string (longitud + datos) y enviar al Storage
    char buffer[1024];
    const ssize_t bytes_serializados = serializar_string(operacion, buffer, sizeof(buffer));
    
    if (bytes_serializados == -1) {
        log_error(logger, "Error al serializar operación %s", nombre_operacion);
        return -1;
    }

    const ssize_t bytes_enviados = enviar_mensaje(conexion_storage->storage_fd, buffer, bytes_serializados, logger);
    if (bytes_enviados == -1) {
        log_error(logger, "Error al enviar operación %s al Storage", nombre_operacion);
        return -1;
    }

    // Recibir respuesta del Storage
    char respuesta[512];
    const ssize_t bytes_recibidos = recibir_respuesta_de_storage(conexion_storage, respuesta, sizeof(respuesta), logger);
    if (bytes_recibidos <= 0) {
        log_error(logger, "Error al recibir respuesta de %s del Storage", nombre_operacion);
        return -1;
    }

    log_debug(logger, "Respuesta %s del Storage: %s", nombre_operacion, respuesta);

    return 0;
}
