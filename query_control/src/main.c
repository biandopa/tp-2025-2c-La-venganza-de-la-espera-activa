#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <netdb.h>
#include <sys/socket.h>
#include <commons/log.h>
#include <commons/config.h>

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
    t_config* config = config_create(argv[1]);
    char* ip_master = config_get_string_value(config, "IP_MASTER");
    char* puerto_master = config_get_string_value(config, "PUERTO_MASTER");
    char* log_level = config_get_string_value(config, "LOG_LEVEL");

    // Logger
    t_log* logger = log_create("query_control.log", "QUERY_CONTROL", 1,
        log_level_from_string(log_level));

    // Conectar a Master
    struct addrinfo hints = {0}, *server_info;
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(ip_master, puerto_master, &hints, &server_info) != 0) {
        log_error(logger, "Error al obtener información del master (getaddrinfo)");
        config_destroy(config);
        log_destroy(logger);
        return EXIT_FAILURE;
    }

    const int master_fd = socket(server_info->ai_family, server_info->ai_socktype, server_info->ai_protocol);
    if (connect(master_fd, server_info->ai_addr, server_info->ai_addrlen) != 0) {
        log_error(logger, "Error al conectar con el master");
        freeaddrinfo(server_info);
        close(master_fd);
        config_destroy(config);
        log_destroy(logger);
        return EXIT_FAILURE;
    }
    freeaddrinfo(server_info);

    log_info(logger, "## Conexión al Master exitosa. IP: %s, Puerto: %s", ip_master, puerto_master);

    // Enviar mensaje
    char mensaje[256];
    snprintf(mensaje, sizeof(mensaje), "{archivo_query:%s, prioridad: %d}", archivo_query, prioridad);
    send(master_fd, mensaje, strlen(mensaje), 0);

    log_info(logger, "## Solicitud de ejecución de Query: %s, prioridad: %d", archivo_query, prioridad);

    // Cerrar
    close(master_fd);
    config_destroy(config);
    log_destroy(logger);

    return EXIT_SUCCESS;
}
