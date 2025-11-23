#ifndef LA_VENGANZA_DE_LA_ESPERA_ACTIVA_WORKER_OPERACIONES_H
#define LA_VENGANZA_DE_LA_ESPERA_ACTIVA_WORKER_OPERACIONES_H

#include <commons/log.h>
#include "tipos.h"

/**
 * @brief Tipos de operaciones soportadas por el Worker
 */
typedef enum {
    OP_CREATE,
    OP_TRUNCATE,
    OP_WRITE,
    OP_READ,
    OP_COMMIT,
    OP_DELETE,
    OP_TAG,
    OP_FLUSH
} tipo_operacion_t;

/**
 * @brief Estructura para pasar parámetros variables a las operaciones
 * 
 * Esta estructura contiene todos los posibles parámetros que pueden
 * necesitar las diferentes operaciones. No todos los campos son utilizados
 * por todas las operaciones.
 */
typedef struct {
    int query_id;                  ///< ID de la query que realiza la operación
    const char* nombre_archivo;    ///< Nombre del archivo
    const char* tag;               ///< Tag del archivo
    const char* nombre_destino;    ///< Nombre del archivo destino (solo TAG)
    const char* tag_destino;       ///< Tag del archivo destino (solo TAG)
    int direccion_base;            ///< Dirección base en memoria (READ/WRITE)
    int tamanio;                   ///< Tamaño (TRUNCATE/READ)
    const char* contenido;         ///< Contenido a escribir (WRITE)
} parametros_operacion_t;

/**
 * @brief Construye la cadena de operación según el tipo
 * @param tipo Tipo de operación a construir
 * @param params Estructura con los parámetros necesarios
 * @param buffer Buffer donde se escribirá la operación
 * @param buffer_size Tamaño del buffer
 * @return 0 si fue exitoso, -1 en caso de error
 */
int construir_operacion(tipo_operacion_t tipo, const parametros_operacion_t* params, char* buffer, size_t buffer_size);

/**
 * @brief Ejecuta una operación genérica en el Storage
 * @param conexion_storage Conexión con el Storage
 * @param tipo Tipo de operación a ejecutar
 * @param params Parámetros de la operación
 * @param logger Logger para registrar información
 * @param nombre_operacion Nombre de la operación para logs
 * @param buffer_error Buffer para guardar el mensaje de error (puede ser NULL)
 * @param tam_buffer_error Tamaño del buffer de error
 * @param buffer_datos Buffer para retornar datos leídos (solo READ, puede ser NULL)
 * @param tam_buffer_datos Tamaño del buffer de datos
 * @return 0 si fue exitoso, -1 en caso de error
 */
int ejecutar_operacion_en_storage(t_conexion_storage* conexion_storage, tipo_operacion_t tipo,
                                   const parametros_operacion_t* params, t_log* logger,
                                   const char* nombre_operacion, char* buffer_error, size_t tam_buffer_error,
                                   char* buffer_datos, size_t tam_buffer_datos);

#endif //LA_VENGANZA_DE_LA_ESPERA_ACTIVA_WORKER_OPERACIONES_H
