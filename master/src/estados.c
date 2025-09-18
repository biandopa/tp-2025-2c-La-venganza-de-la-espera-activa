#include "../include/estados.h"
#include "../../utils/src/utils/id_manager.h"

// Array de estados válidos
const char *ESTADOS[] = { ESTADO_READY, ESTADO_EXEC, ESTADO_EXIT };

t_query* crear_query(const char* archivo_query, const char* prioridad) {
    t_query* nueva_query = malloc(sizeof(t_query));
    if (nueva_query == NULL) {
        return NULL;
    }
    
    // Asignar ID auto-incremental
    nueva_query->id = obtener_proximo_id();
    
    // Asignar archivo de query
    nueva_query->archivo_query = malloc(strlen(archivo_query) + 1);
    strcpy(nueva_query->archivo_query, archivo_query);
    
    // Asignar prioridad
    nueva_query->prioridad = malloc(strlen(prioridad) + 1);
    strcpy(nueva_query->prioridad, prioridad);
    
    // Inicializar en estado READY
    nueva_query->estado = malloc(strlen(ESTADO_READY) + 1);
    strcpy(nueva_query->estado, ESTADO_READY);
    
    nueva_query->worker_asignado = -1; // Sin worker asignado inicialmente
    
    return nueva_query;
}

int cambiar_estado_query(t_query* query, char* nuevo_estado, t_log* logger) {
    if (query == NULL || nuevo_estado == NULL) {
        if (logger) {
            log_error(logger, "Error: query o nuevo_estado es NULL");
        }
        return -1;
    }
    
    // Validar que el nuevo estado sea válido
    int estado_valido = 0;
    for (int i = 0; i < 3; i++) {
        if (strcmp(nuevo_estado, ESTADOS[i]) == 0) {
            estado_valido = 1;
            break;
        }
    }
    
    if (!estado_valido) {
        if (logger) {
            log_error(logger, "Estado inválido: %s", nuevo_estado);
        }
        return -1;
    }
    
    // Liberar memoria del estado anterior
    free(query->estado);
    
    // Asignar nuevo estado
    query->estado = malloc(strlen(nuevo_estado) + 1);
    strcpy(query->estado, nuevo_estado);
    
    if (logger) {
        log_debug(logger, "## Query ID %d cambió de estado a %s", query->id, nuevo_estado);
    }
    
    return 0;
}

int asignar_worker_a_query(t_query* query, int worker_id, t_log* logger) {
    if (query == NULL) {
        if (logger) {
            log_error(logger, "Error: query es NULL");
        }
        return -1;
    }
    
    // Verificar que la query esté en estado READY
    if (strcmp(query->estado, ESTADO_READY) != 0) {
        if (logger) {
            log_error(logger, "No se puede asignar worker a query ID %d: estado actual es %s, debe ser %s", 
                     query->id, query->estado, ESTADO_READY);
        }
        return -1;
    }
    
    // Asignar worker
    query->worker_asignado = worker_id;
    
    // Cambiar estado a EXEC
    int resultado = cambiar_estado_query(query, ESTADO_EXEC, logger);
    if (resultado == 0 && logger) {
        log_debug(logger, "## Query ID %d asignada al Worker %d", query->id, worker_id);
    }
    
    return resultado;
}

void destruir_query(t_query* query) {
    if (query != NULL) {
        free(query->archivo_query);
        free(query->prioridad);
        free(query->estado);
        free(query);
    }
}

char* obtener_estado_query(t_query* query) {
    if (query == NULL) {
        return NULL;
    }
    return query->estado;
}