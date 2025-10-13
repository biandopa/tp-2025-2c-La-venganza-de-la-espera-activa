#ifndef SERIALIZACION_MASTER_H_
#define SERIALIZACION_MASTER_H_

#include <commons/log.h>
#include "tipos.h"

/* ========================== SERIALIZACIÓN QUERY_CONTROL ========================== */

/**
 * @brief Serializa una estructura t_mensaje_a_master específica para este módulo
 * @param mensaje Puntero a la estructura a serializar
 * @param buffer Buffer donde se almacenarán los bytes serializados
 * @param tam_buffer Tamaño del buffer de destino
 * @return Número de bytes serializados, o -1 en caso de error
 */
ssize_t serializar_mensaje(const t_mensaje_a_master* mensaje, char* buffer, size_t tam_buffer);

/**
 * @brief Deserializa bytes a una estructura t_mensaje_a_master específica para este módulo
 * @param buffer Buffer con los bytes a deserializar
 * @param tamaño Tamaño de los datos a deserializar
 * @param mensaje Puntero donde se almacenará la estructura deserializada
 * @return 0 si fue exitoso, -1 en caso de error
 */
int deserializar_mensaje_de_master(const char* buffer, size_t tamaño, t_mensaje_a_master* mensaje);

/**
 * @brief Recibe un mensaje de query control (incluye deserialización automática)
 * @param socket_fd File descriptor del socket
 * @param mensaje Estructura donde se almacenará el mensaje recibido
 * @param logger Logger para registrar información
 * @return 0 si fue exitoso, -1 en caso de error, -2 si la conexión se cerró
 */
int recibir_mensaje_de_query_control(int socket_fd, t_mensaje_a_master* mensaje, t_log* logger);

/* ========================== SERIALIZACIÓN WORKER ========================== */

/**
 * @brief Serializa una estructura t_mensaje_worker específica para este módulo
 * @param mensaje Puntero a la estructura a serializar
 * @param buffer Buffer donde se almacenarán los bytes serializados
 * @param tam_buffer Tamaño del buffer de destino
 * @return Número de bytes serializados, o -1 en caso de error
 */
ssize_t serializar_mensaje_worker(const t_mensaje_worker* mensaje, char* buffer, size_t tam_buffer);

/**
 * @brief Deserializa bytes a una estructura t_mensaje_worker específica para este módulo
 * @param buffer Buffer con los bytes a deserializar
 * @param tamaño Tamaño de los datos a deserializar
 * @param mensaje Puntero donde se almacenará la estructura deserializada
 * @return 0 si fue exitoso, -1 en caso de error
 */
int deserializar_mensaje_worker(const char* buffer, size_t tamaño, t_mensaje_worker* mensaje);

/**
 * @brief Recibe un mensaje de worker (incluye deserialización automática)
 * @param socket_fd File descriptor del socket
 * @param mensaje Estructura donde se almacenará el mensaje recibido
 * @param logger Logger para registrar información
 * @return 0 si fue exitoso, -1 en caso de error, -2 si la conexión se cerró
 */
int recibir_mensaje_de_worker(int socket_fd, t_mensaje_worker* mensaje, t_log* logger);

/**
 * @brief Envía un mensaje a worker (incluye serialización automática)
 * @param socket_fd File descriptor del socket
 * @param mensaje Estructura a enviar
 * @param logger Logger para registrar información
 * @return Número de bytes enviados, o -1 en caso de error
 */
ssize_t enviar_mensaje_a_worker_serializado(int socket_fd, const t_mensaje_worker* mensaje, t_log* logger);

/* ========================== SERIALIZACIÓN MENSAJE A WORKER ========================== */

/**
 * @brief Serializa una estructura t_mensaje_a_worker para enviar del Master al Worker
 * @param mensaje Puntero a la estructura a serializar
 * @param buffer Buffer donde se almacenarán los bytes serializados
 * @param tam_buffer Tamaño del buffer de destino
 * @return Número de bytes serializados, o -1 en caso de error
 */
ssize_t serializar_mensaje_a_worker(const t_mensaje_a_worker* mensaje, char* buffer, size_t tam_buffer);

/**
 * @brief Envía un mensaje del Master a un Worker (incluye serialización automática)
 * @param socket_fd File descriptor del socket del worker
 * @param mensaje Estructura a enviar (información de la query a ejecutar)
 * @param logger Logger para registrar información
 * @return Número de bytes enviados, o -1 en caso de error
 */
ssize_t enviar_query_a_worker(int socket_fd, const t_mensaje_a_worker* mensaje, t_log* logger);

#endif /* SERIALIZACION_MASTER_H_ */
