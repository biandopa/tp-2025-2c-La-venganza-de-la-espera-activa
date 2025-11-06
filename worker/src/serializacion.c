#include "../include/serializacion.h"
#include "../include/tipos.h"
#include "../../utils/include/conexiones.h"
#include <string.h>
#include <stdlib.h>

/* ----------------------- Implementación t_mensaje_worker_id ---------------------------------- */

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

    // Deserializar
    char* worker_id = buffer_read_string(buffer);
    if (worker_id == NULL) {
        free(mensaje);
        return NULL;
    }

    // Copiar al array de tamaño fijo
    strncpy(mensaje->worker_id, worker_id, sizeof(mensaje->worker_id) - 1);
    mensaje->worker_id[sizeof(mensaje->worker_id) - 1] = '\0';
    free(worker_id);

    return mensaje;
}

/* ----------------------- Implementación t_mensaje_de_master ---------------------------------- */

t_buffer* serializar_mensaje_de_master(const t_mensaje_de_master* mensaje) {
    if (mensaje == NULL) {
        return NULL;
    }

    // Calcular tamaño: string1 + int + int + string2
    uint32_t worker_id_len = strlen(mensaje->worker_id);
    uint32_t path_len = strlen(mensaje->path_query);
    uint32_t buffer_size = (sizeof(uint32_t) + worker_id_len) +  // worker_id
                           sizeof(uint32_t) +                      // query_id
                           sizeof(uint32_t) +                      // pc
                           (sizeof(uint32_t) + path_len);          // path_query

    // Crear buffer
    t_buffer* buffer = buffer_create(buffer_size);
    if (buffer == NULL) {
        return NULL;
    }

    // Serializar campo por campo
    if (buffer_add_string(buffer, mensaje->worker_id) != 0 ||
        buffer_add_uint32(buffer, (uint32_t)mensaje->query_id) != 0 ||
        buffer_add_uint32(buffer, (uint32_t)mensaje->pc) != 0 ||
        buffer_add_string(buffer, mensaje->path_query) != 0) {
        buffer_destroy(buffer);
        return NULL;
    }

    return buffer;
}

t_mensaje_de_master* deserializar_mensaje_de_master(t_buffer* buffer) {
    if (buffer == NULL) {
        return NULL;
    }

    buffer_reset(buffer);

    t_mensaje_de_master* mensaje = malloc(sizeof(t_mensaje_de_master));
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

    // Deserializar es_desalojo
    mensaje->es_desalojo = (int)buffer_read_uint32(buffer);

    return mensaje;
}

/* ----------------------- Implementación t_mensaje_resultado_worker ---------------------------------- */

t_buffer* serializar_resultado_worker(const t_mensaje_resultado_worker* resultado) {
    if (resultado == NULL) {
        return NULL;
    }

    // Calcular tamaño: int + int + string1 + string2
    uint32_t estado_len = strlen(resultado->estado);
    uint32_t resultado_len = strlen(resultado->resultado);
    uint32_t buffer_size = sizeof(uint32_t) +                      // query_id
                           sizeof(uint32_t) +                      // pc
                           (sizeof(uint32_t) + estado_len) +       // estado
                           (sizeof(uint32_t) + resultado_len);     // resultado

    // Crear buffer
    t_buffer* buffer = buffer_create(buffer_size);
    if (buffer == NULL) {
        return NULL;
    }

    // Serializar campo por campo
    if (buffer_add_uint32(buffer, (uint32_t)resultado->query_id) != 0 ||
        buffer_add_uint32(buffer, (uint32_t)resultado->pc) != 0 ||
        buffer_add_string(buffer, resultado->estado) != 0 ||
        buffer_add_string(buffer, resultado->resultado) != 0) {
        buffer_destroy(buffer);
        return NULL;
    }

    return buffer;
}

t_mensaje_resultado_worker* deserializar_resultado_worker(t_buffer* buffer) {
    if (buffer == NULL) {
        return NULL;
    }

    buffer_reset(buffer);

    t_mensaje_resultado_worker* resultado = malloc(sizeof(t_mensaje_resultado_worker));
    if (resultado == NULL) {
        return NULL;
    }

    // Deserializar query_id y pc
    resultado->query_id = (int)buffer_read_uint32(buffer);
    resultado->pc = (int)buffer_read_uint32(buffer);

    // Deserializar estado
    char* estado = buffer_read_string(buffer);
    if (estado == NULL) {
        free(resultado);
        return NULL;
    }
    strncpy(resultado->estado, estado, sizeof(resultado->estado) - 1);
    resultado->estado[sizeof(resultado->estado) - 1] = '\0';
    free(estado);

    // Deserializar resultado
    char* resultado_str = buffer_read_string(buffer);
    if (resultado_str == NULL) {
        free(resultado);
        return NULL;
    }
    strncpy(resultado->resultado, resultado_str, sizeof(resultado->resultado) - 1);
    resultado->resultado[sizeof(resultado->resultado) - 1] = '\0';
    free(resultado_str);

    return resultado;
}

