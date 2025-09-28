#ifndef LA_VENGANZA_DE_LA_ESPERA_ACTIVA_STORAGE_TIPOS_H
#define LA_VENGANZA_DE_LA_ESPERA_ACTIVA_STORAGE_TIPOS_H

#include <pthread.h>
#include <commons/log.h>
#include <commons/collections/list.h>

// Forward declarations
typedef struct t_conexion_worker t_conexion_worker;
typedef struct t_mensaje_worker t_mensaje_worker;
typedef struct t_storage_estado t_storage_estado;
typedef struct t_thread_conexion_args t_thread_args;

/* ----------------------- Conexiones ---------------------------------- */
// Estructura para gestionar una conexión de Worker
struct t_conexion_worker {
    int cliente_fd;
    pthread_t thread_id;
    char worker_id[16];       // ID del worker que se conecta
    int activa;              // 1 si la conexión está activa, 0 si se cerró
};

/* -------------------------- Mensajes ---------------------------------- */
// Estructura para recibir el mensaje de Worker
struct t_mensaje_worker {
    char worker_id[16];
    char contenido[256];
};

/* -------------------------- Estado Global de Storage ---------------------------- */

// Estructura para pasar argumentos seguros a threads de conexión
struct t_thread_conexion_args {
    int cliente_fd;
    t_storage_estado* estado;
};

// Estructura global para gestionar el estado del Storage
struct t_storage_estado {
    int server_fd;
    t_list* conexiones_activas_worker; // Lista de t_conexion_worker*
    pthread_mutex_t mutex_conexiones_worker; // Mutex para proteger acceso a la lista de conexiones de Workers
    pthread_mutex_t mutex_logger;    // Mutex para proteger acceso al logger
    t_log* logger;
    int running;              // Flag para controlar el bucle de aceptación de conexiones
    int worker_count;         // Contador de workers activos
};

#endif //LA_VENGANZA_DE_LA_ESPERA_ACTIVA_STORAGE_TIPOS_H
