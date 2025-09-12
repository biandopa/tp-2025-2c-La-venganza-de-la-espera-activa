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
    //Creará un servidor multihilo y quedará a la espera de las conexiones de los Workers.


    // Leer config
    char config_file[256];
    snprintf(config_file, sizeof(config_file), "configs/%s", argv[1]);

    t_config* config = config_create(config_file);
    const int puerto_escucha = config_get_int_value(config, "PUERTO");
    char* log_level = config_get_string_value(config, "LOG_LEVEL");

    // Logger
    t_log* logger = log_create("storage.log", "STORAGE", 1, log_level_from_string(log_level));

    // Socket servidor
    const int server_fd = crear_servidor(puerto_escucha, BACKLOG, logger);
    if (server_fd == -1) {
        config_destroy(config);
        log_destroy(logger);
        return EXIT_FAILURE;
    }

    
    // Log obligatorio
    log_info(logger, "## Storage escuchando en puerto %d", puerto_escucha);

    //Creará un servidor multihilo y quedará a la espera de las conexiones de los Workers.

    // Aceptar conexión
    const int cliente_fd = aceptar_conexion(server_fd, logger);

    // Recibir mensaje
    char buffer[MAX_BUFFER];
    recibir_mensaje(cliente_fd, buffer, sizeof(buffer), logger);
    int worker_id;
    int worker_activos = 0;
    sscanf(buffer, "{worker_id:}", worker_id);

    worker_activos++;

    // Log obligatorio
    log_info(logger, "##Se conecta el Worker  %d <WORKER_ID> - Cantidad de Workers:  %d<CANTIDAD>",worker_id, worker_activos );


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
