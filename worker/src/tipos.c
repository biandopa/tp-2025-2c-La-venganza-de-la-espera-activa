#include "../include/tipos.h"
#include <stdlib.h>
#include <string.h>


t_mensaje_a_master* crear_mensaje_a_master(const char* worker_id) {
    t_mensaje_a_master* mensaje = malloc(sizeof(t_mensaje_a_master));
    if (mensaje == NULL) {
        return NULL;
    }

    // Asignar archivo de query
    strncpy(mensaje->worker_id, worker_id, sizeof(mensaje->worker_id) - 1);
    mensaje->worker_id[sizeof(mensaje->worker_id) - 1] = '\0'; // Asegurar null-terminación

    return mensaje;
}
