#include "../include/conexiones.h"
#include "../include/error_codes.h"
#include <netdb.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>

int crear_servidor(int puerto, int backlog, t_log* logger) {
    // Crear socket
    const int server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd == -1) {
        log_error(logger, "Error al crear el socket servidor");
        return -1;
    }

    // Configurar SO_REUSEADDR para permitir reutilización inmediata del puerto. Sino hay que esperar entre 1 a 2 minutos para poder volver a usar el puerto.
    const int optval = 1;
    if (setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &optval, sizeof(optval)) == -1) {
        log_warning(logger, "No se pudo configurar SO_REUSEADDR (puerto %d)", puerto);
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
    
    // Configurar timeout por defecto de 3 minutos para todas las conexiones
    struct timeval timeout;
    timeout.tv_sec = 180;  // 3 minutos
    timeout.tv_usec = 0;
    
    if (setsockopt(cliente_fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout)) < 0) {
        log_warning(logger, "No se pudo configurar timeout por defecto para socket");
    } else {
        log_debug(logger, "Timeout configurado: 3 minutos");
    }
    
    log_debug(logger, "Conexión exitosa al servidor - IP: %s, Puerto: %s", ip, puerto);
    
    return cliente_fd;
}

ssize_t enviar_mensaje(const int socket_fd, const void* mensaje, size_t tamaño, t_log* logger) {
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

int recibir_mensaje(const int socket_fd, void* buffer, size_t tamaño, t_log* logger)
{
    log_debug(logger, "Intentando recibir mensaje de %zd bytes en socket FD %d", tamaño, socket_fd);
    
    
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
    return bytes_recibidos; // Retornar número de bytes recibidos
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

/* ----------------------- Implementación del Sistema de Buffers ---------------------------------- */

t_buffer* buffer_create(uint32_t size) {
    t_buffer* buffer = malloc(sizeof(t_buffer));
    if (buffer == NULL) {
        return NULL;
    }
    
    buffer->stream = malloc(size);
    if (buffer->stream == NULL) {
        free(buffer);
        return NULL;
    }
    
    buffer->size = size;
    buffer->offset = 0;
    
    return buffer;
}

void buffer_destroy(t_buffer* buffer) {
    if (buffer == NULL) {
        return;
    }
    
    if (buffer->stream != NULL) {
        free(buffer->stream);
    }
    
    free(buffer);
}

int buffer_add(t_buffer* buffer, const void* data, uint32_t size) {
    if (buffer == NULL || data == NULL || size == 0) {
        return -1;
    }
    
    // Verificar que tengamos espacio suficiente
    if (buffer->offset + size > buffer->size) {
        return -1;
    }
    
    // Copiar datos al buffer y avanzar el offset
    memcpy(buffer->stream + buffer->offset, data, size);
    buffer->offset += size;
    
    return 0;
}

int buffer_read(t_buffer* buffer, void* data, uint32_t size) {
    if (buffer == NULL || data == NULL || size == 0) {
        return -1;
    }
    
    // Verificar que tengamos suficientes datos para leer
    if (buffer->offset + size > buffer->size) {
        return -1;
    }
    
    // Copiar datos del buffer y avanzar el offset
    memcpy(data, buffer->stream + buffer->offset, size);
    buffer->offset += size;
    
    return 0;
}

void buffer_reset(t_buffer* buffer) {
    if (buffer != NULL) {
        buffer->offset = 0;
    }
}

/* ----------------------- Funciones helper para tipos específicos ---------------------------------- */

int buffer_add_uint32(t_buffer* buffer, uint32_t data) {
    return buffer_add(buffer, &data, sizeof(uint32_t));
}

uint32_t buffer_read_uint32(t_buffer* buffer) {
    uint32_t data = 0;
    buffer_read(buffer, &data, sizeof(uint32_t));
    return data;
}

int buffer_add_uint8(t_buffer* buffer, uint8_t data) {
    return buffer_add(buffer, &data, sizeof(uint8_t));
}

uint8_t buffer_read_uint8(t_buffer* buffer) {
    uint8_t data = 0;
    buffer_read(buffer, &data, sizeof(uint8_t));
    return data;
}

int buffer_add_string(t_buffer* buffer, const char* string) {
    if (buffer == NULL || string == NULL) {
        return -1;
    }
    
    uint32_t length = strlen(string);
    
    // Agregar longitud del string
    if (buffer_add_uint32(buffer, length) != 0) {
        return -1;
    }
    
    // Agregar el string en sí (sin null terminator)
    if (buffer_add(buffer, string, length) != 0) {
        return -1;
    }
    
    return 0;
}

char* buffer_read_string(t_buffer* buffer) {
    if (buffer == NULL) {
        return NULL;
    }
    
    // Leer la longitud del string
    uint32_t length = buffer_read_uint32(buffer);
    if (length == 0) {
        return NULL;
    }
    
    // Verificar que haya suficientes datos
    if (buffer->offset + length > buffer->size) {
        return NULL;
    }
    
    // Reservar memoria para el string (+ null terminator)
    char* string = malloc(length + 1);
    if (string == NULL) {
        return NULL;
    }
    
    // Leer el string
    if (buffer_read(buffer, string, length) != 0) {
        free(string);
        return NULL;
    }
    
    // Null-terminate
    string[length] = '\0';
    
    return string;
}

int enviar_buffer(int socket_fd, t_buffer* buffer, t_log* logger) {
    if (buffer == NULL || logger == NULL) {
        return -1;
    }
    
    // Enviar primero el tamaño del buffer
    uint32_t size_red = htonl(buffer->offset);  // Usar offset como tamaño real de datos
    ssize_t bytes_enviados = send(socket_fd, &size_red, sizeof(uint32_t), 0);
    
    if (bytes_enviados != sizeof(uint32_t)) {
        log_error(logger, "Error al enviar tamaño del buffer");
        return -1;
    }
    
    // Enviar el contenido del buffer
    bytes_enviados = send(socket_fd, buffer->stream, buffer->offset, 0);
    
    if (bytes_enviados != (ssize_t)buffer->offset) {
        log_error(logger, "Error al enviar contenido del buffer");
        return -1;
    }
    
    log_debug(logger, "Buffer enviado exitosamente (%u bytes)", buffer->offset);
    return 0;
}

t_buffer* recibir_buffer(int socket_fd, t_log* logger) {
    if (logger == NULL) {
        return NULL;
    }
    
    // Recibir primero el tamaño del buffer
    uint32_t size_red;
    ssize_t bytes_recibidos = recv(socket_fd, &size_red, sizeof(uint32_t), MSG_WAITALL);
    
    if (bytes_recibidos != sizeof(uint32_t)) {
        if (bytes_recibidos == 0) {
            log_debug(logger, "Conexión cerrada por el otro extremo");
        } else {
            log_error(logger, "Error al recibir tamaño del buffer");
        }
        return NULL;
    }
    
    uint32_t size = ntohl(size_red);
    
    // Verificar tamaño razonable (protección contra tamaños inválidos)
    if (size == 0 || size > 1024 * 1024) { // Máximo 1MB
        log_error(logger, "Tamaño de buffer inválido: %u bytes", size);
        return NULL;
    }
    
    // Crear buffer
    t_buffer* buffer = buffer_create(size);
    if (buffer == NULL) {
        log_error(logger, "Error al crear buffer de %u bytes", size);
        return NULL;
    }
    
    // Recibir el contenido del buffer
    bytes_recibidos = recv(socket_fd, buffer->stream, size, MSG_WAITALL);
    
    if (bytes_recibidos != (ssize_t)size) {
        log_error(logger, "Error al recibir contenido del buffer (esperados: %u, recibidos: %zd)", 
                  size, bytes_recibidos);
        buffer_destroy(buffer);
        return NULL;
    }
    
    // Establecer offset a 0 para comenzar a leer
    buffer->offset = 0;
    buffer->size = size;
    
    log_debug(logger, "Buffer recibido exitosamente (%u bytes)", size);
    return buffer;
}