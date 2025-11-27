#ifndef LA_VENGANZA_DE_LA_ESPERA_ACTIVA_WORKER_TIPOS_H
#define LA_VENGANZA_DE_LA_ESPERA_ACTIVA_WORKER_TIPOS_H

#include <pthread.h>
#include <commons/log.h>
#include <commons/collections/dictionary.h>
#include <commons/collections/list.h>

// Forward declarations
typedef struct t_mensaje_worker_id t_mensaje_worker_id;
typedef struct t_mensaje_de_master t_mensaje_de_master;
typedef struct t_worker_estado t_worker_estado;
typedef struct t_conexion_storage t_conexion_storage;
typedef struct t_conexion_master t_conexion_master;

/* -------------------------- Query Worker ---------------------------------- */
typedef struct {
    int pid;
    char* archivo_query;
    int pc;
    int interrumpida;           // Flag: 1 si recibió desalojo, 0 si continúa normal
    pthread_mutex_t mutex_interrupcion; // Mutex para proteger acceso al flag
} t_query_worker;

/* -------------------------- Mensajes ---------------------------------- */

// Estructura para enviar el mensaje con su ID
struct t_mensaje_worker_id {
    char worker_id[10];
};

struct t_mensaje_de_master {
    char worker_id[10];
    int query_id;
    int pc;
    char path_query[256];
    int es_desalojo; // 1 si es desalojo, 0 si es asignación normal
};

// Estructura para enviar resultado al Master después de ejecutar una query
typedef struct {
    int query_id;
    int pc;
    char estado[16];       // "OK", "ERROR", "INTERRUPTED"
    char resultado[256];   // Mensaje de resultado o error
} t_mensaje_resultado_worker;

/* -------------------------- Conexiones ---------------------------------- */

// Estructura para gestionar la conexión con Storage
struct t_conexion_storage {
    int storage_fd;
    char worker_id[16];
    int activa;              // 1 si la conexión está activa, 0 si se cerró
    int block_size;          // Tamaño de bloque recibido del Storage durante handshake
};

// Estructura para gestionar la conexión con Master
struct t_conexion_master {
    int master_fd;
    char worker_id[16];
    int activa;              // 1 si la conexión está activa, 0 si se cerró
};

/* -------------------------- Memoria Interna con Paginación ---------------------------- */

typedef struct {
    char* file_tag;       // Ej: "archivo1:etiquetaA"
    t_list* paginas;      // Lista de t_entrada_pagina*
} t_tabla_paginas;

typedef struct {
    void* memoria;  //
    int cant_paginas_libres;  // Cantidad total de páginas libres
    bool* bitmap_libres;
    t_dictionary* tabla_de_paginas;
    int tam_pagina;

    int tamanio_memoria;
    char* algoritmo;            //algoritmo de ordenamiento
    t_list* paginasOrdenadas;   // Lista de t_entrada_pagina*
    int puntero_clock;          // posición actual del puntero del reloj
} t_memoria_interna;

typedef struct {
    int numero_pagina;    // número de página lógica (dentro del archivo)
    int bloque;           // número de marco (posición en memoria física)
    bool bit_modificado;   // 0  no modificado // 1 modificado
    bool bit_uso;          // 0  no modificado // 1 modificado
    char* file_tag;        // file:tag al que pertenece esta página (ej: "archivo:etiqueta")
} t_entrada_pagina;


/* -------------------------- Thread Listener ---------------------------- */

// Estructura para pasar argumentos al thread listener de desalojos
typedef struct {
    t_conexion_master* conexion;
    t_query_worker* query_actual;
    t_log* logger;
    t_worker_estado* estado;  // Estado del worker para ejecutar FLUSHs
} t_listener_args;

/* -------------------------- Estado Global del Worker ---------------------------- */

// Estructura global para gestionar el estado del Worker
struct t_worker_estado {
    char worker_id[16];      // ID del worker
    t_log* logger;           // Logger del worker
    int running;             // Flag para controlar el bucle principal

    // Conexiones
    t_conexion_storage* conexion_storage;
    t_conexion_master* conexion_master;

    // Memoria interna
    t_memoria_interna* memoria_interna;

    // Configuración
    int tam_memoria;
    int tam_pagina;
    char path_queries[256];
    int retardo_memoria; // en milisegundos

    // Error handling
    char ultimo_error[256];  // Último mensaje de error del Storage

    // Thread management
    pthread_t listener_thread_id;  // ID del thread listener de desalojos
    int listener_thread_activo;    // Flag: 1 si hay thread activo, 0 si no

    // Mensaje pendiente recibido por el listener (para coordinar con el hilo principal)
    int hay_mensaje_pendiente;          // 1 si hay un mensaje pendiente por procesar en el hilo principal
    t_mensaje_de_master mensaje_pendiente; // Copia del último mensaje recibido por el listener
};

#endif //LA_VENGANZA_DE_LA_ESPERA_ACTIVA_WORKER_TIPOS_H