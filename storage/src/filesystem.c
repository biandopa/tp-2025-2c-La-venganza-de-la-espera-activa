#include "../include/filesystem.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <commons/bitarray.h>
#include <commons/config.h>
#include <commons/crypto.h>
#include <commons/log.h>
#include <commons/string.h>
#include <commons/collections/list.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include "../include/tipos.h"

// Constante para el tamaño máximo de las rutas de archivos
#define MAX_PATH_SIZE 1024

/* ----------------------- Inicialización del File System ---------------------------------- */

t_filesystem* inicializar_filesystem(const char* mount_path, const int fs_size, const int block_size,
                                     const int fresh_start, t_log* logger)
{
    t_filesystem* fs = malloc(sizeof(t_filesystem));
    if (fs == NULL)
    {
        log_error(logger, "Error al asignar memoria para el filesystem");
        return NULL;
    }

    // Inicializar paths
    fs->mount_path = malloc(strlen(mount_path) + 1);
    strcpy(fs->mount_path, mount_path);
    snprintf(fs->superblock_path, sizeof(fs->superblock_path), "%s/superblock.config", mount_path);
    snprintf(fs->bitmap_path, sizeof(fs->bitmap_path), "%s/bitmap.bin", mount_path);
    snprintf(fs->hash_index_path, sizeof(fs->hash_index_path), "%s/blocks_hash_index.config", mount_path);
    snprintf(fs->physical_blocks_path, sizeof(fs->physical_blocks_path), "%s/physical_blocks", mount_path);
    snprintf(fs->files_path, sizeof(fs->files_path), "%s/files", mount_path);

    // Inicializar mutex
    if (pthread_mutex_init(&fs->mutex_bitmap, NULL) != 0 ||
        pthread_mutex_init(&fs->mutex_hash_index, NULL) != 0 ||
        pthread_mutex_init(&fs->mutex_file_system, NULL) != 0)
    {
        log_error(logger, "Error al inicializar mutex del filesystem");
        free(fs->mount_path);
        free(fs);
        return NULL;
    }

    // Crear directorio de montaje si no existe
    if (mkdir(mount_path, 0755) != 0 && errno != EEXIST)
    {
        log_error(logger, "Error al crear directorio raíz: %s", mount_path);
        pthread_mutex_destroy(&fs->mutex_bitmap);
        pthread_mutex_destroy(&fs->mutex_hash_index);
        pthread_mutex_destroy(&fs->mutex_file_system);
        free(fs->mount_path);
        free(fs);
        return NULL;
    }

    if (fresh_start)
    {
        log_debug(logger, "FRESH_START=TRUE - Formateando volumen para iniciar FS nuevo");

        // Formatear el volumen (eliminar archivos existentes excepto superblock.config)
        if (formatear_volumen(fs, logger) != 0)
        {
            log_error(logger, "Error al formatear volumen");
            destruir_filesystem(fs, logger);
            return NULL;
        }
    }

    // Inicializar componentes del FS
    if (inicializar_superblock(fs, fs_size, block_size, logger) != 0)
    {
        log_error(logger, "Error al inicializar superblock");
        destruir_filesystem(fs, logger);
        return NULL;
    }

    if (inicializar_bitmap(fs, logger) != 0)
    {
        log_error(logger, "Error al inicializar bitmap");
        destruir_filesystem(fs, logger);
        return NULL;
    }

    if (inicializar_hash_index(fs, logger) != 0)
    {
        log_error(logger, "Error al inicializar hash index");
        destruir_filesystem(fs, logger);
        return NULL;
    }

    // Si NO es fresh_start, reconstruir bitmap desde hash_index para corregir inconsistencias
    if (!fresh_start)
    {
        if (reconstruir_bitmap_desde_hash_index(fs, logger) != 0)
        {
            log_error(logger, "Error al reconstruir bitmap desde hash index");
            destruir_filesystem(fs, logger);
            return NULL;
        }
    }

    if (crear_directorio_bloques_fisicos(fs, logger) != 0)
    {
        log_error(logger, "Error al crear directorio de bloques físicos");
        destruir_filesystem(fs, logger);
        return NULL;
    }

    if (crear_directorio_archivos(fs, logger) != 0)
    {
        log_error(logger, "Error al crear directorio de archivos");
        destruir_filesystem(fs, logger);
        return NULL;
    }

    // Si es fresh start, crear el archivo initial_file con tag BASE
    if (fresh_start)
    {
        if (crear_archivo_inicial(fs, logger) != 0)
        {
            log_error(logger, "Error al crear archivo inicial");
            destruir_filesystem(fs, logger);
            return NULL;
        }
    }

    log_debug(logger, "File System inicializado exitosamente en: %s", mount_path);
    log_debug(logger, "FS_SIZE: %d bytes, BLOCK_SIZE: %d bytes, TOTAL_BLOCKS: %d",
              fs->superblock->fs_size, fs->superblock->block_size, fs->superblock->total_blocks);

    return fs;
}

