#include "../include/estados.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../utils/include/conexiones.h"
#include "../../utils/include/id_manager.h"
#include "../include/planificador.h"
#include "../include/serializacion.h"

// Declaración extern del estado global del master
extern t_master_estado* estado_global;

// Array de estados válidos
const char* ESTADOS[] = {ESTADO_READY, ESTADO_EXEC, ESTADO_EXIT};


t_query* crear_query(const char* archivo_query, const int prioridad, const int cliente_fd)
{
    t_query* nueva_query = malloc(sizeof(t_query));
    if (nueva_query == NULL)
    {
        return NULL;
    }

    // Asignar ID auto-incremental
    nueva_query->id = obtener_proximo_id();
    nueva_query->ultimo_aging_ms = 0;
    nueva_query->aging_activo = 0;
    nueva_query->aging_thread_creado = 0;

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
    nueva_query->pc = 0; // Inicializar PC en 0

    // Inicializar mecanismos de sincronización
    pthread_mutex_init(&nueva_query->mutex_finalizacion, NULL);
    pthread_cond_init(&nueva_query->cond_finalizacion, NULL);
    nueva_query->finalizada = 0;
    nueva_query->monitor_thread_creado = 0;

    return nueva_query;
}

int cambiar_estado_query(t_query* query, char* nuevo_estado, t_log* logger)
{
    if (query == NULL || nuevo_estado == NULL)
    {
        if (logger)
        {
            log_error(logger, "Error: query o nuevo_estado es NULL");
        }
        return -1;
    }

    // Validar que el nuevo estado sea válido
    int estado_valido = 0;
    for (int i = 0; i < 3; i++)
    {
        if (strcmp(nuevo_estado, ESTADOS[i]) == 0)
        {
            estado_valido = 1;
            break;
        }
    }

    if (!estado_valido)
    {
        if (logger)
        {
            log_error(logger, "Estado inválido: %s", nuevo_estado);
        }
        return -1;
    }

    // Liberar memoria del estado anterior
    free(query->estado);

    // Asignar nuevo estado
    query->estado = malloc(strlen(nuevo_estado) + 1);
    strcpy(query->estado, nuevo_estado);

    if (logger)
    {
        log_debug(logger, "## Query ID %d cambió de estado a %s", query->id, nuevo_estado);
    }

    return 0;
}

// Función para asignar una query a un worker
int asignar_query_a_worker(t_query* query, const int worker_id, t_log* logger)
{
    if (query == NULL || worker_id < 0 || estado_global == NULL)
    {
        return -1;
    }

    // Verificar que la query esté en estado READY
    if (strcmp(query->estado, ESTADO_READY) != 0)
    {
        if (logger)
        {
            log_error(logger, "No se puede asignar worker a query ID %d: estado actual es %s, debe ser %s",
                      query->id, query->estado, ESTADO_READY);
        }
        return -1;
    }

    // Verificar que el worker existe y está libre
    pthread_mutex_lock(&estado_global->mutex_conexiones_worker);

    t_conexion_worker* worker = list_get(estado_global->conexiones_activas_worker, worker_id);
    if (worker == NULL || !worker->activa || worker->query_asignada != NULL)
    {
        pthread_mutex_unlock(&estado_global->mutex_conexiones_worker);
        return -1; // Worker no válido o ya ocupado
    }

    // Asignar query al worker
    worker->query_asignada = query;
    query->worker_asignado = worker_id;

    pthread_mutex_unlock(&estado_global->mutex_conexiones_worker);

    // Cambiar estado de la query a EXEC
    const int resultado = cambiar_estado_query(query, ESTADO_EXEC, logger);

    if (resultado == 0)
    {
        log_debug(logger, "## Query ID %d asignada correctamente al Worker %d",
                  query->id, worker_id);

        // Enviar al worker la información de la query a ejecutar (PC, query y filepath)
        t_mensaje_a_worker mensaje_query = {0};

        // Copiar worker_id
        strncpy(mensaje_query.worker_id, worker->worker_id, sizeof(mensaje_query.worker_id) - 1);
        mensaje_query.worker_id[sizeof(mensaje_query.worker_id) - 1] = '\0';

        // Asignar query_id y PC
        mensaje_query.query_id = query->id;
        mensaje_query.pc = query->pc;

        // Copiar path de la query
        strncpy(mensaje_query.path_query, query->archivo_query, sizeof(mensaje_query.path_query) - 1);
        mensaje_query.path_query[sizeof(mensaje_query.path_query) - 1] = '\0';

        // No es desalojo, es asignación normal
        mensaje_query.es_desalojo = 0;

        // Enviar mensaje serializado al worker
        const ssize_t bytes_enviados = enviar_query_a_worker(worker->cliente_fd, &mensaje_query, logger);

        if (bytes_enviados == -1)
        {
            log_error(logger, "Error al enviar query al Worker %d (ID: %s)",
                      worker_id, worker->worker_id);

            // Revertir asignación en caso de error
            pthread_mutex_lock(&estado_global->mutex_conexiones_worker);
            worker->query_asignada = NULL;
            query->worker_asignado = -1;
            pthread_mutex_unlock(&estado_global->mutex_conexiones_worker);

            // Despertar al planificador para que asigne queries pendientes en READY
            pthread_mutex_lock(&cola_ready.mutex_workers);
            sem_post(&cola_ready.semaforo_workers);
            pthread_mutex_unlock(&cola_ready.mutex_workers);

            // Revertir estado de la query
            cambiar_estado_query(query, ESTADO_READY, logger);

            return -1;
        }

        // Log obligatorio - Envío de Query a Worker
        log_info(logger, "## Se envía la Query %d (%d) al Worker %s",
                 query->id, query->prioridad, worker->worker_id);
    }
    else
    {
        // Revertir asignación en caso de error
        pthread_mutex_lock(&estado_global->mutex_conexiones_worker);
        worker->query_asignada = NULL;
        query->worker_asignado = -1;
        pthread_mutex_unlock(&estado_global->mutex_conexiones_worker);

        // Despertar al planificador para que asigne queries pendientes en READY
        pthread_mutex_lock(&cola_ready.mutex_workers);
        sem_post(&cola_ready.semaforo_workers);
        pthread_mutex_unlock(&cola_ready.mutex_workers);
    }

    return resultado;
}


