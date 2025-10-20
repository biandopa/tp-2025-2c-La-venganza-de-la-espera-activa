#include "../include/operaciones.h"
#include "../include/filesystem.h"
#include <string.h>
#include <commons/log.h>


// Auxiliar: separa tabla y tag de un string tipo "TABLA:TAG". Devuelve 1 si ok, 0 si no hay ':'
int separar_tabla_y_tag(const char* tabla_version, char* tabla, size_t tabla_len, char* tag, size_t tag_len) {
    if (!tabla_version) return 0;
    const char* sep = strchr(tabla_version, ':');
    if (!sep) return 0;
    size_t tlen = sep - tabla_version;
    if (tlen >= tabla_len) tlen = tabla_len - 1;
    strncpy(tabla, tabla_version, tlen);
    tabla[tlen] = '\0';
    strncpy(tag, sep + 1, tag_len - 1);
    tag[tag_len - 1] = '\0';
    return 1;
}

t_creacion_file crear_file(const t_solicitud_storage* solicitud, t_filesystem* fs, t_log* logger) {
    t_creacion_file mock;
    memset(&mock, 0, sizeof(t_creacion_file));
    
    separar_tabla_y_tag(solicitud->tabla_version, mock.nombre_archivo, sizeof(mock.nombre_archivo), mock.tag_inicial, sizeof(mock.tag_inicial));
    
    strcpy(mock.estado, "WORK_IN_PROGRESS");
    mock.bloques_asignados = 0;

    return mock;
}

t_truncado_file truncar_file(const t_solicitud_storage* solicitud, t_filesystem* fs, t_log* logger) {
    t_truncado_file mock;
    memset(&mock, 0, sizeof(t_truncado_file));
    separar_tabla_y_tag(solicitud->tabla_version, mock.nombre_archivo, sizeof(mock.nombre_archivo), mock.tag, sizeof(mock.tag));
    mock.nuevo_tamanio = solicitud->longitud;

    // Simulación: asigna o libera bloques según el tamaño
    if (mock.nuevo_tamanio > 0) {
        mock.bloques_asignados = mock.nuevo_tamanio / 4096; // Supón tamaño de bloque 4096
        mock.bloques_liberados = 0;
        mock.exito = 1;
    } else {
        mock.bloques_asignados = 0;
        mock.bloques_liberados = 1; // Simula que libera uno
        mock.exito = 1;
    }

    return mock;
}

t_tag_file taggear_file(const t_solicitud_storage* solicitud, t_filesystem* fs, t_log* logger) {
    t_tag_file result;
    memset(&result, 0, sizeof(t_tag_file));
    
    // Separar tabla y tag origen
    separar_tabla_y_tag(solicitud->tabla_version, result.nombre_archivo, sizeof(result.nombre_archivo), result.tag_origen, sizeof(result.tag_origen));
    
    // Tag destino: parsear para extraer solo el tag (después del ':')
    char tabla_destino_dummy[128];
    separar_tabla_y_tag(solicitud->tag_destino, tabla_destino_dummy, sizeof(tabla_destino_dummy), result.tag_destino, sizeof(result.tag_destino));
    
    // Validar que File:Tag origen existe
    if (!existe_file_tag(fs, result.nombre_archivo, result.tag_origen)) {
        log_error(logger, "Error TAG: File:Tag origen no existe - %s:%s", result.nombre_archivo, result.tag_origen);
        result.exito = 0;
        return result;
    }
    
    // Validar que File:Tag destino NO existe
    if (existe_file_tag(fs, result.nombre_archivo, result.tag_destino)) {
        log_error(logger, "Error TAG: File:Tag destino ya existe - %s:%s", result.nombre_archivo, result.tag_destino);
        result.exito = 0;
        return result;
    }
    
    // Copiar directorio completo del tag origen al destino
    if (copiar_tag_completo(fs, result.nombre_archivo, result.tag_origen, result.tag_destino, logger) != 0) {
        log_error(logger, "Error al copiar tag completo: %s:%s -> %s:%s", 
                 result.nombre_archivo, result.tag_origen, result.nombre_archivo, result.tag_destino);
        result.exito = 0;
        return result;
    }
    
    strcpy(result.estado, "WORK_IN_PROGRESS");
    result.exito = 1;
    
    return result;
}

t_commit_file commit_file(const t_solicitud_storage* solicitud, t_filesystem* fs, t_log* logger) {
    t_commit_file mock;
    memset(&mock, 0, sizeof(t_commit_file));
    separar_tabla_y_tag(solicitud->tabla_version, mock.nombre_archivo, sizeof(mock.nombre_archivo), mock.tag, sizeof(mock.tag));
    strcpy(mock.estado, "COMMITED");
    mock.bloques_deduplicados = 2; // Simulación
    mock.exito = 1;
    
    return mock;
}

