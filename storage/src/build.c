#include "../include/build.h"
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <commons/log.h>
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

    // Identificar y validar el worker
    char worker_id[16];
    if (identificar_worker(cliente_fd, worker_id, estado->logger) != 0) {
        log_error(estado->logger, "Error al identificar Worker (FD: %d)", cliente_fd);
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
        
        free(nueva_conexion);
        return (void*)-1;
    }
    
    // Actualizar worker_id en la conexión
    strcpy(nueva_conexion->worker_id, worker_id);
    
    // Log obligatorio
    log_debug(estado->logger, "##Se conecta el Worker %s - Cantidad de Workers: %d",
             worker_id, estado->worker_count);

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
    
    // Bucle para manejar mensajes del worker mientras esté activo
    while (conexion->activa && estado->running) {
        const ssize_t bytes_recibidos = recibir_mensaje(conexion->cliente_fd, buffer, sizeof(buffer), estado->logger);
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

        // Parsear la solicitud del worker
        t_solicitud_storage solicitud;
        if (parsear_solicitud_worker(buffer, &solicitud) != 0) {
            log_error(estado->logger, "Error al parsear solicitud de Worker %s: %s", 
                     conexion->worker_id, buffer);
            
            const char* respuesta_error = "Formato de solicitud inválido";
            enviar_mensaje(conexion->cliente_fd, respuesta_error, estado->logger);
            continue;
        }

        // Procesar la operación solicitada
        if (procesar_operacion_storage(&solicitud, conexion, estado) == 0) {
            log_debug(estado->logger, "Operación procesada exitosamente para Worker %s", conexion->worker_id);
        } else {
            log_error(estado->logger, "Error al procesar operación para Worker %s", conexion->worker_id);
        }
    }

    return NULL;
}

int identificar_worker(int cliente_fd, char* worker_id, t_log* logger) {
    char buffer[64];
    
    // Recibir tipo de cliente (debería ser "NEW_WORKER")
    ssize_t bytes_recibidos = recibir_mensaje(cliente_fd, buffer, sizeof(buffer), logger);
    if (bytes_recibidos <= 0) {
        if (bytes_recibidos == 0) {
            log_debug(logger, "Cliente cerró la conexión antes de identificarse (FD: %d)", cliente_fd);
        } else {
            log_error(logger, "Error al identificar tipo de cliente (FD: %d)", cliente_fd);
        }
        return -1;
    }
    
    log_debug(logger, "Tipo de cliente recibido: '%s' (FD: %d)", buffer, cliente_fd);
    
    // Validar que sea un worker
    if (strcmp(buffer, "NEW_WORKER") != 0) {
        log_error(logger, "Tipo de cliente inválido para Storage: '%s' (FD: %d)", buffer, cliente_fd);
        return -1;
    }
    
    // Recibir worker_id en un mensaje separado
    bytes_recibidos = recibir_mensaje(cliente_fd, buffer, sizeof(buffer), logger);
    if (bytes_recibidos <= 0) {
        log_error(logger, "Error al recibir worker_id (FD: %d)", cliente_fd);
        return -1;
    }
    
    // Parsear worker_id (formato esperado: "{worker_id:X}")
    if (sscanf(buffer, "{worker_id:%15[^}]}", worker_id) != 1) {
        log_error(logger, "Formato de worker_id inválido: %s (FD: %d)", buffer, cliente_fd);
        return -1;
    }
    
    log_debug(logger, "Worker identificado exitosamente: %s (FD: %d)", worker_id, cliente_fd);
    return 0;
}