char* obtener_estado_query(const t_query* query)
{
    if (query == NULL)
    {
        return NULL;
    }
    return query->estado;
}

// Función auxiliar para buscar una query por su ID en las conexiones activas
t_query* buscar_query_por_id(int query_id, t_master_estado* estado)
{
    if (estado == NULL)
    {
        return NULL;
    }

    // Buscar en conexiones de Query Control
    pthread_mutex_lock(&estado->mutex_conexiones_query);
    for (int i = 0; i < list_size(estado->conexiones_activas_query); i++)
    {
        t_conexion_query_control* conexion = list_get(estado->conexiones_activas_query, i);
        if (conexion != NULL && conexion->query_actual != NULL &&
            conexion->query_actual->id == query_id)
        {
            t_query* query = conexion->query_actual;
            pthread_mutex_unlock(&estado->mutex_conexiones_query);
            return query;
        }
    }
    pthread_mutex_unlock(&estado->mutex_conexiones_query);

    return NULL;
}

int enviar_mensaje_a_query_control(t_master_estado* estado, t_query* query, const char* tipo, const char* archivo,
                                   const char* contenido)
{
    if (estado == NULL || tipo == NULL || query == NULL)
    {
        return -1;
    }

    // Crear estructura de respuesta usando el sistema de buffers
    t_respuesta_master respuesta;
    strncpy(respuesta.tipo, tipo, sizeof(respuesta.tipo) - 1);
    respuesta.tipo[sizeof(respuesta.tipo) - 1] = '\0';

    strncpy(respuesta.archivo, archivo ? archivo : "", sizeof(respuesta.archivo) - 1);
    respuesta.archivo[sizeof(respuesta.archivo) - 1] = '\0';

    strncpy(respuesta.contenido, contenido ? contenido : "", sizeof(respuesta.contenido) - 1);
    respuesta.contenido[sizeof(respuesta.contenido) - 1] = '\0';

    // Enviar respuesta serializada
    if (enviar_respuesta_a_query_control(query->cliente_fd, &respuesta, estado->logger) != 0)
    {
        log_error(estado->logger, "Error al enviar respuesta al Query Control (Query ID: %d)", query->id);
        return -1;
    }

    log_debug(estado->logger, "Respuesta enviada al Query Control (Query ID: %d, tipo: %s)", query->id, tipo);
    return 0;
}

void enviar_resultado_a_query_control(int cliente_fd, t_log* logger, const char* contenido_query,
                                      const char* archivo_query)
{
    // Crear estructura de respuesta usando el sistema de buffers
    t_respuesta_master respuesta;
    strcpy(respuesta.tipo, "RESULTADO");
    strncpy(respuesta.archivo, archivo_query, sizeof(respuesta.archivo) - 1);
    respuesta.archivo[sizeof(respuesta.archivo) - 1] = '\0';
    strncpy(respuesta.contenido, contenido_query, sizeof(respuesta.contenido) - 1);
    respuesta.contenido[sizeof(respuesta.contenido) - 1] = '\0';

    // Enviar respuesta serializada
    enviar_respuesta_a_query_control(cliente_fd, &respuesta, logger);

    log_debug(logger, "## Resultado enviado al Query Control - archivo: %s, contenido: %s",
              archivo_query, contenido_query);
}

void destruir_query(t_query* query)
{
    if (query != NULL)
    {
        if (query->aging_thread_creado)
        {
            query->aging_activo = 0;
            pthread_join(query->aging_thread_id, NULL);
        }

        // Destruir mecanismos de sincronización
        pthread_mutex_destroy(&query->mutex_finalizacion);
        pthread_cond_destroy(&query->cond_finalizacion);

        free(query->archivo_query);
        free(query->estado);
        free(query);
    }
}
