#include "../include/planificador.h"
#include <pthread.h>
#include <stdlib.h>
#include <unistd.h>
#include "estados.c"
#include "../include/tipos.h"

cola_t cola_ready; // definición real

void cola_init() {
    cola_ready.head = cola_ready.tail = NULL;
    pthread_mutex_init(&cola_ready.lock, NULL);
    sem_init(&cola_ready.semaforo_queries, 0, 0); // Inicializar semáforo en 0
}

void cola_destroy() {
    // Liberar todos los nodos restantes en la cola
    pthread_mutex_lock(&cola_ready.lock);
    while (cola_ready.head) {
        nodo_t* temp = cola_ready.head;
        cola_ready.head = cola_ready.head->next;
        free(temp);
    }
    cola_ready.tail = NULL;
    pthread_mutex_unlock(&cola_ready.lock);
    
    // Destruir mutex y semáforo
    pthread_mutex_destroy(&cola_ready.lock);
    sem_destroy(&cola_ready.semaforo_queries);
}

void cola_push(t_query* q) {
    nodo_t* n = malloc(sizeof(nodo_t));
    n->query = q;
    n->next = NULL;

    pthread_mutex_lock(&cola_ready.lock);
    if (cola_ready.tail) {
        cola_ready.tail->next = n;
    } else {
        cola_ready.head = n;
    }
    cola_ready.tail = n;
    pthread_mutex_unlock(&cola_ready.lock);
    
    // Señalizar al planificador que hay una nueva query disponible
    sem_post(&cola_ready.semaforo_queries);
}

t_query* cola_pop() {
    pthread_mutex_lock(&cola_ready.lock);
    nodo_t* n = cola_ready.head;
    if (!n) {
        pthread_mutex_unlock(&cola_ready.lock);
        return NULL;
    }
    cola_ready.head = n->next;
    if (!cola_ready.head) cola_ready.tail = NULL;
    pthread_mutex_unlock(&cola_ready.lock);

    t_query* q = n->query;
    free(n);
    return q;
}

// Inserción ordenada por prioridad (menor número = más prioridad)
void encolar_prioridad(t_query* query) {
    if (!cola_ready.head || query->prioridad < cola_ready.head->query->prioridad) {
        nodo_t* n = malloc(sizeof(nodo_t));
        n->query = query;
        n->next = cola_ready.head;
        cola_ready.head = n;
        if (!cola_ready.tail) cola_ready.tail = n;
        // Señalizar que hay una nueva query disponible
        sem_post(&cola_ready.semaforo_queries);
        return;
    }

    nodo_t* actual = cola_ready.head;
    while (actual->next && actual->next->query->prioridad <= query->prioridad) {
        actual = actual->next;
    }
    nodo_t* n = malloc(sizeof(nodo_t));
    n->query = query;
    n->next = actual->next;
    actual->next = n;
    if (!n->next) cola_ready.tail = n;
    
    // Señalizar que hay una nueva query disponible
    sem_post(&cola_ready.semaforo_queries);
}

//Loop de planificacion en hilo aparte
void* loop_planificacion(void* arg) {
    t_log* logger = arg;

    while (1) {
        // Esperar hasta que haya una query disponible (bloqueo eficiente)
        sem_wait(&cola_ready.semaforo_queries);
        
        t_query* query = cola_pop();
        if (!query) { 
            // Esto puede pasar en casos de race condition, simplemente continuar
            continue; 
        }

        int worker_libre = obtener_worker_libre();

        if (worker_libre == -1) {
            if (strcmp(algoritmo, "PRIORIDADES") == 0) {
                encolar_prioridad(query);
                // Revisar desalojos según prioridad
                int worker_a_desalojar = buscar_worker_menor_prioridad(query->prioridad);
                if (worker_a_desalojar != -1) {
                    int pc = desalojar_worker(worker_a_desalojar);
                    reencolar_query_en_ready(worker_a_desalojar, pc);
                    worker_libre = worker_a_desalojar;
                } else {
                    // No se puede desalojar, volver a encolar
                    cola_push(query);
                    continue;
                }
            } else if (strcmp(algoritmo, "FIFO") == 0) {
                // FIFO: no hay workers libres, volver a encolar
                cola_push(query);
                continue;
            } else{
                log_error(logger, "Algoritmo de planificación desconocido: %s", algoritmo);
                cola_push(query);
                continue;
            }
        }

        // Asignar worker y cambiar estado a EXEC
        if (asignar_worker_a_query(query, worker_libre, logger) == 0) {
            log_debug(logger, "## Query ID %d pasa de READY a EXEC - Worker asignado: %d", query->id, worker_libre);
        } else {
            log_error(logger, "Error al asignar worker a la query ID %d", query->id);
        }

        // Aquí deberías notificar al worker y manejar la ejecución real
    }

    return NULL;
}


// Placeholder para obtener un worker libre
int obtener_worker_libre() {
    // Implementar lógica real de workers
    // Retornar -1 si no hay workers libres
    return 1; // Simulación: siempre hay un worker libre
}
