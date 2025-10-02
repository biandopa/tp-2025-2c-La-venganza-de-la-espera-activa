#ifndef LA_VENGANZA_DE_LA_ESPERA_ACTIVA_STORAGE_BUILD_H
#define LA_VENGANZA_DE_LA_ESPERA_ACTIVA_STORAGE_BUILD_H

#include "tipos.h"

/**
 * @brief Inicializa el estado global del Storage
 * @param server_fd File descriptor del servidor
 * @param logger Logger del sistema
 * @return Puntero al estado inicializado
 */
t_storage_estado* inicializar_storage_estado(int server_fd, t_log* logger);

/**
 * @brief Limpia y libera recursos del estado del Storage
 * @param estado Puntero al estado del Storage
 */
void destruir_storage_estado(t_storage_estado* estado);

/**
 * @brief Maneja una nueva conexión entrante de Worker en un thread separado
 * @param arg Puntero a los argumentos del thread (t_thread_args*)
 * @return void* (NULL si es exitoso, o error code si no lo es)
 */
void* manejar_conexion_worker(void* arg);

/**
 * @brief Bucle principal para recibir y manejar mensajes de una conexión de Worker
 * @param conexion Puntero a la estructura de conexión de Worker
 * @param estado Puntero al estado global del Storage
 * @return void* (NULL si es exitoso, o error code si no lo es)
 */
void* recibir_mensaje_worker(t_conexion_worker* conexion, t_storage_estado* estado);

/**
 * @brief Identifica y valida que el cliente es un Worker válido
 * @param cliente_fd File descriptor del cliente
 * @param worker_id Buffer para almacenar el ID del worker
 * @param logger Logger del sistema
 * @return 0 si es exitoso, -1 si hay error
 */
int identificar_worker(int cliente_fd, char* worker_id, t_log* logger);

/**
 * @brief Procesa una operación solicitada por un Worker
 * @param solicitud Estructura con la solicitud de operación
 * @param conexion Conexión del worker que solicita la operación
 * @param estado Estado global del Storage
 * @return 0 si es exitoso, -1 si hay error
 */
int procesar_operacion_storage(t_solicitud_storage* solicitud, t_conexion_worker* conexion, const t_storage_estado* estado);

/**
 * @brief Parsea un mensaje recibido para extraer la operación solicitada
 * @param mensaje Mensaje recibido del worker
 * @param solicitud Estructura donde se almacenará la solicitud parseada
 * @return 0 si es exitoso, -1 si hay error en el formato
 */
int parsear_solicitud_worker(const char* mensaje, t_solicitud_storage* solicitud);

#endif //LA_VENGANZA_DE_LA_ESPERA_ACTIVA_STORAGE_BUILD_H
