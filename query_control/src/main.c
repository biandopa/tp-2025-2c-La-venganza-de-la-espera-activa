#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <commons/config.h>
#include <commons/log.h>
#include "../../utils/include/conexiones.h"
#include "../include/serializacion.h"
#include "../include/tipos.h"

// Variables globales para el manejo de señales
static int master_fd_global = -1;
static volatile sig_atomic_t signal_recibida = 0;

/**
 * @brief Manejador de señales SIGINT y SIGTERM para cerrar limpiamente
 * @param signal Número de señal recibida
 */
void manejar_signal_query_control(int signal)
{
    signal_recibida = 1;

    // Cerrar la conexión con el Master
    // El Master detectará la desconexión y limpiará los recursos
    if (master_fd_global != -1)
    {
        // Cerrar el socket - el Master detectará la desconexión
        close(master_fd_global);
        master_fd_global = -1;
    }

    exit(EXIT_SUCCESS);
}

// argc -> Argument Count
// argv -> Argument Vector (Array de Strings)
int main(int argc, char* argv[])
{
    if (argc < 4)
    {
        printf("Faltan argumentos!! Estos son: [archivo_config] [archivo_query] [prioridad]");
        return EXIT_FAILURE;
    }

    char* archivo_query = argv[2];
    const char* prioridad_str = argv[3];
    char* endptr;
    // Convertir prioridad a entero y validar. El segundo argumento guarda los errores por caracteres inválidos
    const int prioridad = (int)strtol(prioridad_str, &endptr, 10);
    if (*endptr != '\0')
    {
        printf("La prioridad debe ser un número entero válido.\n");
        return EXIT_FAILURE;
    }

    if (prioridad < 0)
    {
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
    char logger_filename[256];
    snprintf(logger_filename, sizeof(logger_filename), "query_control-%s-%s.log", argv[1], archivo_query);
    t_log* logger = log_create(logger_filename, "QUERY_CONTROL", 1,
                               log_level_from_string(log_level));


    // Configurar manejadores de señales
    signal(SIGINT, manejar_signal_query_control); // Ctrl+C
    signal(SIGTERM, manejar_signal_query_control); // kill

    // Conectar a Master
    const int master_fd = conectar_a_servidor(ip_master, puerto_master, logger);
    if (master_fd == -1)
    {
        config_destroy(config);
        log_destroy(logger);
        return EXIT_FAILURE;
    }

    // Asignar master_fd global para el manejador de señales
    master_fd_global = master_fd;

    // Log obligatorio
    log_info(logger, "## Conexión al Master exitosa. IP: %s, Puerto: %s", ip_master, puerto_master);

    // Enviar tipo de cliente para que Master lo identifique
    if (enviar_tipo_cliente(master_fd, NEW_QUERY_CONTROL, logger) != 0)
    {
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
    if (mensaje == NULL)
    {
        log_error(logger, "Error al crear mensaje a master");
        cerrar_socket(master_fd, logger);
        config_destroy(config);
        log_destroy(logger);
        return EXIT_FAILURE;
    }

    ssize_t bytes_enviados = enviar_mensaje_a_master(master_fd, mensaje, logger);
    if (bytes_enviados == -1)
    {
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
    t_respuesta_master* respuesta;

    while ((respuesta = recibir_respuesta_de_master(master_fd, logger)) != NULL)
    {
        log_debug(logger, "Respuesta recibida del Master - Tipo: %s", respuesta->tipo);

        // Si el mensaje indica finalización, salir del bucle
        if (strcmp(respuesta->tipo, "END") == 0)
        {
            // Log obligatorio
            log_info(logger, "## Query Finalizada - %s", respuesta->contenido);
            free(respuesta);
            break;
        }

        // Si es un mensaje de error
        if (strcmp(respuesta->tipo, "ERROR") == 0)
        {
            // Log obligatorio
            log_info(logger, "## Query Finalizada - DESCONEXIÓN DE WORKER");
            free(respuesta);
            break;
        }

        // Si es un resultado de lectura
        if (strcmp(respuesta->tipo, "RESULTADO") == 0)
        {
            // Log obligatorio
            log_info(logger, "## Lectura realizada: File %s, contenido: %s",
                     respuesta->archivo, respuesta->contenido);
        }

        free(respuesta);
    }

    if (respuesta == NULL)
    {
        log_info(logger, "Error al recibir respuestas del Master o conexión cerrada.");
    }

    // Limpiar variables globales antes de cerrar
    master_fd_global = -1;

    // Cerrar
    cerrar_socket(master_fd, logger);
    config_destroy(config);
    log_destroy(logger);

    return EXIT_SUCCESS;
}
