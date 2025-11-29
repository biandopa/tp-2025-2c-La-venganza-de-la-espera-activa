#include "../include/build.h"
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <sys/socket.h>
#include <sys/select.h>
#include "../../utils/include/conexiones.h"
#include "../include/estados.h"
#include "../include/planificador.h"
#include "../include/serializacion.h"
#include "../include/aging.h"

// Algoritmo de planificación configurado en el Master (definido en main.c)
extern char algoritmo[32];

t_master_estado* inicializar_master_estado(const int server_fd, t_log* logger)
{
    t_master_estado* estado = malloc(sizeof(t_master_estado));
    if (estado == NULL)
    {
        log_error(logger, "Error al asignar memoria para el estado del Master");
        return NULL;
    }

    estado->server_fd = server_fd;
    estado->logger = logger;
    estado->running = 1;

    // Inicializar listas
    estado->conexiones_activas_query = list_create();
    estado->conexiones_activas_worker = list_create();

    // Inicializar mutex (no necesitamos mutex_threads para threads detached)
    if (pthread_mutex_init(&estado->mutex_conexiones_query, NULL) != 0 ||
        pthread_mutex_init(&estado->mutex_conexiones_worker, NULL) != 0)
    {
        log_error(logger, "Error al inicializar mutex de conexiones o queries");
        list_destroy(estado->conexiones_activas_query);
        list_destroy(estado->conexiones_activas_worker);
        free(estado);
        return NULL;
    }

    log_debug(logger, "Estado del Master inicializado correctamente");
    return estado;
}

void destruir_master_estado(t_master_estado* estado)
{
    if (estado == NULL)
    {
        return;
    }

    estado->running = 0;

    // Limpiar conexiones activas
    pthread_mutex_lock(&estado->mutex_conexiones_query);
    if (estado->conexiones_activas_query != NULL)
    {
        for (int i = 0; i < list_size(estado->conexiones_activas_query); i++)
        {
            t_conexion_query_control* conexion = list_get(estado->conexiones_activas_query, i);
            if (conexion != NULL)
            {
                cerrar_socket(conexion->cliente_fd, estado->logger);
                free(conexion);
            }
        }
        list_destroy(estado->conexiones_activas_query);
    }
    pthread_mutex_unlock(&estado->mutex_conexiones_query);

    pthread_mutex_lock(&estado->mutex_conexiones_worker);
    if (estado->conexiones_activas_worker != NULL)
    {
        for (int i = 0; i < list_size(estado->conexiones_activas_worker); i++)
        {
            t_conexion_worker* conexion = list_get(estado->conexiones_activas_worker, i);
            if (conexion != NULL)
            {
                cerrar_socket(conexion->cliente_fd, estado->logger);
                free(conexion);
            }
        }
        list_destroy(estado->conexiones_activas_worker);
    }
    pthread_mutex_unlock(&estado->mutex_conexiones_worker);

    // Destruir mutex
    pthread_mutex_destroy(&estado->mutex_conexiones_query);
    pthread_mutex_destroy(&estado->mutex_conexiones_worker);

    free(estado);
}

