#ifndef CONEXIONES_H_
#define CONEXIONES_H_

#include <commons/log.h>

typedef enum
{
    DESCONEXION = 0,
    NEW_QUERY_CONTROL = 1,
    NEW_WORKER = 2,
    NEW_MASTER = 3,
    NEW_STORAGE = 4,
    ERROR = -1
}t_tipo_cliente;

/**
 * @brief Crea un socket servidor y lo configura para escuchar en el puerto especificado
 * @param puerto Puerto en el que el servidor va a escuchar
 * @param backlog Número máximo de conexiones pendientes
 * @param logger Logger para registrar errores
 * @return File descriptor del socket servidor, o -1 en caso de error
 */
int crear_servidor(int puerto, int backlog, t_log* logger);

/**
 * @brief Acepta una conexión entrante en un socket servidor
 * @param server_fd File descriptor del socket servidor
 * @param logger Logger para registrar información
 * @return File descriptor del cliente conectado, o -1 en caso de error
 */
int aceptar_conexion(int server_fd, t_log* logger);

/**
 * @brief Crea una conexión cliente hacia un servidor
 * @param ip Dirección IP del servidor
 * @param puerto Puerto del servidor
 * @param logger Logger para registrar errores
 * @return File descriptor del socket cliente, o -1 en caso de error
 */
int conectar_a_servidor(char* ip, char* puerto, t_log* logger);

/**
 * @brief Envía un mensaje a través de un socket
 * @param socket_fd File descriptor del socket
 * @param mensaje Mensaje a enviar
 * @param logger Logger para registrar información
 * @return Número de bytes enviados, o -1 en caso de error
 */
ssize_t enviar_mensaje(int socket_fd, const char* mensaje, t_log* logger);

/**
 * @brief Recibe un mensaje a través de un socket
 * @param socket_fd File descriptor del socket
 * @param buffer Buffer donde se almacenará el mensaje recibido
 * @param tam_buffer Tamaño del buffer
 * @param logger Logger para registrar información
 * @return Número de bytes recibidos, 0 si la conexión se cerró, o -1 en caso de error
 */
ssize_t recibir_mensaje(int socket_fd, char* buffer, size_t tam_buffer, t_log* logger);

/**
 * @brief Recibe un mensaje a través de un socket y lo almacena en un buffer dinámico
 * @param socket_fd File descriptor del socket
 * @param buffer Puntero al buffer donde se almacenará el mensaje recibido (luego debe ser liberado por quien llama a esta función)
 * @param logger Logger para registrar información
 * @return -2 si la conexión se cerró, -1 en caso de error o 0 si fue exitoso
 */
int recibir_mensaje_mejorado(int socket_fd, void* buffer, t_log* logger);

/**
 * @brief Identifica el tipo de cliente conectado a través del socket
 * @param socket_fd File descriptor del socket
 * @param logger Logger para registrar información
 * @return Tipo de cliente identificado, o ERROR en caso de error
 */
t_tipo_cliente identificar_cliente(int socket_fd, t_log* logger);

/**
 * @brief Cierra un socket de forma segura
 * @param socket_fd File descriptor del socket a cerrar
 * @param logger Logger para registrar información
 */
void cerrar_socket(int socket_fd, t_log* logger);

#endif /* CONEXIONES_H_ */
