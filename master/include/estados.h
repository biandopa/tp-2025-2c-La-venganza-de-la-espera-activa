#ifndef LA_VENGANZA_DE_LA_ESPERA_ACTIVA_ESTADOS_H
#define LA_VENGANZA_DE_LA_ESPERA_ACTIVA_ESTADOS_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <commons/log.h>

// Definición de estados
#define ESTADO_READY "READY"
#define ESTADO_EXEC "EXEC"
#define ESTADO_EXIT "EXIT"

// Estructura para representar una query
typedef struct {
    int id;
    char* archivo_query;
    char* prioridad;
    char* estado;
    int worker_asignado;  // -1 si no tiene worker asignado
} t_query;

/**
 * @brief Crea una nueva query con estado READY y asigna ID automáticamente
 * @param archivo_query Nombre del archivo de query
 * @param prioridad Prioridad de la query
 * @return Puntero a la nueva query creada
 */
t_query* crear_query(const char* archivo_query, const char* prioridad);

/**
 * @brief Cambia el estado de una query
 * @param query Puntero a la query
 * @param nuevo_estado Nuevo estado a asignar
 * @param logger Logger para registrar el cambio
 * @return 0 si fue exitoso, -1 en caso de error
 */
int cambiar_estado_query(t_query* query, char* nuevo_estado, t_log* logger);

/**
 * @brief Asigna un worker a una query y cambia su estado a EXEC
 * @param query Puntero a la query
 * @param worker_id ID del worker asignado
 * @param logger Logger para registrar la asignación
 * @return 0 si fue exitoso, -1 en caso de error
 */
int asignar_worker_a_query(t_query* query, int worker_id, t_log* logger);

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
char* obtener_estado_query(t_query* query);

#endif //LA_VENGANZA_DE_LA_ESPERA_ACTIVA_ESTADOS_H