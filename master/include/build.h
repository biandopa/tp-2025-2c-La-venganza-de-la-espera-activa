#ifndef LA_VENGANZA_DE_LA_ESPERA_ACTIVA_BUILD_H
#define LA_VENGANZA_DE_LA_ESPERA_ACTIVA_BUILD_H

#include "tipos.h"
#include "estados.h"

/**
 * @brief Inicializa el estado global del Master
 * @param server_fd File descriptor del servidor
 * @param logger Logger del sistema
 * @return Puntero al estado inicializado
 */
t_master_estado* inicializar_master_estado(int server_fd, t_log* logger);


/**
 * @brief Limpia y libera recursos del estado del Master
 * @param estado Puntero al estado del Master
 */
void destruir_master_estado(t_master_estado* estado);

/**
 * @brief Maneja una nueva conexión entrante de Query Control o Worker en un thread separado
 * @param arg Puntero a los argumentos del thread (t_thread_args*)
 * @return void* (NULL si es exitoso, o error code si no lo es)
 */
void* manejar_conexion_cliente(void* arg);

/**
 * @brief Thread que monitorea la conexión del Query Control para detectar desconexiones
 * Esta implementación NO usa espera activa: select() se bloquea hasta que ocurra un evento
 * @param arg Puntero a t_monitor_args con los datos necesarios
 * @return void* (NULL siempre)
 */
void* monitor_query_control_connection(void* arg);

/**
 * @brief Bucle principal para recibir y manejar mensajes de una conexión de Query Control
 * @param conexion Puntero a la estructura de conexión de Query Control
 * @param estado Puntero al estado global del Master
 * @return void* (NULL si es exitoso, o error code si no lo es)
 */
void* recibir_mensaje_query_control(t_conexion_query_control* conexion, t_master_estado* estado);

/**
 * @brief Bucle principal para recibir y manejar mensajes de una conexión de Worker
 * @param args Puntero a los argumentos del thread (t_worker_thread_args*)
 * @return void* (NULL si es exitoso, o error code si no lo es)
 */
void* recibir_mensaje_worker(void* args);


#endif //LA_VENGANZA_DE_LA_ESPERA_ACTIVA_BUILD_H