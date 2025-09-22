#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <commons/config.h>
#include <commons/log.h>
#include "../../utils/include/conexiones.h"
#include "../include/serializacion.h"
#include "../include/tipos.h"

#define TIPO_CLIENTE "NEW_WORKER"

int main(const int argc, char* argv[]) {
    if (argc < 3) {
        printf("Faltan argumentos!! Estos son: [archivo_config] [ID Worker]");
        return EXIT_FAILURE;
    }

    const char* worker_id = argv[2];

    // Leer config
    char config_file[256];
    snprintf(config_file, sizeof(config_file), "configs/%s", argv[1]);

    t_config* config = config_create(config_file);
    char* log_level = config_get_string_value(config, "LOG_LEVEL");
    char* ip_master = config_get_string_value(config, "IP_MASTER");
    char* puerto_master = config_get_string_value(config, "PUERTO_MASTER");
    char* ip_storage = config_get_string_value(config, "IP_STORAGE");
    char* puerto_storage = config_get_string_value(config, "PUERTO_STORAGE");

    // Logger
    t_log* logger = log_create("worker.log", "WORKER", 1, log_level_from_string(log_level));

    /*Al momento de iniciar el Worker, 
    el mismo deberá conectarse al módulo Storage 
    y una vez realizada la conexión deberá conectarse al módulo Master indicando su ID a fin de que el Master pueda identificarlo.
    */

    // Conectar a Storage
    const int storage_fd = conectar_a_servidor(ip_storage, puerto_storage, logger);
    if (storage_fd == -1) {
        config_destroy(config);
        log_destroy(logger);
        return EXIT_FAILURE;
    }

    // Log obligatorio
    log_debug(logger, "## Conexión al Storage exitosa. IP: %s, Puerto: %s", ip_storage, puerto_storage);

    // Enviar mensaje
    char mensaje[256];
    snprintf(mensaje, sizeof(mensaje), "{worker_id:%s}", worker_id);
    enviar_mensaje(storage_fd, mensaje, logger);

    // VER!!!

    char buffer[512];
    ssize_t bytes_recibidos;

    while ((bytes_recibidos = recibir_mensaje(storage_fd, buffer, sizeof(buffer), logger)) > 0) {
        log_debug(logger, "Mensaje recibido del Master: %s", buffer);

        // Si el mensaje indica finalización, salir del bucle
        if (strstr(buffer, "END") != NULL) {
            // Log obligatorio
            // TODO: Ver qué es el motivo ???
            log_info(logger, "## Query Finalizada - %s", buffer);
            break;
        }

        char archivo_recibido[128];
        char contenido[512];
        sscanf(buffer, "{\"archivo\":\"%127[^\"]\", \"contenido\":\"%511[^\"]\"}", archivo_recibido, contenido);

        // Log obligatorio
        log_info(logger, "## Lectura realizada: Archivo %s, contenido: %s", archivo_recibido, contenido);
    }

    if (bytes_recibidos == 0) {
        log_info(logger, "El Storage cerró la conexión.");
    } else if (bytes_recibidos < 0) {
        log_error(logger, "Error al recibir datos del Storage.");
    }


    //HACER CONEXION A MASTER CUANDO RECIBA 
    //CONFIRMACION DE STORAGE

    // Conectar a Master
    const int master_fd = conectar_a_servidor(ip_master, puerto_master, logger);
    if (master_fd == -1) {
        config_destroy(config);
        log_destroy(logger);
        return EXIT_FAILURE;
    }

    // Enviar tipo de cliente para que Master lo identifique
    const char* tipo_cliente = TIPO_CLIENTE;
    ssize_t bytes_enviados = enviar_tipo_cliente(master_fd, tipo_cliente, logger);
    if (bytes_enviados == -1) {
        log_error(logger, "Error al enviar tipo de cliente");
        cerrar_socket(master_fd, logger);
        config_destroy(config);
        log_destroy(logger);
        return EXIT_FAILURE;
    }

    // Enviar datos del query directamente (sin esperar ACK)
    log_debug(logger, "Enviando datos del query al Master...");

    // Enviar mensaje con los datos del query
    t_mensaje_a_master* mensaje_a_master = crear_mensaje_a_master(worker_id);
    if (mensaje_a_master == NULL) {
        log_error(logger, "Error al crear mensaje a master");
        cerrar_socket(master_fd, logger);
        config_destroy(config);
        log_destroy(logger);
        return EXIT_FAILURE;
    }

    bytes_enviados = enviar_mensaje_a_master(master_fd, mensaje_a_master, logger);
    if (bytes_enviados == -1) {
        log_error(logger, "Error al enviar mensaje a master");
        free(mensaje_a_master);
        cerrar_socket(master_fd, logger);
        config_destroy(config);
        log_destroy(logger);
        return EXIT_FAILURE;
    }
    free(mensaje_a_master); // Liberar memoria del mensaje

    char buffer_master[512];
    ssize_t bytes_recibidos_master;

    while ((bytes_recibidos_master = recibir_mensaje(master_fd, buffer_master, sizeof(buffer_master), logger)) > 0) {
        log_debug(logger, "Mensaje recibido del Master: %s", buffer_master);

        // Si el mensaje indica finalización, salir del bucle
        if (strstr(buffer_master, "END") != NULL) {
            // Log obligatorio
            // TODO: Ver qué es el motivo ???
            log_info(logger, "## Query Finalizada - %s", buffer_master);
            break;
        }

        char archivo_recibido[128];
        char contenido[512];
        sscanf(buffer_master, "{\"archivo\":\"%127[^\"]\", \"contenido\":\"%511[^\"]\"}", archivo_recibido, contenido);

        // Log obligatorio
        log_info(logger, "## Lectura realizada: Archivo %s, contenido: %s", archivo_recibido, contenido);
    }

    if (bytes_recibidos_master == 0) {
        log_info(logger, "El Master cerró la conexión.");
    } else if (bytes_recibidos_master < 0) {
        log_error(logger, "Error al recibir datos del Master.");
    }



    // Cerrar Socket de Storage
    cerrar_socket(storage_fd, logger);
    // Cerrar Socket de master
    cerrar_socket(master_fd, logger);
    // Cerrar General
    config_destroy(config);
    log_destroy(logger);

    return EXIT_SUCCESS;
}

