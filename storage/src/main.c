#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <commons/config.h>
#include <commons/log.h>
#include "../../utils/include/conexiones.h"
#include "../../utils/include/error_codes.h"
#include "../include/build.h"
#include "../include/conexion_worker.h"

#define BACKLOG 10

// Variable global para manejar las señales sobre el estado del Storage
t_storage_estado* estado_global = NULL;

void manejar_signal(const int signal)
{
    if (estado_global != NULL)
    {
        log_debug(estado_global->logger, "## Señal %d recibida, iniciando shutdown graceful...", signal);
        estado_global->running = 0;

        // Cerrar socket servidor para interrumpir accept() bloqueante
        if (estado_global->server_fd != -1)
        {
            close(estado_global->server_fd);
            estado_global->server_fd = -1;
        }
    }
}

int main(const int argc, char* argv[])
{
    if (argc < 2)
    {
        printf("Falta el argumento!! Este es: [archivo_config]\n");
        return EXIT_FAILURE;
    }

    // Leer config
    char config_file[256];
    snprintf(config_file, sizeof(config_file), "configs/%s", argv[1]);

    t_config* config = config_create(config_file);
    if (config == NULL)
    {
        printf("Error al leer archivo de configuración: %s\n", config_file);
        return EXIT_FAILURE;
    }

    const int puerto_escucha = config_get_int_value(config, "PUERTO");
    char* log_level = config_get_string_value(config, "LOG_LEVEL");
    const char* mount_path = config_get_string_value(config, "PUNTO_MONTAJE");
    const int fs_size = config_get_int_value(config, "FS_SIZE");
    const int block_size = config_get_int_value(config, "BLOCK_SIZE");
    const int retardo_operacion = config_get_int_value(config, "RETARDO_OPERACION");
    const int retardo_acceso_bloque = config_get_int_value(config, "RETARDO_ACCESO_BLOQUE");
    const char* fresh_start_str = config_get_string_value(config, "FRESH_START");

    // Settear el valor como entero (1=TRUE, 0=FALSE)
    const int fresh_start = (fresh_start_str != NULL && strcmp(fresh_start_str, "TRUE") == 0) ? 1 : 0;

    // Logger
    char logger_name[150];
    snprintf(logger_name, sizeof(logger_name), "storage-%s.log", argv[1]);
    t_log* logger = log_create(logger_name, "STORAGE", 1, log_level_from_string(log_level));
    if (logger == NULL)
    {
        printf("Error al crear el logger\n");
        config_destroy(config);
        return EXIT_FAILURE;
    }

    // Socket servidor
    const int server_fd = crear_servidor(puerto_escucha, BACKLOG, logger);
    if (server_fd == -1)
    {
        config_destroy(config);
        log_destroy(logger);
        return EXIT_FAILURE;
    }

    // Inicializar estado del Storage
    t_storage_estado* estado = inicializar_storage_estado(server_fd, logger, mount_path, fs_size, block_size,
                                                          fresh_start);
    if (estado == NULL)
    {
        cerrar_socket(server_fd, logger);
        config_destroy(config);
        log_destroy(logger);
        return EXIT_FAILURE;
    }

    // Asignar retardos desde config al estado
    estado->retardo_operacion = retardo_operacion;
    estado->retardo_acceso_bloque = retardo_acceso_bloque;

    // Configurar manejo de señales para terminar adecuadamente el Storage
    estado_global = estado;
    signal(SIGINT, manejar_signal); // Ctrl+C
    signal(SIGTERM, manejar_signal); // kill

    // Bucle principal para aceptar conexiones de Workers
    while (estado->running)
    {
        // Aceptar nueva conexión
        const int cliente_fd = aceptar_conexion(server_fd, logger);
        if (cliente_fd < 0)
        {
            // Si el socket fue cerrado por la señal, salimos del bucle sin loguear error
            if (cliente_fd == ACCEPT_ERROR_SOCKET_CLOSED && !estado->running)
            {
                break; // fin de shutdown graceful
            }

            // Otros errores de accept: loguear si seguíamos "running"
            if (estado->running)
            {
                log_error(logger, "Error al aceptar conexión de Worker (código %d)", cliente_fd);
            }
            continue;
        }

        // Crear argumentos para el thread
        t_thread_args* args = malloc(sizeof(t_thread_args));
        if (args == NULL)
        {
            log_error(logger, "Error al asignar memoria para argumentos del thread");
            cerrar_socket(cliente_fd, logger);
            continue;
        }

        args->cliente_fd = cliente_fd;
        args->estado = estado;

        pthread_t nuevo_thread;

        // Configurar thread como detached para que se ejecute en background
        pthread_attr_t attr;
        pthread_attr_init(&attr);
        pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);

        const int resultado = pthread_create(&nuevo_thread, &attr, manejar_conexion_worker, args);
        pthread_attr_destroy(&attr);

        if (resultado != 0)
        {
            log_error(logger, "Error al crear thread para nueva conexión (errno: %d)", resultado);
            free(args);
            cerrar_socket(cliente_fd, logger);
            continue;
        }

        log_debug(logger, "Nuevo thread creado para manejar conexión de Worker (FD: %d)", cliente_fd);
    }

    log_debug(logger, "## Cerrando Storage...");

    // Cerrar socket servidor
    if (server_fd != -1)
    {
        cerrar_socket(server_fd, logger);
    }

    // Limpiar estado del Storage
    destruir_storage_estado(estado);

    config_destroy(config);
    log_destroy(logger);

    return EXIT_SUCCESS;
}
