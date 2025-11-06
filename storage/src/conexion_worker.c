#include "../include/conexion_worker.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <commons/log.h>
#include <commons/collections/list.h>
#include "../../utils/include/conexiones.h"
#include "../include/build.h"

// Función auxiliar para mapear strings a operaciones
static t_storage_operation string_to_operation(const char* op_string) {
    if (strcmp(op_string, "CREATE") == 0) return OP_CREATE;
    if (strcmp(op_string, "TRUNCATE") == 0) return OP_TRUNCATE;
    if (strcmp(op_string, "WRITE") == 0) return OP_WRITE;
    if (strcmp(op_string, "FLUSH") == 0) return OP_FLUSH;
    if (strcmp(op_string, "COMMIT") == 0) return OP_COMMIT;
    if (strcmp(op_string, "READ") == 0) return OP_READ;
    if (strcmp(op_string, "TAG") == 0) return OP_TAG;
    if (strcmp(op_string, "DELETE") == 0) return OP_DELETE;
    if (strcmp(op_string, "END") == 0) return OP_END;
    return OP_UNKNOWN;
}

void* manejar_conexion_worker(void* arg) {
    // Validar que el argumento no sea NULL
    if (arg == NULL) {
        fprintf(stderr, "ERROR CRÍTICO: arg es NULL en manejar_conexion_worker\n");
        return (void*)-1;
    }

    // Extraer argumentos del thread correctamente
    t_thread_args* args = arg;
    const int cliente_fd = args->cliente_fd;
    t_storage_estado* estado = args->estado;

    // Validar que el estado no sea NULL antes de liberar args
    if (estado == NULL) {
        fprintf(stderr, "ERROR CRÍTICO: estado es NULL en manejar_conexion_worker (FD: %d)\n", cliente_fd);
        free(args);
        close(cliente_fd);
        return (void*)-1;
    }

    // Validar que los campos críticos del estado no sean NULL
    if (estado->logger == NULL) {
        fprintf(stderr, "ERROR CRÍTICO: estado->logger es NULL en manejar_conexion_worker (FD: %d)\n", cliente_fd);
        free(args);
        close(cliente_fd);
        return (void*)-1;
    }

    if (estado->fs == NULL) {
        log_error(estado->logger, "ERROR CRÍTICO: estado->fs es NULL en manejar_conexion_worker (FD: %d)", cliente_fd);
        free(args);
        close(cliente_fd);
        return (void*)-1;
    }

    // Liberar la memoria de los argumentos del thread, ya que no la necesitamos más
    free(args);

    // Log de debug para confirmar que el estado está correcto
    log_debug(estado->logger, "Thread worker iniciado correctamente (FD: %d, estado: %p, logger: %p, fs: %p)", 
              cliente_fd, (void*)estado, (void*)estado->logger, (void*)estado->fs);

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
    
    log_info(estado->logger, "##Se conecta el Worker %s - Cantidad de Workers: %d",
             worker_id, estado->worker_count);

    log_debug(estado->logger, "## Worker %s registrado exitosamente (FD: %d)", worker_id, cliente_fd);
    
    // Enviar block_size al Worker como parte del handshake
    const int block_size = estado->fs->superblock->block_size;
    t_buffer* buffer_handshake = buffer_create(sizeof(uint32_t));
    if (buffer_handshake == NULL) {
        log_error(estado->logger, "Error al crear buffer para enviar block_size al Worker %s", worker_id);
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
    
    buffer_add_uint32(buffer_handshake, (uint32_t)block_size);
    
    if (enviar_buffer(cliente_fd, buffer_handshake, estado->logger) != 0) {
        log_error(estado->logger, "Error al enviar block_size al Worker %s", worker_id);
        buffer_destroy(buffer_handshake);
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
    
    buffer_destroy(buffer_handshake);
    log_debug(estado->logger, "Block_size (%d bytes) enviado al Worker %s", block_size, worker_id);
    
    // Iniciar el bucle de recepción de mensajes del Worker
    recibir_mensaje_worker(nueva_conexion, estado);
    
    // Cuando termina el bucle, marcar conexión como inactiva y limpiar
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
    return NULL;
}

void* recibir_mensaje_worker(t_conexion_worker* conexion, t_storage_estado* estado) {
    // Bucle para manejar mensajes del worker mientras esté activo
    while (conexion->activa && estado->running) {
        log_debug(estado->logger, "Esperando mensaje del Worker %s (FD: %d)", conexion->worker_id, conexion->cliente_fd);
        
        // Recibir primero la longitud del mensaje (4 bytes)
        uint32_t longitud_red;
        ssize_t bytes_recibidos = recv(conexion->cliente_fd, &longitud_red, sizeof(uint32_t), MSG_WAITALL);
        
        if (bytes_recibidos != sizeof(uint32_t)) {
            if (bytes_recibidos == 0) {
                log_debug(estado->logger, "## Worker %s cerró la conexión (FD: %d)", 
                         conexion->worker_id, conexion->cliente_fd);
                
                // Log obligatorio - Desconexión de Worker
                pthread_mutex_lock(&estado->mutex_conexiones_worker);
                const int cantidad_workers = estado->worker_count;
                pthread_mutex_unlock(&estado->mutex_conexiones_worker);
                log_info(estado->logger, "##Se desconecta el Worker %s - Cantidad de Workers: %d", 
                         conexion->worker_id, cantidad_workers);
            } else {
                log_error(estado->logger, "Error al recibir longitud del mensaje de Worker %s (FD: %d)", 
                         conexion->worker_id, conexion->cliente_fd);
            }
            break;
        }
        
        // Deserializar la longitud
        uint32_t longitud = ntohl(longitud_red);
        log_debug(estado->logger, "Storage: Longitud del mensaje a recibir: %u bytes", longitud);
        
        // Verificar tamaño razonable
        if (longitud == 0 || longitud > 10240) { // Máximo 10KB para mensajes
            log_error(estado->logger, "Tamaño de mensaje inválido del Worker %s: %u bytes", 
                     conexion->worker_id, longitud);
            break;
        }
        
        // Reservar memoria para el mensaje
        char* mensaje_deserializado = malloc(longitud + 1);
        if (mensaje_deserializado == NULL) {
            log_error(estado->logger, "Error al asignar memoria para mensaje de Worker %s", conexion->worker_id);
            break;
        }
        
        // Recibir el contenido del mensaje
        bytes_recibidos = recv(conexion->cliente_fd, mensaje_deserializado, longitud, MSG_WAITALL);
        
        if (bytes_recibidos != (ssize_t)longitud) {
            log_error(estado->logger, "Error al recibir contenido del mensaje de Worker %s (esperados: %u, recibidos: %zd)", 
                     conexion->worker_id, longitud, bytes_recibidos);
            free(mensaje_deserializado);
            break;
        }
        
        // Null-terminate el mensaje
        mensaje_deserializado[longitud] = '\0';
        
        log_debug(estado->logger, "Mensaje recibido de Worker %s: %s", conexion->worker_id, mensaje_deserializado);

        // Parsear la solicitud del worker
        t_solicitud_storage solicitud;
        if (parsear_solicitud_worker(mensaje_deserializado, &solicitud) != 0) {
            log_error(estado->logger, "Error al parsear solicitud de Worker %s: %s", 
                     conexion->worker_id, mensaje_deserializado);
            
            // Enviar respuesta de error serializada
            char buffer_error[256];
            const char* error_msg = "ERROR: Formato de solicitud inválido";
            ssize_t bytes_serializados = serializar_string(error_msg, buffer_error, sizeof(buffer_error));
            if (bytes_serializados > 0) {
                enviar_mensaje(conexion->cliente_fd, buffer_error, bytes_serializados, estado->logger);
            }
            
            free(mensaje_deserializado);
            continue;
        }

        // Procesar la operación solicitada (esta función ya envía la respuesta)
        int resultado_procesamiento = procesar_operacion_storage(&solicitud, conexion, estado);
        
        if (resultado_procesamiento == 0) {
            log_debug(estado->logger, "Operación procesada exitosamente para Worker %s", conexion->worker_id);
        } else {
            log_error(estado->logger, "Error al procesar operación para Worker %s", conexion->worker_id);
        }
        
        // Liberar memoria del mensaje
        free(mensaje_deserializado);
    }

    return NULL;
}

int identificar_worker(const int cliente_fd, char* worker_id, t_log* logger) {
    t_tipo_cliente tipo_cliente = identificar_cliente(cliente_fd, logger);
    
    if (tipo_cliente == ERROR) {
        log_error(logger, "Error al identificar tipo de cliente (FD: %d)", cliente_fd);
        return -1;
    }
    
    if (tipo_cliente == DESCONEXION) {
        log_warning(logger, "Cliente cerró la conexión antes de identificarse (FD: %d)", cliente_fd);
        return -1;
    }
    
    // Validar que sea un worker
    if (tipo_cliente != NEW_WORKER) {
        log_error(logger, "Tipo de cliente inválido para Storage: %d (esperado: NEW_WORKER) (FD: %d)", 
                 tipo_cliente, cliente_fd);
        return -1;
    }

    // Recibir worker_id usando el protocolo serializado de string
    char buffer[256];
    
    // Primero recibir la longitud del mensaje (4 bytes)
    ssize_t bytes_recibidos = recv(cliente_fd, buffer, sizeof(uint32_t), 0);
    if (bytes_recibidos != sizeof(uint32_t)) {
        log_error(logger, "Error al recibir longitud del worker_id (FD: %d)", cliente_fd);
        return -1;
    }
    
    // Deserializar la longitud
    uint32_t longitud_red;
    memcpy(&longitud_red, buffer, sizeof(uint32_t));
    const uint32_t longitud = ntohl(longitud_red);
    
    // Recibir el mensaje del worker_id
    bytes_recibidos = recv(cliente_fd, buffer, longitud, 0);
    if (bytes_recibidos != (ssize_t)longitud) {
        log_error(logger, "Error al recibir worker_id (FD: %d)", cliente_fd);
        return -1;
    }
    
    // Null-terminate el mensaje y copiar directamente al buffer
    buffer[longitud] = '\0';
    strncpy(worker_id, buffer, 15);
    worker_id[15] = '\0';
    
    log_debug(logger, "Worker identificado exitosamente: %s (FD: %d)", worker_id, cliente_fd);
    return 0;
}


int parsear_solicitud_worker(const char* mensaje, t_solicitud_storage* solicitud) {
    if (mensaje == NULL || solicitud == NULL) {
        return -1;
    }
    
    // Inicializar la solicitud
    solicitud->operacion = OP_UNKNOWN;
    solicitud->query_id = 0;
    memset(solicitud->tabla_version, 0, sizeof(solicitud->tabla_version));
    memset(solicitud->parametros, 0, sizeof(solicitud->parametros));
    memset(solicitud->contenido, 0, sizeof(solicitud->contenido));
    memset(solicitud->tag_destino, 0, sizeof(solicitud->tag_destino));
    solicitud->posicion = -1;
    solicitud->longitud = -1;
    
    // Crear una copia del mensaje para tokenizar
    char mensaje_copia[1024];
    strncpy(mensaje_copia, mensaje, sizeof(mensaje_copia) - 1);
    mensaje_copia[sizeof(mensaje_copia) - 1] = '\0';
    
    // Tokenizar el mensaje
    const char* token = strtok(mensaje_copia, " ");
    if (token == NULL) {
        return -1;
    }
    
    // Verificar si el mensaje incluye QUERY_ID
    if (strcmp(token, "QUERY_ID") == 0) {
        // Leer el query_id
        token = strtok(NULL, " ");
        if (token != NULL) {
            solicitud->query_id = atoi(token);
        }
        // Leer el siguiente token que será la operación
        token = strtok(NULL, " ");
        if (token == NULL) {
            return -1;
        }
    }
    
    // Determinar la operación
    solicitud->operacion = string_to_operation(token);
    
    // Parsear según la operación usando switch
    switch (solicitud->operacion) {
        case OP_CREATE:
            token = strtok(NULL, " ");
            if (token != NULL) {
                strncpy(solicitud->tabla_version, token, sizeof(solicitud->tabla_version) - 1);
            }
            break;
            
        case OP_TRUNCATE:
            token = strtok(NULL, " ");
            if (token != NULL) {
                strncpy(solicitud->tabla_version, token, sizeof(solicitud->tabla_version) - 1);
                token = strtok(NULL, " ");
                if (token != NULL) {
                    solicitud->longitud = atoi(token);
                }
            }
            break;
            
        case OP_WRITE:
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
            break;
            
        case OP_FLUSH:
            token = strtok(NULL, " ");
            if (token != NULL) {
                strncpy(solicitud->tabla_version, token, sizeof(solicitud->tabla_version) - 1);
            }
            break;
            
        case OP_COMMIT:
            token = strtok(NULL, " ");
            if (token != NULL) {
                strncpy(solicitud->tabla_version, token, sizeof(solicitud->tabla_version) - 1);
            }
            break;
            
        case OP_READ:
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
            break;
            
        case OP_TAG:
            token = strtok(NULL, " ");
            if (token != NULL) {
                strncpy(solicitud->tabla_version, token, sizeof(solicitud->tabla_version) - 1);
                token = strtok(NULL, " ");
                if (token != NULL) {
                    strncpy(solicitud->tag_destino, token, sizeof(solicitud->tag_destino) - 1);
                }
            }
            break;
            
        case OP_DELETE:
            token = strtok(NULL, " ");
            if (token != NULL) {
                strncpy(solicitud->tabla_version, token, sizeof(solicitud->tabla_version) - 1);
            }
            break;
            
        case OP_END:
            // No requiere parámetros adicionales
            break;
            
        case OP_UNKNOWN:
        default:
            return -1;
    }
    
    return 0;
}

