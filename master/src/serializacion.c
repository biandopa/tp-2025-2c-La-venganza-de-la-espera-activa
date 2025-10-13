#include "../include/serializacion.h"
#include "../include/tipos.h"
#include "../../utils/include/conexiones.h"
#include <string.h>
#include <stdlib.h>

/* ========================== SERIALIZACIÓN QUERY_CONTROL ========================== */

ssize_t serializar_mensaje(const t_mensaje_a_master* mensaje, char* buffer, size_t tam_buffer) {
    if (mensaje == NULL || buffer == NULL) {
        return -1;
    }

    // Usar la función genérica de utils/conexiones
    return serializar_estructura(mensaje, buffer, sizeof(t_mensaje_a_master), tam_buffer);
}

int deserializar_mensaje(const char* buffer, size_t tamaño, t_mensaje_a_master* mensaje) {
    if (buffer == NULL || mensaje == NULL) {
        return -1;
    }

    // Usar la función genérica de utils/conexiones
    return deserializar_estructura(buffer, tamaño, mensaje, sizeof(t_mensaje_a_master));
}

int recibir_mensaje_de_query_control(int socket_fd, t_mensaje_a_master* mensaje, t_log* logger) {
    if (mensaje == NULL) {
        return -1;
    }

    char buffer[sizeof(t_mensaje_a_master)];
    int resultado = recibir_mensaje_mejorado(socket_fd, buffer, sizeof(buffer), logger);
    
    if (resultado != 0) {
        return resultado; // Propagar error (-1 o -2)
    }

    return deserializar_mensaje(buffer, sizeof(buffer), mensaje);
}

/* ========================== SERIALIZACIÓN WORKER ========================== */

ssize_t serializar_mensaje_worker(const t_mensaje_worker* mensaje, char* buffer, size_t tam_buffer) {
    if (mensaje == NULL || buffer == NULL) {
        return -1;
    }

    // Usar la función genérica de utils/conexiones
    return serializar_estructura(mensaje, buffer, sizeof(t_mensaje_worker), tam_buffer);
}

int deserializar_mensaje_worker(const char* buffer, size_t tamaño, t_mensaje_worker* mensaje) {
    if (buffer == NULL || mensaje == NULL) {
        return -1;
    }

    // Usar la función genérica de utils/conexiones
    return deserializar_estructura(buffer, tamaño, mensaje, sizeof(t_mensaje_worker));
}

int recibir_mensaje_de_worker(int socket_fd, t_mensaje_worker* mensaje, t_log* logger) {
    if (mensaje == NULL) {
        return -1;
    }

    char buffer[sizeof(t_mensaje_worker)];
    int resultado = recibir_mensaje_mejorado(socket_fd, buffer, sizeof(buffer), logger);
    
    if (resultado != 0) {
        return resultado; // Propagar error (-1 o -2)
    }

    return deserializar_mensaje_worker(buffer, sizeof(buffer), mensaje);
}

ssize_t enviar_mensaje_a_worker_serializado(int socket_fd, const t_mensaje_worker* mensaje, t_log* logger) {
    if (mensaje == NULL) {
        return -1;
    }

    char buffer[sizeof(t_mensaje_worker)];
    ssize_t bytes_serializados = serializar_mensaje_worker(mensaje, buffer, sizeof(buffer));
    
    if (bytes_serializados == -1) {
        log_error(logger, "Error al serializar mensaje a worker");
        return -1;
    }

    return enviar_mensaje_mejorado(socket_fd, buffer, bytes_serializados, logger);
}

/* ========================== SERIALIZACIÓN MENSAJE A WORKER ========================== */

ssize_t serializar_mensaje_a_worker(const t_mensaje_a_worker* mensaje, char* buffer, size_t tam_buffer) {
    if (mensaje == NULL || buffer == NULL) {
        return -1;
    }

    // Usar la función genérica de utils/conexiones
    return serializar_estructura(mensaje, buffer, sizeof(t_mensaje_a_worker), tam_buffer);
}

ssize_t enviar_query_a_worker(int socket_fd, const t_mensaje_a_worker* mensaje, t_log* logger) {
    if (mensaje == NULL) {
        return -1;
    }

    char buffer[sizeof(t_mensaje_a_worker)];
    ssize_t bytes_serializados = serializar_mensaje_a_worker(mensaje, buffer, sizeof(buffer));
    
    if (bytes_serializados == -1) {
        log_error(logger, "Error al serializar mensaje a worker");
        return -1;
    }

    return enviar_mensaje_mejorado(socket_fd, buffer, bytes_serializados, logger);
}

