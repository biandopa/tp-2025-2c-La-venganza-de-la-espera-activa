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
 * @brief Libera la lista de instrucciones y toda la memoria asociada
 * @param instrucciones Lista de instrucciones a liberar
 */
 void liberar_lista_instrucciones(t_list* instrucciones);

/**
 * @brief Ejecuta una query desde un archivo
 * @param estado Estado del worker
 * @param query_id ID de la query
 * @param pc Contador de programa (línea inicial)
 * @param path_query Ruta al archivo de query
 * @return 0 si fue exitoso, -1 en caso de error
 */
int ejecutar_query(t_worker_estado* estado, int query_id, int pc, const char* path_query);

/**
 * @brief Lee y parsea un archivo de query
 * @param path_query Ruta al archivo de query
 * @param logger Logger para registrar información
 * @return Lista de instrucciones parseadas, o NULL en caso de error
 */
t_list* leer_archivo_query(const char* path_query, t_log* logger);

/**
 * @brief Ejecuta una instrucción individual
 * @param estado Estado del worker
 * @param instruccion Instrucción a ejecutar
 * @return 0 si fue exitoso, -1 en caso de error
 */
int ejecutar_instruccion(t_worker_estado* estado, const char* instruccion);

// Funciones específicas para cada instrucción
int ejecutar_create(t_worker_estado* estado, const char* instruccion);
int ejecutar_truncate(t_worker_estado* estado, const char* instruccion);
int ejecutar_write(t_worker_estado* estado, const char* instruccion);
int ejecutar_read(t_worker_estado* estado, const char* instruccion);
int ejecutar_tag(t_worker_estado* estado, const char* instruccion);
int ejecutar_commit(t_worker_estado* estado, const char* instruccion);
int ejecutar_flush(t_worker_estado* estado, const char* instruccion);
int ejecutar_delete(t_worker_estado* estado, const char* instruccion);
int ejecutar_end(t_worker_estado* estado, const char* instruccion);

#endif //LA_VENGANZA_DE_LA_ESPERA_ACTIVA_WORKER_QUERY_INTERPRETER_H
