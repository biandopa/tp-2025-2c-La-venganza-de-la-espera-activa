#include "../include/operaciones.h"
#include <string.h>
#include <stdlib.h>
#include <commons/log.h>
#include "../include/filesystem.h"
#include <unistd.h>
#include <errno.h>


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

t_creacion_file crear_file(const t_solicitud_storage* solicitud, t_storage_estado* estado) {
    t_creacion_file resp;
    memset(&resp, 0, sizeof(t_creacion_file));

    // Aplicar retardo al inicio de la operación
    if (estado && estado->retardo_operacion > 0) usleep(estado->retardo_operacion * 1000);

    // Separar tabla:tag
    if (!separar_tabla_y_tag(solicitud->tabla_version, resp.nombre_archivo, sizeof(resp.nombre_archivo), resp.tag_inicial, sizeof(resp.tag_inicial))) {
        log_error(estado->logger, "Formato inválido para tabla_version: %s", solicitud->tabla_version);
        strcpy(resp.estado, "ERROR");
        resp.bloques_asignados = -1;
        return resp;
    }

    // Verificar si el archivo ya existe (cargar metadatos)
    pthread_mutex_lock(&estado->mutex_file_system); // proteger acceso al FS
    t_file_metadata* existing = cargar_metadatos_archivo(estado->fs, resp.nombre_archivo, resp.tag_inicial, estado->logger);
    pthread_mutex_unlock(&estado->mutex_file_system);

    if (existing != NULL) {
        // File preexistente
        log_warning(estado->logger, "Intento de crear File preexistente: %s:%s", resp.nombre_archivo, resp.tag_inicial);
        strcpy(resp.estado, "ALREADY_EXISTS");
        resp.bloques_asignados = 0;
        destruir_metadatos_archivo(existing);
        return resp;
    }

    // Crear en el filesystem
    pthread_mutex_lock(&estado->mutex_file_system);
    int rc = crear_archivo_fs(estado->fs, resp.nombre_archivo, resp.tag_inicial, estado->logger);
    pthread_mutex_unlock(&estado->mutex_file_system);

    if (rc != 0) {
        log_error(estado->logger, "Error al crear archivo en FS: %s:%s", resp.nombre_archivo, resp.tag_inicial);
        strcpy(resp.estado, "ERROR");
        resp.bloques_asignados = -1;
        return resp;
    }

    strcpy(resp.estado, "WORK_IN_PROGRESS");
    resp.bloques_asignados = 0;
    return resp;
}

