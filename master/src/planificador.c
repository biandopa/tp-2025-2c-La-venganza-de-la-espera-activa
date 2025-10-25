#include "../include/planificador.h"
#include <poll.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "../include/estados.h"
#include "../include/serializacion.h"
#include "../include/tipos.h"

cola_t cola_ready; // definición real
extern t_master_estado* estado_global; // Estado global del master

void cola_init()
{
    cola_ready.head = cola_ready.tail = NULL;
    pthread_mutex_init(&cola_ready.lock, NULL);
    sem_init(&cola_ready.semaforo_queries, 0, 0); // Inicializar semáforo en 0
}

void cola_destroy()
{
    // Liberar todos los nodos restantes en la cola
    pthread_mutex_lock(&cola_ready.lock);
    while (cola_ready.head)
    {
        nodo_t* temp = cola_ready.head;
        cola_ready.head = cola_ready.head->next;
        free(temp); // Solo libera el nodo, NO la query
    }
    cola_ready.tail = NULL;
    pthread_mutex_unlock(&cola_ready.lock);

    // Destruir mutex y semáforo
    pthread_mutex_destroy(&cola_ready.lock);
    sem_destroy(&cola_ready.semaforo_queries);
}

void cola_push(t_query* q)
{
    nodo_t* n = malloc(sizeof(nodo_t));
    n->query = q;
    n->next = NULL;

    pthread_mutex_lock(&cola_ready.lock);
    if (cola_ready.tail)
    {
        cola_ready.tail->next = n;
    }
    else
    {
        cola_ready.head = n;
    }
    cola_ready.tail = n;
    pthread_mutex_unlock(&cola_ready.lock);

    // Señalizar al planificador que hay una nueva query disponible
    sem_post(&cola_ready.semaforo_queries);
}

