#ifndef LA_VENGANZA_DE_LA_ESPERA_ACTIVA_STORAGE_FILESYSTEM_H
#define LA_VENGANZA_DE_LA_ESPERA_ACTIVA_STORAGE_FILESYSTEM_H

#include "tipos.h"

/* ----------------------- Inicialización del File System ---------------------------------- */

/**
 * @brief Inicializa el File System del Storage
 * @param mount_path Ruta de montaje del FS
 * @param fs_size Tamaño del File System en bytes
 * @param block_size Tamaño de cada bloque en bytes
 * @param fresh_start Indica si se debe formatear el volumen (1=TRUE, 0=FALSE)
 * @param logger Logger del sistema
 * @return Puntero al filesystem inicializado o NULL si hay error
 */
t_filesystem* inicializar_filesystem(const char* mount_path, int fs_size, int block_size, int fresh_start, t_log* logger);

/**
 * @brief Destruye y libera recursos del File System
 * @param fs Puntero al filesystem
 * @param logger Logger del sistema
 */
void destruir_filesystem(t_filesystem* fs, t_log* logger);

/**
 * @brief Formatea el volumen eliminando archivos existentes excepto superblock.config
 * @param fs Puntero al filesystem
 * @param logger Logger del sistema
 * @return 0 si es exitoso, -1 si hay error
 */
int formatear_volumen(t_filesystem* fs, t_log* logger);

/**
 * @brief Crea el archivo inicial "initial_file" con tag "BASE"
 * @param fs Puntero al filesystem
 * @param logger Logger del sistema
 * @return 0 si es exitoso, -1 si hay error
 */
int crear_archivo_inicial(t_filesystem* fs, t_log* logger);

/**
 * @brief Verifica si un archivo es el archivo inicial protegido
 * @param file_name Nombre del archivo
 * @param tag_name Nombre del tag
 * @return 1 si es el archivo inicial protegido, 0 si no
 */
int es_archivo_inicial_protegido(const char* file_name, const char* tag_name);

/* ----------------------- Manejo del Superbloque ---------------------------------- */

/**
 * @brief Crea o carga el archivo superblock.config
 * @param fs Puntero al filesystem
 * @param fs_size Tamaño del File System en bytes
 * @param block_size Tamaño de cada bloque en bytes
 * @param logger Logger del sistema
 * @return 0 si es exitoso, -1 si hay error
 */
int inicializar_superblock(t_filesystem* fs, int fs_size, int block_size, t_log* logger);

/* ----------------------- Manejo del Bitmap ---------------------------------- */

/**
 * @brief Inicializa el bitmap de bloques usando mmap
 * @param fs Puntero al filesystem
 * @param logger Logger del sistema
 * @return 0 si es exitoso, -1 si hay error
 */
int inicializar_bitmap(t_filesystem* fs, t_log* logger);

/**
 * @brief Encuentra un bloque libre en el bitmap
 * @param fs Puntero al filesystem
 * @return Número de bloque libre o -1 si no hay bloques disponibles
 */
int encontrar_bloque_libre(t_filesystem* fs);

/**
 * @brief Marca un bloque como ocupado en el bitmap
 * @param fs Puntero al filesystem
 * @param block_num Número de bloque a marcar
 * @return 0 si es exitoso, -1 si hay error
 */
int marcar_bloque_ocupado(t_filesystem* fs, int block_num);

/**
 * @brief Marca un bloque como libre en el bitmap
 * @param fs Puntero al filesystem
 * @param block_num Número de bloque a liberar
 * @return 0 si es exitoso, -1 si hay error
 */
int marcar_bloque_libre(t_filesystem* fs, int block_num);

/**
 * @brief Sincroniza el bitmap con el archivo usando msync
 * @param fs Puntero al filesystem
 * @return 0 si es exitoso, -1 si hay error
 */
int sincronizar_bitmap(t_filesystem* fs);

/**
 * @brief Reconstruye el bitmap desde el hash_index para corregir inconsistencias
 * @param fs Puntero al filesystem
 * @param logger Logger del sistema
 * @return 0 si es exitoso, -1 si hay error
 */
int reconstruir_bitmap_desde_hash_index(t_filesystem* fs, t_log* logger);

/* ----------------------- Manejo del Hash Index ---------------------------------- */

/**
 * @brief Inicializa el archivo blocks_hash_index.config
 * @param fs Puntero al filesystem
 * @param logger Logger del sistema
 * @return 0 si es exitoso, -1 si hay error
 */
int inicializar_hash_index(t_filesystem* fs, t_log* logger);

/**
 * @brief Calcula el hash MD5 de un contenido
 * @param contenido Contenido a hashear
 * @param tamaño Tamaño del contenido
 * @param hash_resultado Buffer para almacenar el hash (33 chars)
 * @return 0 si es exitoso, -1 si hay error
 */
int calcular_hash_md5(const void* contenido, size_t tamaño, char* hash_resultado);

/**
 * @brief Busca un bloque por su hash
 * @param fs Puntero al filesystem
 * @param hash Hash a buscar
 * @return Número de bloque o -1 si no se encuentra
 */
int buscar_bloque_por_hash(t_filesystem* fs, const char* hash);

/**
 * @brief Asocia un hash con un número de bloque
 * @param fs Puntero al filesystem
 * @param hash Hash del contenido
 * @param block_num Número de bloque
 * @return 0 si es exitoso, -1 si hay error
 */
