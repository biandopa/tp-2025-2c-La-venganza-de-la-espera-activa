#include "../include/serializacion.h"
#include "../include/tipos.h"
#include "../../utils/include/conexiones.h"
#include <string.h>
#include <stdlib.h>

/* ========================== SERIALIZACIÓN QUERY_CONTROL ========================== */

t_buffer* serializar_mensaje_a_master(const t_mensaje_a_master* mensaje) {
    if (mensaje == NULL) {
        return NULL;
    }

    // Calcular tamaño: string (4 bytes + longitud) + int (4 bytes)
    uint32_t archivo_len = strlen(mensaje->archivo_query);
    uint32_t buffer_size = sizeof(uint32_t) + archivo_len + sizeof(uint32_t);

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

t_mensaje_a_master* deserializar_mensaje_a_master(t_buffer* buffer) {
    if (buffer == NULL) {
        return NULL;
    }

    buffer_reset(buffer);

    t_mensaje_a_master* mensaje = malloc(sizeof(t_mensaje_a_master));
    if (mensaje == NULL) {
        return NULL;
    }

    // Deserializar archivo_query
    char* archivo_query = buffer_read_string(buffer);
    if (archivo_query == NULL) {
        free(mensaje);
        return NULL;
    }
    strncpy(mensaje->archivo_query, archivo_query, sizeof(mensaje->archivo_query) - 1);
    mensaje->archivo_query[sizeof(mensaje->archivo_query) - 1] = '\0';
    free(archivo_query);

    // Deserializar prioridad
    mensaje->prioridad = (int)buffer_read_uint32(buffer);

    return mensaje;
}

int recibir_mensaje_de_query_control(int socket_fd, t_mensaje_a_master* mensaje, t_log* logger) {
    if (mensaje == NULL || logger == NULL) {
        return -1;
    }

    // Recibir buffer
    t_buffer* buffer = recibir_buffer(socket_fd, logger);
    if (buffer == NULL) {
        return -1;
    }

    // Deserializar mensaje
    t_mensaje_a_master* msg_temp = deserializar_mensaje_a_master(buffer);
    buffer_destroy(buffer);

    if (msg_temp == NULL) {
        log_error(logger, "Error al deserializar mensaje de query control");
        return -1;
    }

    // Copiar al mensaje destino
    memcpy(mensaje, msg_temp, sizeof(t_mensaje_a_master));
    free(msg_temp);

    return 0;
}

/* ========================== SERIALIZACIÓN RESPUESTA A QUERY CONTROL ========================== */

t_buffer* serializar_respuesta_master(const t_respuesta_master* respuesta) {
    if (respuesta == NULL) {
        return NULL;
    }

    // Calcular tamaño: string1 + string2 + string3
    uint32_t tipo_len = strlen(respuesta->tipo);
    uint32_t archivo_len = strlen(respuesta->archivo);
    uint32_t contenido_len = strlen(respuesta->contenido);
    uint32_t buffer_size = (sizeof(uint32_t) + tipo_len) +      // tipo
                           (sizeof(uint32_t) + archivo_len) +    // archivo
                           (sizeof(uint32_t) + contenido_len);   // contenido

    // Crear buffer
    t_buffer* buffer = buffer_create(buffer_size);
    if (buffer == NULL) {
        return NULL;
    }

    // Serializar campo por campo
    if (buffer_add_string(buffer, respuesta->tipo) != 0) {
        buffer_destroy(buffer);
        return NULL;
    }
    
    if (buffer_add_string(buffer, respuesta->archivo) != 0) {
        buffer_destroy(buffer);
        return NULL;
    }
    
    if (buffer_add_string(buffer, respuesta->contenido) != 0) {
        buffer_destroy(buffer);
        return NULL;
    }

    return buffer;
}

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

int enviar_respuesta_a_query_control(int socket_fd, const t_respuesta_master* respuesta, t_log* logger) {
    if (respuesta == NULL || logger == NULL) {
        return -1;
    }

    // Debug: verificar contenido de respuesta antes de serializar
    uint32_t tipo_len = strlen(respuesta->tipo);
    uint32_t archivo_len = strlen(respuesta->archivo);
    uint32_t contenido_len = strlen(respuesta->contenido);
    
    log_debug(logger, "Intentando serializar respuesta - Tipo: [%s] (len=%u), Archivo: [%s] (len=%u), Contenido: [%.50s...] (len=%u)",
             respuesta->tipo, tipo_len, respuesta->archivo, archivo_len, respuesta->contenido, contenido_len);

    // Serializar respuesta
    t_buffer* buffer = serializar_respuesta_master(respuesta);
    if (buffer == NULL) {
        log_error(logger, "Error al serializar respuesta a query control - Tipo: [%s] (len=%u), Archivo: [%s] (len=%u), Contenido len=%u",
                 respuesta->tipo, tipo_len, respuesta->archivo, archivo_len, contenido_len);
        return -1;
    }

    // Enviar buffer
    int resultado = enviar_buffer(socket_fd, buffer, logger);
    buffer_destroy(buffer);

    if (resultado != 0) {
        log_error(logger, "Error al enviar respuesta al query control");
        return -1;
    }

    return 0;
}

/* ========================== SERIALIZACIÓN WORKER_ID ========================== */

t_buffer* serializar_mensaje_worker_id(const t_mensaje_worker_id* mensaje) {
    if (mensaje == NULL) {
        return NULL;
    }

    // Calcular tamaño: string (4 bytes + longitud)
    uint32_t worker_id_len = strlen(mensaje->worker_id);
    uint32_t buffer_size = sizeof(uint32_t) + worker_id_len;

    // Crear buffer
    t_buffer* buffer = buffer_create(buffer_size);
    if (buffer == NULL) {
        return NULL;
    }

    // Serializar
    if (buffer_add_string(buffer, mensaje->worker_id) != 0) {
        buffer_destroy(buffer);
        return NULL;
    }

    return buffer;
}

t_mensaje_worker_id* deserializar_mensaje_worker_id(t_buffer* buffer) {
    if (buffer == NULL) {
        return NULL;
    }

    buffer_reset(buffer);

    t_mensaje_worker_id* mensaje = malloc(sizeof(t_mensaje_worker_id));
    if (mensaje == NULL) {
        return NULL;
    }

    // Deserializar worker_id
    char* worker_id = buffer_read_string(buffer);
    if (worker_id == NULL) {
        free(mensaje);
        return NULL;
    }
    strncpy(mensaje->worker_id, worker_id, sizeof(mensaje->worker_id) - 1);
    mensaje->worker_id[sizeof(mensaje->worker_id) - 1] = '\0';
    free(worker_id);

    return mensaje;
}

int recibir_worker_id(int socket_fd, t_mensaje_worker_id* mensaje, t_log* logger) {
    if (mensaje == NULL || logger == NULL) {
        return -1;
    }

    // Recibir buffer
    t_buffer* buffer = recibir_buffer(socket_fd, logger);
    if (buffer == NULL) {
        return -1;
    }

    // Deserializar mensaje
    t_mensaje_worker_id* msg_temp = deserializar_mensaje_worker_id(buffer);
    buffer_destroy(buffer);

    if (msg_temp == NULL) {
        log_error(logger, "Error al deserializar worker_id");
        return -1;
    }

    // Copiar al mensaje destino
    memcpy(mensaje, msg_temp, sizeof(t_mensaje_worker_id));
    free(msg_temp);

    return 0;
}

/* ========================== SERIALIZACIÓN RESULTADO WORKER ========================== */

t_buffer* serializar_resultado_worker(const t_mensaje_worker* mensaje) {
    if (mensaje == NULL) {
        return NULL;
    }

    // Calcular tamaño: int + int + string1 + string2
    uint32_t estado_len = strlen(mensaje->estado);
    uint32_t resultado_len = strlen(mensaje->resultado);
    uint32_t buffer_size = sizeof(uint32_t) +                      // id_query
                           sizeof(uint32_t) +                      // pc
                           (sizeof(uint32_t) + estado_len) +       // estado
                           (sizeof(uint32_t) + resultado_len);     // resultado

    // Crear buffer
    t_buffer* buffer = buffer_create(buffer_size);
    if (buffer == NULL) {
        return NULL;
    }

    // Serializar campo por campo
    if (buffer_add_uint32(buffer, (uint32_t)mensaje->id_query) != 0 ||
        buffer_add_uint32(buffer, (uint32_t)mensaje->pc) != 0 ||
        buffer_add_string(buffer, mensaje->estado) != 0 ||
        buffer_add_string(buffer, mensaje->resultado) != 0) {
        buffer_destroy(buffer);
        return NULL;
    }

    return buffer;
}

t_mensaje_worker* deserializar_resultado_worker(t_buffer* buffer) {
    if (buffer == NULL) {
        return NULL;
    }

    buffer_reset(buffer);

    t_mensaje_worker* mensaje = malloc(sizeof(t_mensaje_worker));
    if (mensaje == NULL) {
        return NULL;
    }

    // Deserializar id_query y pc
    mensaje->id_query = (int)buffer_read_uint32(buffer);
    mensaje->pc = (int)buffer_read_uint32(buffer);

    // Deserializar estado
    char* estado = buffer_read_string(buffer);
    if (estado == NULL) {
        free(mensaje);
        return NULL;
    }
    strncpy(mensaje->estado, estado, sizeof(mensaje->estado) - 1);
    mensaje->estado[sizeof(mensaje->estado) - 1] = '\0';
    free(estado);

    // Deserializar resultado
    char* resultado = buffer_read_string(buffer);
    if (resultado == NULL) {
        free(mensaje);
        return NULL;
    }
    strncpy(mensaje->resultado, resultado, sizeof(mensaje->resultado) - 1);
    mensaje->resultado[sizeof(mensaje->resultado) - 1] = '\0';
    free(resultado);

    return mensaje;
}

int recibir_resultado_de_worker(int socket_fd, t_mensaje_worker* mensaje, t_log* logger) {
    if (mensaje == NULL || logger == NULL) {
        return -1;
    }

    // Recibir buffer
    t_buffer* buffer = recibir_buffer(socket_fd, logger);
    if (buffer == NULL) {
        return -1;
    }

    // Deserializar mensaje
    t_mensaje_worker* msg_temp = deserializar_resultado_worker(buffer);
    buffer_destroy(buffer);

    if (msg_temp == NULL) {
        log_error(logger, "Error al deserializar resultado de worker");
        return -1;
    }

    // Copiar al mensaje destino
    memcpy(mensaje, msg_temp, sizeof(t_mensaje_worker));
    free(msg_temp);

    return 0;
}

// Alias para compatibilidad con código existente
int recibir_mensaje_de_worker(int socket_fd, t_mensaje_worker* mensaje, t_log* logger) {
    return recibir_resultado_de_worker(socket_fd, mensaje, logger);
}

/* ========================== SERIALIZACIÓN INSTRUCCIÓN A WORKER ========================== */

t_buffer* serializar_mensaje_a_worker(const t_mensaje_a_worker* mensaje) {
    if (mensaje == NULL) {
        return NULL;
    }

    // Calcular tamaño: string1 + int + int + string2 + int(es_desalojo)
    uint32_t worker_id_len = strlen(mensaje->worker_id);
    uint32_t path_len = strlen(mensaje->path_query);
    uint32_t buffer_size = (sizeof(uint32_t) + worker_id_len) +    // worker_id
                           sizeof(uint32_t) +                        // query_id
                           sizeof(uint32_t) +                        // pc
                           (sizeof(uint32_t) + path_len) +           // path_query
                           sizeof(uint32_t);                         // es_desalojo

    // Crear buffer
    t_buffer* buffer = buffer_create(buffer_size);
    if (buffer == NULL) {
        return NULL;
    }

    // Serializar campo por campo
    if (buffer_add_string(buffer, mensaje->worker_id) != 0 ||
        buffer_add_uint32(buffer, (uint32_t)mensaje->query_id) != 0 ||
        buffer_add_uint32(buffer, (uint32_t)mensaje->pc) != 0 ||
        buffer_add_string(buffer, mensaje->path_query) != 0 ||
        buffer_add_uint32(buffer, (uint32_t)mensaje->es_desalojo) != 0) {
        buffer_destroy(buffer);
        return NULL;
    }

    return buffer;
}

t_mensaje_a_worker* deserializar_mensaje_a_worker(t_buffer* buffer) {
    if (buffer == NULL) {
        return NULL;
    }

    buffer_reset(buffer);

    t_mensaje_a_worker* mensaje = malloc(sizeof(t_mensaje_a_worker));
    if (mensaje == NULL) {
        return NULL;
    }

    // Deserializar worker_id
    char* worker_id = buffer_read_string(buffer);
    if (worker_id == NULL) {
        free(mensaje);
        return NULL;
    }
    strncpy(mensaje->worker_id, worker_id, sizeof(mensaje->worker_id) - 1);
    mensaje->worker_id[sizeof(mensaje->worker_id) - 1] = '\0';
    free(worker_id);

    // Deserializar query_id y pc
    mensaje->query_id = (int)buffer_read_uint32(buffer);
    mensaje->pc = (int)buffer_read_uint32(buffer);

    // Deserializar path_query
    char* path_query = buffer_read_string(buffer);
    if (path_query == NULL) {
        free(mensaje);
        return NULL;
    }
    strncpy(mensaje->path_query, path_query, sizeof(mensaje->path_query) - 1);
    mensaje->path_query[sizeof(mensaje->path_query) - 1] = '\0';
    free(path_query);

    return mensaje;
}

int enviar_query_a_worker(int socket_fd, const t_mensaje_a_worker* mensaje, t_log* logger) {
    if (mensaje == NULL || logger == NULL) {
        return -1;
    }

    // Serializar mensaje
    t_buffer* buffer = serializar_mensaje_a_worker(mensaje);
    if (buffer == NULL) {
        log_error(logger, "Error al serializar mensaje a worker");
        return -1;
    }

    // Enviar buffer
    int resultado = enviar_buffer(socket_fd, buffer, logger);
    buffer_destroy(buffer);

    if (resultado != 0) {
        log_error(logger, "Error al enviar query al worker");
        return -1;
    }

    return 0;
}

