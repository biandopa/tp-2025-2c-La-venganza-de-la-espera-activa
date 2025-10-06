#include "../include/filesystem.h"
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
#include <commons/string.h>
#include <commons/collections/list.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include "../include/tipos.h"

/* ----------------------- Inicialización del File System ---------------------------------- */

t_filesystem* inicializar_filesystem(const char* mount_path, const int fs_size, const int block_size, t_log* logger) {
    t_filesystem* fs = malloc(sizeof(t_filesystem));
    if (fs == NULL) {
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
        pthread_mutex_init(&fs->mutex_filesystem, NULL) != 0) {
        log_error(logger, "Error al inicializar mutex del filesystem");
        free(fs->mount_path);
        free(fs);
        return NULL;
    }

    // Crear directorio de montaje si no existe
    if (mkdir(mount_path, 0755) != 0 && errno != EEXIST) {
        log_error(logger, "Error al crear directorio raíz: %s", mount_path);
        pthread_mutex_destroy(&fs->mutex_bitmap);
        pthread_mutex_destroy(&fs->mutex_hash_index);
        pthread_mutex_destroy(&fs->mutex_filesystem);
        free(fs->mount_path);
        free(fs);
        return NULL;
    }

    // Inicializar componentes del FS
    if (inicializar_superblock(fs, fs_size, block_size, logger) != 0) {
        log_error(logger, "Error al inicializar superblock");
        destruir_filesystem(fs, logger);
        return NULL;
    }

    if (inicializar_bitmap(fs, logger) != 0) {
        log_error(logger, "Error al inicializar bitmap");
        destruir_filesystem(fs, logger);
        return NULL;
    }

    if (inicializar_hash_index(fs, logger) != 0) {
        log_error(logger, "Error al inicializar hash index");
        destruir_filesystem(fs, logger);
        return NULL;
    }

    if (crear_directorio_bloques_fisicos(fs, logger) != 0) {
        log_error(logger, "Error al crear directorio de bloques físicos");
        destruir_filesystem(fs, logger);
        return NULL;
    }

    if (crear_directorio_archivos(fs, logger) != 0) {
        log_error(logger, "Error al crear directorio de archivos");
        destruir_filesystem(fs, logger);
        return NULL;
    }

    log_info(logger, "File System inicializado exitosamente en: %s", mount_path);
    log_info(logger, "FS_SIZE: %d bytes, BLOCK_SIZE: %d bytes, TOTAL_BLOCKS: %d", 
             fs->superblock->fs_size, fs->superblock->block_size, fs->superblock->total_blocks);

    return fs;
}

void destruir_filesystem(t_filesystem* fs, t_log* logger) {
    if (fs == NULL) {
        return;
    }

    // Sincronizar bitmap antes de cerrar
    if (fs->bitmap != NULL) {
        sincronizar_bitmap(fs);
    }

    // Cerrar mmap del bitmap
    if (fs->bitmap_mmap != NULL && fs->bitmap_mmap != MAP_FAILED) {
        munmap(fs->bitmap_mmap, (fs->superblock->total_blocks + 7) / 8);
    }

    if (fs->bitmap_fd != -1) {
        close(fs->bitmap_fd);
    }

    // Liberar recursos
    if (fs->superblock != NULL) {
        free(fs->superblock);
    }

    if (fs->bitmap != NULL) {
        bitarray_destroy(fs->bitmap);
    }

    if (fs->hash_index != NULL) {
        config_destroy(fs->hash_index);
    }

    if (fs->mount_path != NULL) {
        free(fs->mount_path);
    }

    // Destruir mutex
    pthread_mutex_destroy(&fs->mutex_bitmap);
    pthread_mutex_destroy(&fs->mutex_hash_index);
    pthread_mutex_destroy(&fs->mutex_filesystem);

    free(fs);
    log_debug(logger, "File System destruido exitosamente");
}

/* ----------------------- Manejo del Superbloque ---------------------------------- */

