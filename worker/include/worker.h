#ifndef WORKER_H_
#define WORKER_H_

#include <commons/log.h>
#include "tipos.h"

typedef struct {
    int pid;
    char* archivo_query;
    int pc;
} t_query_worker;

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

/**
 * @brief Ejecuta una instrucción recibida
 * @param logger Logger para registrar errores
 * @param instrucciones Array de instrucciones
 * @param storage_fd File descriptor del storage
 * @param query_worker Puntero a la query del worker
 * @param mem Puntero a la memoria interna
 */
void ciclo_de_instruccion(char** instrucciones, int storage_fd, t_query_worker* query_worker, t_log* logger, t_memoria_interna* mem);


#endif /* WORKER_H_ */