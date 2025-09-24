#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <../../utils/include/conexiones.h>
#include <commons/config.h>
#include <commons/log.h>
#include "../include/build.h"
#include "../include/estados.h"
#include "../include/planificador.h"
#include <pthread.h>
#include "../include/aging.h"

#define BACKLOG 10
#define MAX_BUFFER 1024

// Variable global para manejar las señales sobre el estado del Master
t_master_estado* estado_global = NULL;

void manejar_signal(const int signal) {
    if (estado_global != NULL)
    {
        log_debug(estado_global->logger, "## Señal %d recibida, iniciando shutdown graceful...", signal);
        estado_global->running = 0;

        // Cerrar socket servidor para interrumpir accept() bloqueante
        if (estado_global->server_fd != -1) {
            close(estado_global->server_fd);
            estado_global->server_fd = -1;
        }
    }
}

int main(const int argc, char* argv[]) {
    if (argc < 2) {
        printf("Falta el argumento!! Este es: [archivo_config]\n");
        return EXIT_FAILURE;
    }

    // Leer config
    char config_file[256];
    // Variable global para el algoritmo de planificación
    char algoritmo[32];
    snprintf(config_file, sizeof(config_file), "configs/%s", argv[1]);

    t_config* config = config_create(config_file);
    if (config == NULL) {
        printf("Error al leer archivo de configuración: %s\n", config_file);
        return EXIT_FAILURE;
    }

    const int puerto_escucha = config_get_int_value(config, "PUERTO");
    char* log_level = config_get_string_value(config, "LOG_LEVEL");
    int tiempo_aging = config_get_int_value(config, "TIEMPO_AGING");
    strcpy(algoritmo, config_get_string_value(config, "ALGORITMO_PLANIFICACION"));

    // Logger
    t_log* logger = log_create("master.log", "MASTER", 1, log_level_from_string(log_level));
    if (logger == NULL) {
        printf("Error al crear el logger\n");
        config_destroy(config);
        return EXIT_FAILURE;
    }

    // Socket servidor
    const int server_fd = crear_servidor(puerto_escucha, BACKLOG, logger);
    if (server_fd == -1) {
        config_destroy(config);
        log_destroy(logger);
        return EXIT_FAILURE;
    }

    log_debug(logger, "## Master escuchando en puerto %d", puerto_escucha);


    // Inicializar la cola FIFO de queries
    cola_init();

    // Lanzar hilo de planificación
    pthread_t planificador_thread;
    pthread_create(&planificador_thread, NULL, loop_planificacion, logger);

    // Lanzar hilo de aging solo si corresponde
    if (strcmp(algoritmo, "PRIORIDADES") == 0 && tiempo_aging > 0) {
        intervalo_aging_ms = tiempo_aging;  // variable global
        pthread_t aging_thread;
        pthread_create(&aging_thread, NULL, loop_aging, NULL);
        log_info(logger, "## Aging activado cada %d ms", tiempo_aging);
    } else {
        log_info(logger, "## Aging desactivado");
    }

    // Inicializar estado del Master
    t_master_estado* estado = inicializar_master_estado(server_fd, logger);
    if (estado == NULL) {
        cerrar_socket(server_fd, logger);
        config_destroy(config);
        log_destroy(logger);
        return EXIT_FAILURE;
    }

    //Encolo la query en READY
    cola_push(nueva_query);

    // TODO: Implementar conteo de workers conectados para nivel de multiprocesamiento
    int num_workers = 1; // Placeholder - implementar detección real de workers

    // Configurar manejo de señales para cerrar adecuadamente el Master
    estado_global = estado;
    signal(SIGINT, manejar_signal); // Ctrl+C
    signal(SIGTERM, manejar_signal); // kill

    // TODO: Implementar algoritmo de planificación para seleccionar worker
    // Por ahora simulamos la asignación al worker 1
    //int worker_seleccionado = 1;

    // Asignar worker y cambiar estado a EXEC
    //if (asignar_worker_a_query(nueva_query, worker_seleccionado, logger) == 0) {
    //    log_debug(logger, "## Query ID %d pasa de READY a EXEC - Worker asignado: %d",
    //             nueva_query->id, worker_seleccionado);
    //} else {
    //    log_error(logger, "Error al asignar worker a la query ID %d", nueva_query->id);
    //}

    // Bucle principal para aceptar conexiones de Query Control
    while (estado->running) {
        // Aceptar nueva conexión (bloqueante por la función accept)
        const int cliente_fd = aceptar_conexion(server_fd, logger);
        if (cliente_fd == -1) {
            if (estado->running) {
                log_error(logger, "Error al aceptar conexión de Query Control");
            }
            continue;
        }

        // Crear argumentos para el thread
        t_thread_args* args = malloc(sizeof(t_thread_args));
        if (args == NULL) {
            log_error(logger, "Error al asignar memoria para argumentos del thread");
            cerrar_socket(cliente_fd, logger);
            continue;
        }

        args->cliente_fd = cliente_fd;
        args->estado = estado;

        // Crear thread para manejar esta conexión específica
        pthread_t nuevo_thread;

        // Configurar thread como detached para que se ejecute independientemente
        pthread_attr_t attr;
        pthread_attr_init(&attr);
        pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);

        const int resultado = pthread_create(&nuevo_thread, &attr, manejar_conexion_cliente, args);
        pthread_attr_destroy(&attr);

        if (resultado != 0) {
            log_error(logger, "Error al crear thread para nueva conexión (errno: %d)", resultado);
            free(args);
            cerrar_socket(cliente_fd, logger);
            continue;
        }

        log_debug(logger, "Nuevo thread creado para manejar conexión (FD: %d)", cliente_fd);
    }

    log_debug(logger, "## Cerrando Master...");

    // Cerrar socket servidor
    cerrar_socket(server_fd, logger);
    
    // Limpiar estado del Master
    destruir_master_estado(estado);
    
    config_destroy(config);
    log_destroy(logger);

    return EXIT_SUCCESS;
}