int inicializar_superblock(t_filesystem* fs, const int fs_size, const int block_size, t_log* logger) {
    fs->superblock = malloc(sizeof(t_superblock));
    if (fs->superblock == NULL) {
        log_error(logger, "Error al asignar memoria para superblock");
        return -1;
    }

    fs->superblock->fs_size = fs_size;
    fs->superblock->block_size = block_size;
    fs->superblock->total_blocks = fs->superblock->fs_size / fs->superblock->block_size;

    // Crear o sobrescribir archivo superblock
    FILE* file = fopen(fs->superblock_path, "w");
    if (file == NULL) {
        log_error(logger, "Error al crear archivo superblock: %s", fs->superblock_path);
        free(fs->superblock);
        return -1;
    }

    fprintf(file, "FS_SIZE=%d\n", fs->superblock->fs_size);
    fprintf(file, "BLOCK_SIZE=%d\n", fs->superblock->block_size);
    fclose(file);

    log_info(logger, "Superblock inicializado con FS_SIZE=%d, BLOCK_SIZE=%d", 
             fs->superblock->fs_size, fs->superblock->block_size);

    return 0;
}

/* ----------------------- Manejo del Bitmap ---------------------------------- */

int inicializar_bitmap(t_filesystem* fs, t_log* logger) {
    // Calcular tamaño del bitmap en bytes
    const int bitmap_size_bits = fs->superblock->total_blocks;
    const int bitmap_size_bytes = (bitmap_size_bits + 7) / 8; // Redondear hacia arriba

    // Abrir o crear archivo bitmap
    fs->bitmap_fd = open(fs->bitmap_path, O_CREAT | O_RDWR, 0644);
    if (fs->bitmap_fd == -1) {
        log_error(logger, "Error al abrir archivo bitmap: %s", fs->bitmap_path);
        return -1;
    }

    // Verificar si el archivo existe y tiene el tamaño correcto
    struct stat st;
    if (fstat(fs->bitmap_fd, &st) == -1) {
        log_error(logger, "Error al obtener información del archivo bitmap");
        close(fs->bitmap_fd);
        return -1;
    }

    // Si el archivo es nuevo o tiene tamaño incorrecto, truncarlo al tamaño correcto
    if (st.st_size != bitmap_size_bytes) {
        if (ftruncate(fs->bitmap_fd, bitmap_size_bytes) == -1) {
            log_error(logger, "Error al truncar archivo bitmap al tamaño: %d", bitmap_size_bytes);
            close(fs->bitmap_fd);
            return -1;
        }
        log_debug(logger, "Archivo bitmap truncado a %d bytes", bitmap_size_bytes);
    }

    // Crear mapeo de memoria usando mmap
    fs->bitmap_mmap = mmap(NULL, bitmap_size_bytes, PROT_READ | PROT_WRITE, MAP_SHARED, fs->bitmap_fd, 0);
    if (fs->bitmap_mmap == MAP_FAILED) {
        log_error(logger, "Error al crear mmap del bitmap: %s", strerror(errno));
        close(fs->bitmap_fd);
        return -1;
    }

    // Crear bitarray usando el mapeo de memoria
    fs->bitmap = bitarray_create_with_mode(fs->bitmap_mmap, bitmap_size_bytes, MSB_FIRST);
    if (fs->bitmap == NULL) {
        log_error(logger, "Error al crear bitarray");
        munmap(fs->bitmap_mmap, bitmap_size_bytes);
        close(fs->bitmap_fd);
        return -1;
    }

    log_debug(logger, "Bitmap inicializado: %d bloques, %d bytes, mapeado en memoria",
             bitmap_size_bits, bitmap_size_bytes);

    return 0;
}

int encontrar_bloque_libre(t_filesystem* fs) {
    pthread_mutex_lock(&fs->mutex_bitmap);
    
    for (int i = 0; i < fs->superblock->total_blocks; i++) {
        if (!bitarray_test_bit(fs->bitmap, i)) {
            pthread_mutex_unlock(&fs->mutex_bitmap);
            return i;
        }
    }
    
    pthread_mutex_unlock(&fs->mutex_bitmap);
    return -1; // No hay bloques libres
}