t_escritura_bloque escribir_bloque(const t_solicitud_storage* solicitud, t_filesystem* fs, t_log* logger) {
    t_escritura_bloque mock;
    memset(&mock, 0, sizeof(t_escritura_bloque));
    separar_tabla_y_tag(solicitud->tabla_version, mock.nombre_archivo, sizeof(mock.nombre_archivo), mock.tag, sizeof(mock.tag));
    mock.numero_bloque = solicitud->posicion;
    mock.exito = 1;
    
    return mock;
}

t_lectura_bloque leer_bloque(const t_solicitud_storage* solicitud, t_filesystem* fs, t_log* logger) {
    t_lectura_bloque mock;
    memset(&mock, 0, sizeof(t_lectura_bloque));
    separar_tabla_y_tag(solicitud->tabla_version, mock.nombre_archivo, sizeof(mock.nombre_archivo), mock.tag, sizeof(mock.tag));
    mock.numero_bloque = solicitud->posicion;
    strncpy(mock.contenido, "CONTENIDO_MOCK", sizeof(mock.contenido) - 1);
    mock.exito = 1;
    
    return mock;
}

t_eliminacion_tag eliminar_tag(const t_solicitud_storage* solicitud, t_filesystem* fs, t_log* logger) {
    t_eliminacion_tag result;
    memset(&result, 0, sizeof(t_eliminacion_tag));
    
    // Separar tabla y tag
    separar_tabla_y_tag(solicitud->tabla_version, result.nombre_archivo, sizeof(result.nombre_archivo), result.tag, sizeof(result.tag));
    
    // Validar que File:Tag existe
    if (!existe_file_tag(fs, result.nombre_archivo, result.tag)) {
        log_error(logger, "Error DELETE: File:Tag no existe - %s:%s", result.nombre_archivo, result.tag);
        result.exito = 0;
        return result;
    }
    
    // Validar que NO es el archivo inicial protegido
    if (es_archivo_inicial_protegido(result.nombre_archivo, result.tag)) {
        log_error(logger, "Error DELETE: No se puede eliminar el archivo inicial protegido - %s:%s", 
                 result.nombre_archivo, result.tag);
        result.exito = 0;
        return result;
    }
    
    // Cargar metadatos del archivo
    t_file_metadata* metadata = cargar_metadatos_archivo(fs, result.nombre_archivo, result.tag, logger);
    if (metadata == NULL) {
        log_error(logger, "Error al cargar metadatos para DELETE: %s:%s", result.nombre_archivo, result.tag);
        result.exito = 0;
        return result;
    }
    
    // Para cada bloque lógico
    for (int i = 0; i < list_size(metadata->blocks); i++) {
        int* bloque_fisico = list_get(metadata->blocks, i);
        
        // Obtener path del hard link
        char logical_path[1024];
        snprintf(logical_path, sizeof(logical_path), "%s/%s/%s/logical_blocks/%06d.dat", 
                 fs->files_path, result.nombre_archivo, result.tag, i);
        
        // Contar referencias al bloque físico ANTES de eliminar el hard link
        int referencias = contar_referencias_bloque(fs, *bloque_fisico, logger);
        
        // Eliminar hard link
        if (unlink(logical_path) == 0) {
            log_info(logger, "##%d - %s:%s Se eliminó el hard link del bloque lógico %d al bloque físico %d",
                    solicitud->query_id, result.nombre_archivo, result.tag, i, *bloque_fisico);
        }
        
        // Si no hay otras referencias (solo quedaba este hard link), marcar libre en bitmap
        if (referencias == 1) {
            if (marcar_bloque_libre(fs, *bloque_fisico) == 0) {
                log_info(logger, "##%d - Bloque Físico Liberado - Número de Bloque: %d",
                        solicitud->query_id, *bloque_fisico);
            }
        }
    }
    
    // Eliminar directorio del tag completo
    char tag_path[1024];
    snprintf(tag_path, sizeof(tag_path), "%s/%s/%s", fs->files_path, result.nombre_archivo, result.tag);
    
    if (eliminar_directorios(tag_path, logger) != 0) {
        log_error(logger, "Error al eliminar directorio del tag: %s", tag_path);
        destruir_metadatos_archivo(metadata);
        result.exito = 0;
        return result;
    }
    
    // Verificar si no quedan más tags del file
    int tags_restantes = contar_tags_de_file(fs, result.nombre_archivo, logger);
    if (tags_restantes == 0) {
        // Eliminar directorio del file
        char file_path[1024];
        snprintf(file_path, sizeof(file_path), "%s/%s", fs->files_path, result.nombre_archivo);
        
        if (eliminar_directorios(file_path, logger) != 0) {
            log_error(logger, "Error al eliminar directorio del file: %s", file_path);
        } else {
            log_debug(logger, "Directorio del file eliminado (no quedan tags): %s", file_path);
        }
    }
    
    destruir_metadatos_archivo(metadata);
    result.exito = 1;
    
    return result;
}