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
 * @return File descriptor del cliente conectado (>=0), o código de error específico:
 *         -1: Error desconocido
 *         -2: No hay conexiones pendientes (socket no-bloqueante)
 *         -3: Conexión abortada por el cliente
 *         -4: Llamada interrumpida por señal (se puede reintentar)
 *         -7: El descriptor no es un socket válido
 *         -8: El socket no es de tipo SOCK_STREAM
 *         -9: Socket cerrado (típico durante shutdown del programa)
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
 * @brief Envía un mensaje a través de un socket (versión mejorada para estructuras)
 * @param socket_fd File descriptor del socket
 * @param mensaje Puntero al mensaje a enviar
 * @param tamaño Tamaño en bytes del mensaje a enviar
 * @param logger Logger para registrar información
 * @return Número de bytes enviados, o -1 en caso de error
 */
ssize_t enviar_mensaje_mejorado(int socket_fd, const void* mensaje, size_t tamaño, t_log* logger);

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
 * @brief Recibe un mensaje a través de un socket y lo almacena en un buffer
 * @param socket_fd File descriptor del socket
 * @param buffer Puntero al buffer donde se almacenará el mensaje recibido
 * @param tamaño Tamaño esperado del mensaje en bytes
 * @param logger Logger para registrar información
 * @return -2 si la conexión se cerró, -1 en caso de error o 0 si fue exitoso
 */
int recibir_mensaje_mejorado(int socket_fd, void* buffer, size_t tamaño, t_log* logger);

/**
 * @brief Envía el tipo de cliente a través del socket usando el enum
 * @param socket_fd File descriptor del socket
 * @param tipo Tipo de cliente a enviar (enum t_tipo_cliente)
 * @param logger Logger para registrar información
 * @return 0 si es exitoso, -1 en caso de error
 */
int enviar_tipo_cliente(int socket_fd, t_tipo_cliente tipo, t_log* logger);

/**
 * @brief Identifica el tipo de cliente conectado a través del socket
 * @param socket_fd File descriptor del socket
 * @param logger Logger para registrar información
 * @return Tipo de cliente identificado, DESCONEXION si se cerró, o ERROR en caso de error
 */
t_tipo_cliente identificar_cliente(int socket_fd, t_log* logger);

/**
 * @brief Cierra un socket de forma segura
 * @param socket_fd File descriptor del socket a cerrar
 * @param logger Logger para registrar información
 */
void cerrar_socket(int socket_fd, t_log* logger);

/**
 * @brief Serializa una estructura genérica a bytes
 * @param estructura Puntero a la estructura a serializar
 * @param buffer Buffer donde se almacenarán los bytes serializados
 * @param tam_estructura Tamaño de la estructura a serializar
 * @param tam_buffer Tamaño del buffer de destino
 * @return Número de bytes serializados, o -1 en caso de error
 */
ssize_t serializar_estructura(const void* estructura, char* buffer, size_t tam_estructura, size_t tam_buffer);

/**
 * @brief Deserializa bytes a una estructura genérica
 * @param buffer Buffer con los bytes a deserializar
 * @param tam_datos Tamaño de los datos a deserializar
 * @param estructura Puntero donde se almacenará la estructura deserializada
 * @param tam_estructura Tamaño esperado de la estructura
 * @return 0 si fue exitoso, -1 en caso de error
 */
int deserializar_estructura(const char* buffer, size_t tam_datos, void* estructura, size_t tam_estructura);

/**
 * @brief Serializa un string para envío por red (incluye longitud)
 * @param cadena String a serializar
 * @param buffer Buffer donde se almacenarán los bytes serializados
 * @param tam_buffer Tamaño del buffer de destino
 * @return Número de bytes serializados, o -1 en caso de error
 */
ssize_t serializar_string(const char* cadena, char* buffer, size_t tam_buffer);

/**
 * @brief Deserializa un string desde bytes (lee longitud + datos)
 * @param buffer Buffer con los bytes a deserializar
 * @param tamaño Tamaño disponible del buffer
 * @param cadena Buffer donde se almacenará el string deserializado
 * @param tam_cadena Tamaño máximo del buffer de destino
 * @return Número de bytes leídos, o -1 en caso de error
 */
ssize_t deserializar_string(const char* buffer, size_t tamaño, char* cadena, size_t tam_cadena);

#endif /* CONEXIONES_H_ */