void* manejar_conexion_cliente(void* arg)
{
    // Extraer argumentos del thread correctamente
    t_thread_args* args = arg;
    const int cliente_fd = args->cliente_fd;
    t_master_estado* estado = args->estado;

    // Liberar la memoria de los argumentos del thread, ya que no la necesitamos más
    free(args);

    int err = 0;

    // Identificar tipo de cliente
    const t_tipo_cliente tipo_cliente = identificar_cliente(cliente_fd, estado->logger);

    if (tipo_cliente == ERROR)
    {
        log_error(estado->logger, "Error al identificar tipo de cliente (FD: %d)", cliente_fd);
        cerrar_socket(cliente_fd, estado->logger);
        return (void*)-1;
    }

    if (tipo_cliente == DESCONEXION)
    {
        log_warning(estado->logger, "Cliente cerró la conexión antes de identificarse (FD: %d)", cliente_fd);
        cerrar_socket(cliente_fd, estado->logger);
        return (void*)-1;
    }

    switch (tipo_cliente)
    {
    case NEW_QUERY_CONTROL:
        {
            // Crear estructura de conexión
            t_conexion_query_control* nueva_conexion = malloc(sizeof(t_conexion_query_control));
            if (nueva_conexion == NULL)
            {
                log_error(estado->logger, "Error al asignar memoria para nueva conexión");
                cerrar_socket(cliente_fd, estado->logger);
                err = -1;
                break;
            }

            nueva_conexion->cliente_fd = cliente_fd;
            nueva_conexion->thread_id = pthread_self();
            nueva_conexion->query_actual = NULL;
            nueva_conexion->activa = 1;

            // Agregar conexión a la lista
            pthread_mutex_lock(&estado->mutex_conexiones_query);
            list_add(estado->conexiones_activas_query, nueva_conexion);
            pthread_mutex_unlock(&estado->mutex_conexiones_query);

            log_debug(estado->logger, "## Nueva conexión de Query Control establecida (FD: %d)", cliente_fd);

            recibir_mensaje_query_control(nueva_conexion, estado);

            // Marcar conexión como inactiva y remover de la lista
            if (!nueva_conexion->activa)
            {
                pthread_mutex_lock(&estado->mutex_conexiones_query);
                for (int i = 0; i < list_size(estado->conexiones_activas_query); i++)
                {
                    if (list_get(estado->conexiones_activas_query, i) == nueva_conexion)
                    {
                        list_remove(estado->conexiones_activas_query, i);
                        break;
                    }
                }
                pthread_mutex_unlock(&estado->mutex_conexiones_query);
                free(nueva_conexion);
            }
            break;
        }
    case NEW_WORKER:
        {
            // Crear estructura de conexión
            t_conexion_worker* nueva_conexion = malloc(sizeof(t_conexion_worker));
            if (nueva_conexion == NULL)
            {
                log_error(estado->logger, "Error al asignar memoria para nueva conexión");
                cerrar_socket(cliente_fd, estado->logger);
                err = -1;
                break;
            }

            nueva_conexion->cliente_fd = cliente_fd;
            nueva_conexion->thread_id = pthread_self();
            nueva_conexion->query_asignada = NULL;
            nueva_conexion->activa = 1;
            memset(nueva_conexion->worker_id, 0, sizeof(nueva_conexion->worker_id));

            // Recibir el worker_id del worker
            t_mensaje_worker_id worker_id_msg;
            const int resultado = recibir_worker_id(cliente_fd, &worker_id_msg, estado->logger);

            if (resultado != 0)
            {
                log_error(estado->logger, "Error al recibir worker_id del Worker (FD: %d)", cliente_fd);
                cerrar_socket(cliente_fd, estado->logger);
                free(nueva_conexion);
                err = -1;
                break;
            }

            // Almacenar el worker_id en la estructura de conexión
            strncpy(nueva_conexion->worker_id, worker_id_msg.worker_id, sizeof(nueva_conexion->worker_id) - 1);
            nueva_conexion->worker_id[sizeof(nueva_conexion->worker_id) - 1] = '\0';

            // Agregar conexión a la lista
            pthread_mutex_lock(&estado->mutex_conexiones_worker);
            list_add(estado->conexiones_activas_worker, nueva_conexion);
            int cantidad_workers = list_size(estado->conexiones_activas_worker);
            pthread_mutex_unlock(&estado->mutex_conexiones_worker);

            // Señalizar que hay un worker libre nuevo
            pthread_mutex_lock(&cola_ready.mutex_workers);
            sem_post(&cola_ready.semaforo_workers);
            pthread_mutex_unlock(&cola_ready.mutex_workers);

            /*
             * En algoritmo PRIORIDADES el planificador se despierta por nuevas
             * queries en READY (semaforo_queries) o por aging. Para evitar
             * esto, cuando se conecta un Worker nuevo y hay al menos una query
             * en READY, despertamos explícitamente al planificador.
             */
            if (strcmp(algoritmo, "PRIORIDADES") == 0)
            {
                pthread_mutex_lock(&cola_ready.lock);
                int hay_ready = (cola_ready.head != NULL);
                pthread_mutex_unlock(&cola_ready.lock);

                if (hay_ready)
                {
                    sem_post(&cola_ready.semaforo_queries);
                }
            }

            // Log obligatorio - Conexión de Worker
            log_info(estado->logger, "## Se conecta el Worker %s - Cantidad total de Workers: %d",
                     nueva_conexion->worker_id, cantidad_workers);

            // Crear thread para escuchar mensajes del Worker
            pthread_t thread_worker;
            pthread_attr_t attr_worker;
            pthread_attr_init(&attr_worker);
            pthread_attr_setdetachstate(&attr_worker, PTHREAD_CREATE_DETACHED);

            // Crear argumentos para el thread
            t_worker_thread_args* t_args = malloc(sizeof(t_worker_thread_args));
            if (t_args == NULL)
            {
                // Error al asignar memoria
                log_error(estado->logger, "Error al asignar memoria para argumentos del thread Worker");
                pthread_mutex_lock(&estado->mutex_conexiones_worker);
                list_remove(estado->conexiones_activas_worker, list_size(estado->conexiones_activas_worker) - 1);
                pthread_mutex_unlock(&estado->mutex_conexiones_worker);
                cerrar_socket(cliente_fd, estado->logger);
                free(nueva_conexion);
                err = -1;
                break;
            }

            t_args->conexion = nueva_conexion;
            t_args->estado = estado;

            const int resultado_thread = pthread_create(
                &thread_worker, &attr_worker,
                recibir_mensaje_worker,
                t_args
            );

            pthread_attr_destroy(&attr_worker);

            if (resultado_thread != 0)
            {
                log_error(estado->logger, "Error al crear thread para Worker %s", nueva_conexion->worker_id);
                free(t_args);
                // Remover de la lista en caso de error
                pthread_mutex_lock(&estado->mutex_conexiones_worker);
                list_remove(estado->conexiones_activas_worker, list_size(estado->conexiones_activas_worker) - 1);
                pthread_mutex_unlock(&estado->mutex_conexiones_worker);
                cerrar_socket(cliente_fd, estado->logger);
                free(nueva_conexion);
                err = -1;
                break;
            }

            // Almacenar el thread_id en la conexión
            nueva_conexion->thread_id = thread_worker;

            break;
        }
    default:
        log_warning(estado->logger, "Tipo de cliente no reconocido o error al identificar (FD: %d)", cliente_fd);
        cerrar_socket(cliente_fd, estado->logger);
        err = -1;
        break;
    }

    if (err != 0)
    {
        return (void*)-1; // Retorna error
    }

    return NULL;
}

