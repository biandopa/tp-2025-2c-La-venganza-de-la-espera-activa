#include "../include/build.h"
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <commons/log.h>
#include <commons/collections/list.h>
#include "../../utils/include/conexiones.h"
#include "../include/filesystem.h"
#include "../include/operaciones.h"
#include "../include/tipos.h"

t_storage_estado* inicializar_storage_estado(const int server_fd, t_log* logger, const char* mount_path, const int fs_size, const int block_size, const int fresh_start) {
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

    // Inicializar File System
    estado->fs = inicializar_filesystem(mount_path, fs_size, block_size, fresh_start, logger);
    if (estado->fs == NULL) {
        log_error(logger, "Error al inicializar File System");
        list_destroy(estado->conexiones_activas_worker);
        pthread_mutex_destroy(&estado->mutex_conexiones_worker);
        pthread_mutex_destroy(&estado->mutex_logger);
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

    // Destruir File System
    if (estado->fs != NULL) {
        destruir_filesystem(estado->fs, estado->logger);
    }

    // Destruir mutex
    pthread_mutex_destroy(&estado->mutex_conexiones_worker);
    pthread_mutex_destroy(&estado->mutex_logger);

    free(estado);
}

int procesar_operacion_storage(t_solicitud_storage* solicitud, t_conexion_worker* conexion, t_storage_estado* estado) {
    if (solicitud == NULL || conexion == NULL || estado == NULL) {
        return -1;
    }
    
    char respuesta[1024];
    int resultado = 0;
    
    log_debug(estado->logger, "Procesando operación %d para Worker %s - Tabla: %s", 
              solicitud->operacion, conexion->worker_id, solicitud->tabla_version);
    
    switch (solicitud->operacion) {
        case OP_CREATE: {
                // Parsear nombre de archivo y tag
                /*
            char file_name[64], tag_name[64];
            if (sscanf(solicitud->tabla_version, "%63[^:]:%63s", file_name, tag_name) == 2) {
                if (crear_archivo_fs(estado->fs, file_name, tag_name, estado->logger) == 0) {
                    snprintf(respuesta, sizeof(respuesta), "OK");
                    log_info(estado->logger, "Archivo creado: %s:%s", file_name, tag_name);
                } else {
                    snprintf(respuesta, sizeof(respuesta), "ERROR: No se pudo crear el archivo");
                    resultado = -1;
                }
            } else {
                snprintf(respuesta, sizeof(respuesta), "ERROR: Formato de tabla:version inválido");
                resultado = -1;
            } 
            */
            crear_file(solicitud, estado->logger);
            break;
        }

        case OP_TRUNCATE: {
            // TODO: Implementar truncate de archivo
            /*
            snprintf(respuesta, sizeof(respuesta), "OK");
            log_info(estado->logger, "TODO: Implementar operación TRUNCATE para tabla: %s con tamaño: %d", 
                     solicitud->tabla_version, solicitud->longitud); */
             t_truncado_file file = truncar_file(solicitud, estado->logger);
            snprintf(respuesta, sizeof(respuesta),
                "TRUNCATED|archivo:%s|tag:%s|nuevo_tamanio:%d|bloques_asignados:%d|bloques_liberados:%d|exito:%d",
                file.nombre_archivo, file.tag, file.nuevo_tamanio, file.bloques_asignados, file.bloques_liberados, file.exito);
            break;
        }

        case OP_WRITE: {
            t_escritura_bloque file = escribir_bloque(solicitud, estado->logger);
            snprintf(respuesta, sizeof(respuesta),
                "WRITE|archivo:%s|tag:%s|bloque:%d|exito:%d",
                file.nombre_archivo, file.tag, file.numero_bloque, file.exito);
            break;
        }

        case OP_FLUSH: {
            /*
            // Sincronizar bitmap
            if (sincronizar_bitmap(estado->fs) == 0) {
                snprintf(respuesta, sizeof(respuesta), "OK");
                log_info(estado->logger, "FLUSH ejecutado para tabla: %s", solicitud->tabla_version);
            } else {
                snprintf(respuesta, sizeof(respuesta), "ERROR: Error al sincronizar");
                resultado = -1;
            }
                */
            break;
        }

        case OP_COMMIT: {
            /*
            // Cambiar estado del archivo a COMMITED
            char file_name[64], tag_name[64];
            if (sscanf(solicitud->tabla_version, "%63[^:]:%63s", file_name, tag_name) == 2) {
                t_file_metadata* metadata = cargar_metadatos_archivo(estado->fs, file_name, tag_name, estado->logger);
                if (metadata != NULL) {
                    metadata->estado = ESTADO_COMMITED;
                    if (guardar_metadatos_archivo(estado->fs, metadata, estado->logger) == 0) {
                        snprintf(respuesta, sizeof(respuesta), "OK");
                        log_info(estado->logger, "Archivo commiteado: %s:%s", file_name, tag_name);
                    } else {
                        snprintf(respuesta, sizeof(respuesta), "ERROR: Error al guardar metadatos");
                        resultado = -1;
                    }
                    destruir_metadatos_archivo(metadata);
                } else {
                    snprintf(respuesta, sizeof(respuesta), "ERROR: Archivo no encontrado");
                    resultado = -1;
                }
            } else {
                snprintf(respuesta, sizeof(respuesta), "ERROR: Formato de tabla:version inválido");
                resultado = -1;
            }
                */
            t_commit_file file = commit_file(solicitud, estado->logger);
            snprintf(respuesta, sizeof(respuesta),
                "COMMITED|archivo:%s|tag:%s|estado:%s|deduplicados:%d|exito:%d",
                file.nombre_archivo, file.tag, file.estado, file.bloques_deduplicados, file.exito);

            break;
        }

        case OP_READ: {
            t_lectura_bloque file = leer_bloque(solicitud, estado->logger);
            snprintf(respuesta, sizeof(respuesta),
                "READ|archivo:%s|tag:%s|bloque:%d|contenido:%s|exito:%d",
                file.nombre_archivo, file.tag, file.numero_bloque, file.contenido, file.exito);
            break;
        }

        case OP_TAG: {
            t_tag_file file = taggear_file(solicitud, estado->logger);
            snprintf(respuesta, sizeof(respuesta),
                "TAGGED|archivo:%s|origen:%s|destino:%s|estado:%s|exito:%d",
                file.nombre_archivo, file.tag_origen, file.tag_destino, file.estado, file.exito);

            break;
        }

        case OP_DELETE: {
            t_eliminacion_tag file = eliminar_tag(solicitud, estado->logger);
            snprintf(respuesta, sizeof(respuesta),
                "DELETE|archivo:%s|tag:%s|exito:%d",
                file.nombre_archivo, file.tag, file.exito);
            break;
        }

        case OP_END: {
            // Operación END - finalizar sesión
            snprintf(respuesta, sizeof(respuesta), "OK");
            log_info(estado->logger, "Operación END recibida - Finalizando sesión para Worker: %s", conexion->worker_id);
            conexion->activa = 0; // Marcar conexión como inactiva para cerrar el bucle
            break;
        }

        default: {
            snprintf(respuesta, sizeof(respuesta), "ERROR: Operación no soportada");
            log_error(estado->logger, "Operación no soportada: %d", solicitud->operacion);
            resultado = -1;
            break;
        }
    }
    
    // Enviar respuesta al worker
    const ssize_t bytes_enviados = enviar_mensaje(conexion->cliente_fd, respuesta, strlen(respuesta), estado->logger);
    if (bytes_enviados <= 0) {
        log_error(estado->logger, "Error al enviar respuesta a Worker %s", conexion->worker_id);
        resultado = -1;
    } else {
        log_debug(estado->logger, "Respuesta enviada a Worker %s: %s", conexion->worker_id, respuesta);
    }
    
    return resultado;
}