t_truncado_file truncar_file(const t_solicitud_storage* solicitud, t_storage_estado* estado) {
    t_truncado_file res;
    memset(&res, 0, sizeof(t_truncado_file));
    separar_tabla_y_tag(solicitud->tabla_version, res.nombre_archivo, sizeof(res.nombre_archivo), res.tag, sizeof(res.tag));
    res.nuevo_tamanio = solicitud->longitud;

    // Aplicar retardo al inicio de la operación
    if (estado && estado->retardo_operacion > 0) usleep(estado->retardo_operacion * 1000);

    if (!estado || !estado->fs) {
        log_error(estado ? estado->logger : NULL, "Estado o FS nulo en truncar_file");
        res.exito = 0;
        return res;
    }

    t_filesystem* fs = estado->fs;
    const int block_size = fs->superblock->block_size;

    // Cargar metadatos existentes
    pthread_mutex_lock(&estado->mutex_file_system);
    t_file_metadata* meta = cargar_metadatos_archivo(fs, res.nombre_archivo, res.tag, estado->logger);
    if (meta == NULL) {
        pthread_mutex_unlock(&estado->mutex_file_system);
        log_error(estado->logger, "##%d - TRUNCATE error: archivo no existe %s:%s", solicitud->query_id, res.nombre_archivo, res.tag);
        res.exito = 0;
        return res;
    }

    // Validar estado (no permitir escritura si está COMMITED)
    if (meta->estado == ESTADO_COMMITED) {
        pthread_mutex_unlock(&estado->mutex_file_system);
        log_warning(estado->logger, "##%d - TRUNCATE rechazado: %s:%s en ESTADO COMMITED", solicitud->query_id, res.nombre_archivo, res.tag);
        res.exito = 0;
        return res;
    }

    int tamanio_viejo = meta->tamaño;
    int bloques_viejos = (tamanio_viejo + block_size - 1) / block_size; // ceil
    int bloques_nuevos = (res.nuevo_tamanio + block_size - 1) / block_size; // ceil
    if (res.nuevo_tamanio == 0) bloques_nuevos = 0;

    res.bloques_asignados = 0;
    res.bloques_liberados = 0;

    // Aumentar tamaño
    if (bloques_nuevos > bloques_viejos) {
        int faltan = bloques_nuevos - bloques_viejos;
        for (int i = 0; i < faltan; i++) {
            int libre = encontrar_bloque_libre(fs);
            if (libre < 0) {
                log_error(estado->logger, "##%d - TRUNCATE error: no hay bloques libres al solicitar %s:%s", solicitud->query_id, res.nombre_archivo, res.tag);
                // rollback: liberar los bloques que pudimos asignar
                for (int j = 0; j < res.bloques_asignados; j++) {
                    int ultimo = *((int*)list_get(meta->blocks, bloques_viejos + j));
                    marcar_bloque_libre(fs, ultimo);
                    log_info(estado->logger, "##%d - Bloque Físico Liberado - Número de Bloque: %d", solicitud->query_id, ultimo);
                }
                destruir_metadatos_archivo(meta);
                pthread_mutex_unlock(&estado->mutex_file_system);
                res.exito = 0;
                return res;
            }

            // Marcar ocupado y agregar a metadata
            marcar_bloque_ocupado(fs, libre);
            log_info(estado->logger, "##%d - Bloque Físico Reservado - Número de Bloque: %d", solicitud->query_id, libre);

            // Agregar al final de la lista de bloques físicos
            int* pblock = malloc(sizeof(int));
            *pblock = libre;
            list_add(meta->blocks, pblock);
            res.bloques_asignados++;

            // Crear hard link lógico
            if (crear_hard_links_logicos(fs, meta, estado->logger) != 0) {
                log_error(estado->logger, "##%d - Error creando hard links para %s:%s tras reservar bloque %d", solicitud->query_id, res.nombre_archivo, res.tag, libre);
            } else {
                int logical_index = list_size(meta->blocks) - 1;
                log_info(estado->logger, "##%d - %s:%s Se agregó el hard link del bloque lógico %d al bloque físico %d", solicitud->query_id, res.nombre_archivo, res.tag, logical_index, libre);
            }
        }
        meta->tamaño = res.nuevo_tamanio;
    }

    // Reducir tamaño
    else if (bloques_nuevos < bloques_viejos) {
        int sobran = bloques_viejos - bloques_nuevos;
        for (int i = 0; i < sobran; i++) {
            int ultimo_indice = list_size(meta->blocks) - 1;
            if (ultimo_indice < 0) break;
            int* pphys = list_get(meta->blocks, ultimo_indice);
            int phys = *pphys;

            // Contar referencias: buscar en todos los archivos si este bloque físico está referenciado
            int referencias = 0;
    
            for (int k = 0; k < list_size(meta->blocks); k++) {
                int* b = list_get(meta->blocks, k);
                if (*b == phys) referencias++;
            }

            // Si solo aparece una vez en esta metadata, liberarlo
            if (referencias <= 1) {
                marcar_bloque_libre(fs, phys);
                log_info(estado->logger, "##%d - Bloque Físico Liberado - Número de Bloque: %d", solicitud->query_id, phys);
            }

            // Eliminar hard link lógico correspondiente: recrear hard links sin el último
            list_remove_and_destroy_element(meta->blocks, ultimo_indice, free);
            res.bloques_liberados++;
            log_info(estado->logger, "##%d - %s:%s Se eliminó el hard link del bloque lógico %d al bloque físico %d", solicitud->query_id, res.nombre_archivo, res.tag, ultimo_indice, phys);
        }
        meta->tamaño = res.nuevo_tamanio;
    }

    // Igual tamaño: nada que hacer

    // Guardar metadata actualizada
    if (guardar_metadatos_archivo(fs, meta, estado->logger) != 0) {
        log_error(estado->logger, "##%d - Error guardando metadatos tras TRUNCATE para %s:%s", solicitud->query_id, res.nombre_archivo, res.tag);
        destruir_metadatos_archivo(meta);
        pthread_mutex_unlock(&estado->mutex_file_system);
        res.exito = 0;
        return res;
    }

    // Asegurar hard links lógicos correctos para el nuevo conjunto
    if (crear_hard_links_logicos(fs, meta, estado->logger) != 0) {
        log_error(estado->logger, "##%d - Error recreando hard links lógicos tras TRUNCATE %s:%s", solicitud->query_id, res.nombre_archivo, res.tag);
    }

    destruir_metadatos_archivo(meta);
    pthread_mutex_unlock(&estado->mutex_file_system);

    res.exito = 1;
    return res;
}

