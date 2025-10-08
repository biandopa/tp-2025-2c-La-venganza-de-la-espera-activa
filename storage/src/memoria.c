#include <stdio.h>
#include <string.h>
#include <commons/log.h>
#include <utils/conexiones.h>

#define MAX_BUFFER 1024

void atender_worker_mock(int cliente_fd, t_log* logger) {
    char buffer[MAX_BUFFER];
    ssize_t bytes_recibidos;

    while ((bytes_recibidos = recibir_mensaje(cliente_fd, buffer, sizeof(buffer) - 1, logger)) > 0) {
        buffer[bytes_recibidos] = '\0';

        log_debug(logger, "## Storage Mock recibió instrucción: %s", buffer);
        printf("STORAGE MOCK: Ejecuté la instrucción: %s\n", buffer);

        if (strncmp(buffer, "END", 3) == 0) {
            log_debug(logger, "## Storage Mock recibió END, cerrando conexión con Worker.");
            break;
        }
    }
}