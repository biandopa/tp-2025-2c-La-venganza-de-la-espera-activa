#include "../include/conexiones.h"
#include "../include/error_codes.h"
#include <netdb.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>

int crear_servidor(int puerto, int backlog, t_log* logger) {
    // Crear socket
    const int server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd == -1) {
        log_error(logger, "Error al crear el socket servidor");
        return -1;
    }

    // Configurar dirección del servidor
    struct sockaddr_in server_addr;
    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = INADDR_ANY;
    server_addr.sin_port = htons(puerto);

    // Bindear socket
    if (bind(server_fd, (struct sockaddr*)&server_addr, sizeof(server_addr)) == -1) {
        log_error(logger, "No se pudo bindear el socket en el puerto %d", puerto);
        close(server_fd);
        return -1;
    }

    // Poner en modo listen
    if (listen(server_fd, backlog) == -1) {
        log_error(logger, "Error al poner el socket en modo listen");
        close(server_fd);
        return -1;
    }

    log_info(logger, "Servidor creado exitosamente en puerto %d", puerto);
    return server_fd;
}

int aceptar_conexion(int server_fd, t_log* logger) {
    struct sockaddr_in cliente_addr;
    socklen_t addr_size = sizeof(cliente_addr);

    const int cliente_fd = accept(server_fd, (struct sockaddr*)&cliente_addr, &addr_size);
    if (cliente_fd == -1) {
        // Manejar errores específicos usando errno
        switch (errno) {
            case EWOULDBLOCK:
            #if EWOULDBLOCK != EAGAIN
            case EAGAIN:
            #endif
                log_debug(logger, "No hay conexiones pendientes en el socket");
                return ACCEPT_ERROR_NO_PENDING;
                
            case ECONNABORTED:
                log_warning(logger, "Conexión abortada por el cliente antes de completarse");
                return ACCEPT_ERROR_CONN_ABORTED;
                
            case EINTR:
                log_debug(logger, "accept() interrumpido por señal");
                return ACCEPT_ERROR_INTERRUPTED;
                
            case EBADF:
                log_debug(logger, "Socket cerrado durante accept() - probablemente shutdown del programa");
                return ACCEPT_ERROR_SOCKET_CLOSED;
                
            case ENOTSOCK:
                log_error(logger, "El descriptor no es un socket válido");
                return ACCEPT_ERROR_NOT_SOCKET;
                
            case EOPNOTSUPP:
                log_error(logger, "El socket no es de tipo SOCK_STREAM");
                return ACCEPT_ERROR_WRONG_TYPE;
                
            default:
                log_error(logger, "Error desconocido al aceptar conexión: %s", strerror(errno));
                return ACCEPT_ERROR_UNKNOWN;
        }
    }

    char* ip_cliente = inet_ntoa(cliente_addr.sin_addr);
    log_debug(logger, "Cliente conectado desde IP: %s", ip_cliente);
    
    return cliente_fd;
}

int conectar_a_servidor(char* ip, char* puerto, t_log* logger) {
    struct addrinfo hints = {0}, *server_info;
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;

    // Obtener información del servidor
    if (getaddrinfo(ip, puerto, &hints, &server_info) != 0) {
        log_error(logger, "Error al obtener información del servidor (getaddrinfo) - IP: %s, Puerto: %s", ip, puerto);
        return -1;
    }

    // Crear socket cliente
    int cliente_fd = socket(server_info->ai_family, server_info->ai_socktype, server_info->ai_protocol);
    if (cliente_fd == -1) {
        log_error(logger, "Error al crear socket cliente");
        freeaddrinfo(server_info);
        return -1;
    }

    // Conectar al servidor
    if (connect(cliente_fd, server_info->ai_addr, server_info->ai_addrlen) != 0) {
        log_error(logger, "Error al conectar con el servidor - IP: %s, Puerto: %s", ip, puerto);
        freeaddrinfo(server_info);
        close(cliente_fd);
        return -1;
    }

    freeaddrinfo(server_info);
    log_debug(logger, "Conexión exitosa al servidor - IP: %s, Puerto: %s", ip, puerto);
    
    return cliente_fd;
}

