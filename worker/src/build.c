#include "../include/build.h"
#include <stdlib.h>
#include <string.h>
#include "../include/memoria.h"
#include "../include/tipos.h"

t_worker_estado* inicializar_worker_estado(t_log* logger, const char* worker_id, const int tam_memoria,
    const int tam_pagina, const char* path_queries, const int retardo_memoria, const char* algoritmo_reemplazo) {
    if (logger == NULL || worker_id == NULL || path_queries == NULL) {
        return NULL;
    }

    t_worker_estado* estado = malloc(sizeof(t_worker_estado));
    if (estado == NULL) {
        log_error(logger, "Error al asignar memoria para el estado del Worker");
        return NULL;
    }

    // Inicializar campos básicos
    strncpy(estado->worker_id, worker_id, sizeof(estado->worker_id) - 1);
    estado->worker_id[sizeof(estado->worker_id) - 1] = '\0'; // Asegurar terminación nula
    estado->logger = logger;
    estado->running = 1;
    estado->tam_memoria = tam_memoria;
    estado->tam_pagina = tam_pagina;
    estado->retardo_memoria = retardo_memoria;

    // Inicializar path de queries
    strncpy(estado->path_queries, path_queries, sizeof(estado->path_queries) - 1);
    estado->path_queries[sizeof(estado->path_queries) - 1] = '\0';

    // Inicializar conexiones como NULL
    estado->conexion_storage = NULL;
    estado->conexion_master = NULL;

    // Inicializar buffer de error
    estado->ultimo_error[0] = '\0';

    // Inicializar thread management
    estado->listener_thread_activo = 0;

    // Inicializar mensaje pendiente del listener
    estado->hay_mensaje_pendiente = 0;
    memset(&estado->mensaje_pendiente, 0, sizeof(estado->mensaje_pendiente));

    // Inicializar memoria interna
    estado->memoria_interna = crear_memoria_interna(tam_memoria, tam_pagina, algoritmo_reemplazo, logger);
    if (estado->memoria_interna == NULL) {
        log_error(logger, "Error al inicializar memoria interna del Worker");
        free(estado);
        return NULL;
    }

    log_debug(logger, "Estado del Worker inicializado correctamente - ID: %s, Memoria: %d bytes, Página: %d bytes", 
              worker_id, tam_memoria, tam_pagina);
    
    return estado;
}

void destruir_worker_estado(t_worker_estado* estado) {
    if (estado == NULL) {
        return;
    }

    estado->running = 0;

    // Cerrar conexiones si están activas
    if (estado->conexion_storage != NULL) {
        if (estado->conexion_storage->activa) {
            // Cerrar socket de storage si está abierto
            // Nota: No tenemos acceso directo al socket aquí, se maneja en main.c
        }
        free(estado->conexion_storage);
    }

    if (estado->conexion_master != NULL) {
        if (estado->conexion_master->activa) {
            // Cerrar socket de master si está abierto
            // Nota: No tenemos acceso directo al socket aquí, se maneja en main.c
        }
        free(estado->conexion_master);
    }

    // Liberar memoria interna
    if (estado->memoria_interna != NULL) {
        t_memoria_interna* mem = estado->memoria_interna;
        if (mem->memoria != NULL) {
            free(mem->memoria);
        }
        if (mem->bitmap_libres != NULL) {
            free(mem->bitmap_libres);
        }
        if (mem->algoritmo != NULL) {
            free(mem->algoritmo);
        }
        if (mem->paginasOrdenadas != NULL) {
            // Solo destruir la lista, no sus elementos (se liberan en tabla_de_paginas)
            list_destroy(mem->paginasOrdenadas);
        }
        if (mem->tabla_de_paginas != NULL) {
            // Usar el destructor apropiado para las tablas de páginas
            dictionary_destroy_and_destroy_elements(mem->tabla_de_paginas, (void(*)(void*))destruir_tabla_paginas);
        }
        free(mem);
    }

    free(estado);
}