t_query* cola_pop()
{
    pthread_mutex_lock(&cola_ready.lock);
    nodo_t* n = cola_ready.head;
    if (!n)
    {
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
void encolar_prioridad(t_query* query)
{
    pthread_mutex_lock(&cola_ready.lock);

    if (!cola_ready.head || query->prioridad < cola_ready.head->query->prioridad)
    {
        nodo_t* n = malloc(sizeof(nodo_t));
        n->query = query;
        n->next = cola_ready.head;
        cola_ready.head = n;
        if (!cola_ready.tail) cola_ready.tail = n;
        pthread_mutex_unlock(&cola_ready.lock);
        // Señalizar que hay una nueva query disponible
        sem_post(&cola_ready.semaforo_queries);
        return;
    }

    nodo_t* actual = cola_ready.head;
    while (actual->next && actual->next->query->prioridad <= query->prioridad)
    {
        actual = actual->next;
    }
    nodo_t* n = malloc(sizeof(nodo_t));
    n->query = query;
    n->next = actual->next;
    actual->next = n;
    if (!n->next) cola_ready.tail = n;

    pthread_mutex_unlock(&cola_ready.lock);

    // Señalizar que hay una nueva query disponible
    sem_post(&cola_ready.semaforo_queries);
}

//Loop de planificacion en hilo aparte
void* loop_planificacion(void* arg)
{
    t_master_estado* estado = (t_master_estado*)arg;
    t_log* logger = estado->logger;

    while (1)
    {
        // Esperar hasta que haya una query disponible (bloqueo eficiente)
        sem_wait(&cola_ready.semaforo_queries);

        t_query* query = cola_pop();
        if (!query)
        {
            // Esto puede pasar en casos de race condition, simplemente continuar
            continue;
        }

        int worker_libre = obtener_worker_libre();

        if (worker_libre == -1)
        {
            if (strcmp(algoritmo, "PRIORIDADES") == 0)
            {
                // Revisar desalojos según prioridad
                int worker_a_desalojar = buscar_worker_menor_prioridad(query->prioridad);
                if (worker_a_desalojar != -1)
                {
                    // Desalojar worker (el PC se almacena automáticamente en la query)
                    if (desalojar_worker(worker_a_desalojar, "PRIORIDADES") == 0)
                    {
                        worker_libre = worker_a_desalojar;
                    }
                    else
                    {
                        // Error al desalojar, encolar y continuar
                        encolar_prioridad(query);
                        continue;
                    }
                }
                else
                {
                    // No se puede desalojar, encolar en base a su prioridad y continuar
                    encolar_prioridad(query);
                    continue;
                }
            }
            else if (strcmp(algoritmo, "FIFO") == 0)
            {
                // FIFO: no hay workers libres, volver a encolar
                cola_push(query);
                continue;
            }
            else
            {
                log_error(logger, "Algoritmo de planificación desconocido: %s", algoritmo);
                cola_push(query);
                continue;
            }
        }

        // Asignar worker y cambiar estado a EXEC
        if (asignar_query_a_worker(query, worker_libre, logger) == 0)
        {
            log_debug(logger, "## Query ID %d pasa de READY a EXEC - Worker asignado: %d", query->id, worker_libre);
        }
        else
        {
            log_error(logger, "Error al asignar worker a la query ID %d", query->id);
            // En caso de error, reencolar la query
            cola_push(query);
        }

        // Aquí deberías notificar al worker y manejar la ejecución real
    }

    return NULL;
}


// Función para obtener un worker libre
int obtener_worker_libre()
{
    if (estado_global == NULL)
    {
        return -1;
    }

    pthread_mutex_lock(&estado_global->mutex_conexiones_worker);

    // Iterar sobre todos los workers activos
    for (int i = 0; i < list_size(estado_global->conexiones_activas_worker); i++)
    {
        t_conexion_worker* worker = list_get(estado_global->conexiones_activas_worker, i);
        if (worker != NULL && worker->activa && worker->query_asignada == NULL)
        {
            // Worker está activo y no tiene query asignada (libre)
            pthread_mutex_unlock(&estado_global->mutex_conexiones_worker);
            return i;
        }
    }

    pthread_mutex_unlock(&estado_global->mutex_conexiones_worker);
    return -1; // No hay workers libres
}

// Función para buscar worker con menor prioridad que la query dada
int buscar_worker_menor_prioridad(const int prioridad_query)
{
    if (estado_global == NULL)
    {
        return -1;
    }

    int worker_menor_prioridad = -1;
    int menor_prioridad_encontrada = prioridad_query; // Solo desalojar si la prioridad es menor

    pthread_mutex_lock(&estado_global->mutex_conexiones_worker);

    // Iterar sobre todos los workers activos
    for (int i = 0; i < list_size(estado_global->conexiones_activas_worker); i++)
    {
        t_conexion_worker* worker = list_get(estado_global->conexiones_activas_worker, i);
        if (worker != NULL && worker->activa && worker->query_asignada != NULL)
        {
            // Worker tiene una query asignada, verificar su prioridad
            t_query* query_ejecutando = worker->query_asignada;

            // Si encontramos una query con menor prioridad (número mayor = menor prioridad)
            if (query_ejecutando->prioridad > menor_prioridad_encontrada)
            {
                menor_prioridad_encontrada = query_ejecutando->prioridad;
                worker_menor_prioridad = i;
            }
        }
    }

    pthread_mutex_unlock(&estado_global->mutex_conexiones_worker);
    return worker_menor_prioridad;
}

// Función para desalojar la query de un worker.
// Solicita al worker el PC y lo almacena en la query desalojada.
// Retorna 0 si fue exitoso, -1 en caso de error.
int desalojar_worker(const int worker_id, const char* motivo)
{
    if (estado_global == NULL || worker_id < 0)
    {
        return -1;
    }

    pthread_mutex_lock(&estado_global->mutex_conexiones_worker);

    // Obtener el worker específico
    if (worker_id >= list_size(estado_global->conexiones_activas_worker))
    {
        pthread_mutex_unlock(&estado_global->mutex_conexiones_worker);
        return -1;
    }

    t_conexion_worker* worker = list_get(estado_global->conexiones_activas_worker, worker_id);
    if (worker == NULL || !worker->activa || worker->query_asignada == NULL)
    {
        pthread_mutex_unlock(&estado_global->mutex_conexiones_worker);
        return -1; // Worker no válido o no tiene query asignada
    }

    t_query* query_desalojada = worker->query_asignada;

    // 1. Enviar mensaje de desalojo al Worker
    t_mensaje_a_worker mensaje_desalojo;
    strncpy(mensaje_desalojo.worker_id, worker->worker_id, sizeof(mensaje_desalojo.worker_id) - 1);
    mensaje_desalojo.worker_id[sizeof(mensaje_desalojo.worker_id) - 1] = '\0';
    mensaje_desalojo.query_id = query_desalojada->id;
    mensaje_desalojo.pc = query_desalojada->pc;
    strncpy(mensaje_desalojo.path_query, query_desalojada->archivo_query, sizeof(mensaje_desalojo.path_query) - 1);
    mensaje_desalojo.path_query[sizeof(mensaje_desalojo.path_query) - 1] = '\0';
    mensaje_desalojo.es_desalojo = 1;

    int envio_ok = enviar_query_a_worker(worker->cliente_fd, &mensaje_desalojo, estado_global->logger);
    if (envio_ok != 0)
    {
        pthread_mutex_unlock(&estado_global->mutex_conexiones_worker);
        log_error(estado_global->logger, "Error al enviar mensaje de desalojo al Worker %s", worker->worker_id);
        return -1;
    }

    // 2. Esperar respuesta del Worker con timeout (SOLO si es por PRIORIDAD)
    int pc_actual_del_worker = query_desalojada->pc; // valor por defecto

    if (strcmp(motivo, "PRIORIDADES") == 0)
    {
        // Solo esperamos respuesta si es desalojo por prioridad
        // (si es por DESCONEXION, el Worker no puede responder a tiempo)
        t_mensaje_worker respuesta_worker;
        int timeout_ms = 2000; // 2 segundos
        struct pollfd pfd;
        pfd.fd = worker->cliente_fd;
        pfd.events = POLLIN;
        int poll_result = poll(&pfd, 1, timeout_ms);

        if (poll_result > 0 && (pfd.revents & POLLIN))
        {
            // Hay datos para leer
            int recv_ok = recibir_mensaje_de_worker(worker->cliente_fd, &respuesta_worker, estado_global->logger);
            if (recv_ok == 0)
            {
                // El worker debe enviar el PC actual en respuesta_worker.resultado
                pc_actual_del_worker = atoi(respuesta_worker.resultado);
            }
            else
            {
                log_error(estado_global->logger, "Error al recibir respuesta de desalojo del Worker %s",
                          worker->worker_id);
            }
        }
        else if (poll_result == 0)
        {
            // Timeout
            log_error(estado_global->logger, "Timeout esperando respuesta de desalojo del Worker %s",
                      worker->worker_id);
        }
        else
        {
            // Error en poll
            log_error(estado_global->logger, "Error en poll esperando respuesta de desalojo del Worker %s",
                      worker->worker_id);
        }

        // Almacenar el PC en la query para poder reanudar posteriormente
        query_desalojada->pc = pc_actual_del_worker;
    }
    // Si es por DESCONEXION, no esperamos respuesta y usamos el PC actual

    if (strcmp(motivo, "PRIORIDADES") == 0)
    {
        // Cambiar estado de la query a READY para que pueda ser reasignada
        cambiar_estado_query(query_desalojada, ESTADO_READY, estado_global->logger);
    }

    // Desasignar el worker de la query y viceversa
    int query_id_desalojada = query_desalojada->id;
    int prioridad_desalojada = query_desalojada->prioridad;
    char worker_id_str[16];
    strncpy(worker_id_str, worker->worker_id, sizeof(worker_id_str) - 1);
    worker_id_str[sizeof(worker_id_str) - 1] = '\0';

    query_desalojada->worker_asignado = -1;
    worker->query_asignada = NULL;

    pthread_mutex_unlock(&estado_global->mutex_conexiones_worker);

    // Log obligatorio - Desalojo de Query en Worker
    log_info(estado_global->logger, "## Se desaloja la Query %d (%d) del Worker %s - Motivo: %s",
             query_id_desalojada, prioridad_desalojada, worker_id_str, motivo);

    if (strcmp(motivo, "PRIORIDADES") == 0)
    {
        // Reencolar la query según el algoritmo
        if (strcmp(algoritmo, "PRIORIDADES") == 0)
        {
            encolar_prioridad(query_desalojada);
        }
        else
        {
            cola_push(query_desalojada);
        }
    }

    log_debug(estado_global->logger,
              "## Worker %d desalojado, Query ID %d (PC:%d) vuelve a READY y es reencolada",
              worker_id, query_id_desalojada, query_desalojada->pc);

    return 0; // Éxito
}
