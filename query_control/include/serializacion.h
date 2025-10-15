#ifndef SERIALIZACION_H_
#define SERIALIZACION_H_

#include <commons/log.h>
#include "tipos.h"
#include "../../utils/include/conexiones.h"

/**
 * @brief Serializa una estructura t_mensaje_a_master usando el sistema de buffers
 * Este método es portátil y serializa campo por campo evitando problemas de padding
 * @param mensaje Puntero a la estructura a serializar
 * @return t_buffer* con los datos serializados, o NULL en caso de error
 *         Debe ser liberado con buffer_destroy()
 */
t_buffer* serializar_mensaje_de_master(const t_mensaje_a_master* mensaje);

/**
 * @brief Deserializa un buffer a una estructura t_mensaje_a_master
 * @param buffer Buffer con los datos serializados
 * @return Puntero a la estructura deserializada, o NULL en caso de error
 *         Debe ser liberado con free()
 */
t_mensaje_a_master* deserializar_mensaje_de_master(t_buffer* buffer);

/**
 * @brief Envía un mensaje a master usando el sistema de buffers
 * Serializa automáticamente y envía en formato: [4 bytes tamaño][contenido]
 * @param socket_fd File descriptor del socket
 * @param mensaje Estructura a enviar
 * @param logger Logger para registrar información
 * @return Número de bytes enviados (incluyendo header), o -1 en caso de error
 */
ssize_t enviar_mensaje_a_master(int socket_fd, const t_mensaje_a_master* mensaje, t_log* logger);

/**
 * @brief Recibe un mensaje de master usando el sistema de buffers
 * Recibe automáticamente en formato: [4 bytes tamaño][contenido] y deserializa
 * @param socket_fd File descriptor del socket
 * @param mensaje Estructura donde se almacenará el mensaje recibido
 * @param logger Logger para registrar información
 * @return 0 si fue exitoso, -1 en caso de error
 */
int recibir_mensaje_de_master(int socket_fd, t_mensaje_a_master* mensaje, t_log* logger);

/* ========================== SERIALIZACIÓN RESPUESTAS DE MASTER ========================== */

/**
 * @brief Deserializa un buffer a t_respuesta_master
 * @param buffer Buffer con los datos serializados
 * @return Puntero a la estructura deserializada, o NULL en caso de error
 */
t_respuesta_master* deserializar_respuesta_master(t_buffer* buffer);

/**
 * @brief Recibe y deserializa una respuesta del Master usando el sistema de buffers
 * @param socket_fd File descriptor del socket
 * @param logger Logger para registrar información
 * @return Puntero a t_respuesta_master deserializado, o NULL si hay error
 */
t_respuesta_master* recibir_respuesta_de_master(int socket_fd, t_log* logger);

#endif /* SERIALIZACION_H_ */
