#ifndef WORKER_H_
#define WORKER_H_

#include <commons/log.h>
#include "tipos.h"

/**
 * @brief Crea una query en el worker
 * @param pid ID del proceso
 * @param pc Programa counter
 * @param archivo_query Nombre del archivo de query
 * @return Puntero a la query
 */
t_query_worker* crear_query_worker(int pid, int pc, const char* archivo_query);

/**
 * @brief 
 * @param logger Logger para registrar errores
 * @param query_worker Puntero a la query del worker
 * @param path_queries Path donde se encuentran los queries
 */
char** obtener_instrucciones(t_log* logger, const t_query_worker* query_worker, const char* path_queries);


#endif /* WORKER_H_ */