int marcar_bloque_ocupado(t_filesystem* fs, const int block_num) {
    if (block_num < 0 || block_num >= fs->superblock->total_blocks) {
        return -1;
    }

    pthread_mutex_lock(&fs->mutex_bitmap);
    bitarray_set_bit(fs->bitmap, block_num);
    pthread_mutex_unlock(&fs->mutex_bitmap);

    return 0;
}

int marcar_bloque_libre(t_filesystem* fs, int block_num) {
    if (block_num < 0 || block_num >= fs->superblock->total_blocks) {
        return -1;
    }

    pthread_mutex_lock(&fs->mutex_bitmap);
    bitarray_clean_bit(fs->bitmap, block_num);
    pthread_mutex_unlock(&fs->mutex_bitmap);

    return 0;
}

int sincronizar_bitmap(t_filesystem* fs) {
    const int bitmap_size_bytes = (fs->superblock->total_blocks + 7) / 8;
    
    if (msync(fs->bitmap_mmap, bitmap_size_bytes, MS_SYNC) == -1) {
        return -1;
    }
    
    return 0;
}

/* ----------------------- Manejo del Hash Index ---------------------------------- */

int inicializar_hash_index(t_filesystem* fs, t_log* logger) {
    // Crear o cargar archivo hash index.
    // Usamos las funciones de commons config para manejar el archivo de tipo clave-valor.
    fs->hash_index = config_create(fs->hash_index_path);
    if (fs->hash_index == NULL) {
        log_error(logger, "Error al inicializar hash index: %s", fs->hash_index_path);
        return -1;
    }

    log_debug(logger, "Hash index inicializado: %s", fs->hash_index_path);
    return 0;
}

int calcular_hash_md5(const void* contenido, const size_t tamaño, char* hash_resultado) {
    // Usar la función crypto_md5 de commons
    char* hash = crypto_md5((char*)contenido, tamaño);
    if (hash == NULL) {
        return -1;
    }
    
    strcpy(hash_resultado, hash);
    free(hash);
    return 0;
}

int buscar_bloque_por_hash(t_filesystem* fs, const char* hash) {
    pthread_mutex_lock(&fs->mutex_hash_index);
    
    if (config_has_property(fs->hash_index, (char*)hash)) {
        const char* block_name = config_get_string_value(fs->hash_index, (char*)hash);
        // Extraer número de bloque del nombre (ej: "block0001" -> 1)
        int block_num = -1;
        if (sscanf(block_name, "block%d", &block_num) == 1) {
            pthread_mutex_unlock(&fs->mutex_hash_index);
            return block_num;
        }
    }
    
    pthread_mutex_unlock(&fs->mutex_hash_index);
    return -1;
}

int asociar_hash_bloque(t_filesystem* fs, const char* hash, const int block_num) {
    pthread_mutex_lock(&fs->mutex_hash_index);
    
    char block_name[16];
    snprintf(block_name, sizeof(block_name), "block%04d", block_num);
    
    config_set_value(fs->hash_index, (char*)hash, block_name);
    config_save(fs->hash_index);
    
    pthread_mutex_unlock(&fs->mutex_hash_index);
    return 0;
}

/* ----------------------- Manejo de Bloques Físicos ---------------------------------- */

int crear_directorio_bloques_fisicos(t_filesystem* fs, t_log* logger) {
    if (mkdir(fs->physical_blocks_path, 0755) != 0 && errno != EEXIST) {
        log_error(logger, "Error al crear directorio de bloques físicos: %s", fs->physical_blocks_path);
        return -1;
    }

    log_debug(logger, "Directorio de bloques físicos creado/verificado: %s", fs->physical_blocks_path);
    return 0;
}

