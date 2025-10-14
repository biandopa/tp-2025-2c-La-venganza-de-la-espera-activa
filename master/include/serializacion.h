#ifndef SERIALIZACION_MASTER_H_
#define SERIALIZACION_MASTER_H_

#include <commons/log.h>
#include "tipos.h"
#include "../../utils/include/conexiones.h"

/* ========================== SERIALIZACIÓN QUERY_CONTROL ========================== */

/**
 * @brief Serializa t_mensaje_a_master usando el sistema de buffers
 * @param mensaje Puntero a la estructura a serializar
 * @return t_buffer* con los datos serializados, o NULL en caso de error
 */
t_buffer* serializar_mensaje_a_master(const t_mensaje_a_master* mensaje);

/**
 * @brief Deserializa un buffer a t_mensaje_a_master
 * @param buffer Buffer con los datos serializados
 * @return Puntero a la estructura deserializada, o NULL en caso de error
 */
t_mensaje_a_master* deserializar_mensaje_a_master(t_buffer* buffer);

/**
 * @brief Recibe un mensaje de query control usando el sistema de buffers
 * @param socket_fd File descriptor del socket
 * @param mensaje Estructura donde se almacenará el mensaje recibido
 * @param logger Logger para registrar información
 * @return 0 si fue exitoso, -1 en caso de error
 */
int recibir_mensaje_de_query_control(int socket_fd, t_mensaje_a_master* mensaje, t_log* logger);

/* ========================== SERIALIZACIÓN RESPUESTA A QUERY CONTROL ========================== */

/**
 * @brief Serializa t_respuesta_master usando el sistema de buffers
 * @param respuesta Puntero a la estructura a serializar
 * @return t_buffer* con los datos serializados, o NULL en caso de error
 */
t_buffer* serializar_respuesta_master(const t_respuesta_master* respuesta);

/**
 * @brief Deserializa un buffer a t_respuesta_master
 * @param buffer Buffer con los datos serializados
 * @return Puntero a la estructura deserializada, o NULL en caso de error
 */
t_respuesta_master* deserializar_respuesta_master(t_buffer* buffer);

/**
 * @brief Envía una respuesta al Query Control usando el sistema de buffers
 * @param socket_fd File descriptor del socket
 * @param respuesta Estructura a enviar
 * @param logger Logger para registrar información
 * @return 0 si fue exitoso, -1 en caso de error
 */
int enviar_respuesta_a_query_control(int socket_fd, const t_respuesta_master* respuesta, t_log* logger);

/* ========================== SERIALIZACIÓN WORKER_ID ========================== */

/**
 * @brief Serializa t_mensaje_worker_id usando el sistema de buffers
 * @param mensaje Puntero a la estructura a serializar
 * @return t_buffer* con los datos serializados, o NULL en caso de error
 */
t_buffer* serializar_mensaje_worker_id(const t_mensaje_worker_id* mensaje);

/**
 * @brief Deserializa un buffer a t_mensaje_worker_id
 * @param buffer Buffer con los datos serializados
 * @return Puntero a la estructura deserializada, o NULL en caso de error
 */
t_mensaje_worker_id* deserializar_mensaje_worker_id(t_buffer* buffer);

/**
 * @brief Recibe el ID de un worker usando el sistema de buffers
 * @param socket_fd File descriptor del socket
 * @param mensaje Estructura donde se almacenará el mensaje recibido
 * @param logger Logger para registrar información
 * @return 0 si fue exitoso, -1 en caso de error
 */
int recibir_worker_id(int socket_fd, t_mensaje_worker_id* mensaje, t_log* logger);

/* ========================== SERIALIZACIÓN RESULTADO WORKER ========================== */

/**
 * @brief Serializa t_mensaje_worker (resultado) usando el sistema de buffers
 * @param mensaje Puntero a la estructura a serializar
 * @return t_buffer* con los datos serializados, o NULL en caso de error
 */
t_buffer* serializar_resultado_worker(const t_mensaje_worker* mensaje);

/**
 * @brief Deserializa un buffer a t_mensaje_worker (resultado)
 * @param buffer Buffer con los datos serializados
 * @return Puntero a la estructura deserializada, o NULL en caso de error
 */
t_mensaje_worker* deserializar_resultado_worker(t_buffer* buffer);

/**
 * @brief Recibe un resultado de worker usando el sistema de buffers
 * @param socket_fd File descriptor del socket
 * @param mensaje Estructura donde se almacenará el mensaje recibido
 * @param logger Logger para registrar información
 * @return 0 si fue exitoso, -1 en caso de error
 */
int recibir_resultado_de_worker(int socket_fd, t_mensaje_worker* mensaje, t_log* logger);

/**
 * @brief Alias de recibir_resultado_de_worker para compatibilidad
 * @param socket_fd File descriptor del socket
 * @param mensaje Estructura donde se almacenará el mensaje recibido
 * @param logger Logger para registrar información
 * @return 0 si fue exitoso, -1 en caso de error
 */
int recibir_mensaje_de_worker(int socket_fd, t_mensaje_worker* mensaje, t_log* logger);

/* ========================== SERIALIZACIÓN INSTRUCCIÓN A WORKER ========================== */

/**
 * @brief Serializa t_mensaje_a_worker usando el sistema de buffers
 * @param mensaje Puntero a la estructura a serializar
 * @return t_buffer* con los datos serializados, o NULL en caso de error
 */
t_buffer* serializar_mensaje_a_worker(const t_mensaje_a_worker* mensaje);

/**
 * @brief Deserializa un buffer a t_mensaje_a_worker
 * @param buffer Buffer con los datos serializados
 * @return Puntero a la estructura deserializada, o NULL en caso de error
 */
t_mensaje_a_worker* deserializar_mensaje_a_worker(t_buffer* buffer);

/**
 * @brief Envía una instrucción a un Worker usando el sistema de buffers
 * @param socket_fd File descriptor del socket del worker
 * @param mensaje Estructura a enviar (información de la query a ejecutar)
 * @param logger Logger para registrar información
 * @return 0 si fue exitoso, -1 en caso de error
 */
int enviar_query_a_worker(int socket_fd, const t_mensaje_a_worker* mensaje, t_log* logger);

#endif /* SERIALIZACION_MASTER_H_ */
