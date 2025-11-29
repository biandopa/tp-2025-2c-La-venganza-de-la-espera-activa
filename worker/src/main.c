#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <commons/config.h>
#include <commons/log.h>
#include "../include/build.h"
#include "../include/conexion_master.h"
#include "../include/conexion_storage.h"
#include "../include/query_interpreter.h"
#include "../include/worker.h"

int main(const int argc, char* argv[])
{
    if (argc < 3)
    {
        printf("Faltan argumentos!! Estos son: [archivo_config] [ID Worker]\n");
        return EXIT_FAILURE;
    }

    const char* worker_id = argv[2];

    // Leer config
    char config_file[256];
    snprintf(config_file, sizeof(config_file), "configs/%s", argv[1]);

    t_config* config = config_create(config_file);
    if (config == NULL)
    {
        printf("Error al leer archivo de configuración: %s\n", config_file);
        return EXIT_FAILURE;
    }

    char* log_level = config_get_string_value(config, "LOG_LEVEL");
    const char* ip_master = config_get_string_value(config, "IP_MASTER");
    const char* puerto_master = config_get_string_value(config, "PUERTO_MASTER");
    char* ip_storage = config_get_string_value(config, "IP_STORAGE");
    char* puerto_storage = config_get_string_value(config, "PUERTO_STORAGE");
    char* path_queries = config_get_string_value(config, "PATH_SCRIPTS");
    const int tam_memoria = config_get_int_value(config, "TAM_MEMORIA");
    const int retardo_memoria = config_get_int_value(config, "RETARDO_MEMORIA");
    const char* algoritmo_reemplazo = config_get_string_value(config, "ALGORITMO_REEMPLAZO");

    // Logger
    char logger_name[150];
    snprintf(logger_name, sizeof(logger_name), "worker-%s.log", argv[1]);
    t_log* logger = log_create(logger_name, "WORKER", 1, log_level_from_string(log_level));
    if (logger == NULL)
    {
        printf("Error al crear el logger\n");
        config_destroy(config);
        return EXIT_FAILURE;
    }

    // Conectar al Storage primero para obtener el block_size
    t_conexion_storage* conexion_storage = conectar_a_storage(ip_storage, puerto_storage, worker_id, logger);
    if (conexion_storage == NULL)
    {
        log_error(logger, "Error al conectar al Storage");
        config_destroy(config);
        log_destroy(logger);
        return EXIT_FAILURE;
    }

    // Usar el block_size del Storage (obtenido durante el handshake)
    const int tam_pagina = conexion_storage->block_size;

    // Inicializar estado del Worker
    t_worker_estado* estado = inicializar_worker_estado(logger, worker_id, tam_memoria, tam_pagina, path_queries,
                                                        retardo_memoria, algoritmo_reemplazo);
    if (estado == NULL)
    {
        log_error(logger, "Error al inicializar estado del Worker");
        cerrar_conexion_storage(conexion_storage, logger);
        config_destroy(config);
        log_destroy(logger);
        return EXIT_FAILURE;
    }

    // Asignar la conexión al Storage al estado
    estado->conexion_storage = conexion_storage;

    log_debug(logger, "## Worker %s iniciado - Memoria: %d bytes, Página: %d bytes (del Storage)", worker_id,
              tam_memoria, tam_pagina);

    // Conectar al Master
    estado->conexion_master = conectar_a_master(ip_master, puerto_master, worker_id, logger);
    if (estado->conexion_master == NULL)
    {
        log_error(logger, "Error al conectar al Master");
        cerrar_conexion_storage(estado->conexion_storage, logger);
        destruir_worker_estado(estado);
        config_destroy(config);
        log_destroy(logger);
        return EXIT_FAILURE;
    }

    // Bucle principal para recibir y ejecutar queries del Master
    while (estado->running)
    {
        // Recibir mensaje del Master con información de la query
        t_mensaje_de_master mensaje_recibido;
        int resultado = 0;

        // Si el listener dejó un mensaje pendiente, usarlo en lugar de leer del socket
        if (estado->hay_mensaje_pendiente)
        {
            mensaje_recibido = estado->mensaje_pendiente;
            estado->hay_mensaje_pendiente = 0;
        }
        else
        {
            resultado = recibir_mensaje_de_master(estado->conexion_master->master_fd, &mensaje_recibido, logger);

            if (resultado == -2)
            {
                log_info(logger, "Master cerró la conexión");
                break;
            }
            if (resultado == -1)
            {
                log_error(logger, "Error al recibir mensaje del Master");
                break;
            }
        }

        // Verificar si es un mensaje de desalojo antes de iniciar ejecución
        // (esto solo ocurriría si llega un desalojo antes de que el Worker empiece a ejecutar)
        if (mensaje_recibido.es_desalojo == 1)
        {
            log_debug(logger, "## Query %d: Recibido mensaje de DESALOJO del Master antes de ejecutar",
                      mensaje_recibido.query_id);

            t_mensaje_resultado_worker respuesta_desalojo = {
                .query_id = mensaje_recibido.query_id,
                .pc = mensaje_recibido.pc
            };
            strncpy(respuesta_desalojo.estado, "DESALOJADO", sizeof(respuesta_desalojo.estado) - 1);
            snprintf(respuesta_desalojo.resultado, sizeof(respuesta_desalojo.resultado), "%d", mensaje_recibido.pc);

            if (enviar_resultado_a_master(estado->conexion_master, &respuesta_desalojo, logger) != 0)
            {
                log_error(logger, "Error al enviar respuesta de desalojo al Master");
            }

            continue;
        }

        // Log obligatorio - Recepción de Query
        log_info(logger, "## Query %d: Se recibe la Query. El path de operaciones es: %s",
                 mensaje_recibido.query_id, mensaje_recibido.path_query);

        t_query_worker* query = crear_query_worker(mensaje_recibido.query_id, mensaje_recibido.pc,
                                                   mensaje_recibido.path_query);
        if (query == NULL)
        {
            log_error(logger, "Error al crear estructura de query");
            // Terminar el programa
            break;
        }

        char** instrucciones = obtener_instrucciones(logger, query, path_queries);
        if (instrucciones == NULL)
        {
            log_error(logger, "Error al obtener instrucciones de la query");

            // Enviar error al Master
            t_mensaje_resultado_worker resultado_error = {
                .query_id = mensaje_recibido.query_id,
                .pc = query->pc
            };
            strncpy(resultado_error.estado, "ERROR", sizeof(resultado_error.estado) - 1);
            // Limitar tamaño del path para evitar truncamiento (%.200s limita a 200 caracteres)
            snprintf(resultado_error.resultado, sizeof(resultado_error.resultado),
                     "Error al obtener instrucciones: %.200s", mensaje_recibido.path_query);
            enviar_resultado_a_master(estado->conexion_master, &resultado_error, logger);

            pthread_mutex_destroy(&query->mutex_interrupcion);
            free(query->archivo_query);
            free(query);
            continue;
        }

        // Crear thread listener para detectar desalojos durante la ejecución
        t_listener_args* listener_args = malloc(sizeof(t_listener_args));
        if (listener_args != NULL)
        {
            listener_args->conexion = estado->conexion_master;
            listener_args->query_actual = query;
            listener_args->logger = logger;
            listener_args->estado = estado;

            pthread_attr_t attr_listener;
            pthread_attr_init(&attr_listener);

            if (pthread_create(&estado->listener_thread_id, &attr_listener, listener_desalojos_master, listener_args) != 0)
            {
                log_error(logger, "Error al crear thread listener para Query %d", mensaje_recibido.query_id);
                free(listener_args);
                listener_args = NULL;
                estado->listener_thread_activo = 0;
            }
            else
            {
                estado->listener_thread_activo = 1;
                log_debug(logger, "Thread listener creado para Query %d", mensaje_recibido.query_id);
            }

            pthread_attr_destroy(&attr_listener);
        }
        else
        {
            log_error(logger, "Error al asignar memoria para argumentos del thread listener");
            estado->listener_thread_activo = 0;
        }

        const int resultado_ejecucion = ejecutar_query(estado, query, instrucciones);

        // Verificar tipo de resultado
        if (resultado_ejecucion == -2)
        {
            // Query interrumpida por desalojo - el listener ya envió la respuesta
            log_info(logger, "## Query %d interrumpida por desalojo", mensaje_recibido.query_id);
        }
        else if (resultado_ejecucion != 0)
        {
            // Error en la ejecución
            log_error(logger, "Error al ejecutar la query %d", mensaje_recibido.query_id);

            t_mensaje_resultado_worker msg_resultado = {
                .query_id = mensaje_recibido.query_id,
                .pc = query->pc
            };
            strncpy(msg_resultado.estado, "ERROR", sizeof(msg_resultado.estado) - 1);

            // Usar el mensaje de error específico del Storage si está disponible
            if (strlen(estado->ultimo_error) > 0)
            {
                snprintf(msg_resultado.resultado, sizeof(msg_resultado.resultado),
                         "%s", estado->ultimo_error);
                // Limpiar el buffer de error para la próxima query
                estado->ultimo_error[0] = '\0';
            }
            else
            {
                snprintf(msg_resultado.resultado, sizeof(msg_resultado.resultado),
                         "Error en la ejecución de la query");
            }

            // Enviar resultado de error al Master
            if (enviar_resultado_a_master(estado->conexion_master, &msg_resultado, logger) != 0)
            {
                log_error(logger, "Error al enviar resultado de error al Master para Query %d",
                          mensaje_recibido.query_id);
            }
        }
        else
        {
            // Query finalizada exitosamente
            log_debug(logger, "## Query %d finalizada exitosamente", mensaje_recibido.query_id);
        }

        // Esperar a que el thread listener termine ANTES de liberar la query
        if (estado->listener_thread_activo)
        {
            log_debug(logger, "Esperando a que el thread listener termine para Query %d...", mensaje_recibido.query_id);
            pthread_join(estado->listener_thread_id, NULL);
            estado->listener_thread_activo = 0;
            log_debug(logger, "Thread listener finalizado para Query %d", mensaje_recibido.query_id);
        }

        // Liberar instrucciones
        for (int i = 0; instrucciones[i] != NULL; i++)
        {
            free(instrucciones[i]);
        }
        free(instrucciones);

        // Destruir mutex y liberar query
        pthread_mutex_destroy(&query->mutex_interrupcion);
        free(query->archivo_query);
        free((void*)query);
    }

    log_debug(logger, "## Worker %s finalizando...", worker_id);

    // Cerrar conexiones
    if (estado->conexion_storage != NULL)
    {
        cerrar_conexion_storage(estado->conexion_storage, logger);
        estado->conexion_storage = NULL;
    }

    if (estado->conexion_master != NULL)
    {
        cerrar_conexion_master(estado->conexion_master, logger);
        estado->conexion_master = NULL;
    }

    // Limpiar recursos
    destruir_worker_estado(estado);
    config_destroy(config);
    log_destroy(logger);

    return EXIT_SUCCESS;
}