t_tag_file taggear_file(const t_solicitud_storage* solicitud, t_log* logger) {
    t_tag_file mock;
    memset(&mock, 0, sizeof(t_tag_file));
    // Separar tabla y tag origen
    separar_tabla_y_tag(solicitud->tabla_version, mock.nombre_archivo, sizeof(mock.nombre_archivo), mock.tag_origen, sizeof(mock.tag_origen));
    // Tag destino: parsear para extraer solo el tag (después del ':')
    char tabla_destino_dummy[128];
    separar_tabla_y_tag(solicitud->tag_destino, tabla_destino_dummy, sizeof(tabla_destino_dummy), mock.tag_destino, sizeof(mock.tag_destino));
    strcpy(mock.estado, "WORK_IN_PROGRESS");
    mock.exito = 1;
    
    return mock;
}

t_commit_file commit_file(const t_solicitud_storage* solicitud, t_log* logger) {
    t_commit_file mock;
    memset(&mock, 0, sizeof(t_commit_file));
    separar_tabla_y_tag(solicitud->tabla_version, mock.nombre_archivo, sizeof(mock.nombre_archivo), mock.tag, sizeof(mock.tag));
    strcpy(mock.estado, "COMMITED");
    mock.bloques_deduplicados = 2; // Simulación
    mock.exito = 1;
    
    return mock;
}

