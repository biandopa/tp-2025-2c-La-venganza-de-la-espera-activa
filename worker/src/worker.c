#include "../include/worker.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <pthread.h>
#include <commons/log.h>
#include "../include/query_interpreter.h"

t_query_worker* crear_query_worker(const int pid, const int pc, const char* archivo_query) {
    t_query_worker* nueva_query = malloc(sizeof(t_query_worker));
    if (nueva_query == NULL) {
        return NULL;
    }
    
    // Asignar pid
    nueva_query->pid = pid;
    //malloc(strlen(pid) + 1);
   // strcpy(nueva_query->pid, pid);
    
    // Asignar archivo de query
    nueva_query->archivo_query = malloc(strlen(archivo_query) + 1);
    strcpy(nueva_query->archivo_query, archivo_query);
    
    // Asignar prioridad
    nueva_query->pc = pc;
    // malloc(strlen(pc) + 1);
    //strcpy(nueva_query->pc, pc);
    
    // Inicializar flag de interrupción y mutex
    nueva_query->interrumpida = 0;
    pthread_mutex_init(&nueva_query->mutex_interrupcion, NULL);
        
    return nueva_query;
}

char** obtener_instrucciones(t_log* logger, const t_query_worker* query_worker, const char* path_queries)
{
    char* path_completo = calloc(strlen(path_queries) + strlen(query_worker->archivo_query) + 2, sizeof(char));
    strcat(path_completo, path_queries);
    strcat(path_completo, "/");
    strcat(path_completo, query_worker->archivo_query);

    FILE* archivo = fopen(path_completo, "r");
    if (!archivo) {
        log_error(logger, "Error abriendo el archivo de query: %s", path_completo);
        free(path_completo);
        return NULL;
    }

    char** instrucciones = NULL;
    char* linea = NULL;
    size_t len = 0;
    int cantidad = 0;

    while (getline(&linea, &len, archivo) != -1) {
        instrucciones = realloc(instrucciones, (cantidad + 1) * sizeof(char*));
        if (!instrucciones) {
            perror("realloc fallo");
            free(linea);
            fclose(archivo);
            free(path_completo);
            exit(EXIT_FAILURE);
        }

        instrucciones[cantidad] = strdup(linea);
        cantidad++;
    }

    // Agregar NULL al final del array para marcar el fin
    instrucciones = realloc(instrucciones, (cantidad + 1) * sizeof(char*));
    if (!instrucciones) {
        perror("realloc fallo");
        free(linea);
        fclose(archivo);
        free(path_completo);
        exit(EXIT_FAILURE);
    }
    instrucciones[cantidad] = NULL;

    free(linea);
    fclose(archivo);
    free(path_completo);

    return instrucciones;
}