int escribir_bloque_fisico(t_filesystem* fs, const int block_num, const void* contenido, const size_t tamaño, t_log* logger) {
    char block_path[512];
    snprintf(block_path, sizeof(block_path), "%s/block%04d.dat", fs->physical_blocks_path, block_num);

    // Abrir o crear archivo del bloque
    const int fd = open(block_path, O_CREAT | O_RDWR, 0644);
    if (fd == -1) {
        log_error(logger, "Error al abrir bloque físico: %s", block_path);
        return -1;
    }

    // Truncar al tamaño del bloque
    if (ftruncate(fd, fs->superblock->block_size) == -1) {
        log_error(logger, "Error al truncar bloque físico: %s", block_path);
        close(fd);
        return -1;
    }

    // Mapear en memoria
    void* mmap_ptr = mmap(NULL, fs->superblock->block_size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (mmap_ptr == MAP_FAILED) {
        log_error(logger, "Error al mapear bloque físico en memoria: %s", block_path);
        close(fd);
        return -1;
    }

    // Escribir contenido
    const size_t bytes_to_write = tamaño > fs->superblock->block_size ? fs->superblock->block_size : tamaño;
    memcpy(mmap_ptr, contenido, bytes_to_write);

    // Sincronizar
    if (msync(mmap_ptr, fs->superblock->block_size, MS_SYNC) == -1) {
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

int leer_bloque_fisico(t_filesystem* fs, int block_num, void* buffer, const size_t tamaño, t_log* logger) {
    char block_path[512];
    snprintf(block_path, sizeof(block_path), "%s/block%04d.dat", fs->physical_blocks_path, block_num);

    const int fd = open(block_path, O_RDONLY);
    if (fd == -1) {
        log_error(logger, "Error al abrir bloque físico para lectura: %s", block_path);
        return -1;
    }

    // Mapear en memoria para lectura
    void* mmap_ptr = mmap(NULL, fs->superblock->block_size, PROT_READ, MAP_SHARED, fd, 0);
    if (mmap_ptr == MAP_FAILED) {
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

int crear_directorio_archivos(t_filesystem* fs, t_log* logger) {
    if (mkdir(fs->files_path, 0755) != 0 && errno != EEXIST) {
        log_error(logger, "Error al crear directorio de archivos del FS: %s", fs->files_path);
        return -1;
    }

    log_debug(logger, "Directorio de archivos creado: %s", fs->files_path);
    return 0;
}

int crear_archivo_fs(t_filesystem* fs, const char* file_name, const char* tag_name, t_log* logger) {
    char file_dir[512], tag_dir[512], metadata_path[512], logical_blocks_dir[512];
    
    // Crear directorio del archivo
    snprintf(file_dir, sizeof(file_dir), "%s/%s", fs->files_path, file_name);
    if (mkdir(file_dir, 0755) != 0 && errno != EEXIST) {
        log_error(logger, "Error al crear directorio del archivo: %s", file_dir);
        return -1;
    }

    // Crear directorio del tag
    snprintf(tag_dir, sizeof(tag_dir), "%s/%s", file_dir, tag_name);
    if (mkdir(tag_dir, 0755) != 0 && errno != EEXIST) {
        log_error(logger, "Error al crear directorio del tag: %s", tag_dir);
        return -1;
    }

    // Crear directorio de bloques lógicos
    snprintf(logical_blocks_dir, sizeof(logical_blocks_dir), "%s/logical_blocks", tag_dir);
    if (mkdir(logical_blocks_dir, 0755) != 0 && errno != EEXIST) {
        log_error(logger, "Error al crear directorio de bloques lógicos: %s", logical_blocks_dir);
        return -1;
    }

    // Crear archivo de metadatos inicial si no existe
    snprintf(metadata_path, sizeof(metadata_path), "%s/metadata.config", tag_dir);
    if (access(metadata_path, F_OK) != 0) {
        t_config* metadata_config = config_create(metadata_path);
        if (metadata_config == NULL) {
            log_error(logger, "Error al crear archivo de metadatos: %s", metadata_path);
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

t_file_metadata* cargar_metadatos_archivo(t_filesystem* fs, const char* file_name, const char* tag_name, t_log* logger) {
    char metadata_path[512];
    snprintf(metadata_path, sizeof(metadata_path), "%s/%s/%s/metadata.config", fs->files_path, file_name, tag_name);

    t_config* config = config_create(metadata_path);
    if (config == NULL) {
        log_error(logger, "Error al cargar metadatos: %s", metadata_path);
        return NULL;
    }

    t_file_metadata* metadata = malloc(sizeof(t_file_metadata));
    if (metadata == NULL) {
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
    if (strcmp(estado_str, "COMMITED") == 0) {
        metadata->estado = ESTADO_COMMITED;
    } else {
        metadata->estado = ESTADO_WORK_IN_PROGRESS;
    }

    // Cargar lista de bloques
    metadata->blocks = list_create();
    char** blocks_array = config_get_array_value(config, "BLOCKS");
    if (blocks_array != NULL) {
        for (int i = 0; blocks_array[i] != NULL; i++) {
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

int guardar_metadatos_archivo(t_filesystem* fs, t_file_metadata* metadata, t_log* logger) {
    char metadata_path[512];
    snprintf(metadata_path, sizeof(metadata_path), "%s/%s/%s/metadata.config", 
             fs->files_path, metadata->file_name, metadata->tag_name);

    t_config* config = config_create(metadata_path);
    if (config == NULL) {
        log_error(logger, "Error al abrir archivo de metadatos para escritura: %s", metadata_path);
        return -1;
    }

    // Escribir tamaño
    char tamaño_str[32];
    snprintf(tamaño_str, sizeof(tamaño_str), "%d", metadata->tamaño);
    config_set_value(config, "TAMAÑO", tamaño_str);

    // Escribir lista de bloques
    char blocks_str[1024] = "[";
    for (int i = 0; i < list_size(metadata->blocks); i++) {
        const int* block_num = list_get(metadata->blocks, i);
        char block_str[16];
        snprintf(block_str, sizeof(block_str), "%s%d", (i > 0) ? "," : "", *block_num);
        strcat(blocks_str, block_str);
    }
    strcat(blocks_str, "]");
    config_set_value(config, "BLOCKS", blocks_str);

    // Escribir estado
    const char* estado_str = (metadata->estado == ESTADO_COMMITED) ? "COMMITED" : "WORK_IN_PROGRESS";
    config_set_value(config, "ESTADO", (char*)estado_str);

    config_save(config);
    config_destroy(config);

    log_debug(logger, "Metadatos guardados para %s:%s", metadata->file_name, metadata->tag_name);
    return 0;
}

int crear_hard_links_logicos(t_filesystem* fs, t_file_metadata* metadata, t_log* logger) {
    char logical_blocks_dir[512];
    snprintf(logical_blocks_dir, sizeof(logical_blocks_dir), "%s/%s/%s/logical_blocks", 
             fs->files_path, metadata->file_name, metadata->tag_name);

    for (int i = 0; i < list_size(metadata->blocks); i++) {
        const int* block_num = list_get(metadata->blocks, i);
        
        char physical_path[512], logical_path[512];
        snprintf(physical_path, sizeof(physical_path), "%s/block%04d.dat", fs->physical_blocks_path, *block_num);
        snprintf(logical_path, sizeof(logical_path), "%s/%06d.dat", logical_blocks_dir, i);

        // Eliminar link existente si existe
        unlink(logical_path);

        // Crear hard link
        if (link(physical_path, logical_path) == -1) {
            log_error(logger, "Error al crear hard link: %s -> %s", physical_path, logical_path);
            return -1;
        }
    }

    log_debug(logger, "Hard links creados para %s:%s (%d bloques)", 
              metadata->file_name, metadata->tag_name, list_size(metadata->blocks));
    return 0;
}

void destruir_metadatos_archivo(t_file_metadata* metadata) {
    if (metadata == NULL) {
        return;
    }

    if (metadata->blocks != NULL) {
        list_destroy_and_destroy_elements(metadata->blocks, free);
    }

    free(metadata);
}
