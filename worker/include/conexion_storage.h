#ifndef LA_VENGANZA_DE_LA_ESPERA_ACTIVA_WORKER_CONEXION_STORAGE_H
#define LA_VENGANZA_DE_LA_ESPERA_ACTIVA_WORKER_CONEXION_STORAGE_H

#include "tipos.h"

/**
 * @brief Conecta al Storage y se identifica siguiendo el protocolo esperado
 * @param ip_storage IP del servidor Storage
 * @param puerto_storage Puerto del servidor Storage
 * @param worker_id ID del worker
 * @param logger Logger para registrar información
 * @return Puntero a la conexión establecida, o NULL en caso de error
 */
t_conexion_storage* conectar_a_storage(char* ip_storage, char* puerto_storage, const char* worker_id, t_log* logger);

/**
 * @brief Cierra la conexión con el Storage
 * @param conexion Puntero a la conexión a cerrar
 * @param logger Logger para registrar información
 */
void cerrar_conexion_storage(t_conexion_storage* conexion, t_log* logger);

/**
 * @brief Envía una mensaje al Storage con su ID
 * @param conexion Puntero a la conexión con Storage
 * @param mensaje Operación a enviar (ej: "CREATE tabla:version")
 * @param mensaje_size Tamaño del mensaje
 * @param logger Logger para registrar información
 * @return 0 si fue exitoso, -1 en caso de error
 */
ssize_t enviar_mensaje_a_storage(const t_conexion_storage* conexion, const void* mensaje, size_t mensaje_size, t_log* logger);

/**
 * @brief Recibe una respuesta del Storage
 * @param conexion Puntero a la conexión con Storage
 * @param buffer Buffer donde se almacenará la respuesta
 * @param tam_buffer Tamaño del buffer
 * @param logger Logger para registrar información
 * @return Número de bytes recibidos, 0 si la conexión se cerró, o -1 en caso de error
 */
ssize_t recibir_respuesta_de_storage(t_conexion_storage* conexion, char* buffer, size_t tam_buffer, t_log* logger);

#endif //LA_VENGANZA_DE_LA_ESPERA_ACTIVA_WORKER_CONEXION_STORAGE_H
