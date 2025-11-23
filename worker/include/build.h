#ifndef LA_VENGANZA_DE_LA_ESPERA_ACTIVA_WORKER_BUILD_H
#define LA_VENGANZA_DE_LA_ESPERA_ACTIVA_WORKER_BUILD_H

#include <commons/log.h>
#include "tipos.h"

/**
 * @brief Inicializa el estado del Worker
 * @param logger Logger para registrar información
 * @param worker_id ID del worker
 * @param tam_memoria Tamaño de la memoria interna
 * @param tam_pagina Tamaño de página
 * @param path_queries Path del directorio donde se encuentran los scripts de queries
 * @param retardo_memoria Retardo en milisegundos para operaciones de memoria
 * @return Puntero al estado inicializado, o NULL en caso de error
 */
t_worker_estado* inicializar_worker_estado(t_log* logger, const char* worker_id, int tam_memoria,
    int tam_pagina, const char* path_queries, int retardo_memoria, const char* algoritmo_reemplazo);

/**
 * @brief Destruye el estado del Worker y libera recursos
 * @param estado Puntero al estado a destruir
 */
void destruir_worker_estado(t_worker_estado* estado);

#endif //LA_VENGANZA_DE_LA_ESPERA_ACTIVA_WORKER_BUILD_H
