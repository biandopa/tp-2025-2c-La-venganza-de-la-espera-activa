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
 * @brief Asigna una query a un worker, manejando correctamente los estados
 * @param query Query a asignar
 * @param worker_id ID del worker al que asignar la query
 * @param logger Logger para registrar eventos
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
t_query* buscar_query_por_id(int query_id, t_master_estado* estado);

/**
 * @brief Busca una query por su ID
 * @param estado Estado del Master
 * @param query
 * @param query_id ID de la query a buscar
 * @param mensaje
 * @return Puntero a la query encontrada, o NULL si no existe
 */
//t_query* buscar_query_por_id(t_master_estado* estado, int query_id);

/**
 * @brief Envía un mensaje estructurado a un Query Control
 * @param estado Estado del Master
 * @param query Puntero a la query
 * @param tipo Tipo de respuesta: "RESULTADO", "END", "ERROR"
 * @param archivo Nombre del archivo (opcional)
 * @param contenido Contenido o mensaje (opcional)
 * @return 0 si fue exitoso, -1 en caso de error
 */
int enviar_mensaje_a_query_control(t_master_estado* estado, t_query* query, const char* tipo, const char* archivo, const char* contenido);

/**
 * @brief Envía un resultado de lectura al Query Control
 * @param cliente_fd File descriptor del Query Control
 * @param logger Logger para registrar el envío
 * @param contenido_query Contenido leído
 * @param archivo_query Nombre del archivo leído
 */
void enviar_resultado_a_query_control(int cliente_fd, t_log* logger, const char* contenido_query, const char* archivo_query);

#endif //LA_VENGANZA_DE_LA_ESPERA_ACTIVA_ESTADOS_H