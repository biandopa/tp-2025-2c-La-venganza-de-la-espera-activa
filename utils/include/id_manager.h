#ifndef UTILS_QUERY_MANAGER_H_
#define UTILS_QUERY_MANAGER_H_

#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>

/**
 * @brief Obtiene el siguiente ID único autoincremental
 * @return ID único autoincremental iniciado en 0
 */
int obtener_proximo_id(void);

/**
 * @brief Reinicia el contador de IDs a 0 (útil para testing)
 * @return No devuelve nada
 */
void reiniciar_contador(void);

/**
 * @brief Obtiene el ID actual sin incrementarlo
 * @return ID actual del contador
 */
int obtener_id(void);

#endif /* UTILS_QUERY_MANAGER_H_ */
