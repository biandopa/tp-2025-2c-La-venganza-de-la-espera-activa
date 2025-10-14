#include "../include/serializacion.h"
#include "../include/tipos.h"
#include "../../utils/include/conexiones.h"
#include <stdlib.h>
#include <string.h>

t_buffer* serializar_mensaje_de_master(const t_mensaje_a_master* mensaje) {
    if (mensaje == NULL) {
        return NULL;
    }

    // Calcular tamaño del buffer: string (4 bytes + longitud) + int (4 bytes)
    const uint32_t archivo_len = strlen(mensaje->archivo_query);
    const uint32_t buffer_size = sizeof(uint32_t) + archivo_len + sizeof(uint32_t);

    // Crear buffer
    t_buffer* buffer = buffer_create(buffer_size);
    if (buffer == NULL) {
        return NULL;
    }

    // Serializar campo por campo
    if (buffer_add_string(buffer, mensaje->archivo_query) != 0 ||
        buffer_add_uint32(buffer, (uint32_t)mensaje->prioridad) != 0) {
        buffer_destroy(buffer);
        return NULL;
    }

    return buffer;
}

t_mensaje_a_master* deserializar_mensaje_de_master(t_buffer* buffer) {
    if (buffer == NULL) {
        return NULL;
    }

    // Resetear offset para leer desde el principio
    buffer_reset(buffer);

    t_mensaje_a_master* mensaje = malloc(sizeof(t_mensaje_a_master));
    if (mensaje == NULL) {
        return NULL;
    }

    // Deserializar campo por campo
    char* archivo_query = buffer_read_string(buffer);
    if (archivo_query == NULL) {
        free(mensaje);
        return NULL;
    }

    // Copiar el string al array de tamaño fijo
    strncpy(mensaje->archivo_query, archivo_query, sizeof(mensaje->archivo_query) - 1);
    mensaje->archivo_query[sizeof(mensaje->archivo_query) - 1] = '\0';
    free(archivo_query);

    mensaje->prioridad = (int)buffer_read_uint32(buffer);

    return mensaje;
}

ssize_t enviar_mensaje_a_master(int socket_fd, const t_mensaje_a_master* mensaje, t_log* logger) {
    if (mensaje == NULL || logger == NULL) {
        return -1;
    }

    // Serializar mensaje
    t_buffer* buffer = serializar_mensaje_de_master(mensaje);
    if (buffer == NULL) {
        log_error(logger, "Error al serializar mensaje a master");
        return -1;
    }

    // Guardar el tamaño antes de enviar
    ssize_t bytes_a_enviar = sizeof(uint32_t) + buffer->offset;

    // Enviar buffer
    int resultado = enviar_buffer(socket_fd, buffer, logger);
    
    // Limpiar
    buffer_destroy(buffer);
    
    return (resultado == 0) ? bytes_a_enviar : -1;
}

int recibir_mensaje_de_master(int socket_fd, t_mensaje_a_master* mensaje, t_log* logger) {
    if (mensaje == NULL || logger == NULL) {
        return -1;
    }

    // Recibir buffer
    t_buffer* buffer = recibir_buffer(socket_fd, logger);
    if (buffer == NULL) {
        return -1;
    }

    // Deserializar mensaje
    t_mensaje_a_master* msg_temp = deserializar_mensaje_de_master(buffer);
    buffer_destroy(buffer);

    if (msg_temp == NULL) {
        log_error(logger, "Error al deserializar mensaje de master");
        return -1;
    }

    // Copiar al mensaje destino
    memcpy(mensaje, msg_temp, sizeof(t_mensaje_a_master));
    free(msg_temp);
    
    return 0;
}

/* ========================== SERIALIZACIÓN RESPUESTAS DE MASTER ========================== */

t_respuesta_master* deserializar_respuesta_master(t_buffer* buffer) {
    if (buffer == NULL) {
        return NULL;
    }

    buffer_reset(buffer);

    t_respuesta_master* respuesta = malloc(sizeof(t_respuesta_master));
    if (respuesta == NULL) {
        return NULL;
    }

    // Deserializar tipo
    char* tipo = buffer_read_string(buffer);
    if (tipo == NULL) {
        free(respuesta);
        return NULL;
    }
    strncpy(respuesta->tipo, tipo, sizeof(respuesta->tipo) - 1);
    respuesta->tipo[sizeof(respuesta->tipo) - 1] = '\0';
    free(tipo);

    // Deserializar archivo
    char* archivo = buffer_read_string(buffer);
    if (archivo == NULL) {
        free(respuesta);
        return NULL;
    }
    strncpy(respuesta->archivo, archivo, sizeof(respuesta->archivo) - 1);
    respuesta->archivo[sizeof(respuesta->archivo) - 1] = '\0';
    free(archivo);

    // Deserializar contenido
    char* contenido = buffer_read_string(buffer);
    if (contenido == NULL) {
        free(respuesta);
        return NULL;
    }
    strncpy(respuesta->contenido, contenido, sizeof(respuesta->contenido) - 1);
    respuesta->contenido[sizeof(respuesta->contenido) - 1] = '\0';
    free(contenido);

    return respuesta;
}

t_respuesta_master* recibir_respuesta_de_master(int socket_fd, t_log* logger) {
    if (logger == NULL) {
        return NULL;
    }

    // Recibir buffer
    t_buffer* buffer = recibir_buffer(socket_fd, logger);
    if (buffer == NULL) {
        log_error(logger, "Error al recibir buffer de respuesta del Master");
        return NULL;
    }

    // Deserializar
    t_respuesta_master* respuesta = deserializar_respuesta_master(buffer);
    buffer_destroy(buffer);

    if (respuesta == NULL) {
        log_error(logger, "Error al deserializar respuesta del Master");
        return NULL;
    }

    return respuesta;
}

