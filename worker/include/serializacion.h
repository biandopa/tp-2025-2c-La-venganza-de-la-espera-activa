#ifndef SERIALIZACION_WORKER_H_
#define SERIALIZACION_WORKER_H_

#include <commons/log.h>
#include "tipos.h"
#include "../../utils/include/conexiones.h"

/* ----------------------- Serialización t_mensaje_worker_id ---------------------------------- */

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

/* ----------------------- Serialización t_mensaje_de_master ---------------------------------- */

/**
 * @brief Serializa t_mensaje_de_master usando el sistema de buffers
 * @param mensaje Puntero a la estructura a serializar
 * @return t_buffer* con los datos serializados, o NULL en caso de error
 */
t_buffer* serializar_mensaje_de_master(const t_mensaje_de_master* mensaje);

/**
 * @brief Deserializa un buffer a t_mensaje_de_master
 * @param buffer Buffer con los datos serializados
 * @return Puntero a la estructura deserializada, o NULL en caso de error
 */
t_mensaje_de_master* deserializar_mensaje_de_master(t_buffer* buffer);

/* ----------------------- Serialización t_mensaje_resultado_worker ---------------------------------- */

/**
 * @brief Serializa t_mensaje_resultado_worker usando el sistema de buffers
 * @param resultado Puntero a la estructura a serializar
 * @return t_buffer* con los datos serializados, o NULL en caso de error
 */
t_buffer* serializar_resultado_worker(const t_mensaje_resultado_worker* resultado);

/**
 * @brief Deserializa un buffer a t_mensaje_resultado_worker
 * @param buffer Buffer con los datos serializados
 * @return Puntero a la estructura deserializada, o NULL en caso de error
 */
t_mensaje_resultado_worker* deserializar_resultado_worker(t_buffer* buffer);

#endif /* SERIALIZACION_WORKER_H_ */