void* monitor_query_control_connection(void* arg)
{
    t_monitor_args* args = arg;
    t_conexion_query_control* conexion = args->conexion;
    t_query* query = args->query;
    t_master_estado* estado = args->estado;

    // Liberar argumentos ya que no los necesitaremos más
    free(args);

    log_debug(estado->logger, "Thread monitor iniciado para Query Control (FD: %d)", conexion->cliente_fd);

    // Variables para select y recv
    fd_set readfds;
    char buffer[1];

    while (estado->running)
    {
        // Verificar si la query ya finalizó antes de bloquear
        pthread_mutex_lock(&query->mutex_finalizacion);
        int finalizada = query->finalizada;
        pthread_mutex_unlock(&query->mutex_finalizacion);

        if (finalizada)
        {
            log_debug(estado->logger, "Query finalizada normalmente, terminando monitor (FD: %d)",
                      conexion->cliente_fd);
            break;
        }

        // Configurar el conjunto de descriptores
        FD_ZERO(&readfds);
        FD_SET(conexion->cliente_fd, &readfds);

        // Select SIN timeout - se bloquea hasta que haya actividad en el socket
        // Esto NO es espera activa: el thread se suspende completamente
        int resultado = select(conexion->cliente_fd + 1, &readfds, NULL, NULL, NULL);

        if (resultado < 0)
        {
            // Error en select (puede ser EINTR si se interrumpió por señal)
            if (errno == EINTR)
            {
                continue; // Señal recibida, reintentar
            }
            log_error(estado->logger, "Error en select() monitoreando Query Control (FD: %d): %s",
                      conexion->cliente_fd, strerror(errno));
            break;
        }
        else if (resultado > 0 && FD_ISSET(conexion->cliente_fd, &readfds))
        {
            // Hay actividad en el socket - verificar si se desconectó
            // Usar recv con MSG_PEEK para no consumir datos (si los hay)
            ssize_t bytes = recv(conexion->cliente_fd, buffer, 1, MSG_PEEK | MSG_DONTWAIT);

            if (bytes == 0)
            {
                // Conexión cerrada por el cliente (Query Control desconectado)
                log_warning(estado->logger, "## Query Control desconectado inesperadamente (FD: %d) - Query ID: %d",
                            conexion->cliente_fd, query->id);

                // Marcar query como finalizada para despertar el thread principal
                pthread_mutex_lock(&query->mutex_finalizacion);
                if (!query->finalizada)
                {
                    query->finalizada = 1;

                    // Guardar información para logs
                    int query_id = query->id;
                    int prioridad = query->prioridad;
                    int cantidad_workers = list_size(estado->conexiones_activas_worker);

                    // Si está en ejecución, desalojar el worker
                    if (strcmp(query->estado, ESTADO_EXEC) == 0)
                    {
                        desalojar_worker(query->worker_asignado, "DESCONEXION");
                    }
                    // Si está en READY, removerla de la cola READY
                    else if (strcmp(query->estado, ESTADO_READY) == 0)
                    {
                        // Remover de la cola READY antes de destruirla
                        cola_remove_by_id(query_id);
                    }

                    // NO cambiar el estado aquí - el thread principal llamará a destruir_query
                    // que liberará toda la memoria incluyendo el estado

                    // Log obligatorio
                    log_info(estado->logger,
                             "## Se desconecta un Query Control. Se finaliza la Query %d con prioridad %d. Nivel multiprocesamiento %d",
                             query_id, prioridad, cantidad_workers);

                    // Despertar al thread que está esperando
                    pthread_cond_signal(&query->cond_finalizacion);
                }
                pthread_mutex_unlock(&query->mutex_finalizacion);
                break;
            }
            else if (bytes < 0)
            {
                // Error al leer
                if (errno == EAGAIN || errno == EWOULDBLOCK)
                {
                    // No hay datos disponibles (falsa alarma), continuar
                    continue;
                }
                else
                {
                    log_error(estado->logger, "Error al leer socket de Query Control (FD: %d): %s",
                              conexion->cliente_fd, strerror(errno));
                    break;
                }
            }
            // Si bytes > 0, hay datos inesperados - los ignoramos y continuamos
            log_debug(estado->logger, "Datos inesperados en socket de Query Control (FD: %d)", conexion->cliente_fd);
        }
    }

    log_debug(estado->logger, "Thread monitor de Query Control finalizado (FD: %d)", conexion->cliente_fd);
    return NULL;
}