t_escritura_bloque escribir_bloque(const t_solicitud_storage* solicitud, t_storage_estado* estado) {
    t_escritura_bloque res;
    memset(&res, 0, sizeof(t_escritura_bloque));
    separar_tabla_y_tag(solicitud->tabla_version, res.nombre_archivo, sizeof(res.nombre_archivo), res.tag, sizeof(res.tag));

    if (!estado || !estado->fs) {
        log_error(estado ? estado->logger : NULL, "WRITE: estado o fs nulo");
        res.exito = 0;
        return res;
    }

    t_filesystem* fs = estado->fs;
    const int block_size = fs->superblock->block_size;

    // Aplicar retardo global de operación si está configurado (config)

    // Proteger acceso al FS
    pthread_mutex_lock(&estado->mutex_file_system);

    // Cargar metadatos
    t_file_metadata* meta = cargar_metadatos_archivo(fs, res.nombre_archivo, res.tag, estado->logger);
    if (meta == NULL) {
        pthread_mutex_unlock(&estado->mutex_file_system);
        log_error(estado->logger, "##%d - WRITE error: File/Tag inexistente %s:%s", solicitud->query_id, res.nombre_archivo, res.tag);
        res.exito = 0;
        return res;
    }

    // Validar estado
    if (meta->estado == ESTADO_COMMITED) {
        pthread_mutex_unlock(&estado->mutex_file_system);
        log_warning(estado->logger, "##%d - WRITE rechazado: %s:%s en ESTADO COMMITED", solicitud->query_id, res.nombre_archivo, res.tag);
        res.exito = 0;
        destruir_metadatos_archivo(meta);
        return res;
    }

    // Validar que posición < tamaño
    if (solicitud->posicion < 0 || solicitud->posicion >= meta->tamaño) {
        pthread_mutex_unlock(&estado->mutex_file_system);
        log_error(estado->logger, "##%d - WRITE fuera de límite: posición %d >= tamaño %d para %s:%s", solicitud->query_id, solicitud->posicion, meta->tamaño, res.nombre_archivo, res.tag);
        res.exito = 0;
        destruir_metadatos_archivo(meta);
        return res;
    }

    // Calcular bloque lógico
    int bloque_logico = solicitud->posicion / block_size;
    res.numero_bloque = bloque_logico;

    // Verificar que bloque lógico está asignado
    if (bloque_logico < 0 || bloque_logico >= list_size(meta->blocks)) {
        pthread_mutex_unlock(&estado->mutex_file_system);
        log_error(estado->logger, "##%d - WRITE fuera de límite lógico: bloque lógico %d no asignado en %s:%s", solicitud->query_id, bloque_logico, res.nombre_archivo, res.tag);
        res.exito = 0;
        destruir_metadatos_archivo(meta);
        return res;
    }

    int* pphys = list_get(meta->blocks, bloque_logico);
    int phys = *pphys;

    // Contar referencias al bloque físico dentro de esta metadata (simplificado)
    int referencias = 0;
    for (int i = 0; i < list_size(meta->blocks); i++) {
        int* b = list_get(meta->blocks, i);
        if (*b == phys) referencias++;
    }

    // Si es única referencia -> escribir directamente en el bloque físico
    if (referencias <= 1) {
        // TODO: Aplicar retardo acceso bloque si está configurado (usleep en microsegundos)

    if (estado && estado->retardo_acceso_bloque > 0) usleep(estado->retardo_acceso_bloque * 1000);
    if (escribir_bloque_fisico(fs, phys, solicitud->contenido, strlen(solicitud->contenido), estado->logger) != 0) {
            log_error(estado->logger, "##%d - WRITE error al escribir bloque físico %d para %s:%s", solicitud->query_id, phys, res.nombre_archivo, res.tag);
            pthread_mutex_unlock(&estado->mutex_file_system);
            destruir_metadatos_archivo(meta);
            res.exito = 0;
            return res;
        }
        log_info(estado->logger, "##%d - %s:%s Bloque lógico %d escrito en bloque físico %d", solicitud->query_id, res.nombre_archivo, res.tag, bloque_logico, phys);
    }

    // Si múltiples referencias -> crear nuevo bloque físico
    else {
        int nuevo = encontrar_bloque_libre(fs);
        if (nuevo < 0) {
            log_error(estado->logger, "##%d - WRITE error: no hay bloques libres para COW en %s:%s", solicitud->query_id, res.nombre_archivo, res.tag);
            pthread_mutex_unlock(&estado->mutex_file_system);
            destruir_metadatos_archivo(meta);
            res.exito = 0;
            return res;
        }

        // Marcar ocupado y log
        marcar_bloque_ocupado(fs, nuevo);
        log_info(estado->logger, "##%d - Bloque Físico Reservado - Número de Bloque: %d", solicitud->query_id, nuevo);

        // Escribir contenido en nuevo bloque físico
    if (estado && estado->retardo_acceso_bloque > 0) usleep(estado->retardo_acceso_bloque * 1000);
    if (escribir_bloque_fisico(fs, nuevo, solicitud->contenido, strlen(solicitud->contenido), estado->logger) != 0) {
            log_error(estado->logger, "##%d - WRITE error al escribir nuevo bloque físico %d para %s:%s", solicitud->query_id, nuevo, res.nombre_archivo, res.tag);
            // rollback marca libre
            marcar_bloque_libre(fs, nuevo);
            pthread_mutex_unlock(&estado->mutex_file_system);
            destruir_metadatos_archivo(meta);
            res.exito = 0;
            return res;
        }

        // Actualizar metadata para apuntar al nuevo bloque
        *pphys = nuevo;

        // Actualizar hard links: recrear enlaces y logear cambio
        if (crear_hard_links_logicos(fs, meta, estado->logger) != 0) {
            log_error(estado->logger, "##%d - Error recreando hard links tras COW %s:%s", solicitud->query_id, res.nombre_archivo, res.tag);
        } else {
            log_info(estado->logger, "##%d - %s:%s Se agregó el hard link del bloque lógico %d al bloque físico %d", solicitud->query_id, res.nombre_archivo, res.tag, bloque_logico, nuevo);
            log_info(estado->logger, "##%d - %s:%s Se eliminó el hard link del bloque lógico %d al bloque físico %d", solicitud->query_id, res.nombre_archivo, res.tag, bloque_logico, phys);
        }

        // Si despues de esto el bloque viejo ya no tiene referencias internas, liberarlo
        int referencias_after = 0;
        for (int i = 0; i < list_size(meta->blocks); i++) {
            int* b = list_get(meta->blocks, i);
            if (*b == phys) referencias_after++;
        }
        if (referencias_after == 0) {
            marcar_bloque_libre(fs, phys);
            log_info(estado->logger, "##%d - Bloque Físico Liberado - Número de Bloque: %d", solicitud->query_id, phys);
        }
    }

    // Guardar metadata actualizada
    if (guardar_metadatos_archivo(fs, meta, estado->logger) != 0) {
        log_error(estado->logger, "##%d - WRITE error guardando metadata para %s:%s", solicitud->query_id, res.nombre_archivo, res.tag);
        pthread_mutex_unlock(&estado->mutex_file_system);
        destruir_metadatos_archivo(meta);
        res.exito = 0;
        return res;
    }

    destruir_metadatos_archivo(meta);
    pthread_mutex_unlock(&estado->mutex_file_system);

    res.exito = 1;
    return res;
}

