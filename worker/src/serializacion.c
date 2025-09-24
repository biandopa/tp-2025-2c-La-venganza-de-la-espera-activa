#include "../include/serializacion.h"
#include "../include/tipos.h"
#include "../../utils/include/conexiones.h"
#include <string.h>

ssize_t serializar_mensaje_de_master(const t_mensaje_a_master* mensaje, char* buffer, size_t tam_buffer) {
    if (mensaje == NULL || buffer == NULL) {
        return -1;
    }

    // Usar la función genérica de utils/conexiones
    return serializar_estructura(mensaje, buffer, sizeof(t_mensaje_a_master), tam_buffer);
}

int deserializar_mensaje_de_master(const char* buffer, size_t tamaño, t_mensaje_a_master* mensaje) {
    if (buffer == NULL || mensaje == NULL) {
        return -1;
    }

    // Usar la función genérica de utils/conexiones
    return deserializar_estructura(buffer, tamaño, mensaje, sizeof(t_mensaje_a_master));
}

ssize_t enviar_mensaje_a_master(const int socket_fd, const t_mensaje_a_master* mensaje, t_log* logger) {
    if (mensaje == NULL) {
        return -1;
    }

    char buffer[sizeof(t_mensaje_a_master)] = {0};

    const ssize_t bytes_serializados = serializar_mensaje_de_master(mensaje, buffer, sizeof(buffer));
    
    if (bytes_serializados == -1) {
        log_error(logger, "Error al serializar mensaje a master");
        return -1;
    }

    return enviar_mensaje_mejorado(socket_fd, buffer, sizeof(buffer), logger);
}

int recibir_mensaje_de_master(const int socket_fd, t_mensaje_a_master* mensaje, t_log* logger) {
    if (mensaje == NULL) {
        return -1;
    }

    char buffer[sizeof(t_mensaje_a_master)];
    const int resultado = recibir_mensaje_mejorado(socket_fd, buffer, sizeof(buffer), logger);
    
    if (resultado != 0) {
        return resultado; // Propagar error (-1 o -2)
    }

    return deserializar_mensaje_de_master(buffer, sizeof(buffer), mensaje);
}

ssize_t enviar_tipo_cliente(int socket_fd, const char* tipo_cliente, t_log* logger) {
    if (tipo_cliente == NULL) {
        return -1;
    }

    char buffer[512] = {0};

    const ssize_t bytes_serializados = serializar_string(tipo_cliente, buffer, sizeof(buffer));
    
    if (bytes_serializados == -1) {
        log_error(logger, "Error al serializar tipo de cliente");
        return -1;
    }

    return enviar_mensaje_mejorado(socket_fd, buffer, sizeof(buffer), logger);
}
