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
                                  const char* nombre_operacion, char* buffer_error, size_t tam_buffer_error,
                                  char* buffer_datos, size_t tam_buffer_datos) {
    if (conexion_storage == NULL || params == NULL || logger == NULL || nombre_operacion == NULL) {
        log_error(logger, "ejecutar_operacion_en_storage: Parámetros NULL");
        if (buffer_error != NULL && tam_buffer_error > 0) {
            snprintf(buffer_error, tam_buffer_error, "Parámetros NULL en operación");
        }
        return -1;
    }

    // Construir la operación como string
    char operacion[512];
    if (construir_operacion(tipo, params, operacion, sizeof(operacion)) != 0) {
        log_error(logger, "Error al construir operación %s", nombre_operacion);
        if (buffer_error != NULL && tam_buffer_error > 0) {
            snprintf(buffer_error, tam_buffer_error, "Error al construir operación %s", nombre_operacion);
        }
        return -1;
    }

    log_debug(logger, "Enviando operación %s al Storage: %s", nombre_operacion, operacion);

    // Serializar como string (longitud + datos) y enviar al Storage
    char buffer[1024];
    const ssize_t bytes_serializados = serializar_string(operacion, buffer, sizeof(buffer));
    
    if (bytes_serializados == -1) {
        log_error(logger, "Error al serializar operación %s", nombre_operacion);
        if (buffer_error != NULL && tam_buffer_error > 0) {
            snprintf(buffer_error, tam_buffer_error, "Error al serializar operación %s", nombre_operacion);
        }
        return -1;
    }

    const ssize_t bytes_enviados = enviar_mensaje(conexion_storage->storage_fd, buffer, bytes_serializados, logger);
    if (bytes_enviados == -1) {
        log_error(logger, "Error al enviar operación %s al Storage", nombre_operacion);
        if (buffer_error != NULL && tam_buffer_error > 0) {
            snprintf(buffer_error, tam_buffer_error, "Error al enviar operación %s al Storage", nombre_operacion);
        }
        return -1;
    }

    // Recibir respuesta del Storage
    char respuesta[1024];
    const ssize_t bytes_recibidos = recibir_respuesta_de_storage(conexion_storage, respuesta, sizeof(respuesta), logger);
    if (bytes_recibidos <= 0) {
        log_error(logger, "Error al recibir respuesta de %s del Storage", nombre_operacion);
        if (buffer_error != NULL && tam_buffer_error > 0) {
            snprintf(buffer_error, tam_buffer_error, "Error al recibir respuesta de %s del Storage", nombre_operacion);
        }
        return -1;
    }

    log_debug(logger, "Respuesta %s del Storage: %s", nombre_operacion, respuesta);

    // Verificar si la respuesta indica un error
    if (strncmp(respuesta, "ERROR|", 6) == 0) {
        // Extraer el mensaje de error (después de "ERROR|")
        const char* mensaje_error = respuesta + 6;
        log_error(logger, "## Query %d: %s RECHAZADO por Storage - %s", 
                  params->query_id, nombre_operacion, mensaje_error);
        
        // Guardar el mensaje de error en el buffer si se proporcionó
        if (buffer_error != NULL && tam_buffer_error > 0) {
            snprintf(buffer_error, tam_buffer_error, "%s", mensaje_error);
        }
        
        return -1;
    }

    // Si la operación fue exitosa y se proporcionó buffer_datos, procesar la respuesta
    // Para la operación READ, el Storage responde con el formato:
    // "READ|archivo:<FILE>|tag:<TAG>|bloque:<N>|contenido:<CONTENIDO>|exito:<0/1>"
    // En ese caso, al caller solo le interesa el <CONTENIDO>, no el mensaje completo.
    if (buffer_datos != NULL && tam_buffer_datos > 0)
    {
        if (tipo == OP_READ)
        {
            // Inicializar el buffer en vacío
            buffer_datos[0] = '\0';

            const char* clave_contenido = "contenido:";
            char* inicio_contenido = strstr(respuesta, clave_contenido);

            if (inicio_contenido != NULL)
            {
                inicio_contenido += strlen(clave_contenido);

                // El contenido termina antes del próximo '|' o al final de la cadena
                char* fin_contenido = strchr(inicio_contenido, '|');
                size_t longitud_contenido =
                    (fin_contenido != NULL) ? (size_t)(fin_contenido - inicio_contenido) : strlen(inicio_contenido);

                if (longitud_contenido >= (size_t)tam_buffer_datos)
                {
                    longitud_contenido = (size_t)tam_buffer_datos - 1;
                }

                memcpy(buffer_datos, inicio_contenido, longitud_contenido);
                buffer_datos[longitud_contenido] = '\0';
            }
            else
            {
                // Si por algún motivo no encontramos "contenido:", como fallback
                // copiamos la respuesta completa (comportamiento anterior)
                strncpy(buffer_datos, respuesta, tam_buffer_datos - 1);
                buffer_datos[tam_buffer_datos - 1] = '\0';
            }
        }
        else
        {
            // Resto de las operaciones: mantener el comportamiento original
            strncpy(buffer_datos, respuesta, tam_buffer_datos - 1);
            buffer_datos[tam_buffer_datos - 1] = '\0';
        }
    }

    return 0;
}
