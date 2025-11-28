#ifndef PLANIFICADOR_H_
#define PLANIFICADOR_H_

#include <pthread.h>
#include <semaphore.h>
#include "tipos.h"


typedef struct nodo
{
    t_query* query;
    struct nodo* next;
} nodo_t;

typedef struct
{
    nodo_t* head;
    nodo_t* tail;
    pthread_mutex_t lock;
    sem_t semaforo_queries; // Semáforo para señalizar nuevas queries disponibles
    pthread_mutex_t mutex_workers;
    sem_t semaforo_workers; // Semáforo para señalizar workers libres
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
 * @brief Remueve una query específica de la cola READY por su ID
 * @param query_id ID de la query a remover
 * @return 0 si fue removida exitosamente, -1 si no se encontró
 */
int cola_remove_by_id(int query_id);

/**
 * @brief Encola una query en la cola READY por prioridad
 * @param query Query a encolar
 * @return Void
 */
void encolar_prioridad(t_query* query);

/**
 * @brief Loop de planificación que se ejecuta en un hilo aparte
 * @param arg Puntero al t_master_estado con el estado del Master
 * @return Void*
 */
void* loop_planificacion(void* arg);

/**
 * @brief Obtiene un worker libre disponible
 * @return ID del worker libre, o -1 si no hay workers disponibles
 */
int obtener_worker_libre();

/**
 * @brief Busca un worker ejecutando una query de menor prioridad
 * @param prioridad_query Prioridad de la query que busca desalojar
 * @return ID del worker a desalojar, o -1 si no hay candidatos
 */
int buscar_worker_menor_prioridad(int prioridad_query);

/**
 * @brief Desaloja un worker, interrumpiendo la query en ejecución
 * @param posicion_worker ID del worker a desalojar
 * @return 0 si fue exitoso, -1 en caso de error
 * @note El PC de la query desalojada se almacena automáticamente en query->pc
 */
int desalojar_worker(int posicion_worker, const char* motivo);

/**
 * @brief Reencola una query en la cola READY después de ser desalojada
 * @param worker_id ID del worker que fue desalojado
 * @param pc Program Counter de donde debe continuar la query
 * @return Void
 */
void reencolar_query_en_ready(int worker_id, int pc);

/**
 * @brief Asigna una query a un worker, manejando correctamente los estados
 * @param query Query a asignar
 * @param worker_id ID del worker al que asignar la query
 * @param logger Logger para registrar eventos
 * @return 0 si fue exitoso, -1 en caso de error
 */
int asignar_query_a_worker_completo(t_query* query, int worker_id, t_log* logger);

#endif /* PLANIFICADOR_H_ */
