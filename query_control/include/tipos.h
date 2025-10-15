#ifndef LA_VENGANZA_DE_LA_ESPERA_ACTIVA_TIPOS_H
#define LA_VENGANZA_DE_LA_ESPERA_ACTIVA_TIPOS_H

typedef struct t_mensaje_a_master t_mensaje_a_master;

/* -------------------------- Mensajes ---------------------------------- */

// Estructura para recibir el mensaje de Query Control
struct t_mensaje_a_master {
    char archivo_query[128];
    int prioridad;
};

// Estructura para recibir respuestas del Master
typedef struct {
    char tipo[16];          // "RESULTADO", "END", "ERROR"
    char archivo[128];      // Nombre del archivo (si aplica)
    char contenido[512];    // Contenido o mensaje
} t_respuesta_master;

/**
 * @brief Crea un mensaje para enviar al Master
 * @param archivo_query Nombre del archivo de query
 * @param prioridad Prioridad de la query
 * @return Puntero al mensaje creado
 */
t_mensaje_a_master* crear_mensaje_a_master(const char* archivo_query, int prioridad);

#endif //LA_VENGANZA_DE_LA_ESPERA_ACTIVA_TIPOS_H