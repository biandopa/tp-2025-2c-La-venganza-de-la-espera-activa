#ifndef LA_VENGANZA_DE_LA_ESPERA_ACTIVA_TIPOS_H
#define LA_VENGANZA_DE_LA_ESPERA_ACTIVA_TIPOS_H

typedef struct t_mensaje_a_master t_mensaje_a_master;

/* -------------------------- Mensajes ---------------------------------- */

// Estructura para recibir el mensaje de Query Control
struct t_mensaje_a_master {
    char worker_id[10];
};

/**
 * @brief Crea un mensaje para enviar al Master
 * @param worker_id ID del worker
 * @return Puntero al mensaje creado
 */
t_mensaje_a_master* crear_mensaje_a_master(const char* worker_id);

#endif //LA_VENGANZA_DE_LA_ESPERA_ACTIVA_TIPOS_H