int asociar_hash_bloque(t_filesystem* fs, const char* hash, int block_num);

/* ----------------------- Manejo de Bloques Físicos ---------------------------------- */

/**
 * @brief Crea la estructura de directorios para bloques físicos
 * @param fs Puntero al filesystem
 * @param logger Logger del sistema
 * @return 0 si es exitoso, -1 si hay error
 */
int crear_directorio_bloques_fisicos(t_filesystem* fs, t_log* logger);

/**
 * @brief Escribe contenido en un bloque físico
 * @param fs Puntero al filesystem
 * @param block_num Número de bloque
 * @param contenido Contenido a escribir
 * @param tamaño Tamaño del contenido
 * @param logger Logger del sistema
 * @return 0 si es exitoso, -1 si hay error
 */
int escribir_bloque_fisico(t_filesystem* fs, int block_num, const void* contenido, size_t tamaño, t_log* logger);

/**
 * @brief Lee contenido de un bloque físico
 * @param fs Puntero al filesystem
 * @param block_num Número de bloque
 * @param buffer Buffer para almacenar el contenido
 * @param tamaño Tamaño a leer
 * @param logger Logger del sistema
 * @return Bytes leídos o -1 si hay error
 */
int leer_bloque_fisico(t_filesystem* fs, int block_num, void* buffer, size_t tamaño, t_log* logger);

/* ----------------------- Manejo de Archivos y Tags ---------------------------------- */

/**
 * @brief Crea la estructura de directorios para archivos lógicos
 * @param fs Puntero al filesystem
 * @param logger Logger del sistema
 * @return 0 si es exitoso, -1 si hay error
 */
int crear_directorio_archivos(t_filesystem* fs, t_log* logger);

/**
 * @brief Crea un archivo en el FS
 * @param fs Puntero al filesystem
 * @param file_name Nombre del archivo
 * @param tag_name Nombre del tag
 * @param logger Logger del sistema
 * @return 0 si es exitoso, -1 si hay error
 */
int crear_archivo_fs(t_filesystem* fs, const char* file_name, const char* tag_name, t_log* logger);

/**
 * @brief Carga metadatos de un archivo
 * @param fs Puntero al filesystem
 * @param file_name Nombre del archivo
 * @param tag_name Nombre del tag
 * @param logger Logger del sistema
 * @return Puntero a metadatos o NULL si hay error
 */
t_file_metadata* cargar_metadatos_archivo(t_filesystem* fs, const char* file_name, const char* tag_name, t_log* logger);

/**
 * @brief Guarda metadatos de un archivo
 * @param fs Puntero al filesystem
 * @param metadata Metadatos a guardar
 * @param logger Logger del sistema
 * @return 0 si es exitoso, -1 si hay error
 */
int guardar_metadatos_archivo(t_filesystem* fs, t_file_metadata* metadata, t_log* logger);

/**
 * @brief Crea hard links para los bloques lógicos
 * @param fs Puntero al filesystem
 * @param metadata Metadatos del archivo
 * @param logger Logger del sistema
 * @return 0 si es exitoso, -1 si hay error
 */
int crear_hard_links_logicos(t_filesystem* fs, t_file_metadata* metadata, t_log* logger);

/**
 * @brief Libera memoria de metadatos
 * @param metadata Metadatos a liberar
 */
void destruir_metadatos_archivo(t_file_metadata* metadata);

/* ----------------------- Funciones Auxiliares ---------------------------------- */

/**
 * @brief Verifica si un File:Tag existe
 * @param fs Puntero al filesystem
 * @param file_name Nombre del archivo
 * @param tag_name Nombre del tag
 * @return 1 si existe, 0 si no existe
 */
int existe_file_tag(t_filesystem* fs, const char* file_name, const char* tag_name);

/**
 * @brief Cuenta las referencias a un bloque físico
 * @param fs Puntero al filesystem
 * @param block_num Número de bloque físico
 * @param logger Logger del sistema
 * @return Número de referencias o -1 si hay error
 */
int contar_referencias_bloque(t_filesystem* fs, int block_num, t_log* logger);

/**
 * @brief Copia un tag completo a un nuevo tag
 * @param fs Puntero al filesystem
 * @param file_name Nombre del archivo
 * @param tag_origen Nombre del tag origen
 * @param tag_destino Nombre del tag destino
 * @param query_id ID de la query para logs
 * @param logger Logger del sistema
 * @return 0 si es exitoso, -1 si hay error
 */
int copiar_tag_completo(t_filesystem* fs, const char* file_name, const char* tag_origen, const char* tag_destino, int query_id, t_log* logger);

/**
 * @brief Elimina un directorio recursivamente
 * @param path Ruta del directorio
 * @param logger Logger del sistema
 * @return 0 si es exitoso, -1 si hay error
 */
int eliminar_directorios(const char* path, t_log* logger);

/**
 * @brief Cuenta cuántos tags tiene un file
 * @param fs Puntero al filesystem
 * @param file_name Nombre del archivo
 * @param logger Logger del sistema
 * @return Número de tags o -1 si hay error
 */
int contar_tags_de_file(t_filesystem* fs, const char* file_name, t_log* logger);

/**
 * @brief Sincroniza el hash_index con disco
 * @param fs Puntero al filesystem
 * @return 0 si es exitoso, -1 si hay error
 */
int sincronizar_hash_index(t_filesystem* fs);

#endif //LA_VENGANZA_DE_LA_ESPERA_ACTIVA_STORAGE_FILESYSTEM_H
