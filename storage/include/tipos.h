#ifndef LA_VENGANZA_DE_LA_ESPERA_ACTIVA_STORAGE_TIPOS_H
#define LA_VENGANZA_DE_LA_ESPERA_ACTIVA_STORAGE_TIPOS_H

#include <pthread.h>
#include <commons/log.h>
#include <commons/collections/list.h>
#include <commons/bitarray.h>
#include <commons/config.h>

// Forward declarations
typedef struct t_conexion_worker t_conexion_worker;
typedef struct t_mensaje_worker t_mensaje_worker;
typedef struct t_storage_estado t_storage_estado;
typedef struct t_thread_conexion_args t_thread_args;
typedef struct t_filesystem t_filesystem;
typedef struct t_superblock t_superblock;
typedef struct t_file_metadata t_file_metadata;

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

// Estados de los archivos en el FS
typedef enum {
    ESTADO_WORK_IN_PROGRESS,
    ESTADO_COMMITED
} t_file_estado;

// Tipos de errores en las operaciones del Storage
typedef enum {
    NINGUN_ERROR,                      // Sin error
    ERROR_FILE_TAG_INEXISTENTE,         // File:Tag no existe
    ERROR_TAG_INEXISTENTE,              // Tag no existe
    ERROR_FILE_TAG_PREEXISTENTE,        // File:Tag ya existe
    ERROR_ESPACIO_INSUFICIENTE,         // No hay bloques físicos disponibles
    ERROR_ESCRITURA_NO_PERMITIDA,       // Intento de escribir/truncar un File:Tag COMMITED
    ERROR_LECTURA_FUERA_LIMITE,         // Lectura fuera del tamaño del File:Tag
    ERROR_ESCRITURA_FUERA_LIMITE,       // Escritura fuera del tamaño del File:Tag
    ERROR_INTERNO                        // Error interno del sistema
} t_storage_error;

// Estructura para una solicitud de operación del Storage
typedef struct {
    t_storage_operation operacion;
    int query_id;               // ID de la query que solicita la operación
    char tabla_version[64];     // Nombre de tabla:version (ej: "MATERIAS:BASE")
    char parametros[256];       // Parámetros adicionales según la operación
    int posicion;               // Para READ/WRITE (posición en el archivo)
    int longitud;               // Para READ/TRUNCATE (longitud a leer o tamaño)
    char contenido[512];        // Para WRITE (contenido a escribir)
    char tag_destino[64];       // Para TAG (nombre del tag destino)
} t_solicitud_storage;

/* ----------------------- File System ---------------------------------- */
// Estructura del superbloque
struct t_superblock {
    int fs_size;        // Tamaño del FS en bytes
    int block_size;     // Tamaño de bloque en bytes
    int total_blocks;   // Número total de bloques (calculado)
};

// Estructura de metadatos de un archivo
struct t_file_metadata {
    int tamaño;                 // Tamaño del archivo en bytes
    t_file_estado estado;       // Estado del archivo (WORK_IN_PROGRESS o COMMITED)
    t_list* blocks;             // Lista de números de bloques físicos
    char file_name[64];         // Nombre del archivo
    char tag_name[64];          // Nombre del tag
};

// Estructura principal del File System
struct t_filesystem {
    char* mount_path;           // Ruta de montaje del FS
    t_superblock* superblock;   // Información del superbloque

    // Bitmap para manejo de bloques
    t_bitarray* bitmap;         // Bitmap de bloques libres/ocupados
    void* bitmap_mmap;          // Mapeo de memoria del bitmap
    int bitmap_fd;              // File descriptor del bitmap

    // Hash index para deduplicación
    t_config* hash_index;       // Configuración del índice de hashes

    // Paths importantes
    char superblock_path[256];
    char bitmap_path[256];
    char hash_index_path[256];
    char physical_blocks_path[256];
    char files_path[256];

    // Mutex para sincronización
    pthread_mutex_t mutex_bitmap;
    pthread_mutex_t mutex_hash_index;
    pthread_mutex_t mutex_file_system;
};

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
    pthread_mutex_t mutex_file_system; // Mutex para proteger operaciones del FileSystem
    t_log* logger;
    int running;              // Flag para controlar el bucle de aceptación de conexiones
    int worker_count;         // Contador de workers activos

    // File System
    t_filesystem* fs;         // Sistema de archivos del Storage
    int retardo_operacion;    // Retardo en milisegundos para iniciar cada operación
    int retardo_acceso_bloque; // Retardo en ms por cada acceso a bloque físico
};

#endif //LA_VENGANZA_DE_LA_ESPERA_ACTIVA_STORAGE_TIPOS_H