#ifndef WORKER_H_
#define WORKER_H_

#include <commons/log.h>
#include "memoria.h"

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
t_query_worker* crear_query_worker(int pid, int pc, char* archivo_query);

/**
 * @brief 
 * @param logger Logger para registrar errores
 * @param storage_fd File descriptor del storage
 * @param queryWorker Puntero a la query del worker
 * @param pathDeLosQueries Path donde se encuentran los queries
 * @param mem Puntero a la memoria interna
 */
void buscarPathDelQuery(t_log* logger, int storage_fd, t_query_worker* queryWorker, char* pathDeLosQueries, MemoriaInterna* mem);

/**
 * @brief Ejecuta una instrucción recibida
 * @param logger Logger para registrar errores
 * @param instrucciones Array de instrucciones
 * @param storage_fd File descriptor del storage
 * @param queryWorker Puntero a la query del worker
 * @param mem Puntero a la memoria interna
 */
void cicloInstruccion(char** instrucciones, int storage_fd, t_query_worker* queryWorker, t_log* logger, MemoriaInterna* mem);


#endif /* WORKER_H_ */