void destruir_filesystem(t_filesystem* fs, t_log* logger)
{
    if (fs == NULL)
    {
        return;
    }

    // Sincronizar bitmap antes de cerrar
    if (fs->bitmap != NULL)
    {
        sincronizar_bitmap(fs);
    }

    // Cerrar mmap del bitmap
    if (fs->bitmap_mmap != NULL && fs->bitmap_mmap != MAP_FAILED)
    {
        munmap(fs->bitmap_mmap, (fs->superblock->total_blocks + 7) / 8);
    }

    if (fs->bitmap_fd != -1)
    {
        close(fs->bitmap_fd);
    }

    // Liberar recursos
    if (fs->superblock != NULL)
    {
        free(fs->superblock);
    }

    if (fs->bitmap != NULL)
    {
        bitarray_destroy(fs->bitmap);
    }

    if (fs->hash_index != NULL)
    {
        config_destroy(fs->hash_index);
    }

    if (fs->mount_path != NULL)
    {
        free(fs->mount_path);
    }

    // Destruir mutex
    pthread_mutex_destroy(&fs->mutex_bitmap);
    pthread_mutex_destroy(&fs->mutex_hash_index);
    pthread_mutex_destroy(&fs->mutex_file_system);

    free(fs);
    log_debug(logger, "File System destruido exitosamente");
}

/* ----------------------- Manejo del Superbloque ---------------------------------- */

int inicializar_superblock(t_filesystem* fs, const int fs_size, const int block_size, t_log* logger)
{
    fs->superblock = malloc(sizeof(t_superblock));
    if (fs->superblock == NULL)
    {
        log_error(logger, "Error al asignar memoria para superblock");
        return -1;
    }

    fs->superblock->fs_size = fs_size;
    fs->superblock->block_size = block_size;
    fs->superblock->total_blocks = fs->superblock->fs_size / fs->superblock->block_size;

    // Crear o sobrescribir archivo superblock
    FILE* file = fopen(fs->superblock_path, "w");
    if (file == NULL)
    {
        log_error(logger, "Error al crear archivo superblock: %s", fs->superblock_path);
        free(fs->superblock);
        return -1;
    }

    fprintf(file, "FS_SIZE=%d\n", fs->superblock->fs_size);
    fprintf(file, "BLOCK_SIZE=%d\n", fs->superblock->block_size);
    fclose(file);

    log_debug(logger, "Superblock inicializado con FS_SIZE=%d, BLOCK_SIZE=%d",
              fs->superblock->fs_size, fs->superblock->block_size);

    return 0;
}

/* ----------------------- Manejo del Bitmap ---------------------------------- */

int inicializar_bitmap(t_filesystem* fs, t_log* logger)
{
    // Calcular tamaño del bitmap en bytes
    const int bitmap_size_bits = fs->superblock->total_blocks;
    const int bitmap_size_bytes = (bitmap_size_bits + 7) / 8; // Redondear hacia arriba

    // Abrir o crear archivo bitmap
    fs->bitmap_fd = open(fs->bitmap_path, O_CREAT | O_RDWR, 0644);
    if (fs->bitmap_fd == -1)
    {
        log_error(logger, "Error al abrir archivo bitmap: %s", fs->bitmap_path);
        return -1;
    }

    // Verificar si el archivo existe y tiene el tamaño correcto
    struct stat st;
    if (fstat(fs->bitmap_fd, &st) == -1)
    {
        log_error(logger, "Error al obtener información del archivo bitmap");
        close(fs->bitmap_fd);
        return -1;
    }

    // Si el archivo es nuevo o tiene tamaño incorrecto, truncarlo al tamaño correcto
    if (st.st_size != bitmap_size_bytes)
    {
        if (ftruncate(fs->bitmap_fd, bitmap_size_bytes) == -1)
        {
            log_error(logger, "Error al truncar archivo bitmap al tamaño: %d", bitmap_size_bytes);
            close(fs->bitmap_fd);
            return -1;
        }
        log_debug(logger, "Archivo bitmap truncado a %d bytes", bitmap_size_bytes);
    }

    // Crear mapeo de memoria usando mmap
    fs->bitmap_mmap = mmap(NULL, bitmap_size_bytes, PROT_READ | PROT_WRITE, MAP_SHARED, fs->bitmap_fd, 0);
    if (fs->bitmap_mmap == MAP_FAILED)
    {
        log_error(logger, "Error al crear mmap del bitmap: %s", strerror(errno));
        close(fs->bitmap_fd);
        return -1;
    }

    // Crear bitarray usando el mapeo de memoria
    fs->bitmap = bitarray_create_with_mode(fs->bitmap_mmap, bitmap_size_bytes, MSB_FIRST);
    if (fs->bitmap == NULL)
    {
        log_error(logger, "Error al crear bitarray");
        munmap(fs->bitmap_mmap, bitmap_size_bytes);
        close(fs->bitmap_fd);
        return -1;
    }

    log_debug(logger, "Bitmap inicializado: %d bloques, %d bytes, mapeado en memoria",
              bitmap_size_bits, bitmap_size_bytes);

    return 0;
}

int encontrar_bloque_libre(t_filesystem* fs)
{
    pthread_mutex_lock(&fs->mutex_bitmap);

    for (int i = 0; i < fs->superblock->total_blocks; i++)
    {
        if (!bitarray_test_bit(fs->bitmap, i))
        {
            pthread_mutex_unlock(&fs->mutex_bitmap);
            return i;
        }
    }

    pthread_mutex_unlock(&fs->mutex_bitmap);
    return -1; // No hay bloques libres
}

int marcar_bloque_ocupado(t_filesystem* fs, const int block_num)
{
    if (block_num < 0 || block_num >= fs->superblock->total_blocks)
    {
        return -1;
    }

    pthread_mutex_lock(&fs->mutex_bitmap);
    bitarray_set_bit(fs->bitmap, block_num);
    pthread_mutex_unlock(&fs->mutex_bitmap);

    return 0;
}

