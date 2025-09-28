#include "../include/build.h"
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "../../utils/include/conexiones.h"

t_storage_estado* inicializar_storage_estado(const int server_fd, t_log* logger) {
    t_storage_estado* estado = malloc(sizeof(t_storage_estado));
    if (estado == NULL) {
        log_error(logger, "Error al asignar memoria para el estado del Storage");
        return NULL;
    }

    estado->server_fd = server_fd;
    estado->logger = logger;
    estado->running = 1;
    estado->worker_count = 0;

    // Inicializar listas
    estado->conexiones_activas_worker = list_create();

    // Inicializar mutex
    if (pthread_mutex_init(&estado->mutex_conexiones_worker, NULL) != 0 ||
        pthread_mutex_init(&estado->mutex_logger, NULL) != 0) {
        log_error(logger, "Error al inicializar mutex de conexiones");
        list_destroy(estado->conexiones_activas_worker);
        free(estado);
        return NULL;
    }

    log_debug(logger, "Estado del Storage inicializado correctamente");
    return estado;
}

void destruir_storage_estado(t_storage_estado* estado) {
    if (estado == NULL) {
        return;
    }

    estado->running = 0;

    // Limpiar conexiones activas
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
    pthread_mutex_destroy(&estado->mutex_conexiones_worker);
    pthread_mutex_destroy(&estado->mutex_logger);

    free(estado);
}

void* manejar_conexion_worker(void* arg) {
    // Extraer argumentos del thread correctamente
    t_thread_args* args = arg;
    const int cliente_fd = args->cliente_fd;
    t_storage_estado* estado = args->estado;

    // Liberar la memoria de los argumentos del thread, ya que no la necesitamos más
    free(args);

    // Crear estructura de conexión
    t_conexion_worker* nueva_conexion = malloc(sizeof(t_conexion_worker));
    if (nueva_conexion == NULL) {
        log_error(estado->logger, "Error al asignar memoria para nueva conexión");
        cerrar_socket(cliente_fd, estado->logger);
        return (void*)-1;
    }

    nueva_conexion->cliente_fd = cliente_fd;
    nueva_conexion->thread_id = pthread_self();
    strcpy(nueva_conexion->worker_id, "UNKNOWN");
    nueva_conexion->activa = 1;

    // Agregar conexión a la lista
    pthread_mutex_lock(&estado->mutex_conexiones_worker);
    list_add(estado->conexiones_activas_worker, nueva_conexion);
    estado->worker_count++;
    pthread_mutex_unlock(&estado->mutex_conexiones_worker);

    log_debug(estado->logger, "## Nueva conexión de Worker establecida (FD: %d)", cliente_fd);

    // Recibir y procesar mensajes del worker
    recibir_mensaje_worker(nueva_conexion, estado);

    // Limpiar recursos de la conexión
    nueva_conexion->activa = 0;
    cerrar_socket(nueva_conexion->cliente_fd, estado->logger);

    // Remover conexión de la lista
    pthread_mutex_lock(&estado->mutex_conexiones_worker);
    for (int i = 0; i < list_size(estado->conexiones_activas_worker); i++) {
        if (list_get(estado->conexiones_activas_worker, i) == nueva_conexion) {
            list_remove(estado->conexiones_activas_worker, i);
            break;
        }
    }
    estado->worker_count--;
    pthread_mutex_unlock(&estado->mutex_conexiones_worker);

    log_debug(estado->logger, "## Thread de conexión de Worker finalizado exitosamente (FD: %d)", cliente_fd);
    free(nueva_conexion);
    return NULL;
}

void* recibir_mensaje_worker(t_conexion_worker* conexion, t_storage_estado* estado) {
    char buffer[1024];
    char worker_id[16];
    
    // Recibir el primer mensaje que debe contener el worker_id
    ssize_t bytes_recibidos = recibir_mensaje(conexion->cliente_fd, buffer, sizeof(buffer), estado->logger);
    if (bytes_recibidos <= 0) {
        log_error(estado->logger, "Error al recibir mensaje inicial de Worker (FD: %d)", conexion->cliente_fd);
        return (void*)-1;
    }

    // Parsear el worker_id del mensaje (asumiendo formato "{worker_id:X}")
    if (sscanf(buffer, "{worker_id:%15[^}]}", worker_id) == 1) {
        strcpy(conexion->worker_id, worker_id);
        
        // Log obligatorio
        log_info(estado->logger, "##Se conecta el Worker %s - Cantidad de Workers: %d",
                 worker_id, estado->worker_count);
    } else {
        log_error(estado->logger, "Formato de mensaje de Worker inválido: %s", buffer);
        return (void*)-1;
    }

    // Bucle para manejar mensajes del worker mientras esté activo
    while (conexion->activa && estado->running) {
        bytes_recibidos = recibir_mensaje(conexion->cliente_fd, buffer, sizeof(buffer), estado->logger);
        if (bytes_recibidos <= 0) {
            if (bytes_recibidos == 0) {
                log_debug(estado->logger, "## Worker %s cerró la conexión (FD: %d)", 
                         conexion->worker_id, conexion->cliente_fd);
            } else {
                log_error(estado->logger, "Error al recibir mensaje de Worker %s (FD: %d)", 
                         conexion->worker_id, conexion->cliente_fd);
            }
            break;
        }

        log_debug(estado->logger, "Mensaje recibido de Worker %s: %s", conexion->worker_id, buffer);

        // Aquí se pueden procesar los mensajes específicos del worker
        // Por ejemplo, peticiones de archivos, respuestas de operaciones, etc.
        
        // Por ahora, enviamos una respuesta simple
        const char* respuesta = "OK";
        enviar_mensaje(conexion->cliente_fd, respuesta, estado->logger);
        log_debug(estado->logger, "Respuesta enviada a Worker %s: %s", conexion->worker_id, respuesta);
    }

    return NULL;
}
