#include "../include/tipos.h"
#include <stdlib.h>
#include <string.h>


t_mensaje_a_master* crear_mensaje_a_master(const char* archivo_query, const int prioridad) {
    t_mensaje_a_master* mensaje = malloc(sizeof(t_mensaje_a_master));
    if (mensaje == NULL) {
        return NULL;
    }

    // Asignar archivo de query
    strncpy(mensaje->archivo_query, archivo_query, sizeof(mensaje->archivo_query) - 1);
    mensaje->archivo_query[sizeof(mensaje->archivo_query) - 1] = '\0'; // Asegurar null-terminación

    // Asignar prioridad
    mensaje->prioridad = prioridad;

    return mensaje;
}
