#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <netdb.h>
#include <string.h>
#include <sys/socket.h>
#include <commons/log.h>
#include <commons/config.h>

#define BACKLOG 10
#define MAX_BUFFER 1024

int main(int argc, char* argv[]) {
    if (argc < 1) {
        printf("Falta el argumento!! Este es: [archivo_config]");
        return EXIT_FAILURE;
    }

    // Leer config
    /*archivo_config = argv[1];
    if archivo_config == NULL {
        printf("No se pudo leer el archivo de configuración. Saliendo del programa.");
        return EXIT_FAILURE;
    }*/

    t_config* config = config_create(argv[1]);
    int puerto_escucha = config_get_int_value(config, "PUERTO");
    char* log_level = config_get_string_value(config, "LOG_LEVEL");

    // Logger
    t_log* logger = log_create("master.log", "MASTER", 1, log_level_from_string(log_level));

    // Socket servidor
    const int server_fd = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in server_addr;
    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = INADDR_ANY;
    server_addr.sin_port = htons(puerto_escucha);

    const int err = bind(server_fd, (struct sockaddr*) &server_addr, sizeof(server_addr));
    if (err == -1) {
        log_error(logger, "No se pudo bindear el socket");
        return EXIT_FAILURE;
    }

    listen(server_fd, BACKLOG);
    // Log obligatorio
    log_info(logger, "## Master escuchando en puerto %d", puerto_escucha);

    // Aceptar conexión
    struct sockaddr_in cliente_addr;
    socklen_t addr_size = sizeof(cliente_addr);
    const int cliente_fd = accept(server_fd, (struct sockaddr*) &cliente_addr, &addr_size);

    // Recibir mensaje
    char buffer[MAX_BUFFER];
    const ssize_t bytes = recv(cliente_fd, buffer, sizeof(buffer) - 1, 0);
    buffer[bytes] = '\0';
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
    send(cliente_fd, mensaje_envio, strlen(mensaje_envio), 0);

    // Log de test
    log_debug(logger, "## Enviando al Query Control el archivo %s con contenido: %s", archivo_query,
             contenido_query);


    // Probamos mandar el "END" para que finalice
    const char* mensaje_end = "END";
    send(cliente_fd, mensaje_end, strlen(mensaje_end), 0);
    log_debug(logger, "## Enviando al Query Control el mensaje de finalización: %s", mensaje_end);


    // Cerrar
    close(cliente_fd);
    close(server_fd);
    config_destroy(config);
    log_destroy(logger);

    return EXIT_SUCCESS;
}