t_lectura_bloque leer_bloque(const t_solicitud_storage* solicitud, t_storage_estado* estado) {
    t_lectura_bloque res;
    memset(&res, 0, sizeof(t_lectura_bloque));
    separar_tabla_y_tag(solicitud->tabla_version, res.nombre_archivo, sizeof(res.nombre_archivo), res.tag, sizeof(res.tag));

    // Aplicar retardo al inicio de la operación
    if (estado && estado->retardo_operacion > 0) usleep(estado->retardo_operacion * 1000);

    if (!estado || !estado->fs) {
        log_error(estado ? estado->logger : NULL, "READ: estado o fs nulo");
        res.exito = 0;
        return res;
    }

    t_filesystem* fs = estado->fs;
    const int block_size = fs->superblock->block_size;

    pthread_mutex_lock(&estado->mutex_file_system);

    t_file_metadata* meta = cargar_metadatos_archivo(fs, res.nombre_archivo, res.tag, estado->logger);
    if (meta == NULL) {
        pthread_mutex_unlock(&estado->mutex_file_system);
        log_error(estado->logger, "##%d - READ error: File/Tag inexistente %s:%s", solicitud->query_id, res.nombre_archivo, res.tag);
        res.exito = 0;
        return res;
    }

    // Validar posición dentro del tamaño
    if (solicitud->posicion < 0 || solicitud->posicion >= meta->tamaño) {
        pthread_mutex_unlock(&estado->mutex_file_system);
        log_error(estado->logger, "##%d - READ fuera de límite: posición %d >= tamaño %d para %s:%s", solicitud->query_id, solicitud->posicion, meta->tamaño, res.nombre_archivo, res.tag);
        res.exito = 0;
        destruir_metadatos_archivo(meta);
        return res;
    }

    // Calcular bloque lógico
    int bloque_logico = solicitud->posicion / block_size;
    res.numero_bloque = bloque_logico;

    if (bloque_logico < 0 || bloque_logico >= list_size(meta->blocks)) {
        pthread_mutex_unlock(&estado->mutex_file_system);
        log_error(estado->logger, "##%d - READ fuera de límite lógico: bloque lógico %d no asignado en %s:%s", solicitud->query_id, bloque_logico, res.nombre_archivo, res.tag);
        res.exito = 0;
        destruir_metadatos_archivo(meta);
        return res;
    }

    int* pphys = list_get(meta->blocks, bloque_logico);
    int phys = *pphys;

    // Leer bloque físico
    char buffer[512]; // tamaño mayor que el bloque_size esperado en configuraciones pequeñas
    memset(buffer, 0, sizeof(buffer));
    if (estado && estado->retardo_acceso_bloque > 0) usleep(estado->retardo_acceso_bloque * 1000);
    int leidos = leer_bloque_fisico(fs, phys, buffer, block_size, estado->logger);
    if (leidos < 0) {
        pthread_mutex_unlock(&estado->mutex_file_system);
        log_error(estado->logger, "##%d - READ error leyendo bloque físico %d para %s:%s", solicitud->query_id, phys, res.nombre_archivo, res.tag);
        res.exito = 0;
        destruir_metadatos_archivo(meta);
        return res;
    }

    // Copiar contenido retornado al struct (asegurar no overflow)
    size_t copy_len = (size_t)leidos < sizeof(res.contenido) - 1 ? (size_t)leidos : sizeof(res.contenido) - 1;
    memcpy(res.contenido, buffer, copy_len);
    res.contenido[copy_len] = '\0';

    // Log
    log_info(estado->logger, "##%d - Bloque Lógico Leído %s:%s - Número de Bloque: %d", solicitud->query_id, res.nombre_archivo, res.tag, bloque_logico);

    destruir_metadatos_archivo(meta);
    pthread_mutex_unlock(&estado->mutex_file_system);

    res.exito = 1;
    return res;
}

t_eliminacion_tag eliminar_tag(const t_solicitud_storage* solicitud, t_log* logger) {
    t_eliminacion_tag mock;
    memset(&mock, 0, sizeof(t_eliminacion_tag));
    separar_tabla_y_tag(solicitud->tabla_version, mock.nombre_archivo, sizeof(mock.nombre_archivo), mock.tag, sizeof(mock.tag));
    mock.exito = 1;
    
    return mock;
}