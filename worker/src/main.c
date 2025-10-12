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

int main(const int argc, char* argv[]) {
    if (argc < 3) {
        printf("Faltan argumentos!! Estos son: [archivo_config] [ID Worker]\n");
        return EXIT_FAILURE;
    }

    const char* worker_id = argv[2];

    // Leer config
    char config_file[256];
    snprintf(config_file, sizeof(config_file), "configs/%s", argv[1]);

    t_config* config = config_create(config_file);
    if (config == NULL) {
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
    const int tam_pagina = config_get_int_value(config, "TAM_PAGINA");
    const int retardo_memoria = config_get_int_value(config, "RETARDO_MEMORIA");

    // Logger
    t_log* logger = log_create("worker.log", "WORKER", 1, log_level_from_string(log_level));
    if (logger == NULL) {
        printf("Error al crear el logger\n");
        config_destroy(config);
        return EXIT_FAILURE;
    }

    // Inicializar estado del Worker
    t_worker_estado* estado = inicializar_worker_estado(logger, worker_id, tam_memoria, tam_pagina, path_queries, retardo_memoria);
    if (estado == NULL) {
        log_error(logger, "Error al inicializar estado del Worker");
        config_destroy(config);
        log_destroy(logger);
        return EXIT_FAILURE;
    }

    log_debug(logger, "## Worker %s iniciado - Memoria: %d bytes, Página: %d bytes", worker_id, tam_memoria, tam_pagina);

    // Conectar al Storage
    estado->conexion_storage = conectar_a_storage(ip_storage, puerto_storage, worker_id, logger);
    if (estado->conexion_storage == NULL) {
        log_error(logger, "Error al conectar al Storage");
        destruir_worker_estado(estado);
        config_destroy(config);
        log_destroy(logger);
        return EXIT_FAILURE;
    }

    // Conectar al Master
    estado->conexion_master = conectar_a_master(ip_master, puerto_master, worker_id, logger);
    if (estado->conexion_master == NULL) {
        log_error(logger, "Error al conectar al Master");
        cerrar_conexion_storage(estado->conexion_storage, logger);
        destruir_worker_estado(estado);
        config_destroy(config);
        log_destroy(logger);
        return EXIT_FAILURE;
    }

    // Bucle principal para recibir y ejecutar queries del Master
    while (estado->running) {
        // Recibir mensaje del Master con información de la query
        t_mensaje_a_master mensaje_recibido;
        const int resultado = recibir_mensaje_de_master(estado->conexion_master->master_fd, &mensaje_recibido, logger);
        
        if (resultado == -2) {
            log_info(logger, "Master cerró la conexión");
            break;
        }
        if (resultado == -1) {
            log_error(logger, "Error al recibir mensaje del Master");
            break;
        }

        // Parsear mensaje del Master (formato: "QUERY|ID|PC|PATH")
        char* token = strtok(mensaje_recibido.worker_id, "|");
        if (token == NULL || strcmp(token, "QUERY") != 0) {
            log_error(logger, "Formato de mensaje inválido del Master");
            continue;
        }

        token = strtok(NULL, "|");
        const int query_id = atoi(token);
        
        token = strtok(NULL, "|");
        const int pc = atoi(token);
        
        token = strtok(NULL, "|");
        char path_query[256];
        snprintf(path_query, sizeof(path_query), "%s/%s", path_queries, token);

        // Ejecutar la query
        if (ejecutar_query(estado, query_id, pc, path_query) != 0) {
            log_error(logger, "Error al ejecutar query %d", query_id);
        }

        // Enviar confirmación de finalización al Master
        t_mensaje_a_master mensaje_fin;
        snprintf(mensaje_fin.worker_id, sizeof(mensaje_fin.worker_id), "END|%d", query_id);
        
        if (enviar_mensaje_a_master(estado->conexion_master->master_fd, &mensaje_fin, logger) != 0) {
            log_error(logger, "Error al enviar confirmación de finalización al Master");
        }
    }

    log_debug(logger, "## Worker %s finalizando...", worker_id);

    // Cerrar conexiones
    if (estado->conexion_storage != NULL) {
        cerrar_conexion_storage(estado->conexion_storage, logger);
    }
    
    if (estado->conexion_master != NULL) {
        cerrar_conexion_master(estado->conexion_master, logger);
    }

    // Limpiar recursos
    destruir_worker_estado(estado);
    config_destroy(config);
    log_destroy(logger);

    return EXIT_SUCCESS;
}

