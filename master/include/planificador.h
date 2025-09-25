#ifndef PLANIFICADOR_H_
#define PLANIFICADOR_H_

#include <pthread.h>
#include <semaphore.h>


typedef struct nodo {
    t_query* query;
    struct nodo* next;
} nodo_t;

typedef struct {
    nodo_t* head;
    nodo_t* tail;
    pthread_mutex_t lock;
    sem_t semaforo_queries; // Semáforo para señalizar nuevas queries disponibles
} cola_t;
extern cola_t cola_ready;
// Variable global para el algoritmo de planificación
extern char algoritmo[32];

/**
 * @brief Inicializa la cola de procesos READY
 * @return Void
 */
void cola_init();

/**
 * @brief Destruye la cola de procesos READY y libera recursos
 * @return Void
 */
void cola_destroy();


/**
 * @brief Inserta una query en la cola de procesos READY
 * @param q Puntero a la query a insertar
 * @return Void
 */
void cola_push(t_query* q);

/**
 * @brief Extrae y retorna la primera query de la cola de procesos READY
 * @return Retorna un puntero a la query extraída, o NULL si la cola está vacía
 */
t_query* cola_pop();

/**
 * @brief Loop de planificación que se ejecuta en un hilo aparte
 * @param arg Puntero al logger para registrar eventos
 * @return Void*
 */
void* loop_planificacion(void* arg);

#endif /* PLANIFICADOR_H_ */