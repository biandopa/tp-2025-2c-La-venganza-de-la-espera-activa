#include "../include/conexion_storage.h"
#include <commons/log.h>
#include <stdlib.h>
#include <string.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include "../../utils/include/conexiones.h"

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
    conexion->block_size = 0; // Se inicializa en 0, luego se actualiza con el valor del Storage

    // Identificarse con el Storage enviando tipo de cliente
    if (enviar_tipo_cliente(storage_fd, NEW_WORKER, logger) != 0) {
        log_error(logger, "Error al enviar tipo de cliente al Storage");
        cerrar_socket(storage_fd, logger);
        free(conexion);
        return NULL;
    }

    // Enviar worker_id
    log_debug(logger, "Enviando worker_id al Storage: '%s'", worker_id);
    
    // Serializar el worker_id como string (longitud + datos)
    char buffer[256];
    const ssize_t bytes_serializados = serializar_string(worker_id, buffer, sizeof(buffer));
    
    if (bytes_serializados == -1) {
        log_error(logger, "Error al serializar worker_id");
        cerrar_socket(storage_fd, logger);
        free(conexion);
        return NULL;
    }
    
    // Enviar el string serializado
    const ssize_t bytes_enviados = enviar_mensaje(storage_fd, buffer, bytes_serializados, logger);
    if (bytes_enviados == -1) {
        log_error(logger, "Error al enviar ID del Worker al Storage");
        cerrar_socket(storage_fd, logger);
        free(conexion);
        return NULL;
    }
    log_debug(logger, "Worker_id enviado exitosamente al Storage (%zd bytes)", bytes_enviados);

    // Recibir block_size del Storage como parte del handshake
    t_buffer* buffer_handshake = recibir_buffer(storage_fd, logger);
    if (buffer_handshake == NULL) {
        log_error(logger, "Error al recibir block_size del Storage");
        cerrar_socket(storage_fd, logger);
        free(conexion);
        return NULL;
    }
    
    const uint32_t block_size_recibido = buffer_read_uint32(buffer_handshake);
    conexion->block_size = (int)block_size_recibido;
    buffer_destroy(buffer_handshake);
    
    log_debug(logger, "Block_size recibido del Storage: %d bytes", conexion->block_size);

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


ssize_t recibir_respuesta_de_storage(t_conexion_storage* conexion, char* buffer, size_t tam_buffer, t_log* logger) {
    if (conexion == NULL || buffer == NULL || logger == NULL) {
        return -1;
    }

    if (!conexion->activa) {
        log_error(logger, "Conexión con Storage no está activa");
        return -1;
    }

    // Primero, leer los 4 bytes de longitud
    uint32_t longitud_red;
    log_debug(logger, "Worker: Antes de recv() para longitud");
    ssize_t bytes_leidos = recv(conexion->storage_fd, &longitud_red, sizeof(uint32_t), MSG_WAITALL);
    log_debug(logger, "Worker: recv() longitud retornó %zd bytes", bytes_leidos);
    log_debug(logger, "Worker: longitud_red (raw) = 0x%08X", longitud_red);
    
    if (bytes_leidos != sizeof(uint32_t)) {
        if (bytes_leidos == 0) {
            log_debug(logger, "Storage cerró la conexión");
            conexion->activa = 0;
            return 0;
        }
        log_error(logger, "Error al recibir longitud de respuesta del Storage (recibidos: %zd, esperados: %zu)", 
                  bytes_leidos, sizeof(uint32_t));
        return -1;
    }
    
    // Convertir la longitud de network byte order
    uint32_t longitud = ntohl(longitud_red);
    log_debug(logger, "Worker: longitud deserializada = %u", longitud);
    
    // Verificar que el buffer sea suficiente
    if (longitud >= tam_buffer) {
        log_error(logger, "Respuesta del Storage demasiado grande (%u bytes, buffer: %zu bytes)", longitud, tam_buffer);
        return -1;
    }
    
    // Leer exactamente 'longitud' bytes del contenido
    bytes_leidos = recv(conexion->storage_fd, buffer, longitud, MSG_WAITALL);
    if (bytes_leidos != (ssize_t)longitud) {
        log_error(logger, "Error al recibir contenido de respuesta del Storage (esperados: %u, recibidos: %zd)", 
                  longitud, bytes_leidos);
        return -1;
    }
    
    // Null-terminate
    buffer[longitud] = '\0';
    
    log_debug(logger, "Respuesta recibida del Storage: %s", buffer);
    return longitud;
}
