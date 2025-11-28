#ifndef LA_VENGANZA_DE_LA_ESPERA_ACTIVA_TIPOS_H
#define LA_VENGANZA_DE_LA_ESPERA_ACTIVA_TIPOS_H

#include <pthread.h>
#include <commons/log.h>
#include <commons/collections/list.h>

// Definición de estados
#define ESTADO_READY "READY"
#define ESTADO_EXEC "EXEC"
#define ESTADO_EXIT "EXIT"

// Forward declarations
typedef struct t_query t_query;
typedef struct t_conexion_query_control t_conexion_query_control;
typedef struct t_mensaje_a_master t_mensaje_a_master;
typedef struct t_conexion_worker t_conexion_worker;
typedef struct t_mensaje_worker t_mensaje_worker;
typedef struct t_master_estado t_master_estado;
typedef struct t_thread_conexion_args t_thread_args;

// Estructura para recibir el ID del worker (debe coincidir con la del worker)
typedef struct
{
    char worker_id[10];
} t_mensaje_worker_id;

/* ----------------------- Queries ---------------------------------- */
// Estructura para representar una query
struct t_query
{
    int id;
    char* archivo_query;
    int prioridad;
    char* estado;
    int worker_asignado; // -1 si no tiene worker asignado
    int cliente_fd; // File descriptor de la conexión del Query Control
    int pc; // Program Counter - posición donde debe continuar la ejecución
    pthread_mutex_t mutex_finalizacion; // Mutex para sincronización de finalización
    pthread_cond_t cond_finalizacion; // Variable de condición para notificar finalización
    int finalizada; // Flag para indicar si la query finalizó (1) o no (0)
    pthread_t monitor_thread_id; // Thread ID del monitor de conexión
    int monitor_thread_creado; // Flag para saber si el monitor thread fue creado (1) o no (0)
    long ultimo_aging_ms;      // timestamp del último aging para esta query
    int aging_activo;          // 1 mientras el hilo de aging de esta query siga vivo
    pthread_t aging_thread_id; // ID del hilo de aging de la query
    int aging_thread_creado;   // flag para saber si hay que hacer join del thread de aging
};

/* ----------------------- Conexiones ---------------------------------- */
// Estructura para gestionar una conexión de Query Control
struct t_conexion_query_control
{
    int cliente_fd;
    pthread_t thread_id;
    t_query* query_actual;
    int activa; // 1 si la conexión está activa, 0 si se cerró
};

// Estructura para gestionar una conexión de Worker
struct t_conexion_worker
{
    int cliente_fd;
    pthread_t thread_id;
    char worker_id[16]; // ID del worker conectado
    t_query* query_asignada; // Query actualmente ejecutándose en este worker (NULL si está libre)
    int activa; // 1 si la conexión está activa, 0 si se cerró
};

// Estructura para pasar argumentos al thread monitor
typedef struct
{
    t_conexion_query_control* conexion;
    t_query* query;
    t_master_estado* estado;
} t_monitor_args;

/* -------------------------- Mensajes ---------------------------------- */

// Estructura para recibir el mensaje de Query Control
struct t_mensaje_a_master
{
    char archivo_query[128];
    int prioridad;
};


// Estructura para recibir el mensaje de Worker
struct t_mensaje_worker
{
    int id_query;
    int pc; // Program Counter enviado por el Worker
    char estado[16];
    char resultado[256];
};

// Estructura para enviar mensajes del Master a los Workers
typedef struct
{
    char worker_id[10];
    int query_id;
    int pc;
    char path_query[256];
    int es_desalojo; // 1 si es desalojo, 0 si es asignación normal
} t_mensaje_a_worker;

// Estructura para enviar respuestas del Master al Query Control
typedef struct
{
    char tipo[16]; // "RESULTADO", "END", "ERROR"
    char archivo[128]; // Nombre del archivo (si aplica)
    char contenido[512]; // Contenido o mensaje
} t_respuesta_master;

/* -------------------------- Estado Global de Master ---------------------------- */

// Estructura para pasar argumentos seguros a threads de conexión
struct t_thread_conexion_args
{
    int cliente_fd;
    t_master_estado* estado;
};

typedef struct
{
    t_conexion_worker* conexion;
    t_master_estado* estado;
} t_worker_thread_args;

// Estructura global para gestionar el estado del Master
struct t_master_estado
{
    int server_fd;
    t_list* conexiones_activas_query; // Lista de t_conexion_query_control*
    t_list* conexiones_activas_worker; // Lista de t_conexion_worker*
    pthread_mutex_t mutex_conexiones_query; // Mutex para proteger acceso a la lista de conexiones de Query Control
    pthread_mutex_t mutex_conexiones_worker; // Mutex para proteger acceso a la lista de conexiones de Workers
    pthread_mutex_t mutex_logger; // Mutex para proteger acceso al logger
    t_log* logger;
    int running; // Flag para controlar el bucle de aceptación de conexiones
};

#endif //LA_VENGANZA_DE_LA_ESPERA_ACTIVA_TIPOS_H
