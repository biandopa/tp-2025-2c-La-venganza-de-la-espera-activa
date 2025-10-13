#include "../include/build.h"
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "../../utils/include/conexiones.h"
#include "../include/planificador.h"
#include "../include/serializacion.h"

t_master_estado* inicializar_master_estado(const int server_fd, t_log* logger) {
    t_master_estado* estado = malloc(sizeof(t_master_estado));
    if (estado == NULL) {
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
        pthread_mutex_init(&estado->mutex_conexiones_worker, NULL) != 0) {
        log_error(logger, "Error al inicializar mutex de conexiones o queries");
        list_destroy(estado->conexiones_activas_query);
        list_destroy(estado->conexiones_activas_worker);
        free(estado);
        return NULL;
        }

    log_debug(logger, "Estado del Master inicializado correctamente");
    return estado;
}

void destruir_master_estado(t_master_estado* estado) {
    if (estado == NULL) {
        return;
    }

    estado->running = 0;

    // Limpiar conexiones activas
    pthread_mutex_lock(&estado->mutex_conexiones_query);
    if (estado->conexiones_activas_query != NULL) {
        for (int i = 0; i < list_size(estado->conexiones_activas_query); i++) {
            t_conexion_query_control* conexion = list_get(estado->conexiones_activas_query, i);
            if (conexion != NULL) {
                cerrar_socket(conexion->cliente_fd, estado->logger);
                free(conexion);
            }
        }
        list_destroy(estado->conexiones_activas_query);
    }
    pthread_mutex_unlock(&estado->mutex_conexiones_query);

    pthread_mutex_lock(&estado->mutex_conexiones_worker);
    if (estado->conexiones_activas_worker != NULL) {
        for (int i = 0; i < list_size(estado->conexiones_activas_worker); i++) {
            t_conexion_worker* conexion = list_get(estado->conexiones_activas_worker, i);
            if (conexion != NULL) {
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

void* manejar_conexion_cliente(void* arg) {
    // Extraer argumentos del thread correctamente
    t_thread_args* args = arg;
    const int cliente_fd = args->cliente_fd;
    t_master_estado* estado = args->estado;

    // Liberar la memoria de los argumentos del thread, ya que no la necesitamos más
    free(args);

    int err = 0;

    // Identificar tipo de cliente
    const t_tipo_cliente tipo_cliente = identificar_cliente(cliente_fd, estado->logger);

    if (tipo_cliente == ERROR) {
        log_error(estado->logger, "Error al identificar tipo de cliente (FD: %d)", cliente_fd);
        cerrar_socket(cliente_fd, estado->logger);
        return (void*)-1;
    }

    if (tipo_cliente == DESCONEXION) {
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
            if (nueva_conexion == NULL) {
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
            if (!nueva_conexion->activa) {
                pthread_mutex_lock(&estado->mutex_conexiones_query);
                for (int i = 0; i < list_size(estado->conexiones_activas_query); i++) {
                    if (list_get(estado->conexiones_activas_query, i) == nueva_conexion) {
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
            if (nueva_conexion == NULL) {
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
            char buffer[sizeof(t_mensaje_worker_id)];
            const int resultado = recibir_mensaje_mejorado(cliente_fd, buffer, sizeof(buffer), estado->logger);
            
            if (resultado != 0) {
                log_error(estado->logger, "Error al recibir worker_id del Worker (FD: %d)", cliente_fd);
                cerrar_socket(cliente_fd, estado->logger);
                free(nueva_conexion);
                err = -1;
                break;
            }

            // Deserializar el worker_id
            if (deserializar_estructura(buffer, sizeof(buffer), &worker_id_msg, sizeof(t_mensaje_worker_id)) != 0) {
                log_error(estado->logger, "Error al deserializar worker_id del Worker (FD: %d)", cliente_fd);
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
            pthread_mutex_unlock(&estado->mutex_conexiones_worker);

            log_debug(estado->logger, "## Nueva conexión de Worker '%s' establecida (FD: %d)", 
                     nueva_conexion->worker_id, cliente_fd);

            recibir_mensaje_worker(nueva_conexion, estado);

            // Marcar conexión como inactiva y remover de la lista
            if (!nueva_conexion->activa) {
                pthread_mutex_lock(&estado->mutex_conexiones_worker);
                for (int i = 0; i < list_size(estado->conexiones_activas_worker); i++) {
                    if (list_get(estado->conexiones_activas_worker, i) == nueva_conexion) {
                        list_remove(estado->conexiones_activas_worker, i);
                        break;
                    }
                }
                pthread_mutex_unlock(&estado->mutex_conexiones_worker);
                log_debug(estado->logger, "## Worker '%s' desconectado (FD: %d)", 
                         nueva_conexion->worker_id, cliente_fd);
                free(nueva_conexion);
            }
            break;
        }
    default:
        log_warning(estado->logger, "Tipo de cliente no reconocido o error al identificar (FD: %d)", cliente_fd);
        cerrar_socket(cliente_fd, estado->logger);
        err = -1;
        break;
    }

    if (err != 0) {
        return (void*)-1; // Retorna error
    }

    return NULL;
}

void* recibir_mensaje_query_control(t_conexion_query_control* conexion, t_master_estado* estado) {
    t_mensaje_a_master* mensaje = malloc(sizeof(t_mensaje_a_master));
    if (mensaje == NULL) {
        log_error(estado->logger, "Error al asignar memoria para recibir el mensaje de Query Control");
        cerrar_socket(conexion->cliente_fd, estado->logger);
        return (void*)-1; // Retorna error
    }

    const int err = recibir_mensaje_de_query_control(conexion->cliente_fd, mensaje, estado->logger);
    if (err != 0) {
        // Conexión cerrada por el cliente o error
        if (err == -2) {
            log_debug(estado->logger, "## Conexión de Query Control cerrada (FD: %d)", conexion->cliente_fd);
        } else {
            log_error(estado->logger, "Error al recibir mensaje de Query Control (FD: %d)", conexion->cliente_fd);
        }
        free(mensaje);
        return (void*)-1; // Retorna error
    }

    // Crear nueva query
    t_query* nueva_query = crear_query(mensaje ->archivo_query, mensaje->prioridad, conexion->cliente_fd);
    if (nueva_query == NULL)
    {
        log_error(estado->logger, "Error al crear query para archivo: %s", mensaje->archivo_query);
        free(mensaje);
        return (void*)-1; // Retorna error
    }

    // Asignar query a la conexión
    conexion->query_actual = nueva_query;

    //Encolo la query en READY
    cola_push(nueva_query);

    // Log obligatorio - Query en estado READY
    log_info(estado->logger, "## Se conecta un Query Control para ejecutar la Query %s con prioridad %d - "
             "Id asignado: %d. Nivel multiprocesamiento %d", mensaje->archivo_query, mensaje->prioridad,
             nueva_query->id, list_size(estado->conexiones_activas_worker));

    log_debug(estado->logger, "## Query ID %d en estado %s, esperando asignación de Worker",
              nueva_query->id, obtener_estado_query(nueva_query));

    // Liberar memoria del mensaje ya que no lo necesitamos más
    free(mensaje);

    /*// Asignar worker y cambiar estado a EXEC
    if (asignar_query_a_worker(nueva_query, worker_seleccionado, estado->logger) == 0)
    {
        log_debug(estado->logger, "## Query ID %d pasa de READY a EXEC - Worker asignado: %d",
                  nueva_query->id, worker_seleccionado);

        // TODO: Eliminar esto, solo es un ejemplo de cómo enviar la query al worker
        const char* contenido_query = "SELECT * FROM tabla WHERE campo = 'valor';";
        enviar_mensaje_a_worker(0, estado->logger, contenido_query, mensaje->archivo_query);

        sleep(5); // Simular tiempo de ejecución
        // Enviar respuesta inmediata de finalización
        // TODO: eliminar
        const char* mensaje_end = "END";
        ssize_t bytes_enviados = enviar_mensaje(conexion->cliente_fd, mensaje_end, estado->logger);
        
        if (bytes_enviados > 0) {
            log_debug(estado->logger, "## Mensaje de finalización enviado exitosamente al Query Control: %s", mensaje_end);
        } else {
            log_error(estado->logger, "## Error al enviar mensaje de finalización al Query Control");
        }

        log_debug(estado->logger, "## Enviando al Query Control el mensaje de finalización: %s", mensaje_end);

        // Cambiar estado a EXIT
        cambiar_estado_query(nueva_query, ESTADO_EXIT, estado->logger);
    } else
    {
        log_error(estado->logger, "Error al asignar worker a la query ID %d", nueva_query->id);
    }

    // Limpiar recursos de la conexión
    conexion->activa = 0;
    cerrar_socket(conexion->cliente_fd, estado->logger);
    destruir_query(conexion->query_actual);

    // Remover conexión de la lista
    pthread_mutex_lock(&estado->mutex_conexiones_query);
    for (int i = 0; i < list_size(estado->conexiones_activas_query); i++) {
        if (list_get(estado->conexiones_activas_query, i) == conexion) {
            list_remove(estado->conexiones_activas_query, i);
            break;
        }
    }
    pthread_mutex_unlock(&estado->mutex_conexiones_query);

    log_debug(estado->logger, "## Thread de conexión finalizado exitosamente (FD: %d)", conexion->cliente_fd);
    free(conexion);*/
    return 0; // Retorna éxito
}

void* recibir_mensaje_worker(t_conexion_worker* conexion, t_master_estado* estado) {
    t_mensaje_worker* mensaje = malloc(sizeof(t_mensaje_worker));
    if (mensaje == NULL) {
        log_error(estado->logger, "Error al asignar memoria para recibir el mensaje de Worker");
        cerrar_socket(conexion->cliente_fd, estado->logger);
        return (void*)-1; // Retorna error
    }

    while (conexion->activa && estado->running) {
        const int err = recibir_mensaje_de_worker(conexion->cliente_fd, mensaje, estado->logger);
        if (err != 0) {
            // Conexión cerrada por el cliente o error
            if (err == -2) {
                log_debug(estado->logger, "## Conexión de Worker cerrada (FD: %d)", conexion->cliente_fd);
            } else {
                log_error(estado->logger, "Error al recibir mensaje de Worker (FD: %d)", conexion->cliente_fd);
            }
            free(mensaje);
            return (void*)-1;
        }

        // 1. Parsear el mensaje recibido
    }

    // Liberar memoria del mensaje
    free(mensaje);

    // Limpiar recursos de la conexión
    conexion->activa = 0;
    cerrar_socket(conexion->cliente_fd, estado->logger);

    // Remover conexión de la lista
    pthread_mutex_lock(&estado->mutex_conexiones_worker);
    for (int i = 0; i < list_size(estado->conexiones_activas_worker); i++) {
        if (list_get(estado->conexiones_activas_worker, i) == conexion) {
            list_remove(estado->conexiones_activas_worker, i);
            break;
        }
    }
    pthread_mutex_unlock(&estado->mutex_conexiones_worker);

    log_debug(estado->logger, "## Thread de conexión finalizado exitosamente (FD: %d)", conexion->cliente_fd);
    free(conexion);
    return 0; // Retorna éxito
}
