#include "../include/operaciones.h"
#include <string.h>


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

t_creacion_file crear_file(const t_solicitud_storage* solicitud) {
    t_creacion_file mock;
    memset(&mock, 0, sizeof(t_creacion_file));
    separar_tabla_y_tag(solicitud->tabla_version, mock.nombre_archivo, sizeof(mock.nombre_archivo), mock.tag_inicial, sizeof(mock.tag_inicial));
    strcpy(mock.estado, "WORK_IN_PROGRESS");
    mock.bloques_asignados = 0;

    // 🔹 Log obligatorio
    //TODO: Necesito el query ID para los logs
    printf("##%d - File Creado %s:%s\n", 1, mock.nombre_archivo, mock.tag_inicial);

    return mock;
}

t_truncado_file truncar_file(const t_solicitud_storage* solicitud) {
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

    // Log obgligatorio
    int query_id = 1; 
    //TODO: Necesito el query ID para los logs
    printf("##%d - File Truncado %s:%s - Tamaño: %d\n", query_id, mock.nombre_archivo, mock.tag, mock.nuevo_tamanio);

    return mock;
}

t_tag_file taggear_file(const t_solicitud_storage* solicitud) {
    t_tag_file mock;
    memset(&mock, 0, sizeof(t_tag_file));
    // Separar tabla y tag origen
    separar_tabla_y_tag(solicitud->tabla_version, mock.nombre_archivo, sizeof(mock.nombre_archivo), mock.tag_origen, sizeof(mock.tag_origen));
    // Tag destino viene en solicitud->tag_destino
    strncpy(mock.tag_destino, solicitud->tag_destino, sizeof(mock.tag_destino) - 1);
    strcpy(mock.estado, "WORK_IN_PROGRESS");
    mock.exito = 1;
    int query_id = 1; 
    //Log obligatorio
    //TODO: Necesito el query ID para los logs
    printf("##%d - Tag creado %s:%s\n", query_id, mock.nombre_archivo, mock.tag_destino);
    return mock;
}

t_commit_file commit_file(const t_solicitud_storage* solicitud) {
    t_commit_file mock;
    memset(&mock, 0, sizeof(t_commit_file));
    separar_tabla_y_tag(solicitud->tabla_version, mock.nombre_archivo, sizeof(mock.nombre_archivo), mock.tag, sizeof(mock.tag));
    strcpy(mock.estado, "COMMITED");
    mock.bloques_deduplicados = 2; // Simulación
    mock.exito = 1;
    int query_id = 1; 
        //Log obligatorio
    //TODO: Necesito el query ID para los logs
    printf("##%d - Commit de File:Tag %s:%s\n", query_id, mock.nombre_archivo, mock.tag);
    return mock;
}

t_escritura_bloque escribir_bloque(const t_solicitud_storage* solicitud) {
    t_escritura_bloque mock;
    memset(&mock, 0, sizeof(t_escritura_bloque));
    separar_tabla_y_tag(solicitud->tabla_version, mock.nombre_archivo, sizeof(mock.nombre_archivo), mock.tag, sizeof(mock.tag));
    mock.numero_bloque = solicitud->posicion;
    mock.exito = 1;
    int query_id = 1;
    //Log obligatorio
    //TODO: Necesito el query ID para los logs
    printf("##%d - Bloque Lógico Escrito %s:%s - Número de Bloque: %d\n", query_id, mock.nombre_archivo, mock.tag, mock.numero_bloque);
    return mock;
}

t_lectura_bloque leer_bloque(const t_solicitud_storage* solicitud) {
    t_lectura_bloque mock;
    memset(&mock, 0, sizeof(t_lectura_bloque));
    separar_tabla_y_tag(solicitud->tabla_version, mock.nombre_archivo, sizeof(mock.nombre_archivo), mock.tag, sizeof(mock.tag));
    mock.numero_bloque = solicitud->posicion;
    strncpy(mock.contenido, "CONTENIDO_MOCK", sizeof(mock.contenido) - 1);
    mock.exito = 1;
    int query_id = 1; 
    //Log obligatorio
    //TODO: Necesito el query ID para los logs
    printf("##%d - Bloque Lógico Leído %s:%s - Número de Bloque: %d\n", query_id, mock.nombre_archivo, mock.tag, mock.numero_bloque);
    return mock;
}

t_eliminacion_tag eliminar_tag(const t_solicitud_storage* solicitud) {
    t_eliminacion_tag mock;
    memset(&mock, 0, sizeof(t_eliminacion_tag));
    separar_tabla_y_tag(solicitud->tabla_version, mock.nombre_archivo, sizeof(mock.nombre_archivo), mock.tag, sizeof(mock.tag));
    mock.exito = 1;
    int query_id = 1; 
    //Log obligatorio
    //TODO: Necesito el query ID para los logs
    printf("##%d - Tag Eliminado %s:%s\n", query_id, mock.nombre_archivo, mock.tag);
    return mock;
}