#ifndef LA_VENGANZA_DE_LA_ESPERA_ACTIVA_STORAGE_OPERACIONES_H
#define LA_VENGANZA_DE_LA_ESPERA_ACTIVA_STORAGE_OPERACIONES_H

#include "tipos.h"


// Estructura mock para la respuesta de creación de archivo
typedef struct {
    char nombre_archivo[128];
    char tag_inicial[64];
    char estado[32]; // Ej: "WORK_IN_PROGRESS"
    int bloques_asignados; // Siempre 0 en la creación
} t_creacion_file;

// Estructura mock para la respuesta de truncado de archivo
typedef struct {
    char nombre_archivo[128];
    char tag[64];
    int nuevo_tamanio;
    int bloques_asignados;
    int bloques_liberados;
    int exito; // 1 si fue exitoso, 0 si hubo error
} t_truncado_file;

// Estructura mock para la respuesta de Tag de File
typedef struct {
    char nombre_archivo[128];
    char tag_origen[64];
    char tag_destino[64];
    char estado[32]; // Ej: "WORK_IN_PROGRESS"
    int exito; // 1 si fue exitoso, 0 si hubo error
} t_tag_file;

// Estructura mock para la respuesta de Commit de Tag
typedef struct {
    char nombre_archivo[128];
    char tag[64];
    char estado[32]; // Ej: "COMMITED"
    int bloques_deduplicados; // Cantidad de bloques deduplicados
    int exito; // 1 si fue exitoso, 0 si hubo error
} t_commit_file;

// Estructura mock para la respuesta de escritura de bloque
typedef struct {
    char nombre_archivo[128];
    char tag[64];
    int numero_bloque;
    int exito;
} t_escritura_bloque;

// Estructura mock para la respuesta de lectura de bloque
typedef struct {
    char nombre_archivo[128];
    char tag[64];
    int numero_bloque;
    char contenido[512];
    int exito;
} t_lectura_bloque;

// Estructura mock para la respuesta de eliminación de tag
typedef struct {
    char nombre_archivo[128];
    char tag[64];
    int exito;
} t_eliminacion_tag;

/**
 * Procesa la operación CREATE recibida desde un worker y devuelve un objeto mock.
 */
t_creacion_file crear_file(const t_solicitud_storage* solicitud, t_filesystem* fs, t_log* logger);

/**
 * Procesa la operación TRUNCATE recibida desde un worker y devuelve un objeto mock.
 */
t_truncado_file truncar_file(const t_solicitud_storage* solicitud, t_filesystem* fs, t_log* logger);
/**
 * Procesa la operación TAG recibida desde un worker y devuelve un objeto mock.
 */
t_tag_file taggear_file(const t_solicitud_storage* solicitud, t_filesystem* fs, t_log* logger);
/**
 * Procesa la operación COMMIT recibida desde un worker y devuelve un objeto mock.
 */
t_commit_file commit_file(const t_solicitud_storage* solicitud, t_filesystem* fs, t_log* logger);

/**
 * Procesa la operación WRITE recibida desde un worker y devuelve un objeto mock.
 */
t_escritura_bloque escribir_bloque(const t_solicitud_storage* solicitud, t_filesystem* fs, t_log* logger);
/**
 * Procesa la operación READ recibida desde un worker y devuelve un objeto mock.
 */
t_lectura_bloque leer_bloque(const t_solicitud_storage* solicitud, t_filesystem* fs, t_log* logger);
/**
 * Procesa la operación DELETE recibida desde un worker y devuelve un objeto mock.
 */
t_eliminacion_tag eliminar_tag(const t_solicitud_storage* solicitud, t_filesystem* fs, t_log* logger);

#endif