void* recibir_mensaje_query_control(t_conexion_query_control* conexion, t_master_estado* estado)
{
    t_mensaje_a_master* mensaje = malloc(sizeof(t_mensaje_a_master));
    if (mensaje == NULL)
    {
        log_error(estado->logger, "Error al asignar memoria para recibir el mensaje de Query Control");
        cerrar_socket(conexion->cliente_fd, estado->logger);
        return (void*)-1; // Retorna error
    }
    // Recibir mensaje inicial del query control
    const int err = recibir_mensaje_de_query_control(conexion->cliente_fd, mensaje, estado->logger);
    if (err != 0)
    {
        // Error o desconexión al recibir mensaje inicial
        // El monitor thread ya está manejando la desconexión, solo cerramos aquí
        free(mensaje);
        cerrar_socket(conexion->cliente_fd, estado->logger);
        return (void*)-1; // Retorna error
    }

    // Crear nueva query
    t_query* nueva_query = crear_query(mensaje->archivo_query, mensaje->prioridad, conexion->cliente_fd);
    if (nueva_query == NULL)
    {
        log_error(estado->logger, "Error al crear query para archivo: %s", mensaje->archivo_query);
        free(mensaje);
        return (void*)-1; // Retorna error
    }

    // Asignar query a la conexión
    conexion->query_actual = nueva_query;

    //Encolo la query en READY
    if (strcmp(algoritmo, "PRIORIDADES") == 0)
    {
        encolar_prioridad(nueva_query);

        if (intervalo_aging_ms > 0)
        {
            nueva_query->aging_activo = 1;
            if (pthread_create(&nueva_query->aging_thread_id, NULL, loop_aging, nueva_query) == 0)
            {
                nueva_query->aging_thread_creado = 1;
            }
            else
            {
                nueva_query->aging_activo = 0;
                log_error(estado->logger, "Error al crear hilo de aging para Query %d", nueva_query->id);
            }
        }
    }
    else
    {
        cola_push(nueva_query);
    }

    // Log obligatorio - Conexión de Query Control
    log_info(estado->logger,
             "## Se conecta un Query Control para ejecutar la Query %s con prioridad %d - Id asignado: %d. Nivel multiprocesamiento %d",
             mensaje->archivo_query, mensaje->prioridad, nueva_query->id, list_size(estado->conexiones_activas_worker));

    // Liberar memoria del mensaje, ya que no lo necesitamos más
    free(mensaje);

    // Crear thread monitor para detectar desconexiones del Query Control
    t_monitor_args* monitor_args = malloc(sizeof(t_monitor_args));
    if (monitor_args != NULL)
    {
        monitor_args->conexion = conexion;
        monitor_args->query = nueva_query;
        monitor_args->estado = estado;

        if (pthread_create(&nueva_query->monitor_thread_id, NULL, monitor_query_control_connection, monitor_args) != 0)
        {
            log_error(estado->logger, "Error al crear thread monitor para Query Control (FD: %d)",
                      conexion->cliente_fd);
            free(monitor_args);
            nueva_query->monitor_thread_creado = 0;
        }
        else
        {
            log_debug(estado->logger, "Thread monitor creado para Query Control (FD: %d)", conexion->cliente_fd);
            nueva_query->monitor_thread_creado = 1;
        }
    }
    else
    {
        log_error(estado->logger, "Error al asignar memoria para argumentos del thread monitor");
        nueva_query->monitor_thread_creado = 0;
    }

    // Esperar a que la query finalice usando variable de condición
    pthread_mutex_lock(&nueva_query->mutex_finalizacion);
    while (!nueva_query->finalizada && estado->running)
    {
        pthread_cond_wait(&nueva_query->cond_finalizacion, &nueva_query->mutex_finalizacion);
    }
    pthread_mutex_unlock(&nueva_query->mutex_finalizacion);

    log_debug(estado->logger, "## Query ID %d finalizada, cerrando conexión con Query Control", nueva_query->id);

    // Esperar a que el thread monitor termine antes de destruir la query
    if (nueva_query->monitor_thread_creado)
    {
        log_debug(estado->logger, "## Esperando a que el thread monitor termine para Query ID %d", nueva_query->id);
        pthread_join(nueva_query->monitor_thread_id, NULL);
        log_debug(estado->logger, "## Thread monitor terminado para Query ID %d", nueva_query->id);
    }

    // Limpiar recursos de la conexión
    conexion->activa = 0;
    cerrar_socket(conexion->cliente_fd, estado->logger);
    destruir_query(conexion->query_actual);

    // Nullificar query_actual para evitar que destruir_master_estado intente liberarla
    conexion->query_actual = NULL;

    // NO liberar ni remover la conexión aquí
    // La función destruir_master_estado() se encargará de limpiar todas las conexiones
    // cuando el Master termine. Solo aseguramos que query_actual sea NULL para evitar double free.

    log_debug(estado->logger, "## Thread de Query Control finalizado exitosamente (FD: %d)", conexion->cliente_fd);

    return 0; // Retorna éxito
}

