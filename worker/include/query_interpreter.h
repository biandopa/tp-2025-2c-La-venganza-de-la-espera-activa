#ifndef LA_VENGANZA_DE_LA_ESPERA_ACTIVA_WORKER_QUERY_INTERPRETER_H
#define LA_VENGANZA_DE_LA_ESPERA_ACTIVA_WORKER_QUERY_INTERPRETER_H

#include "tipos.h"

typedef enum {
    CMD_CREATE,
    CMD_TRUNCATE,
    CMD_WRITE,
    CMD_READ,
    CMD_TAG,
    CMD_COMMIT,
    CMD_FLUSH,
    CMD_DELETE,
    CMD_END,
    CMD_UNKNOWN
} comando_t;

/**
 * @brief Ejecuta las instrucciones de una query desde el PC actual
 * 
 * IMPORTANTE: Esta función NO libera el array de instrucciones.
 * La responsabilidad de liberar la memoria es del caller.
 * 
 * @param estado Estado del worker
 * @param query Estructura de la query a ejecutar (contiene ID, PC inicial)
 * @param instrucciones Array de strings terminado en NULL (NO se libera aquí)
 * @return 0 si fue exitoso, -1 en caso de error
 */
int ejecutar_query(t_worker_estado* estado, t_query_worker* query, char** instrucciones);

/**
 * @brief Ejecuta una instrucción individual
 * @param estado Estado del worker
 * @param instruccion Instrucción a ejecutar
 * @param query_id ID de la query que está ejecutando la instrucción
 * @return 0 si fue exitoso, -1 en caso de error
 */
int ejecutar_instruccion(t_worker_estado* estado, const char* instruccion, int query_id);

// Funciones específicas para cada instrucción
int ejecutar_create(t_worker_estado* estado, const char* instruccion, int query_id);
int ejecutar_truncate(t_worker_estado* estado, const char* instruccion, int query_id);
int ejecutar_write(t_worker_estado* estado, const char* instruccion, int query_id);
int ejecutar_read(t_worker_estado* estado, const char* instruccion, int query_id);
int ejecutar_tag(t_worker_estado* estado, const char* instruccion, int query_id);
int ejecutar_commit(t_worker_estado* estado, const char* instruccion, int query_id);
int ejecutar_flush(t_worker_estado* estado, const char* instruccion, int query_id);
int ejecutar_delete(t_worker_estado* estado, const char* instruccion, int query_id);
int ejecutar_end(t_worker_estado* estado, const char* instruccion, int query_id);

#endif //LA_VENGANZA_DE_LA_ESPERA_ACTIVA_WORKER_QUERY_INTERPRETER_H