int parsear_solicitud_worker(const char* mensaje, t_solicitud_storage* solicitud) {
    if (mensaje == NULL || solicitud == NULL) {
        return -1;
    }
    
    // Inicializar la solicitud
    solicitud->operacion = OP_UNKNOWN;
    memset(solicitud->tabla_version, 0, sizeof(solicitud->tabla_version));
    memset(solicitud->parametros, 0, sizeof(solicitud->parametros));
    memset(solicitud->contenido, 0, sizeof(solicitud->contenido));
    memset(solicitud->tag_destino, 0, sizeof(solicitud->tag_destino));
    solicitud->posicion = -1;
    solicitud->longitud = -1;
    
    // Crear una copia del mensaje
    char mensaje_copia[1024];
    strncpy(mensaje_copia, mensaje, sizeof(mensaje_copia) - 1);
    mensaje_copia[sizeof(mensaje_copia) - 1] = '\0';
    
    // Tokenizar el mensaje
    char* token = strtok(mensaje_copia, " ");
    if (token == NULL) {
        return -1;
    }
    
    // Parsear según la operación
    if (strcmp(token, "CREATE") == 0) {
        solicitud->operacion = OP_CREATE;
        token = strtok(NULL, " ");
        if (token != NULL) {
            strncpy(solicitud->tabla_version, token, sizeof(solicitud->tabla_version) - 1);
        }
    } else if (strcmp(token, "TRUNCATE") == 0) {
        solicitud->operacion = OP_TRUNCATE;
        token = strtok(NULL, " ");
        if (token != NULL) {
            strncpy(solicitud->tabla_version, token, sizeof(solicitud->tabla_version) - 1);
            token = strtok(NULL, " ");
            if (token != NULL) {
                solicitud->longitud = atoi(token);
            }
        }
    } else if (strcmp(token, "WRITE") == 0) {
        solicitud->operacion = OP_WRITE;
        token = strtok(NULL, " ");
        if (token != NULL) {
            strncpy(solicitud->tabla_version, token, sizeof(solicitud->tabla_version) - 1);
            token = strtok(NULL, " ");
            if (token != NULL) {
                solicitud->posicion = atoi(token);
                token = strtok(NULL, "");  // Resto del mensaje es el contenido
                if (token != NULL) {
                    strncpy(solicitud->contenido, token, sizeof(solicitud->contenido) - 1);
                }
            }
        }
    } else if (strcmp(token, "FLUSH") == 0) {
        solicitud->operacion = OP_FLUSH;
        token = strtok(NULL, " ");
        if (token != NULL) {
            strncpy(solicitud->tabla_version, token, sizeof(solicitud->tabla_version) - 1);
        }
    } else if (strcmp(token, "COMMIT") == 0) {
        solicitud->operacion = OP_COMMIT;
        token = strtok(NULL, " ");
        if (token != NULL) {
            strncpy(solicitud->tabla_version, token, sizeof(solicitud->tabla_version) - 1);
        }
    } else if (strcmp(token, "READ") == 0) {
        solicitud->operacion = OP_READ;
        token = strtok(NULL, " ");
        if (token != NULL) {
            strncpy(solicitud->tabla_version, token, sizeof(solicitud->tabla_version) - 1);
            token = strtok(NULL, " ");
            if (token != NULL) {
                solicitud->posicion = atoi(token);
                token = strtok(NULL, " ");
                if (token != NULL) {
                    solicitud->longitud = atoi(token);
                }
            }
        }
    } else if (strcmp(token, "TAG") == 0) {
        solicitud->operacion = OP_TAG;
        token = strtok(NULL, " ");
        if (token != NULL) {
            strncpy(solicitud->tabla_version, token, sizeof(solicitud->tabla_version) - 1);
            token = strtok(NULL, " ");
            if (token != NULL) {
                strncpy(solicitud->tag_destino, token, sizeof(solicitud->tag_destino) - 1);
            }
        }
    } else if (strcmp(token, "DELETE") == 0) {
        solicitud->operacion = OP_DELETE;
        token = strtok(NULL, " ");
        if (token != NULL) {
            strncpy(solicitud->tabla_version, token, sizeof(solicitud->tabla_version) - 1);
        }
    } else if (strcmp(token, "END") == 0) {
        solicitud->operacion = OP_END;
    } else {
        solicitud->operacion = OP_UNKNOWN;
        return -1;
    }
    
    return 0;
}

