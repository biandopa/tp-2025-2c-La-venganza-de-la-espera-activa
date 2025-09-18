#include "id_manager.h"

// Variable global para el contador de IDs, protegida por mutex
static int contador_id = 0;
static pthread_mutex_t mutex_contador = PTHREAD_MUTEX_INITIALIZER;

int obtener_proximo_id(void) {
    int id;
    
    // Usar mutex para asegurar thread-safety
    pthread_mutex_lock(&mutex_contador);
    id = contador_id;
    contador_id++;
    pthread_mutex_unlock(&mutex_contador);
    
    return id;
}

void reiniciar_contador(void) {
    pthread_mutex_lock(&mutex_contador);
    contador_id = 0;
    pthread_mutex_unlock(&mutex_contador);
}

int obtener_id(void) {
    int id;
    
    pthread_mutex_lock(&mutex_contador);
    id = contador_id;
    pthread_mutex_unlock(&mutex_contador);
    
    return id;
}
