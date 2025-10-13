#include "../include/conexion_master.h"
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include "../../utils/include/conexiones.h"

t_conexion_master* conectar_a_master(const char* ip_master, const char* puerto_master, const char* worker_id, t_log* logger) {
    if (ip_master == NULL || puerto_master == NULL || worker_id == NULL || logger == NULL) {
        return NULL;
    }

    // Conectar al servidor Master
    const int master_fd = conectar_a_servidor((char*)ip_master, (char*)puerto_master, logger);
    if (master_fd == -1) {
        log_error(logger, "Error al conectar al Master - IP: %s, Puerto: %s", ip_master, puerto_master);
        return NULL;
    }

    // Crear estructura de conexión
    t_conexion_master* conexion = malloc(sizeof(t_conexion_master));
    if (conexion == NULL) {
        log_error(logger, "Error al asignar memoria para conexión con Master");
        cerrar_socket(master_fd, logger);
        return NULL;
    }

    conexion->master_fd = master_fd;
    strncpy(conexion->worker_id, worker_id, sizeof(conexion->worker_id) - 1);
    conexion->worker_id[sizeof(conexion->worker_id) - 1] = '\0';
    conexion->activa = 1;

    // Enviar tipo de cliente para que Master lo identifique
    if (enviar_tipo_cliente(master_fd, NEW_WORKER, logger) != 0) {
        log_error(logger, "Error al enviar tipo de cliente al Master");
        cerrar_socket(master_fd, logger);
        free(conexion);
        return NULL;
    }

    // Enviar ID del Worker al Master
    t_mensaje_worker_id worker_id_msg = {0};
    strncpy(worker_id_msg.worker_id, worker_id, sizeof(worker_id_msg.worker_id) - 1);
    worker_id_msg.worker_id[sizeof(worker_id_msg.worker_id) - 1] = '\0';

    if (enviar_mensaje_a_master(master_fd, &worker_id_msg, sizeof(worker_id_msg), logger) == -1) {
        log_error(logger, "Error al enviar ID del Worker al Master");
        cerrar_socket(master_fd, logger);
        free(conexion);
        return NULL;
    }

    log_debug(logger, "Worker %s conectado exitosamente a Master", worker_id);
    return conexion;
}

void cerrar_conexion_master(t_conexion_master* conexion, t_log* logger) {
    if (conexion == NULL) {
        return;
    }

    if (conexion->activa) {
        cerrar_socket(conexion->master_fd, logger);
        conexion->activa = 0;
        log_debug(logger, "Conexión con Master cerrada para Worker %s", conexion->worker_id);
    }

    free(conexion);
}

ssize_t enviar_mensaje_a_master(const int socket_fd, const void* mensaje, size_t mensaje_size, t_log* logger) {
    if (mensaje == NULL) {
        return -1;
    }

    char buffer[sizeof(t_mensaje_worker_id)] = {0};

    const ssize_t bytes_serializados = serializar_estructura(mensaje, buffer, mensaje_size, sizeof(buffer));

    if (bytes_serializados == -1) {
        log_error(logger, "Error al serializar mensaje a master");
        return -1;
    }

    return enviar_mensaje(socket_fd, buffer, sizeof(buffer), logger);
}

int recibir_mensaje_de_master(const int socket_fd, t_mensaje_de_master* mensaje, t_log* logger) {
    if (mensaje == NULL) {
        return -1;
    }

    char buffer[sizeof(t_mensaje_de_master)];
    const int resultado = recibir_mensaje(socket_fd, buffer, sizeof(buffer), logger);

    if (resultado != 0) {
        return resultado; // Propagar error (-1 o -2)
    }

    return deserializar_estructura(buffer, sizeof(buffer), mensaje, sizeof(t_mensaje_de_master));
}

int enviar_resultado_a_master(t_conexion_master* conexion, t_mensaje_resultado_worker* resultado, t_log* logger) {
    if (conexion == NULL || resultado == NULL || logger == NULL) {
        return -1;
    }

    if (!conexion->activa) {
        log_error(logger, "Conexión con Master no está activa");
        return -1;
    }

    // Serializar y enviar el mensaje de resultado
    char buffer[sizeof(t_mensaje_resultado_worker)];
    const ssize_t bytes_serializados = serializar_estructura(resultado, buffer, sizeof(t_mensaje_resultado_worker), sizeof(buffer));

    if (bytes_serializados == -1) {
        log_error(logger, "Error al serializar resultado para Master");
        return -1;
    }

    const ssize_t bytes_enviados = enviar_mensaje(conexion->master_fd, buffer, sizeof(buffer), logger);
    
    if (bytes_enviados == -1) {
        log_error(logger, "Error al enviar resultado al Master");
        return -1;
    }

    log_debug(logger, "Resultado de Query %d enviado al Master - Estado: %s", resultado->query_id, resultado->estado);
    return 0;
}
