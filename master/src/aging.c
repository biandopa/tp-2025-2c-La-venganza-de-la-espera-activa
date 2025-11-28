#include "../include/aging.h"
#include <pthread.h>
#include <unistd.h>
#include "../include/planificador.h"
#include "../include/tipos.h"

// Declaración extern del estado global del master
extern t_master_estado* estado_global;

int intervalo_aging_ms = 0; // se inicializa a 0

void* loop_aging(void* arg)
{
    t_query* query = (t_query*)arg;

    while (query->aging_activo && !query->finalizada)
    {
        usleep(intervalo_aging_ms * 1000);

        pthread_mutex_lock(&cola_ready.lock);
        // Buscar si la query sigue en READY (en la cola) y obtener también su anterior
        nodo_t* n = cola_ready.head;
        nodo_t* prev = NULL;
        while (n && n->query != query)
        {
            prev = n;
            n = n->next;
        }

        if (!n)
        {
            // Ya no está en READY (pasó a EXEC/EXIT o fue removida)
            // No cortamos el hilo de aging: simplemente esperamos al próximo
            // intervalo. Si la query vuelve a READY (por desalojo), la volveremos
            // a encontrar en iteraciones futuras.
            pthread_mutex_unlock(&cola_ready.lock);
            continue;
        }

        if (query->prioridad > 0)
        {
            int prioridad_anterior = query->prioridad;
            query->prioridad--;

            if (estado_global && estado_global->logger)
            {
                log_info(estado_global->logger, "## %d Cambio de prioridad: %d - %d",
                         query->id, prioridad_anterior, query->prioridad);
            }

            /*
             * Reinsertar la query en la cola READY respetando el nuevo orden
             * de prioridades (menor número = mayor prioridad). De esta forma
             * la cabecera de la cola siempre tendrá la query más prioritaria.
             */

            // 1) Remover el nodo de su posición actual
            if (prev)
            {
                prev->next = n->next;
            }
            else
            {
                // Era la cabeza
                cola_ready.head = n->next;
            }

            if (cola_ready.tail == n)
            {
                cola_ready.tail = prev;
            }

            // 2) Reinsertar el nodo en la posición correcta según prioridad
            nodo_t* actual = cola_ready.head;
            nodo_t* anterior = NULL;

            while (actual && actual->query->prioridad <= query->prioridad)
            {
                anterior = actual;
                actual = actual->next;
            }

            if (anterior == NULL)
            {
                // Insertar al inicio
                n->next = cola_ready.head;
                cola_ready.head = n;
                if (cola_ready.tail == NULL)
                {
                    cola_ready.tail = n;
                }
            }
            else
            {
                // Insertar entre 'anterior' y 'actual'
                n->next = actual;
                anterior->next = n;
                if (actual == NULL)
                {
                    // Insertamos al final
                    cola_ready.tail = n;
                }
            }

            // 3) Despertar al planificador para que reevalúe asignaciones
            sem_post(&cola_ready.semaforo_queries);
        }

        pthread_mutex_unlock(&cola_ready.lock);
    }

    return NULL;
}