ssize_t enviar_mensaje(const int socket_fd, const char* mensaje, t_log* logger) {
    const ssize_t bytes_enviados = send(socket_fd, mensaje, strlen(mensaje), 0);
    
    if (bytes_enviados == -1) {
        log_error(logger, "Error al enviar mensaje");
        return -1;
    }
    
    log_debug(logger, "Mensaje enviado (%zd bytes): %s", bytes_enviados, mensaje);
    return bytes_enviados;
}

ssize_t enviar_mensaje_mejorado(const int socket_fd, const void* mensaje, size_t tamaño, t_log* logger) {
    const ssize_t bytes_enviados = send(socket_fd, mensaje, tamaño, 0);

    if (bytes_enviados == -1) {
        log_error(logger, "Error al enviar mensaje");
        return -1;
    }

    if (bytes_enviados != tamaño) {
        log_warning(logger, "No se enviaron todos los bytes esperados (%zd de %zu)", bytes_enviados, tamaño);
    }

    log_debug(logger, "Mensaje enviado (%zd bytes)", bytes_enviados);
    return bytes_enviados;
}

ssize_t recibir_mensaje(const int socket_fd, char* buffer, const size_t tam_buffer, t_log* logger) {
    const ssize_t bytes_recibidos = recv(socket_fd, buffer, tam_buffer - 1, 0);
    
    if (bytes_recibidos == -1) {
        log_error(logger, "Error al recibir mensaje");
        return -1;
    }

    if (bytes_recibidos == 0) {
        log_debug(logger, "La conexión fue cerrada por el otro extremo");
        return -2; // Indicar que la conexión se cerró
    }

    buffer[bytes_recibidos] = '\0';  // Null-terminate string
    log_debug(logger, "Mensaje recibido (%zd bytes): %s", bytes_recibidos, buffer);
    
    return bytes_recibidos;
}

// TODO: Usar esta función en lugar de la anterior para poder manejar estructurar en lugar de chars (Me dio fiaca cambiarla en todos lados)
int recibir_mensaje_mejorado(const int socket_fd, void* buffer, size_t tamaño, t_log* logger)
{
    log_debug(logger, "Intentando recibir mensaje de %zd bytes en socket FD %d", tamaño, socket_fd);
    
    // Configurar timeout para recv() para evitar bloqueos indefinidos
    struct timeval timeout;
    timeout.tv_sec = 10;  // 10 segundos de timeout
    timeout.tv_usec = 0;
    
    if (setsockopt(socket_fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout)) < 0) {
        log_warning(logger, "No se pudo configurar timeout para recv() en FD %d", socket_fd);
    }
    
    const ssize_t bytes_recibidos = recv(socket_fd, buffer, tamaño, 0);

    if (bytes_recibidos == -1) {
        if (errno == EAGAIN || errno == EWOULDBLOCK) {
            log_error(logger, "Timeout al recibir mensaje en FD %d - Cliente no envió datos a tiempo", socket_fd);
        } else {
            log_error(logger, "Error al recibir mensaje en FD %d: %s", socket_fd, strerror(errno));
        }
        return -1;
    }

    if (bytes_recibidos == 0) {
        log_debug(logger, "La conexión fue cerrada por el otro extremo (FD %d)", socket_fd);
        return -2; // Indicar que la conexión se cerró
    }

    if (bytes_recibidos != (ssize_t)tamaño) {
        log_warning(logger, "Se recibieron %zd bytes pero se esperaban %zd en FD %d", 
                   bytes_recibidos, tamaño, socket_fd);
    }

    log_debug(logger, "Mensaje recibido exitosamente (%zd bytes) en FD %d", bytes_recibidos, socket_fd);
    return 0; // Éxito
}