int procesar_operacion_storage(t_solicitud_storage* solicitud, t_conexion_worker* conexion, const t_storage_estado* estado) {
    if (solicitud == NULL || conexion == NULL || estado == NULL) {
        return -1;
    }
    
    char respuesta[1024];
    int resultado = 0;
    
    log_debug(estado->logger, "Procesando operación %d para Worker %s - Tabla: %s", 
              solicitud->operacion, conexion->worker_id, solicitud->tabla_version);
    
    switch (solicitud->operacion) {
        case OP_CREATE:
            // TODO: Implementar creación de tabla/archivo
            snprintf(respuesta, sizeof(respuesta), "OK");
            log_info(estado->logger, "TODO: Implementar operación CREATE para tabla: %s", solicitud->tabla_version);
            break;
            
        case OP_TRUNCATE:
            // TODO: Implementar truncate de tabla/archivo
            snprintf(respuesta, sizeof(respuesta), "OK");
            log_info(estado->logger, "TODO: Implementar operación TRUNCATE para tabla: %s con tamaño: %d", 
                     solicitud->tabla_version, solicitud->longitud);
            break;
            
        case OP_WRITE:
            // TODO: Implementar escritura en tabla/archivo
            snprintf(respuesta, sizeof(respuesta), "OK");
            log_info(estado->logger, "TODO: Implementar operación WRITE para tabla: %s en posición: %d con contenido: %s", 
                     solicitud->tabla_version, solicitud->posicion, solicitud->contenido);
            break;
            
        case OP_FLUSH:
            // TODO: Implementar flush de tabla/archivo
            snprintf(respuesta, sizeof(respuesta), "OK");
            log_info(estado->logger, "TODO: Implementar operación FLUSH para tabla: %s", solicitud->tabla_version);
            break;
            
        case OP_COMMIT:
            // TODO: Implementar commit de tabla/archivo
            snprintf(respuesta, sizeof(respuesta), "OK");
            log_info(estado->logger, "TODO: Implementar operación COMMIT para tabla: %s", solicitud->tabla_version);
            break;
            
        case OP_READ:
            // TODO: Implementar lectura de tabla/archivo
            snprintf(respuesta, sizeof(respuesta), "TODO_CONTENIDO_LEIDO");
            log_info(estado->logger, "TODO: Implementar operación READ para tabla: %s desde posición: %d longitud: %d", 
                     solicitud->tabla_version, solicitud->posicion, solicitud->longitud);
            break;
            
        case OP_TAG:
            // TODO: Implementar creación de tag/versión
            snprintf(respuesta, sizeof(respuesta), "OK");
            log_info(estado->logger, "TODO: Implementar operación TAG desde: %s hacia: %s", 
                     solicitud->tabla_version, solicitud->tag_destino);
            break;
            
        case OP_DELETE:
            // TODO: Implementar eliminación de tabla/archivo
            snprintf(respuesta, sizeof(respuesta), "OK");
            log_info(estado->logger, "TODO: Implementar operación DELETE para tabla: %s", solicitud->tabla_version);
            break;
            
        case OP_END:
            // Operación END - finalizar sesión
            snprintf(respuesta, sizeof(respuesta), "OK");
            log_info(estado->logger, "Operación END recibida - Finalizando sesión para Worker: %s", conexion->worker_id);
            conexion->activa = 0; // Marcar conexión como inactiva para cerrar el bucle
            break;
            
        default:
            snprintf(respuesta, sizeof(respuesta), "ERROR: Operación no soportada");
            log_error(estado->logger, "Operación no soportada: %d", solicitud->operacion);
            resultado = -1;
            break;
    }
    
    // Enviar respuesta al worker
    if (enviar_mensaje(conexion->cliente_fd, respuesta, estado->logger) <= 0) {
        log_error(estado->logger, "Error al enviar respuesta a Worker %s", conexion->worker_id);
        resultado = -1;
    } else {
        log_debug(estado->logger, "Respuesta enviada a Worker %s: %s", conexion->worker_id, respuesta);
    }
    
    return resultado;
}
