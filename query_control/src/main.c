#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <commons/config.h>
#include <commons/log.h>
#include "../../utils/include/conexiones.h"
#include "../include/tipos.h"
#include "../include/serializacion.h"

#define TIPO_CLIENTE "NEW_QUERY_CONTROL"

// argc -> Argument Count
// argv -> Argument Vector (Array de Strings)
int main(int argc, char* argv[]) {
    if (argc < 4) {
        printf("Faltan argumentos!! Estos son: [archivo_config] [archivo_query] [prioridad]");
        return EXIT_FAILURE;
    }

    char* archivo_query = argv[2];
    const char* prioridad_str = argv[3];
    char* endptr;
    // Convertir prioridad a entero y validar. El segundo argumento guarda los errores por caracteres inválidos
    const int prioridad = (int)strtol(prioridad_str, &endptr, 10);
    if (*endptr != '\0') {
        printf("La prioridad debe ser un número entero válido.\n");
        return EXIT_FAILURE;
    }

    if (prioridad < 0) {
        printf("La prioridad debe ser un número entero mayor o igual a 0.\n");
        return EXIT_FAILURE;
    }

    // Leer config
    char config_file[256];
    snprintf(config_file, sizeof(config_file), "configs/%s", argv[1]);

    t_config* config = config_create(config_file);
    char* ip_master = config_get_string_value(config, "IP_MASTER");
    char* puerto_master = config_get_string_value(config, "PUERTO_MASTER");
    char* log_level = config_get_string_value(config, "LOG_LEVEL");

    // Logger
    t_log* logger = log_create("query_control.log", "QUERY_CONTROL", 1,
        log_level_from_string(log_level));

    // Conectar a Master
    const int master_fd = conectar_a_servidor(ip_master, puerto_master, logger);
    if (master_fd == -1) {
        config_destroy(config);
        log_destroy(logger);
        return EXIT_FAILURE;
    }

    // Log obligatorio
    log_info(logger, "## Conexión al Master exitosa. IP: %s, Puerto: %s", ip_master, puerto_master);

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
    t_mensaje_a_master* mensaje = crear_mensaje_a_master(archivo_query, prioridad);
    if (mensaje == NULL) {
        log_error(logger, "Error al crear mensaje a master");
        cerrar_socket(master_fd, logger);
        config_destroy(config);
        log_destroy(logger);
        return EXIT_FAILURE;
    }
    
    bytes_enviados = enviar_mensaje_a_master(master_fd, mensaje, logger);
    if (bytes_enviados == -1) {
        log_error(logger, "Error al enviar mensaje a master");
        free(mensaje);
        cerrar_socket(master_fd, logger);
        config_destroy(config);
        log_destroy(logger);
        return EXIT_FAILURE;
    }
    free(mensaje); // Liberar memoria del mensaje

    // Log obligatorio
    log_info(logger, "## Solicitud de ejecución de Query: %s, prioridad: %d", archivo_query, prioridad);

    // Después de enviar el mensaje al Master, esperar mensajes de respuesta
    char buffer[512];
    ssize_t bytes_recibidos;

    while ((bytes_recibidos = recibir_mensaje(master_fd, buffer, sizeof(buffer), logger)) > 0) {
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
        log_info(logger, "El Master cerró la conexión.");
    } else if (bytes_recibidos < 0) {
        log_error(logger, "Error al recibir datos del Master.");
    }



    // Cerrar
    cerrar_socket(master_fd, logger);
    config_destroy(config);
    log_destroy(logger);

    return EXIT_SUCCESS;
}
