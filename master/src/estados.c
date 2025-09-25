#include "../include/estados.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../utils/include/conexiones.h"
#include "../../utils/include/id_manager.h"

// Array de estados válidos
const char *ESTADOS[] = { ESTADO_READY, ESTADO_EXEC, ESTADO_EXIT };

t_query* crear_query(const char* archivo_query, const int prioridad, const int cliente_fd) {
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
    nueva_query->prioridad = prioridad;
    
    // Inicializar en estado READY
    nueva_query->estado = malloc(strlen(ESTADO_READY) + 1);
    strcpy(nueva_query->estado, ESTADO_READY);
    
    nueva_query->worker_asignado = -1; // Sin worker asignado inicialmente
    nueva_query->cliente_fd = cliente_fd; // Asociar con la conexión del Query Control
    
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

int asignar_query_a_worker(t_query* query, const int worker_id, t_log* logger) {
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
    const int resultado = cambiar_estado_query(query, ESTADO_EXEC, logger);

    return resultado;
}

char* obtener_estado_query(const t_query* query) {
    if (query == NULL) {
        return NULL;
    }
    return query->estado;
}

/*t_query* buscar_query_por_id(t_master_estado* estado, int query_id) {
    if (estado == NULL) {
        return NULL;
    }
    
    pthread_mutex_lock(&estado->mutex_queries);
    
    for (int i = 0; i < list_size(estado->queries_activas); i++) {
        t_query* query = list_get(estado->queries_activas, i);
        if (query != NULL && query->id == query_id) {
            pthread_mutex_unlock(&estado->mutex_queries);
            return query;
        }
    }
    
    pthread_mutex_unlock(&estado->mutex_queries);
    return NULL;
}*/

int enviar_mensaje_a_query_control(t_master_estado* estado, const int query_id, const char* mensaje) {
    if (estado == NULL || mensaje == NULL) {
        return -1;
    }

    const t_query* query = buscar_query_por_id(estado, query_id);
    if (query == NULL) {
        log_error(estado->logger, "No se encontró query con ID %d", query_id);
        return -1;
    }

    const ssize_t bytes_enviados = enviar_mensaje(query->cliente_fd, mensaje, estado->logger);
    if (bytes_enviados == -1) {
        log_error(estado->logger, "Error al enviar mensaje al Query Control (Query ID: %d)", query_id);
        return -1;
    }
    
    log_debug(estado->logger, "Mensaje enviado al Query Control (Query ID: %d): %s", query_id, mensaje);
    return 0;
}

void enviar_mensaje_a_worker(const int cliente_fd, t_log* logger, const char* contenido_query, const char* archivo_query) {
    char mensaje_envio[512];
    snprintf(mensaje_envio, sizeof(mensaje_envio), "{\"archivo\":\"%s\", \"contenido\":\"%s\"}",
             archivo_query, contenido_query);
    enviar_mensaje(cliente_fd, mensaje_envio, logger);

    log_debug(logger, "## Enviando al Query Control el archivo %s con contenido: %s",
             archivo_query, contenido_query);
}

void destruir_query(t_query* query) {
    if (query != NULL) {
        free(query->archivo_query);
        free(query->estado);
        free(query);
    }
}