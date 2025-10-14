#include "../include/operaciones.h"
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

t_creacion_file crear_file(const t_solicitud_storage* solicitud, t_log* logger) {
    t_creacion_file mock;
    memset(&mock, 0, sizeof(t_creacion_file));
    separar_tabla_y_tag(solicitud->tabla_version, mock.nombre_archivo, sizeof(mock.nombre_archivo), mock.tag_inicial, sizeof(mock.tag_inicial));
    strcpy(mock.estado, "WORK_IN_PROGRESS");
    mock.bloques_asignados = 0;

    // Log obligatorio - File Creado
    log_info(logger, "##%d - File Creado %s:%s", solicitud->query_id, mock.nombre_archivo, mock.tag_inicial);

    return mock;
}

t_truncado_file truncar_file(const t_solicitud_storage* solicitud, t_log* logger) {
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

    // Log obligatorio - File Truncado
    log_info(logger, "##%d - File Truncado %s:%s - Tamaño: %d", solicitud->query_id, mock.nombre_archivo, mock.tag, mock.nuevo_tamanio);

    return mock;
}

t_tag_file taggear_file(const t_solicitud_storage* solicitud, t_log* logger) {
    t_tag_file mock;
    memset(&mock, 0, sizeof(t_tag_file));
    // Separar tabla y tag origen
    separar_tabla_y_tag(solicitud->tabla_version, mock.nombre_archivo, sizeof(mock.nombre_archivo), mock.tag_origen, sizeof(mock.tag_origen));
    // Tag destino viene en solicitud->tag_destino
    strncpy(mock.tag_destino, solicitud->tag_destino, sizeof(mock.tag_destino) - 1);
    strcpy(mock.estado, "WORK_IN_PROGRESS");
    mock.exito = 1;
    
    // Log obligatorio - Creación de Tag
    log_info(logger, "##%d - Tag creado %s:%s", solicitud->query_id, mock.nombre_archivo, mock.tag_destino);
    return mock;
}

t_commit_file commit_file(const t_solicitud_storage* solicitud, t_log* logger) {
    t_commit_file mock;
    memset(&mock, 0, sizeof(t_commit_file));
    separar_tabla_y_tag(solicitud->tabla_version, mock.nombre_archivo, sizeof(mock.nombre_archivo), mock.tag, sizeof(mock.tag));
    strcpy(mock.estado, "COMMITED");
    mock.bloques_deduplicados = 2; // Simulación
    mock.exito = 1;
    
    // Log obligatorio - Commit de Tag
    log_info(logger, "##%d - Commit de File:Tag %s:%s", solicitud->query_id, mock.nombre_archivo, mock.tag);
    return mock;
}

t_escritura_bloque escribir_bloque(const t_solicitud_storage* solicitud, t_log* logger) {
    t_escritura_bloque mock;
    memset(&mock, 0, sizeof(t_escritura_bloque));
    separar_tabla_y_tag(solicitud->tabla_version, mock.nombre_archivo, sizeof(mock.nombre_archivo), mock.tag, sizeof(mock.tag));
    mock.numero_bloque = solicitud->posicion;
    mock.exito = 1;
    
    // Log obligatorio - Bloque Lógico Escrito
    log_info(logger, "##%d - Bloque Lógico Escrito %s:%s - Número de Bloque: %d", solicitud->query_id, mock.nombre_archivo, mock.tag, mock.numero_bloque);
    return mock;
}

t_lectura_bloque leer_bloque(const t_solicitud_storage* solicitud, t_log* logger) {
    t_lectura_bloque mock;
    memset(&mock, 0, sizeof(t_lectura_bloque));
    separar_tabla_y_tag(solicitud->tabla_version, mock.nombre_archivo, sizeof(mock.nombre_archivo), mock.tag, sizeof(mock.tag));
    mock.numero_bloque = solicitud->posicion;
    strncpy(mock.contenido, "CONTENIDO_MOCK", sizeof(mock.contenido) - 1);
    mock.exito = 1;
    
    // Log obligatorio - Bloque Lógico Leído
    log_info(logger, "##%d - Bloque Lógico Leído %s:%s - Número de Bloque: %d", solicitud->query_id, mock.nombre_archivo, mock.tag, mock.numero_bloque);
    return mock;
}

t_eliminacion_tag eliminar_tag(const t_solicitud_storage* solicitud, t_log* logger) {
    t_eliminacion_tag mock;
    memset(&mock, 0, sizeof(t_eliminacion_tag));
    separar_tabla_y_tag(solicitud->tabla_version, mock.nombre_archivo, sizeof(mock.nombre_archivo), mock.tag, sizeof(mock.tag));
    mock.exito = 1;
    
    // Log obligatorio - Eliminación de Tag
    log_info(logger, "##%d - Tag Eliminado %s:%s", solicitud->query_id, mock.nombre_archivo, mock.tag);
    return mock;
}