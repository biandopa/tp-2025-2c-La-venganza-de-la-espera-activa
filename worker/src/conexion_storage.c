#include "../include/conexion_storage.h"
#include "../../utils/include/conexiones.h"
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <arpa/inet.h>

t_conexion_storage* conectar_a_storage(char* ip_storage, char* puerto_storage, const char* worker_id, t_log* logger) {
    if (ip_storage == NULL || puerto_storage == NULL || worker_id == NULL || logger == NULL) {
        return NULL;
    }

    // Conectar al servidor Storage
    const int storage_fd = conectar_a_servidor(ip_storage, puerto_storage, logger);
    if (storage_fd == -1) {
        log_error(logger, "Error al conectar al Storage - IP: %s, Puerto: %s", ip_storage, puerto_storage);
        return NULL;
    }

    log_debug(logger, "Conexión al Storage exitosa - IP: %s, Puerto: %s", ip_storage, puerto_storage);

    // Crear estructura de conexión
    t_conexion_storage* conexion = malloc(sizeof(t_conexion_storage));
    if (conexion == NULL) {
        log_error(logger, "Error al asignar memoria para conexión con Storage");
        cerrar_socket(storage_fd, logger);
        return NULL;
    }

    conexion->storage_fd = storage_fd;
    strncpy(conexion->worker_id, worker_id, sizeof(conexion->worker_id) - 1);
    conexion->worker_id[sizeof(conexion->worker_id) - 1] = '\0';
    conexion->activa = 1;

    // Identificarse con el Storage enviando tipo de cliente
    if (enviar_tipo_cliente(storage_fd, NEW_WORKER, logger) != 0) {
        log_error(logger, "Error al enviar tipo de cliente al Storage");
        cerrar_socket(storage_fd, logger);
        free(conexion);
        return NULL;
    }

    // Enviar worker_id como string simple
    log_debug(logger, "Enviando worker_id al Storage: '%s'", worker_id);
    
    char buffer_serializado[256];
    const ssize_t bytes_serializados = serializar_string(worker_id, buffer_serializado, sizeof(buffer_serializado));
    if (bytes_serializados == -1) {
        log_error(logger, "Error al serializar worker_id");
        cerrar_socket(storage_fd, logger);
        free(conexion);
        return NULL;
    }

    const ssize_t bytes_enviados = enviar_mensaje_mejorado(storage_fd, buffer_serializado, bytes_serializados, logger);
    if (bytes_enviados == -1) {
        log_error(logger, "Error al enviar worker_id al Storage");
        cerrar_socket(storage_fd, logger);
        free(conexion);
        return NULL;
    }
    log_debug(logger, "Worker_id enviado exitosamente (%zd bytes)", bytes_enviados);

    return conexion;
}

void cerrar_conexion_storage(t_conexion_storage* conexion, t_log* logger) {
    if (conexion == NULL) {
        return;
    }

    if (conexion->activa) {
        cerrar_socket(conexion->storage_fd, logger);
        conexion->activa = 0;
        log_debug(logger, "Conexión con Storage cerrada para Worker %s", conexion->worker_id);
    }

    free(conexion);
}

int enviar_mensaje_a_storage(t_conexion_storage* conexion, const char* msg, t_log* logger) {
    if (conexion == NULL || msg == NULL || logger == NULL) {
        return -1;
    }

    if (!conexion->activa) {
        log_error(logger, "Conexión con Storage no está activa");
        return -1;
    }

    // Usar serialización con longitud para enviar la operación
    char buffer_serializado[512];
    const ssize_t bytes_serializados = serializar_string(msg, buffer_serializado, sizeof(buffer_serializado));
    if (bytes_serializados == -1) {
        log_error(logger, "Error al serializar operación");
        return -1;
    }

    const ssize_t bytes_enviados = enviar_mensaje_mejorado(conexion->storage_fd, buffer_serializado, bytes_serializados, logger);
    if (bytes_enviados == -1) {
        log_error(logger, "Error al enviar operación al Storage");
        return -1;
    }

    log_debug(logger, "Operación enviada exitosamente (%zd bytes)", bytes_enviados);
    return 0;
}

ssize_t recibir_respuesta_de_storage(t_conexion_storage* conexion, char* buffer, size_t tam_buffer, t_log* logger) {
    if (conexion == NULL || buffer == NULL || logger == NULL) {
        return -1;
    }

    if (!conexion->activa) {
        log_error(logger, "Conexión con Storage no está activa");
        return -1;
    }

    // Usar el protocolo de deserialización para recibir la respuesta
    char buffer_temp[512];
    
    // Recibir longitud del mensaje (4 bytes)
    ssize_t bytes_recibidos = recv(conexion->storage_fd, buffer_temp, sizeof(uint32_t), 0);
    if (bytes_recibidos != sizeof(uint32_t)) {
        if (bytes_recibidos == 0) {
            log_debug(logger, "Storage cerró la conexión");
            conexion->activa = 0;
            return 0;
        }
    }
    
    // Deserializar la longitud
    uint32_t longitud_red;
    memcpy(&longitud_red, buffer_temp, sizeof(uint32_t));
    const uint32_t longitud = ntohl(longitud_red);
    
    // Verificar que el buffer de destino sea suficientemente grande
    if (longitud >= tam_buffer) {
        log_error(logger, "Respuesta del Storage demasiado grande (%u bytes, buffer: %zu bytes)", longitud, tam_buffer);
        return -1;
    }
    
    // Recibir el mensaje
    bytes_recibidos = recv(conexion->storage_fd, buffer, longitud, 0);
    if (bytes_recibidos != (ssize_t)longitud) {
        log_error(logger, "Error al recibir respuesta del Storage");
        return -1;
    }
    
    // Null-terminate el mensaje
    buffer[longitud] = '\0';
    
    log_debug(logger, "Respuesta recibida del Storage: %s", buffer);
    return longitud;
}
