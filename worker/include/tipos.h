#ifndef LA_VENGANZA_DE_LA_ESPERA_ACTIVA_WORKER_TIPOS_H
#define LA_VENGANZA_DE_LA_ESPERA_ACTIVA_WORKER_TIPOS_H

#include <commons/log.h>
#include <commons/collections/dictionary.h>
#include <commons/collections/list.h>

// Forward declarations
typedef struct t_mensaje_worker_id t_mensaje_worker_id;
typedef struct t_mensaje_de_master t_mensaje_de_master;
typedef struct t_worker_estado t_worker_estado;
typedef struct t_conexion_storage t_conexion_storage;
typedef struct t_conexion_master t_conexion_master;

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
};

/* -------------------------- Conexiones ---------------------------------- */

// Estructura para gestionar la conexión con Storage
struct t_conexion_storage {
    int storage_fd;
    char worker_id[16];
    int activa;              // 1 si la conexión está activa, 0 si se cerró
};

// Estructura para gestionar la conexión con Master
struct t_conexion_master {
    int master_fd;
    char worker_id[16];
    int activa;              // 1 si la conexión está activa, 0 si se cerró
};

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
    void* memoria_interna;   // t_memoria_interna* (void* para evitar dependencias circulares)
    
    // Configuración
    int tam_memoria;
    int tam_pagina;
    char path_queries[256];
    int retardo_memoria; // en milisegundos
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
} t_memoria_interna;

typedef struct {
    int numero_pagina;    // número de página lógica (dentro del archivo)
    int bloque;           // número de marco (posición en memoria física)
} t_entrada_pagina;

/**
 * @brief Crea un mensaje para enviar al Master
 * @param worker_id ID del worker
 * @return Puntero al mensaje creado
 */
t_mensaje_worker_id* crear_mensaje_a_master(const char* worker_id);

#endif //LA_VENGANZA_DE_LA_ESPERA_ACTIVA_WORKER_TIPOS_H