#ifndef CONEXIONES_H_
#define CONEXIONES_H_

#include <stdint.h>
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
 * @brief Envía un mensaje a través de un socket (versión mejorada para estructuras)
 * @param socket_fd File descriptor del socket
 * @param mensaje Puntero al mensaje a enviar
 * @param tamaño Tamaño en bytes del mensaje a enviar
 * @param logger Logger para registrar información
 * @return Número de bytes enviados, o -1 en caso de error
 */
ssize_t enviar_mensaje(int socket_fd, const void* mensaje, size_t tamaño, t_log* logger);

/**
 * @brief Recibe un mensaje a través de un socket y lo almacena en un buffer
 * @param socket_fd File descriptor del socket
 * @param buffer Puntero al buffer donde se almacenará el mensaje recibido
 * @param tamaño Tamaño esperado del mensaje en bytes
 * @param logger Logger para registrar información
 * @return -2 si la conexión se cerró, -1 en caso de error o 0 si fue exitoso
 */
int recibir_mensaje(int socket_fd, void* buffer, size_t tamaño, t_log* logger);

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

/* ----------------------- Sistema de Buffers ---------------------------------- */

/**
 * @brief Estructura de buffer dinámica para serialización
 * Permite serializar datos de forma ordenada evitando problemas de padding
 */
typedef struct {
    void* stream;      // Puntero al stream de datos
    uint32_t size;     // Tamaño total del buffer
    uint32_t offset;   // Offset actual para lectura/escritura
} t_buffer;

/**
 * @brief Crea un buffer vacío de tamaño especificado
 * @param size Tamaño del buffer a crear
 * @return Puntero al buffer creado, o NULL en caso de error
 */
t_buffer* buffer_create(uint32_t size);

/**
 * @brief Libera la memoria asociada al buffer
 * @param buffer Buffer a liberar
 */
void buffer_destroy(t_buffer* buffer);

/**
 * @brief Agrega datos al buffer en la posición actual y avanza el offset
 * @param buffer Buffer donde agregar los datos
 * @param data Puntero a los datos a agregar
 * @param size Tamaño de los datos
 * @return 0 si es exitoso, -1 en caso de error
 */
int buffer_add(t_buffer* buffer, const void* data, uint32_t size);

/**
 * @brief Lee datos del buffer y avanza el offset
 * @param buffer Buffer de donde leer
 * @param data Puntero donde almacenar los datos leídos
 * @param size Tamaño de los datos a leer
 * @return 0 si es exitoso, -1 en caso de error
 */
int buffer_read(t_buffer* buffer, void* data, uint32_t size);

/**
 * @brief Reinicia el offset del buffer a 0
 * @param buffer Buffer a reiniciar
 */
void buffer_reset(t_buffer* buffer);

/* ----------------------- Funciones helper para tipos específicos ---------------------------------- */

/**
 * @brief Agrega un uint32_t al buffer
 * @param buffer Buffer donde agregar el dato
 * @param data Dato a agregar
 * @return 0 si es exitoso, -1 en caso de error
 */
int buffer_add_uint32(t_buffer* buffer, uint32_t data);

/**
 * @brief Lee un uint32_t del buffer
 * @param buffer Buffer de donde leer
 * @return Valor leído (0 en caso de error)
 */
uint32_t buffer_read_uint32(t_buffer* buffer);

/**
 * @brief Agrega un uint8_t al buffer
 * @param buffer Buffer donde agregar el dato
 * @param data Dato a agregar
 * @return 0 si es exitoso, -1 en caso de error
 */
int buffer_add_uint8(t_buffer* buffer, uint8_t data);

/**
 * @brief Lee un uint8_t del buffer
 * @param buffer Buffer de donde leer
 * @return Valor leído (0 en caso de error)
 */
uint8_t buffer_read_uint8(t_buffer* buffer);

/**
 * @brief Agrega un string al buffer con su longitud (uint32_t + datos)
 * @param buffer Buffer donde agregar el string
 * @param string String a agregar (null-terminated)
 * @return 0 si es exitoso, -1 en caso de error
 */
int buffer_add_string(t_buffer* buffer, const char* string);

/**
 * @brief Lee un string del buffer (longitud + datos)
 * @param buffer Buffer de donde leer
 * @return String leído (debe ser liberado con free), o NULL en caso de error
 */
char* buffer_read_string(t_buffer* buffer);

/**
 * @brief Envía un buffer completo por un socket (incluyendo tamaño)
 * @param socket_fd File descriptor del socket
 * @param buffer Buffer a enviar
 * @param logger Logger para registrar información
 * @return 0 si es exitoso, -1 en caso de error
 */
int enviar_buffer(int socket_fd, t_buffer* buffer, t_log* logger);

/**
 * @brief Recibe un buffer completo desde un socket
 * @param socket_fd File descriptor del socket
 * @param logger Logger para registrar información
 * @return Buffer recibido (debe ser liberado con buffer_destroy), o NULL en caso de error
 */
t_buffer* recibir_buffer(int socket_fd, t_log* logger);

#endif /* CONEXIONES_H_ */
