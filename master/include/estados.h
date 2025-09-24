#ifndef LA_VENGANZA_DE_LA_ESPERA_ACTIVA_ESTADOS_H
#define LA_VENGANZA_DE_LA_ESPERA_ACTIVA_ESTADOS_H

#include "tipos.h"


/**
 * @brief Crea una nueva query con estado READY y asigna ID automáticamente
 * @param archivo_query Nombre del archivo de query
 * @param prioridad Prioridad de la query
 * @param cliente_fd File descriptor de la conexión del Query Control
 * @return Puntero a la nueva query creada
 */
t_query* crear_query(const char* archivo_query, int prioridad, int cliente_fd);

/**
 * @brief Cambia el estado de una query
 * @param query Puntero a la query
 * @param nuevo_estado Nuevo estado a asignar
 * @param logger Logger para registrar el cambio
 * @return 0 si fue exitoso, -1 en caso de error
 */
int cambiar_estado_query(t_query* query, char* nuevo_estado, t_log* logger);

/**
 * @brief Asigna un worker a una query y cambia su estado a EXEC
 * @param query Puntero a la query
 * @param worker_id ID del worker asignado
 * @param logger Logger para registrar la asignación
 * @return 0 si fue exitoso, -1 en caso de error
 */
int asignar_query_a_worker(t_query* query, int worker_id, t_log* logger);

/**
 * @brief Libera la memoria de una query
 * @param query Puntero a la query a liberar
 */
void destruir_query(t_query* query);

/**
 * @brief Obtiene el estado actual de una query
 * @param query Puntero a la query
 * @return String con el estado actual
 */
char* obtener_estado_query(const t_query* query);

/**
 * @brief Busca una query por su ID
 * @param estado Estado del Master
 * @param query_id ID de la query a buscar
 * @return Puntero a la query encontrada, o NULL si no existe
 */
t_query* buscar_query_por_id(t_master_estado* estado, int query_id);

/**
 * @brief Envía un mensaje a un Query Control específico basado en el ID de query
 * @param estado Estado del Master
 * @param query_id ID de la query asociada al Query Control
 * @param mensaje Mensaje a enviar
 * @return 0 si fue exitoso, -1 en caso de error
 */
int enviar_mensaje_a_query_control(t_master_estado* estado, int query_id, const char* mensaje);

/**
 * @brief Envío del contenido de la query al worker asignado y el archivo al worker
 * @param cliente_fd File descriptor del worker
 * @param logger Logger para registrar el envío
 * @param contenido_query Contenido de la query a enviar
 * @param archivo_query Nombre del archivo de la query
 */
void enviar_mensaje_a_worker(int cliente_fd, t_log* logger, const char* contenido_query, const char* archivo_query);

#endif //LA_VENGANZA_DE_LA_ESPERA_ACTIVA_ESTADOS_H