void* recibir_mensaje_worker(void* args)
{
    t_worker_thread_args* argumentos = args;
    t_conexion_worker* conexion = argumentos->conexion;
    t_master_estado* estado = argumentos->estado;
    free(argumentos);

    t_mensaje_worker* mensaje = malloc(sizeof(t_mensaje_worker));
    if (mensaje == NULL)
    {
        log_error(estado->logger, "Error al asignar memoria para recibir el mensaje de Worker");
        cerrar_socket(conexion->cliente_fd, estado->logger);
        return (void*)-1; // Retorna error
    }

    while (conexion->activa && estado->running)
    {
        const int err = recibir_mensaje_de_worker(conexion->cliente_fd, mensaje, estado->logger);
        if (err != 0)
        {
            // Conexión cerrada por el cliente o error
            if (err == -2)
            {
                log_debug(estado->logger, "## Conexión de Worker %s cerrada (FD: %d)",
                          conexion->worker_id, conexion->cliente_fd);
            }
            else
            {
                log_error(estado->logger, "Error al recibir mensaje de Worker %s (FD: %d)",
                          conexion->worker_id, conexion->cliente_fd);
            }

            // Marcar worker como inactivo INMEDIATAMENTE para evitar que el planificador le asigne queries
            pthread_mutex_lock(&estado->mutex_conexiones_worker);
            conexion->activa = 0;
            pthread_mutex_unlock(&estado->mutex_conexiones_worker);

            // Si el worker tenía una query asignada, finalizarla con error
            if (conexion->query_asignada != NULL)
            {
                t_query* query = conexion->query_asignada;
                int query_id = query->id;
                char worker_id_str[16];
                strncpy(worker_id_str, conexion->worker_id, sizeof(worker_id_str) - 1);
                worker_id_str[sizeof(worker_id_str) - 1] = '\0';

                // Preparar mensaje de error para el Query Control
                t_respuesta_master respuesta;
                strcpy(respuesta.tipo, "ERROR");
                strncpy(respuesta.archivo, query->archivo_query, sizeof(respuesta.archivo) - 1);
                respuesta.archivo[sizeof(respuesta.archivo) - 1] = '\0';
                snprintf(respuesta.contenido, sizeof(respuesta.contenido),
                         "Worker %s se desconectó durante la ejecución", worker_id_str);

                // Enviar mensaje de error al Query Control
                enviar_respuesta_a_query_control(query->cliente_fd, &respuesta, estado->logger);

                // Marcar query como finalizada
                pthread_mutex_lock(&query->mutex_finalizacion);
                query->finalizada = 1;
                pthread_cond_signal(&query->cond_finalizacion);
                pthread_mutex_unlock(&query->mutex_finalizacion);

                // Desasignar query del worker
                query->worker_asignado = -1;
                conexion->query_asignada = NULL;

                // Despertar al planificador para que asigne queries pendientes en READY
                pthread_mutex_lock(&cola_ready.mutex_workers);
                sem_post(&cola_ready.semaforo_workers);
                pthread_mutex_unlock(&cola_ready.mutex_workers);

                /*
                 * En algoritmo PRIORIDADES el planificador espera principalmente en
                 * semaforo_queries. Si un worker que ejecutaba una query se cae,
                 * pueden quedar queries en READY que ahora sí podrían utilizar otro
                 * worker disponible. Como en este punto no se encola ninguna query
                 * nueva ni se ejecuta aging (todas podrían estar ya en prioridad 0),
                 * es necesario despertar explícitamente al planificador.
                 */
                if (strcmp(algoritmo, "PRIORIDADES") == 0)
                {
                    pthread_mutex_lock(&cola_ready.lock);
                    int hay_ready = (cola_ready.head != NULL);
                    pthread_mutex_unlock(&cola_ready.lock);

                    if (hay_ready)
                    {
                        sem_post(&cola_ready.semaforo_queries);
                    }
                }

                // Obtener cantidad de workers restantes (contar solo activos)
                pthread_mutex_lock(&estado->mutex_conexiones_worker);
                int cantidad_workers = 0;
                for (int i = 0; i < list_size(estado->conexiones_activas_worker); i++)
                {
                    t_conexion_worker* w = list_get(estado->conexiones_activas_worker, i);
                    if (w != NULL && w->activa)
                    {
                        cantidad_workers++;
                    }
                }
                pthread_mutex_unlock(&estado->mutex_conexiones_worker);

                // Log obligatorio
                log_info(estado->logger,
                         "## Se desconecta el Worker %s - Se finaliza la Query %d - Cantidad total de Workers: %d",
                         worker_id_str, query_id, cantidad_workers);
            }
            else
            {
                // Worker se desconectó sin query asignada
                char worker_id_str[16];
                strncpy(worker_id_str, conexion->worker_id, sizeof(worker_id_str) - 1);
                worker_id_str[sizeof(worker_id_str) - 1] = '\0';

                // Obtener cantidad de workers restantes (contar solo activos)
                pthread_mutex_lock(&estado->mutex_conexiones_worker);
                int cantidad_workers = 0;
                for (int i = 0; i < list_size(estado->conexiones_activas_worker); i++)
                {
                    t_conexion_worker* w = list_get(estado->conexiones_activas_worker, i);
                    if (w != NULL && w->activa)
                    {
                        cantidad_workers++;
                    }
                }
                pthread_mutex_unlock(&estado->mutex_conexiones_worker);

                /*
                 * En algoritmo PRIORIDADES el planificador puede estar bloqueado en
                 * semaforo_queries aun cuando existan queries en READY pero no haya
                 * ocurrido ningún nuevo envejecimiento. Si un worker libre se va,
                 * no cambia el conjunto de workers disponibles, pero mantener
                 * simetría con el caso de desconexión con query asignada ayuda a
                 * evitar escenarios donde el planificador quede dormido teniendo
                 * trabajo pendiente.
                 */
                if (strcmp(algoritmo, "PRIORIDADES") == 0)
                {
                    pthread_mutex_lock(&cola_ready.lock);
                    int hay_ready = (cola_ready.head != NULL);
                    pthread_mutex_unlock(&cola_ready.lock);

                    if (hay_ready)
                    {
                        sem_post(&cola_ready.semaforo_queries);
                    }
                }

                log_info(estado->logger,
                         "## Se desconecta el Worker %s - Cantidad total de Workers: %d",
                         worker_id_str, cantidad_workers);
            }

            break;
        }

        t_query* query = conexion->query_asignada;
        if (query == NULL || query->id != mensaje->id_query)
        {
            // La query podría haber sido desalojada o finalizada antes de que llegara este mensaje
            log_debug(estado->logger,
                      "Query %d no encontrada o ya finalizada - Worker %s (probablemente desalojada)",
                      mensaje->id_query, conexion->worker_id);
            continue;
        }

        // Caso especial: mensaje de desalojo por PRIORIDADES
        if (strcmp(mensaje->estado, "DESALOJADO") == 0)
        {
            // Actualizar PC de la query con el valor informado por el Worker
            query->pc = mensaje->pc;

            // Cambiar estado a READY para que pueda ser reasignada
            cambiar_estado_query(query, ESTADO_READY, estado->logger);

            // Desasignar el worker de la query y viceversa
            pthread_mutex_lock(&estado->mutex_conexiones_worker);
            conexion->query_asignada = NULL;
            pthread_mutex_unlock(&estado->mutex_conexiones_worker);
            query->worker_asignado = -1;

            // Reencolar la query según el algoritmo
            if (strcmp(algoritmo, "PRIORIDADES") == 0)
            {
                encolar_prioridad(query);
            }
            else
            {
                cola_push(query);
            }

            // Despertar al planificador para que asigne queries pendientes en READY
            pthread_mutex_lock(&cola_ready.mutex_workers);
            sem_post(&cola_ready.semaforo_workers);
            pthread_mutex_unlock(&cola_ready.mutex_workers);

            // Log obligatorio - Desalojo de Query en Worker
            char worker_id_str[16];
            strncpy(worker_id_str, conexion->worker_id, sizeof(worker_id_str) - 1);
            worker_id_str[sizeof(worker_id_str) - 1] = '\0';

            log_info(estado->logger,
                     "## Se desaloja la Query %d (%d) del Worker %s - Motivo: PRIORIDADES",
                     query->id, query->prioridad, worker_id_str);

            log_debug(estado->logger,
                      "## Worker %s desalojó la Query %d (PC:%d) que vuelve a READY y es reencolada",
                      conexion->worker_id, query->id, query->pc);

            // No se envía nada al Query Control: el desalojo es transparente para él
            continue;
        }

        // Determinar el tipo de mensaje según el estado
        char tipo_mensaje[16];
        if (strcmp(mensaje->estado, "END") == 0)
        {
            strcpy(tipo_mensaje, "END");
        }
        else if (strcmp(mensaje->estado, "ERROR") == 0)
        {
            strcpy(tipo_mensaje, "ERROR");
        }
        else
        {
            strcpy(tipo_mensaje, "RESULTADO");
        }

        // Preparar respuesta para enviar al Query Control
        t_respuesta_master respuesta;
        memset(&respuesta, 0, sizeof(t_respuesta_master)); // Inicializar a ceros

        strncpy(respuesta.tipo, tipo_mensaje, sizeof(respuesta.tipo) - 1);
        respuesta.tipo[sizeof(respuesta.tipo) - 1] = '\0';

        // Si es RESULTADO, el formato es "file:tag|contenido"
        if (strcmp(tipo_mensaje, "RESULTADO") == 0)
        {
            char* separador = strchr(mensaje->resultado, '|');
            if (separador != NULL)
            {
                // Copiar file:tag (antes del |)
                size_t len_archivo = separador - mensaje->resultado;
                if (len_archivo >= sizeof(respuesta.archivo))
                {
                    len_archivo = sizeof(respuesta.archivo) - 1;
                }
                strncpy(respuesta.archivo, mensaje->resultado, len_archivo);
                respuesta.archivo[len_archivo] = '\0';

                // Copiar contenido (después del |)
                strncpy(respuesta.contenido, separador + 1, sizeof(respuesta.contenido) - 1);
                respuesta.contenido[sizeof(respuesta.contenido) - 1] = '\0';
            }
            else
            {
                // Si no hay separador, usar archivo_query por compatibilidad y fue
                strncpy(respuesta.archivo, query->archivo_query, sizeof(respuesta.archivo) - 1);
                respuesta.archivo[sizeof(respuesta.archivo) - 1] = '\0';
                strncpy(respuesta.contenido, mensaje->resultado, sizeof(respuesta.contenido) - 1);
                respuesta.contenido[sizeof(respuesta.contenido) - 1] = '\0';
            }
        }
        else
        {
            // Para END y ERROR, usar archivo_query
            strncpy(respuesta.archivo, query->archivo_query, sizeof(respuesta.archivo) - 1);
            respuesta.archivo[sizeof(respuesta.archivo) - 1] = '\0';
            strncpy(respuesta.contenido, mensaje->resultado, sizeof(respuesta.contenido) - 1);
            respuesta.contenido[sizeof(respuesta.contenido) - 1] = '\0';
        }

        // Enviar respuesta al Query Control
        if (enviar_respuesta_a_query_control(query->cliente_fd, &respuesta, estado->logger) == 0)
        {
            // Log obligatorio - Mensaje de lectura enviado al Query Control
            if (strcmp(tipo_mensaje, "RESULTADO") == 0)
            {
                log_info(estado->logger,
                         "## Se envía un mensaje de lectura de la Query %d en el Worker %s al Query Control",
                         query->id, conexion->worker_id);
            }
        }
        else
        {
            log_error(estado->logger, "Error al enviar respuesta al Query Control para Query %d", query->id);
        }

        // Si el mensaje es END, finalizar la query
        if (strcmp(mensaje->estado, "END") == 0)
        {
            // Log obligatorio - Finalización de Query
            log_info(estado->logger, "## Se terminó la Query %d en el Worker %s",
                     query->id, conexion->worker_id);

            // NO cambiar el estado a EXIT aquí - el thread principal llamará a destruir_query
            // que liberará toda la memoria incluyendo el estado

            // Marcar query como finalizada y notificar al thread del Query Control
            pthread_mutex_lock(&query->mutex_finalizacion);
            query->finalizada = 1;
            pthread_cond_signal(&query->cond_finalizacion);
            pthread_mutex_unlock(&query->mutex_finalizacion);

            // Liberar el worker
            pthread_mutex_lock(&estado->mutex_conexiones_worker);
            conexion->query_asignada = NULL;
            pthread_mutex_unlock(&estado->mutex_conexiones_worker);

            // Despertar al planificador para que asigne queries pendientes en READY
            pthread_mutex_lock(&cola_ready.mutex_workers);
            sem_post(&cola_ready.semaforo_workers);
            pthread_mutex_unlock(&cola_ready.mutex_workers);

            query->worker_asignado = -1;

            /*
             * En algoritmo PRIORIDADES el planificador espera en semaforo_queries.
             * Cuando una query termina, puede haber otras en READY que ahora sí
             * deberían poder ejecutarse en este worker libre, pero no se encola
             * ninguna query nueva en este momento. Para evitar que el planificador
             * quede dormido, si hay al menos una query en READY despertamos explícitamente
             * el semáforo de queries.
             */
            if (strcmp(algoritmo, "PRIORIDADES") == 0)
            {
                pthread_mutex_lock(&cola_ready.lock);
                int hay_ready = (cola_ready.head != NULL);
                pthread_mutex_unlock(&cola_ready.lock);

                if (hay_ready)
                {
                    sem_post(&cola_ready.semaforo_queries);
                }
            }
        }
    }

    // Liberar memoria del mensaje
    free(mensaje);

    // Limpiar recursos de la conexión
    conexion->activa = 0;
    cerrar_socket(conexion->cliente_fd, estado->logger);

    // Remover conexión de la lista
    pthread_mutex_lock(&estado->mutex_conexiones_worker);
    for (int i = 0; i < list_size(estado->conexiones_activas_worker); i++)
    {
        if (list_get(estado->conexiones_activas_worker, i) == conexion)
        {
            list_remove(estado->conexiones_activas_worker, i);
            break;
        }
    }
    pthread_mutex_unlock(&estado->mutex_conexiones_worker);

    log_debug(estado->logger, "## Thread de Worker %s finalizado exitosamente (FD: %d)",
              conexion->worker_id, conexion->cliente_fd);

    // NO liberar conexion aquí porque podría estar siendo usada por otros threads
    // La conexión se limpiará cuando se destruya el estado del Master

    return 0; // Retorna éxito
}
