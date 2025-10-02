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

/* ----------------------- Operaciones del Storage ---------------------------------- */
// Enum para las operaciones que puede solicitar un Worker al Storage
typedef enum {
    OP_CREATE,      // CREATE tabla:version
    OP_TRUNCATE,    // TRUNCATE tabla:version tamaño
    OP_WRITE,       // WRITE tabla:version posicion contenido
    OP_FLUSH,       // FLUSH tabla:version
    OP_COMMIT,      // COMMIT tabla:version
    OP_READ,        // READ tabla:version posicion longitud
    OP_TAG,         // TAG tabla:version_origen tabla:version_destino
    OP_DELETE,      // DELETE tabla:version
    OP_END,         // END
    OP_UNKNOWN      // Operación no reconocida
} t_storage_operation;

// Estructura para una solicitud de operación del Storage
typedef struct {
    t_storage_operation operacion;
    char tabla_version[64];     // Nombre de tabla:version (ej: "MATERIAS:BASE")
    char parametros[256];       // Parámetros adicionales según la operación
    int posicion;               // Para READ/WRITE (posición en el archivo)
    int longitud;               // Para READ/TRUNCATE (longitud a leer o tamaño)
    char contenido[512];        // Para WRITE (contenido a escribir)
    char tag_destino[64];       // Para TAG (nombre del tag destino)
} t_solicitud_storage;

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
