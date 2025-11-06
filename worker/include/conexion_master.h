#ifndef LA_VENGANZA_DE_LA_ESPERA_ACTIVA_WORKER_CONEXION_MASTER_H
#define LA_VENGANZA_DE_LA_ESPERA_ACTIVA_WORKER_CONEXION_MASTER_H

#include "tipos.h"

/**
 * @brief Conecta al Master y se identifica
 * @param ip_master IP del servidor Master
 * @param puerto_master Puerto del servidor Master
 * @param worker_id ID del worker
 * @param logger Logger para registrar información
 * @return Puntero a la conexión establecida, o NULL en caso de error
 */
t_conexion_master* conectar_a_master(const char* ip_master, const char* puerto_master, const char* worker_id,
                                     t_log* logger);

/**
 * @brief Cierra la conexión con el Master
 * @param conexion Puntero a la conexión a cerrar
 * @param logger Logger para registrar información
 */
void cerrar_conexion_master(t_conexion_master* conexion, t_log* logger);

/**
 * @brief Envía un mensaje a master (incluye serialización del mensaje)
 * @param socket_fd File descriptor del socket
 * @param mensaje Estructura a enviar
 * @param mensaje_size Tamaño de la estructura a enviar
 * @param logger Logger para registrar información
 * @return Número de bytes enviados, o -1 en caso de error
 */
ssize_t enviar_mensaje_a_master(int socket_fd, const void* mensaje, size_t mensaje_size, t_log* logger);

/**
 * @brief Recibe un mensaje de master (incluye deserialización del mensaje)
 * @param socket_fd File descriptor del socket
 * @param mensaje Estructura donde se almacenará el mensaje recibido
 * @param logger Logger para registrar información
 * @return 0 si fue exitoso, -1 en caso de error, -2 si la conexión se cerró
 */
int recibir_mensaje_de_master(int socket_fd, t_mensaje_de_master* mensaje, t_log* logger);

/**
 * @brief Envía un mensaje de resultado al Master después de ejecutar una query
 * @param conexion Conexión con el Master
 * @param resultado Estructura con el resultado de la ejecución
 * @param logger Logger para registrar información
 * @return 0 si fue exitoso, -1 en caso de error
 */
int enviar_resultado_a_master(t_conexion_master* conexion, t_mensaje_resultado_worker* resultado, t_log* logger);

/**
 * @brief Listener para detectar desalojos del Master
 * @param arg Puntero a los argumentos del listener
 * @return NULL
 */
void* listener_desalojos_master(void* arg);

#endif //LA_VENGANZA_DE_LA_ESPERA_ACTIVA_WORKER_CONEXION_MASTER_H
