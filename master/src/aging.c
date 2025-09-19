#include <pthread.h>
#include <unistd.h>
#include "../include/planificador.h"
#include "../include/aging.h"


int intervalo_aging_ms = 0;  // se inicializa a 0

void* loop_aging(void* arg) {
    while (1) {
        if (intervalo_aging_ms <= 0) {
            usleep(100000); // dormir un poco si está desactivado
            continue;
        }

        usleep(intervalo_aging_ms * 1000); // convertir ms a µs

        pthread_mutex_lock(&cola_ready.lock);
        nodo_t* n = cola_ready.head;
        while (n) {
            if (n->query->prioridad > 0) {
                n->query->prioridad--;
            }
            n = n->next;
        }
        pthread_mutex_unlock(&cola_ready.lock);
    }
    return NULL;
}