int enviar_tipo_cliente(const int socket_fd, t_tipo_cliente tipo, t_log* logger) {
    const ssize_t bytes_enviados = send(socket_fd, &tipo, sizeof(t_tipo_cliente), 0);
    if (bytes_enviados == -1) {
        log_error(logger, "Error al enviar tipo de cliente");
        return -1;
    }

    if (bytes_enviados != sizeof(t_tipo_cliente)) {
        log_error(logger, "No se enviaron todos los bytes del tipo de cliente");
        return -1;
    }

    log_debug(logger, "Tipo de cliente enviado exitosamente: %d", tipo);
    return 0;
}

t_tipo_cliente identificar_cliente(const int socket_fd, t_log* logger) {
    t_tipo_cliente cliente;
    const ssize_t bytes_recibidos = recv(socket_fd, &cliente, sizeof(t_tipo_cliente), 0);
    if (bytes_recibidos == -1) {
        log_error(logger, "Error al identificar cliente");
        return ERROR;
    }

    if (bytes_recibidos == 0) {
        log_debug(logger, "La conexión fue cerrada por el cliente");
        return DESCONEXION;
    }

    log_debug(logger, "Cliente identificado con tipo: %d", cliente);
    return cliente;
}

void cerrar_socket(int socket_fd, t_log* logger) {
    if (socket_fd != -1) {
        close(socket_fd);
        log_debug(logger, "Socket cerrado correctamente");
    }
}

ssize_t serializar_estructura(const void* estructura, char* buffer, size_t tam_estructura, size_t tam_buffer) {
    if (estructura == NULL || buffer == NULL || tam_estructura == 0) {
        return -1;
    }

    // Verificar que el buffer sea suficientemente grande
    if (tam_buffer < tam_estructura) {
        return -1;
    }

    // Serializar directamente la estructura (método simple - copia binaria)
    memcpy(buffer, estructura, tam_estructura);
    
    return tam_estructura;
}

int deserializar_estructura(const char* buffer, size_t tam_datos, void* estructura, size_t tam_estructura) {
    if (buffer == NULL || estructura == NULL || tam_estructura == 0) {
        return -1;
    }

    // Verificar que el tamaño sea correcto
    if (tam_datos != tam_estructura) {
        return -1;
    }

    // Deserializar directamente la estructura
    memcpy(estructura, buffer, tam_estructura);
    
    return 0;
}

ssize_t serializar_string(const char* cadena, char* buffer, size_t tam_buffer) {
    if (cadena == NULL || buffer == NULL) {
        return -1;
    }

    size_t longitud = strlen(cadena);
    
    // Verificar que el buffer sea suficientemente grande (4 bytes para longitud + datos)
    if (tam_buffer < sizeof(uint32_t) + longitud) {
        return -1;
    }

    // Serializar longitud (4 bytes) + datos
    uint32_t longitud_red = htonl((uint32_t)longitud);
    memcpy(buffer, &longitud_red, sizeof(uint32_t));
    memcpy(buffer + sizeof(uint32_t), cadena, longitud);
    
    return sizeof(uint32_t) + longitud;
}

ssize_t deserializar_string(const char* buffer, size_t tamaño, char* cadena, size_t tam_cadena) {
    if (buffer == NULL || cadena == NULL) {
        return -1;
    }

    // Verificar que al menos tengamos espacio para la longitud
    if (tamaño < sizeof(uint32_t)) {
        return -1;
    }

    // Leer longitud
    uint32_t longitud_red;
    memcpy(&longitud_red, buffer, sizeof(uint32_t));
    uint32_t longitud = ntohl(longitud_red);
    
    // Verificar que tengamos suficientes datos
    if (tamaño < sizeof(uint32_t) + longitud) {
        return -1;
    }

    // Verificar que el buffer de destino sea suficientemente grande
    if (tam_cadena <= longitud) {
        return -1;
    }

    // Copiar datos y null-terminate
    memcpy(cadena, buffer + sizeof(uint32_t), longitud);
    cadena[longitud] = '\0';
    
    return sizeof(uint32_t) + longitud;
}
