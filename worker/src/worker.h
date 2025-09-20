#ifndef WORKER_H_
#define WORKER_H_

#include <commons/log.h>

typedef struct {
    int pid;
    char* archivo_query;
    int pc;
} t_query_worker;


/**
 * @brief Crea una query en el worker
 * @param archivo_query Nombre del archivo de query
 * @return Puntero a la query
 */
t_query_worker* crear_query_worker(int pid, int pc, char* archivo_query);

/**
 * @brief 
 * @param logger Logger para registrar errores
 */
void buscarPathDelQuery(t_log* logger, t_query_worker* queryWorker, char* pathDeLosQueries);


#endif /* WORKER_H_ */