int marcar_bloque_libre(t_filesystem* fs, int block_num)
{
    if (block_num < 0 || block_num >= fs->superblock->total_blocks)
    {
        return -1;
    }

    pthread_mutex_lock(&fs->mutex_bitmap);
    bitarray_clean_bit(fs->bitmap, block_num);
    pthread_mutex_unlock(&fs->mutex_bitmap);

    return 0;
}

int sincronizar_bitmap(t_filesystem* fs)
{
    const int bitmap_size_bytes = (fs->superblock->total_blocks + 7) / 8;

    if (msync(fs->bitmap_mmap, bitmap_size_bytes, MS_SYNC) == -1)
    {
        return -1;
    }

    return 0;
}

int reconstruir_bitmap_desde_hash_index(t_filesystem* fs, t_log* logger)
{
    log_debug(logger, "Reconstruyendo bitmap desde blocks_hash_index.config...");

    // 1. Limpiar todo el bitmap (marcar todos los bloques como libres)
    pthread_mutex_lock(&fs->mutex_bitmap);
    const int bitmap_size_bytes = (fs->superblock->total_blocks + 7) / 8;
    memset(fs->bitmap_mmap, 0, bitmap_size_bytes);
    pthread_mutex_unlock(&fs->mutex_bitmap);

    // 2. Leer el archivo hash_index directamente línea por línea
    FILE* hash_file = fopen(fs->hash_index_path, "r");
    if (hash_file == NULL)
    {
        log_debug(logger, "Hash index no existe o está vacío, bitmap inicializado en ceros");
        sincronizar_bitmap(fs);
        return 0;
    }

    char line[512];
    int bloques_marcados = 0;
    
    while (fgets(line, sizeof(line), hash_file) != NULL)
    {
        // Formato esperado: hash=block0001
        char* equals = strchr(line, '=');
        if (equals == NULL)
        {
            continue; // Línea inválida, saltar
        }

        // Extraer el valor después del '='
        char* block_name = equals + 1;
        
        // Remover salto de línea si existe
        char* newline = strchr(block_name, '\n');
        if (newline != NULL)
        {
            *newline = '\0';
        }

        int block_num = -1;
        // Extraer número de bloque del formato "block0001"
        if (sscanf(block_name, "block%d", &block_num) == 1)
        {
            if (block_num >= 0 && block_num < fs->superblock->total_blocks)
            {
                pthread_mutex_lock(&fs->mutex_bitmap);
                bitarray_set_bit(fs->bitmap, block_num);
                pthread_mutex_unlock(&fs->mutex_bitmap);
                bloques_marcados++;
            }
            else
            {
                log_warning(logger, "Bloque fuera de rango en hash_index: %d", block_num);
            }
        }
    }

    fclose(hash_file);

    // 3. Sincronizar bitmap al disco
    if (sincronizar_bitmap(fs) != 0)
    {
        log_error(logger, "Error al sincronizar bitmap reconstruido");
        return -1;
    }

    log_info(logger, "Bitmap reconstruido exitosamente: %d bloques marcados como ocupados", bloques_marcados);
    return 0;
}

/* ----------------------- Manejo del Hash Index ---------------------------------- */

int inicializar_hash_index(t_filesystem* fs, t_log* logger)
{
    // Crear o cargar archivo hash index.
    // Usamos las funciones de commons config para manejar el archivo de tipo clave-valor.

    // Verificar si el archivo existe
    int archivo_existe = (access(fs->hash_index_path, F_OK) == 0);

    // Crear el archivo vacío si no existe
    if (!archivo_existe)
    {
        FILE* file = fopen(fs->hash_index_path, "w");
        if (file == NULL)
        {
            log_error(logger, "Error al crear archivo hash index: %s", fs->hash_index_path);
            return -1;
        }
        fclose(file);
        log_debug(logger, "Archivo hash_index creado (no existía previamente)");
    }
    else
    {
        log_debug(logger, "Archivo hash_index existente encontrado, cargando contenido previo");
    }

    // Cargar el archivo de configuración (carga el contenido existente si lo hay)
    fs->hash_index = config_create(fs->hash_index_path);
    if (fs->hash_index == NULL)
    {
        log_error(logger, "Error al cargar hash index: %s", fs->hash_index_path);
        return -1;
    }

    log_debug(logger, "Hash index inicializado: %s", fs->hash_index_path);
    return 0;
}

int calcular_hash_md5(const void* contenido, const size_t tamaño, char* hash_resultado)
{
    // Usar la función crypto_md5 de commons
    char* hash = crypto_md5((char*)contenido, tamaño);
    if (hash == NULL)
    {
        return -1;
    }

    strcpy(hash_resultado, hash);
    free(hash);
    return 0;
}

int buscar_bloque_por_hash(t_filesystem* fs, const char* hash)
{
    pthread_mutex_lock(&fs->mutex_hash_index);

    if (config_has_property(fs->hash_index, (char*)hash))
    {
        const char* block_name = config_get_string_value(fs->hash_index, (char*)hash);
        // Extraer número de bloque del nombre (ej: "block0001" -> 1)
        int block_num = -1;
        if (sscanf(block_name, "block%d", &block_num) == 1)
        {
            pthread_mutex_unlock(&fs->mutex_hash_index);
            return block_num;
        }
    }

    pthread_mutex_unlock(&fs->mutex_hash_index);
    return -1;
}

