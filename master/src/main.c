#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <netdb.h>
#include <string.h>
#include <sys/socket.h>
#include <commons/log.h>
#include <commons/config.h>
#include <utils/conexiones.h>

#define BACKLOG 10
#define MAX_BUFFER 1024

int main(int argc, char* argv[]) {
    if (argc < 1) {
        printf("Falta el argumento!! Este es: [archivo_config]");
        return EXIT_FAILURE;
    }

    // Leer config
    char config_file[256];
    snprintf(config_file, sizeof(config_file), "configs/%s", argv[1]);

    t_config* config = config_create(config_file);
    const int puerto_escucha = config_get_int_value(config, "PUERTO");
    char* log_level = config_get_string_value(config, "LOG_LEVEL");

    // Logger
    t_log* logger = log_create("master.log", "MASTER", 1, log_level_from_string(log_level));

    // Socket servidor
    const int server_fd = crear_servidor(puerto_escucha, BACKLOG, logger);
    if (server_fd == -1) {
        config_destroy(config);
        log_destroy(logger);
        return EXIT_FAILURE;
    }
    
    // Log obligatorio
    log_info(logger, "## Master escuchando en puerto %d", puerto_escucha);

    // Aceptar conexión
    const int cliente_fd = aceptar_conexion(server_fd, logger);

    // Recibir mensaje
    char buffer[MAX_BUFFER];
    const ssize_t bytes = recibir_mensaje(cliente_fd, buffer, sizeof(buffer), logger);
    char archivo_query[128];
    char prioridad[64];
    sscanf(buffer, "{archivo_query:%127[^,], prioridad: %63[^}]}", archivo_query, prioridad);

    // TODO: Poner bien el tema del ID y el nivel de multiprocesamiento
    // Log obligatorio
    log_info(logger, "## Se conecta un Query Control para ejecutar la Query %s con prioridad %s - "
                     "Id asignado: %s. Nivel multiprocesamiento %s", archivo_query, prioridad, "0",
                     "inserte la cantidad de workers");

    // Probamos mandar el archivo de query y el contenido a Query Control
    char* contenido_query = "SELECT * FROM tabla WHERE campo = 'valor';"; // Simulamos el contenido
    char mensaje_envio[512];
    snprintf(mensaje_envio, sizeof(mensaje_envio), "{\"archivo\":\"%s\", \"contenido\":\"%s\"}",
             archivo_query, contenido_query);
    enviar_mensaje(cliente_fd, mensaje_envio, logger);

    // Log de test
    log_debug(logger, "## Enviando al Query Control el archivo %s con contenido: %s", archivo_query,
             contenido_query);


    // Probamos mandar el "END" para que finalice
    const char* mensaje_end = "END";
    enviar_mensaje(cliente_fd, mensaje_end, logger);
    log_debug(logger, "## Enviando al Query Control el mensaje de finalización: %s", mensaje_end);


    // Cerrar
    cerrar_socket(cliente_fd, logger);
    cerrar_socket(server_fd, logger);
    config_destroy(config);
    log_destroy(logger);

    return EXIT_SUCCESS;
}
