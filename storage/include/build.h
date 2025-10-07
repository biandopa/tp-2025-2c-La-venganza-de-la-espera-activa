#ifndef LA_VENGANZA_DE_LA_ESPERA_ACTIVA_STORAGE_BUILD_H
#define LA_VENGANZA_DE_LA_ESPERA_ACTIVA_STORAGE_BUILD_H

#include "tipos.h"

/**
 * @brief Inicializa el estado global del Storage
 * @param server_fd File descriptor del servidor
 * @param logger Logger del sistema
 * @param mount_path Ruta de montaje del File System
 * @param fs_size Tamaño del File System en bytes
 * @param block_size Tamaño de cada bloque en bytes
 * @param fresh_start Indica si se debe formatear el volumen (1=TRUE, 0=FALSE)
 * @return Puntero al estado inicializado
 */
t_storage_estado* inicializar_storage_estado(int server_fd, t_log* logger, const char* mount_path, int fs_size, int block_size, int fresh_start);

/**
 * @brief Limpia y libera recursos del estado del Storage
 * @param estado Puntero al estado del Storage
 */
void destruir_storage_estado(t_storage_estado* estado);

/**
 * @brief Procesa una operación solicitada por un Worker
 * @param solicitud Estructura con la solicitud de operación
 * @param conexion Conexión del worker que solicita la operación
 * @param estado Estado global del Storage
 * @return 0 si es exitoso, -1 si hay error
 */
int procesar_operacion_storage(t_solicitud_storage* solicitud, t_conexion_worker* conexion, t_storage_estado* estado);

#endif //LA_VENGANZA_DE_LA_ESPERA_ACTIVA_STORAGE_BUILD_H