int asociar_hash_bloque(t_filesystem* fs, const char* hash, const int block_num)
{
    pthread_mutex_lock(&fs->mutex_hash_index);

    char block_name[16];
    snprintf(block_name, sizeof(block_name), "block%04d", block_num);

    config_set_value(fs->hash_index, (char*)hash, block_name);
    config_save(fs->hash_index);

    pthread_mutex_unlock(&fs->mutex_hash_index);
    return 0;
}

/* ----------------------- Manejo de Bloques Físicos ---------------------------------- */

int crear_directorio_bloques_fisicos(t_filesystem* fs, t_log* logger)
{
    if (mkdir(fs->physical_blocks_path, 0755) != 0 && errno != EEXIST)
    {
        log_error(logger, "Error al crear directorio de bloques físicos: %s", fs->physical_blocks_path);
        return -1;
    }

    log_debug(logger, "Directorio de bloques físicos creado/verificado: %s", fs->physical_blocks_path);
    return 0;
}

int escribir_bloque_fisico(t_filesystem* fs, const int block_num, const void* contenido, const size_t tamaño,
                           t_log* logger)
{
    char block_path[1024];
    snprintf(block_path, sizeof(block_path), "%s/block%04d.dat", fs->physical_blocks_path, block_num);

    // Abrir o crear archivo del bloque
    const int fd = open(block_path, O_CREAT | O_RDWR, 0644);
    if (fd == -1)
    {
        log_error(logger, "Error al abrir bloque físico: %s", block_path);
        return -1;
    }

    // Truncar al tamaño del bloque
    if (ftruncate(fd, fs->superblock->block_size) == -1)
    {
        log_error(logger, "Error al truncar bloque físico: %s", block_path);
        close(fd);
        return -1;
    }

    // Mapear en memoria
    void* mmap_ptr = mmap(NULL, fs->superblock->block_size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (mmap_ptr == MAP_FAILED)
    {
        log_error(logger, "Error al mapear bloque físico en memoria: %s", block_path);
        close(fd);
        return -1;
    }

    // Escribir contenido
    const size_t bytes_to_write = tamaño > fs->superblock->block_size ? fs->superblock->block_size : tamaño;
    memcpy(mmap_ptr, contenido, bytes_to_write);

    // Sincronizar
    if (msync(mmap_ptr, fs->superblock->block_size, MS_SYNC) == -1)
    {
        log_error(logger, "Error al sincronizar bloque físico: %s", block_path);
        munmap(mmap_ptr, fs->superblock->block_size);
        close(fd);
        return -1;
    }

    munmap(mmap_ptr, fs->superblock->block_size);
    close(fd);

    log_debug(logger, "Bloque físico %d escrito exitosamente (%zu bytes)", block_num, bytes_to_write);
    return 0;
}

int leer_bloque_fisico(t_filesystem* fs, int block_num, void* buffer, const size_t tamaño, t_log* logger)
{
    char block_path[1024];
    snprintf(block_path, sizeof(block_path), "%s/block%04d.dat", fs->physical_blocks_path, block_num);

    const int fd = open(block_path, O_RDONLY);
    if (fd == -1)
    {
        log_error(logger, "Error al abrir bloque físico para lectura: %s", block_path);
        return -1;
    }

    // Mapear en memoria para lectura
    void* mmap_ptr = mmap(NULL, fs->superblock->block_size, PROT_READ, MAP_SHARED, fd, 0);
    if (mmap_ptr == MAP_FAILED)
    {
        log_error(logger, "Error al mapear bloque físico para lectura: %s", block_path);
        close(fd);
        return -1;
    }

    // Leer contenido
    const size_t bytes_to_read = (tamaño > fs->superblock->block_size) ? fs->superblock->block_size : tamaño;
    memcpy(buffer, mmap_ptr, bytes_to_read);

    munmap(mmap_ptr, fs->superblock->block_size);
    close(fd);

    log_debug(logger, "Bloque físico %d leído exitosamente (%zu bytes)", block_num, bytes_to_read);
    return bytes_to_read;
}

/* ----------------------- Manejo de Archivos y Tags ---------------------------------- */

int crear_directorio_archivos(t_filesystem* fs, t_log* logger)
{
    if (mkdir(fs->files_path, 0755) != 0 && errno != EEXIST)
    {
        log_error(logger, "Error al crear directorio de archivos del FS: %s", fs->files_path);
        return -1;
    }

    log_debug(logger, "Directorio de archivos creado: %s", fs->files_path);
    return 0;
}

int crear_archivo_fs(t_filesystem* fs, const char* file_name, const char* tag_name, t_log* logger)
{
    char file_dir[MAX_PATH_SIZE], tag_dir[MAX_PATH_SIZE], metadata_path[MAX_PATH_SIZE], logical_blocks_dir[
             MAX_PATH_SIZE];

    // Crear directorio del archivo
    snprintf(file_dir, sizeof(file_dir), "%s/%s", fs->files_path, file_name);
    if (mkdir(file_dir, 0755) != 0 && errno != EEXIST)
    {
        log_error(logger, "Error al crear directorio del archivo: %s", file_dir);
        return -1;
    }

    // Crear directorio del tag
    snprintf(tag_dir, sizeof(tag_dir), "%s/%s", file_dir, tag_name);
    if (mkdir(tag_dir, 0755) != 0 && errno != EEXIST)
    {
        log_error(logger, "Error al crear directorio del tag: %s", tag_dir);
        return -1;
    }

    // Crear directorio de bloques lógicos
    snprintf(logical_blocks_dir, sizeof(logical_blocks_dir), "%s/logical_blocks", tag_dir);
    if (mkdir(logical_blocks_dir, 0755) != 0 && errno != EEXIST)
    {
        log_error(logger, "Error al crear directorio de bloques lógicos: %s", logical_blocks_dir);
        return -1;
    }

    // Crear archivo de metadatos inicial si no existe
    snprintf(metadata_path, sizeof(metadata_path), "%s/metadata.config", tag_dir);
    if (access(metadata_path, F_OK) != 0)
    {
        // Crear el archivo vacío primero
        FILE* file = fopen(metadata_path, "w");
        if (file == NULL)
        {
            log_error(logger, "Error al crear archivo de metadatos: %s", metadata_path);
            return -1;
        }
        fclose(file);

        t_config* metadata_config = config_create(metadata_path);
        if (metadata_config == NULL)
        {
            log_error(logger, "Error al inicializar archivo de metadatos: %s", metadata_path);
            return -1;
        }

        config_set_value(metadata_config, "TAMAÑO", "0");
        config_set_value(metadata_config, "BLOCKS", "[]");
        config_set_value(metadata_config, "ESTADO", "WORK_IN_PROGRESS");
        config_save(metadata_config);
        config_destroy(metadata_config);
    }

    log_debug(logger, "Archivo FS creado: %s:%s", file_name, tag_name);
    return 0;
}

t_file_metadata* cargar_metadatos_archivo(t_filesystem* fs, const char* file_name, const char* tag_name, t_log* logger)
{
    char metadata_path[MAX_PATH_SIZE];
    snprintf(metadata_path, sizeof(metadata_path), "%s/%s/%s/metadata.config", fs->files_path, file_name, tag_name);

    // Verificar que el archivo existe
    if (access(metadata_path, F_OK) != 0)
    {
        log_error(logger, "Archivo de metadatos no encontrado: %s", metadata_path);
        return NULL;
    }

    t_config* config = config_create(metadata_path);
    if (config == NULL)
    {
        log_error(logger, "Error al cargar metadatos: %s", metadata_path);
        return NULL;
    }

    t_file_metadata* metadata = malloc(sizeof(t_file_metadata));
    if (metadata == NULL)
    {
        log_error(logger, "Error al asignar memoria para metadatos");
        config_destroy(config);
        return NULL;
    }

    // Cargar datos básicos
    metadata->tamaño = config_get_int_value(config, "TAMAÑO");
    strncpy(metadata->file_name, file_name, sizeof(metadata->file_name) - 1);
    strncpy(metadata->tag_name, tag_name, sizeof(metadata->tag_name) - 1);

    // Cargar estado
    const char* estado_str = config_get_string_value(config, "ESTADO");
    if (strcmp(estado_str, "COMMITED") == 0)
    {
        metadata->estado = ESTADO_COMMITED;
    }
    else
    {
        metadata->estado = ESTADO_WORK_IN_PROGRESS;
    }

    // Cargar lista de bloques
    metadata->blocks = list_create();
    char** blocks_array = config_get_array_value(config, "BLOCKS");
    if (blocks_array != NULL)
    {
        for (int i = 0; blocks_array[i] != NULL; i++)
        {
            int* block_num = malloc(sizeof(int));
            *block_num = atoi(blocks_array[i]);
            list_add(metadata->blocks, block_num);
        }
        string_array_destroy(blocks_array);
    }

    config_destroy(config);
    log_debug(logger, "Metadatos cargados para %s:%s (tamaño: %d, bloques: %d)",
              file_name, tag_name, metadata->tamaño, list_size(metadata->blocks));

    return metadata;
}

int guardar_metadatos_archivo(t_filesystem* fs, t_file_metadata* metadata, t_log* logger)
{
    char metadata_path[MAX_PATH_SIZE];
    snprintf(metadata_path, sizeof(metadata_path), "%s/%s/%s/metadata.config",
             fs->files_path, metadata->file_name, metadata->tag_name);

    // Crear el archivo vacío si no existe
    FILE* file = fopen(metadata_path, "w");
    if (file == NULL)
    {
        log_error(logger, "Error al crear archivo de metadatos para escritura: %s", metadata_path);
        return -1;
    }
    fclose(file);

    t_config* config = config_create(metadata_path);
    if (config == NULL)
    {
        log_error(logger, "Error al abrir archivo de metadatos para escritura: %s", metadata_path);
        return -1;
    }

    // Escribir tamaño
    char tamaño_str[32];
    snprintf(tamaño_str, sizeof(tamaño_str), "%d", metadata->tamaño);
    config_set_value(config, "TAMAÑO", tamaño_str);

    // Escribir lista de bloques usando memoria dinámica
    // Calcular tamaño necesario: cada bloque puede ocupar hasta 6 caracteres (",9999") + "[]" + null terminator
    int num_bloques = list_size(metadata->blocks);
    size_t blocks_str_size = 2 + (num_bloques * 6) + 1; // "[" + bloques + "]" + '\0'
    char* blocks_str = malloc(blocks_str_size);
    if (blocks_str == NULL)
    {
        log_error(logger, "Error al asignar memoria para blocks_str");
        config_destroy(config);
        return -1;
    }

    strcpy(blocks_str, "[");
    for (int i = 0; i < num_bloques; i++)
    {
        const int* block_num = list_get(metadata->blocks, i);
        char block_str[16];
        snprintf(block_str, sizeof(block_str), "%s%d", (i > 0) ? "," : "", *block_num);
        strcat(blocks_str, block_str);
    }
    strcat(blocks_str, "]");
    config_set_value(config, "BLOCKS", blocks_str);
    free(blocks_str);

    // Escribir estado
    const char* estado_str = (metadata->estado == ESTADO_COMMITED) ? "COMMITED" : "WORK_IN_PROGRESS";
    config_set_value(config, "ESTADO", (char*)estado_str);

    config_save(config);
    config_destroy(config);

    log_debug(logger, "Metadatos guardados para %s:%s", metadata->file_name, metadata->tag_name);
    return 0;
}

int crear_hard_links_logicos(t_filesystem* fs, t_file_metadata* metadata, t_log* logger)
{
    char logical_blocks_dir[MAX_PATH_SIZE];
    snprintf(logical_blocks_dir, sizeof(logical_blocks_dir), "%s/%s/%s/logical_blocks",
             fs->files_path, metadata->file_name, metadata->tag_name);

    for (int i = 0; i < list_size(metadata->blocks); i++)
    {
        const int* block_num = list_get(metadata->blocks, i);

        char physical_path[MAX_PATH_SIZE], logical_path[MAX_PATH_SIZE];
        snprintf(physical_path, sizeof(physical_path), "%s/block%04d.dat", fs->physical_blocks_path, *block_num);

        snprintf(logical_path, sizeof(logical_path), "%s/%06d.dat", logical_blocks_dir, i);

        // Verificar si el bloque físico existe; si no, crearlo con ceros
        if (access(physical_path, F_OK) != 0)
        {
            log_warning(logger, "Bloque físico %d no existe, creándolo con contenido de ceros", *block_num);

            // Crear bloque físico con contenido de ceros
            char* contenido_ceros = calloc(fs->superblock->block_size, sizeof(char));
            if (contenido_ceros == NULL)
            {
                log_error(logger, "Error al asignar memoria para contenido de ceros");
                return -1;
            }

            // Llenar con caracteres '0' en lugar de null bytes
            memset(contenido_ceros, '0', fs->superblock->block_size);

            if (escribir_bloque_fisico(fs, *block_num, contenido_ceros, fs->superblock->block_size, logger) != 0)
            {
                log_error(logger, "Error al crear bloque físico %d", *block_num);
                free(contenido_ceros);
                return -1;
            }

            free(contenido_ceros);
        }

        // Eliminar link existente si existe
        unlink(logical_path);

        // Crear hard link
        if (link(physical_path, logical_path) == -1)
        {
            log_error(logger, "Error al crear hard link (%s): %s -> %s", strerror(errno), physical_path, logical_path);
            return -1;
        }
    }

    log_debug(logger, "Hard links creados para %s:%s (%d bloques)",
              metadata->file_name, metadata->tag_name, list_size(metadata->blocks));
    return 0;
}

void destruir_metadatos_archivo(t_file_metadata* metadata)
{
    if (metadata == NULL)
    {
        return;
    }

    if (metadata->blocks != NULL)
    {
        list_destroy_and_destroy_elements(metadata->blocks, free);
    }

    free(metadata);
}

/* ----------------------- Funciones de Inicialización FRESH START ---------------------------------- */

int formatear_volumen(t_filesystem* fs, t_log* logger)
{
    log_debug(logger, "Iniciando formateo del volumen en: %s", fs->mount_path);

    // Eliminar directorio de archivos si existe
    if (access(fs->files_path, F_OK) == 0)
    {
        char command[1024];
        // Mamita que peligro
        snprintf(command, sizeof(command), "rm -rf %s", fs->files_path);
        if (system(command) != 0)
        {
            log_error(logger, "Error al eliminar directorio de archivos: %s", fs->files_path);
            return -1;
        }
        log_debug(logger, "Directorio de archivos eliminado: %s", fs->files_path);
    }

    // Eliminar directorio de bloques físicos si existe
    if (access(fs->physical_blocks_path, F_OK) == 0)
    {
        char command[1024];
        snprintf(command, sizeof(command), "rm -rf %s", fs->physical_blocks_path);
        if (system(command) != 0)
        {
            log_error(logger, "Error al eliminar directorio de bloques físicos: %s", fs->physical_blocks_path);
            return -1;
        }
        log_debug(logger, "Directorio de bloques físicos eliminado: %s", fs->physical_blocks_path);
    }

    // Eliminar archivo bitmap si existe
    if (access(fs->bitmap_path, F_OK) == 0)
    {
        if (unlink(fs->bitmap_path) != 0)
        {
            log_error(logger, "Error al eliminar archivo bitmap: %s", fs->bitmap_path);
            return -1;
        }
        log_debug(logger, "Archivo bitmap eliminado: %s", fs->bitmap_path);
    }

    // Eliminar archivo hash index si existe
    if (access(fs->hash_index_path, F_OK) == 0)
    {
        if (unlink(fs->hash_index_path) != 0)
        {
            log_error(logger, "Error al eliminar archivo hash index: %s", fs->hash_index_path);
            return -1;
        }
        log_debug(logger, "Archivo hash index eliminado: %s", fs->hash_index_path);
    }

    log_debug(logger, "Volumen formateado exitosamente");
    return 0;
}

int crear_archivo_inicial(t_filesystem* fs, t_log* logger)
{
    log_debug(logger, "Creando archivo inicial 'initial_file' con tag 'BASE'");

    // Crear el archivo initial_file con tag BASE
    if (crear_archivo_fs(fs, "initial_file", "BASE", logger) != 0)
    {
        log_error(logger, "Error al crear estructura del archivo initial_file");
        return -1;
    }

    // Crear metadatos para el archivo inicial
    t_file_metadata* metadata = malloc(sizeof(t_file_metadata));
    if (metadata == NULL)
    {
        log_error(logger, "Error al asignar memoria para metadatos del archivo inicial");
        return -1;
    }

    // Configurar metadatos
    metadata->tamaño = fs->superblock->block_size; // Un bloque completo
    metadata->estado = ESTADO_COMMITED; // El archivo inicial está commiteado
    strcpy(metadata->file_name, "initial_file");
    strcpy(metadata->tag_name, "BASE");

    // Crear lista de bloques con el bloque 0
    metadata->blocks = list_create();
    int* block_0 = malloc(sizeof(int));
    *block_0 = 0;
    list_add(metadata->blocks, block_0);

    // Marcar el bloque 0 como ocupado en el bitmap
    if (marcar_bloque_ocupado(fs, 0) != 0)
    {
        log_error(logger, "Error al marcar bloque 0 como ocupado");
        destruir_metadatos_archivo(metadata);
        return -1;
    }

    // Crear el bloque físico 0 con contenido de ceros
    char* contenido_ceros = calloc(fs->superblock->block_size, sizeof(char));
    if (contenido_ceros == NULL)
    {
        log_error(logger, "Error al asignar memoria para contenido de ceros");
        destruir_metadatos_archivo(metadata);
        return -1;
    }

    // Llenar con caracteres '0' en lugar de null bytes
    memset(contenido_ceros, '0', fs->superblock->block_size);

    if (escribir_bloque_fisico(fs, 0, contenido_ceros, fs->superblock->block_size, logger) != 0)
    {
        log_error(logger, "Error al escribir bloque físico 0");
        free(contenido_ceros);
        destruir_metadatos_archivo(metadata);
        return -1;
    }

    // Calcular y registrar el hash del bloque 0 en el hash_index
    char hash_bloque0[33]; // 32 caracteres hex + null terminator
    if (calcular_hash_md5(contenido_ceros, fs->superblock->block_size, hash_bloque0) != 0)
    {
        log_error(logger, "Error al calcular hash MD5 del bloque 0");
        free(contenido_ceros);
        destruir_metadatos_archivo(metadata);
        return -1;
    }

    if (asociar_hash_bloque(fs, hash_bloque0, 0) != 0)
    {
        log_error(logger, "Error al asociar hash del bloque 0 al hash_index");
        free(contenido_ceros);
        destruir_metadatos_archivo(metadata);
        return -1;
    }

    log_debug(logger, "Hash del bloque 0 registrado en hash_index: %s", hash_bloque0);

    free(contenido_ceros);

    // Guardar metadatos del archivo
    if (guardar_metadatos_archivo(fs, metadata, logger) != 0)
    {
        log_error(logger, "Error al guardar metadatos del archivo inicial");
        destruir_metadatos_archivo(metadata);
        return -1;
    }

    // Crear hard links lógicos
    if (crear_hard_links_logicos(fs, metadata, logger) != 0)
    {
        log_error(logger, "Error al crear hard links lógicos para archivo inicial");
        destruir_metadatos_archivo(metadata);
        return -1;
    }

    // Liberar metadatos
    destruir_metadatos_archivo(metadata);

    log_debug(logger, "Archivo inicial 'initial_file:BASE' creado exitosamente con bloque físico 0");
    return 0;
}

int es_archivo_inicial_protegido(const char* file_name, const char* tag_name)
{
    if (file_name == NULL || tag_name == NULL)
    {
        return 0;
    }

    return (strcmp(file_name, "initial_file") == 0 && strcmp(tag_name, "BASE") == 0);
}

/* ----------------------- Funciones Auxiliares ---------------------------------- */

int existe_file_tag(t_filesystem* fs, const char* file_name, const char* tag_name)
{
    char metadata_path[MAX_PATH_SIZE];
    snprintf(metadata_path, sizeof(metadata_path), "%s/%s/%s/metadata.config",
             fs->files_path, file_name, tag_name);

    return (access(metadata_path, F_OK) == 0) ? 1 : 0;
}

int contar_referencias_bloque(t_filesystem* fs, int block_num, t_log* logger)
{
    int referencias = 0;
    char block_path[MAX_PATH_SIZE];
    snprintf(block_path, sizeof(block_path), "%s/block%04d.dat", fs->physical_blocks_path, block_num);

    // Obtener información del archivo
    struct stat st;
    if (stat(block_path, &st) != 0)
    {
        log_error(logger, "Error al obtener información del bloque %d: %s", block_num, strerror(errno));
        return -1;
    }

    // st_nlink contiene el número de hard links al archivo
    referencias = st.st_nlink;

    log_debug(logger, "Bloque físico %d tiene %d referencias", block_num, referencias);
    return referencias;
}

int copiar_tag_completo(t_filesystem* fs, const char* file_name, const char* tag_origen, const char* tag_destino,
                        int query_id, t_log* logger)
{
    char tag_origen_path[MAX_PATH_SIZE];
    char tag_destino_path[MAX_PATH_SIZE];
    char logical_blocks_destino[MAX_PATH_SIZE];

    snprintf(tag_origen_path, sizeof(tag_origen_path), "%s/%s/%s", fs->files_path, file_name, tag_origen);
    snprintf(tag_destino_path, sizeof(tag_destino_path), "%s/%s/%s", fs->files_path, file_name, tag_destino);

    // Crear directorio del tag destino
    if (mkdir(tag_destino_path, 0755) != 0)
    {
        log_error(logger, "Error al crear directorio del tag destino: %s", tag_destino_path);
        return -1;
    }

    // Crear directorio de bloques lógicos
    snprintf(logical_blocks_destino, sizeof(logical_blocks_destino), "%s/logical_blocks", tag_destino_path);
    if (mkdir(logical_blocks_destino, 0755) != 0)
    {
        log_error(logger, "Error al crear directorio de bloques lógicos: %s", logical_blocks_destino);
        return -1;
    }

    // Cargar metadatos del origen
    t_file_metadata* metadata_origen = cargar_metadatos_archivo(fs, file_name, tag_origen, logger);
    if (metadata_origen == NULL)
    {
        log_error(logger, "Error al cargar metadatos del tag origen");
        return -1;
    }

    // Crear copia de metadatos para el destino
    t_file_metadata* metadata_destino = malloc(sizeof(t_file_metadata));
    if (metadata_destino == NULL)
    {
        log_error(logger, "Error al asignar memoria para metadatos destino");
        destruir_metadatos_archivo(metadata_origen);
        return -1;
    }

    metadata_destino->tamaño = metadata_origen->tamaño;
    metadata_destino->estado = ESTADO_WORK_IN_PROGRESS; // Siempre WORK_IN_PROGRESS
    strcpy(metadata_destino->file_name, file_name);
    strcpy(metadata_destino->tag_name, tag_destino);

    // Copiar lista de bloques
    metadata_destino->blocks = list_create();
    for (int i = 0; i < list_size(metadata_origen->blocks); i++)
    {
        int* block_num_origen = list_get(metadata_origen->blocks, i);
        int* block_num_destino = malloc(sizeof(int));
        *block_num_destino = *block_num_origen;
        list_add(metadata_destino->blocks, block_num_destino);
    }

    // Guardar metadatos del destino
    if (guardar_metadatos_archivo(fs, metadata_destino, logger) != 0)
    {
        log_error(logger, "Error al guardar metadatos del tag destino");
        destruir_metadatos_archivo(metadata_origen);
        destruir_metadatos_archivo(metadata_destino);
        return -1;
    }

    // Crear hard links para bloques lógicos
    if (crear_hard_links_logicos(fs, metadata_destino, logger) != 0)
    {
        log_error(logger, "Error al crear hard links para tag destino");
        destruir_metadatos_archivo(metadata_origen);
        destruir_metadatos_archivo(metadata_destino);
        return -1;
    }

    // Loguear cada hard link creado para el tag destino
    for (int i = 0; i < list_size(metadata_destino->blocks); i++)
    {
        int* block_num = list_get(metadata_destino->blocks, i);
        log_info(logger, "##%d - %s:%s Se agregó el hard link del bloque lógico %d al bloque físico %d",
                 query_id, file_name, tag_destino, i, *block_num);
    }

    destruir_metadatos_archivo(metadata_origen);
    destruir_metadatos_archivo(metadata_destino);

    log_debug(logger, "Tag copiado exitosamente: %s:%s -> %s:%s", file_name, tag_origen, file_name, tag_destino);
    return 0;
}

int eliminar_directorios(const char* path, t_log* logger)
{
    char command[MAX_PATH_SIZE + 10];
    // Mamita que peligro
    snprintf(command, sizeof(command), "rm -rf %s", path);

    if (system(command) != 0)
    {
        log_error(logger, "Error al eliminar directorio: %s", path);
        return -1;
    }

    log_debug(logger, "Directorio eliminado: %s", path);
    return 0;
}

int contar_tags_de_file(t_filesystem* fs, const char* file_name, t_log* logger)
{
    char file_dir[MAX_PATH_SIZE];
    snprintf(file_dir, sizeof(file_dir), "%s/%s", fs->files_path, file_name);

    // Abrir directorio
    DIR* dir = opendir(file_dir);
    if (dir == NULL)
    {
        log_error(logger, "Error al abrir directorio del file: %s", file_dir);
        return -1;
    }

    int count = 0;
    struct dirent* entry;
    while ((entry = readdir(dir)) != NULL)
    {
        // Ignorar . y ..
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0)
        {
            continue;
        }

        // Verificar que es un directorio
        char entry_path[MAX_PATH_SIZE];
        snprintf(entry_path, sizeof(entry_path), "%s/%s", file_dir, entry->d_name);
        struct stat st;
        if (stat(entry_path, &st) == 0 && S_ISDIR(st.st_mode))
        {
            count++;
        }
    }

    closedir(dir);
    log_debug(logger, "File '%s' tiene %d tags", file_name, count);
    return count;
}

int sincronizar_hash_index(t_filesystem* fs)
{
    pthread_mutex_lock(&fs->mutex_hash_index);

    if (fs->hash_index != NULL)
    {
        config_save(fs->hash_index);
    }

    pthread_mutex_unlock(&fs->mutex_hash_index);
    return 0;
}
