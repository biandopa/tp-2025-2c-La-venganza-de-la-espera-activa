#include "../include/operaciones.h"
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <commons/log.h>
#include "../include/filesystem.h"


// Auxiliar: separa tabla y tag de un string tipo "TABLA:TAG". Devuelve 1 si ok, 0 si no hay ':'
int separar_tabla_y_tag(const char* tabla_version, char* tabla, size_t tabla_len, char* tag, size_t tag_len)
{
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

// Obtiene el mensaje de error correspondiente a un código de error
const char* obtener_mensaje_error(t_storage_error error_code)
{
    switch (error_code)
    {
    case NINGUN_ERROR:
        return "Sin error";
    case ERROR_FILE_TAG_INEXISTENTE:
        return "ERROR: File:Tag inexistente";
    case ERROR_TAG_INEXISTENTE:
        return "ERROR: Tag inexistente";
    case ERROR_FILE_TAG_PREEXISTENTE:
        return "ERROR: File:Tag preexistente";
    case ERROR_ESPACIO_INSUFICIENTE:
        return "ERROR: Espacio insuficiente";
    case ERROR_ESCRITURA_NO_PERMITIDA:
        return "ERROR: Escritura no permitida - File:Tag en estado COMMITED";
    case ERROR_LECTURA_FUERA_LIMITE:
        return "ERROR: Lectura fuera de limite";
    case ERROR_ESCRITURA_FUERA_LIMITE:
        return "ERROR: Escritura fuera de limite";
    case ERROR_INTERNO:
        return "ERROR: Error interno del sistema";
    default:
        return "ERROR: Desconocido";
    }
}

t_creacion_file crear_file(const t_solicitud_storage* solicitud, t_storage_estado* estado)
{
    t_creacion_file resp;
    memset(&resp, 0, sizeof(t_creacion_file));
    resp.error_code = NINGUN_ERROR;
    resp.error_msg[0] = '\0';

    // Aplicar retardo al inicio de la operación
    if (estado && estado->retardo_operacion > 0) usleep(estado->retardo_operacion * 1000);

    // Separar tabla:tag
    if (!separar_tabla_y_tag(solicitud->tabla_version, resp.nombre_archivo, sizeof(resp.nombre_archivo),
                             resp.tag_inicial, sizeof(resp.tag_inicial)))
    {
        log_error(estado->logger, "Formato inválido para tabla_version: %s", solicitud->tabla_version);
        strcpy(resp.estado, "ERROR");
        resp.bloques_asignados = -1;
        resp.error_code = ERROR_INTERNO;
        snprintf(resp.error_msg, sizeof(resp.error_msg), "ERROR: Formato inválido de File:Tag");
        return resp;
    }

    // Verificar si el archivo ya existe
    pthread_mutex_lock(&estado->mutex_file_system);
    char metadata_path[1024];
    snprintf(metadata_path, sizeof(metadata_path), "%s/%s/%s/metadata.config",
             estado->fs->files_path, resp.nombre_archivo, resp.tag_inicial);

    if (access(metadata_path, F_OK) == 0)
    {
        // File:Tag preexistente - ERROR
        log_warning(estado->logger, "##%d - CREATE error: File:Tag preexistente - %s:%s",
                    solicitud->query_id, resp.nombre_archivo, resp.tag_inicial);
        resp.bloques_asignados = 0;
        resp.error_code = ERROR_FILE_TAG_PREEXISTENTE;
        strcpy(resp.error_msg, obtener_mensaje_error(resp.error_code));
        pthread_mutex_unlock(&estado->mutex_file_system);
        return resp;
    }

    // Crear en el filesystem
    int rc = crear_archivo_fs(estado->fs, resp.nombre_archivo, resp.tag_inicial, estado->logger);
    pthread_mutex_unlock(&estado->mutex_file_system);

    if (rc != 0)
    {
        log_error(estado->logger, "Error al crear archivo en FS: %s:%s", resp.nombre_archivo, resp.tag_inicial);
        strcpy(resp.estado, "ERROR");
        resp.bloques_asignados = -1;
        resp.error_code = ERROR_INTERNO;
        snprintf(resp.error_msg, sizeof(resp.error_msg), "ERROR: Fallo interno al crear File:Tag");
        return resp;
    }

    strcpy(resp.estado, "WORK_IN_PROGRESS");
    resp.bloques_asignados = 0;
    return resp;
}

t_truncado_file truncar_file(const t_solicitud_storage* solicitud, t_storage_estado* estado)
{
    t_truncado_file res;
    memset(&res, 0, sizeof(t_truncado_file));
    res.error_code = NINGUN_ERROR;
    res.error_msg[0] = '\0';
    separar_tabla_y_tag(solicitud->tabla_version, res.nombre_archivo, sizeof(res.nombre_archivo), res.tag,
                        sizeof(res.tag));
    res.nuevo_tamanio = solicitud->longitud;

    // Aplicar retardo al inicio de la operación
    if (estado && estado->retardo_operacion > 0) usleep(estado->retardo_operacion * 1000);

    if (!estado || !estado->fs)
    {
        log_error(estado ? estado->logger : NULL, "Estado o FS nulo en truncar_file");
        res.exito = 0;
        res.error_code = ERROR_INTERNO;
        snprintf(res.error_msg, sizeof(res.error_msg), "ERROR: Fallo interno al truncar File:Tag");
        return res;
    }

    t_filesystem* fs = estado->fs;
    const int block_size = fs->superblock->block_size;

    // Cargar metadatos existentes
    pthread_mutex_lock(&estado->mutex_file_system);
    t_file_metadata* meta = cargar_metadatos_archivo(fs, res.nombre_archivo, res.tag, estado->logger);
    if (meta == NULL)
    {
        pthread_mutex_unlock(&estado->mutex_file_system);
        log_error(estado->logger, "##%d - TRUNCATE error: archivo no existe %s:%s", solicitud->query_id,
                  res.nombre_archivo, res.tag);
        res.exito = 0;
        res.error_code = ERROR_FILE_TAG_INEXISTENTE;
        strcpy(res.error_msg, obtener_mensaje_error(res.error_code));
        return res;
    }

    // Validar estado (no permitir escritura si está COMMITED)
    if (meta->estado == ESTADO_COMMITED)
    {
        pthread_mutex_unlock(&estado->mutex_file_system);
        log_warning(estado->logger, "##%d - TRUNCATE error: Escritura no permitida - %s:%s en estado COMMITED",
                    solicitud->query_id, res.nombre_archivo, res.tag);
        res.exito = 0;
        res.error_code = ERROR_ESCRITURA_NO_PERMITIDA;
        strcpy(res.error_msg, obtener_mensaje_error(res.error_code));
        return res;
    }

    int tamanio_viejo = meta->tamaño;
    int bloques_viejos = (tamanio_viejo + block_size - 1) / block_size; // ceil
    int bloques_nuevos = (res.nuevo_tamanio + block_size - 1) / block_size; // ceil
    if (res.nuevo_tamanio == 0) bloques_nuevos = 0;

    res.bloques_asignados = 0;
    res.bloques_liberados = 0;

    // Aumentar tamaño
    if (bloques_nuevos > bloques_viejos)
    {
        int faltan = bloques_nuevos - bloques_viejos;
        // Al incrementar el tamaño, todos los bloques lógicos nuevos deben apuntar inicialmente al bloque físico 0
        int bloque_inicial = bloques_viejos; // Índice del primer bloque lógico nuevo
        for (int i = 0; i < faltan; i++)
        {
            // Agregar bloque 0 a la metadata (todos los nuevos bloques apuntan a bloque 0)
            int* pblock = malloc(sizeof(int));
            *pblock = 0;
            list_add(meta->blocks, pblock);
            res.bloques_asignados++;
            
            // Log obligatorio: Hard Link Agregado (se creará después al llamar crear_hard_links_logicos)
            // Lo logueamos aquí para tener el query_id
            log_info(estado->logger, "##%d - %s:%s Se agregó el hard link del bloque lógico %d al bloque físico 0",
                     solicitud->query_id, res.nombre_archivo, res.tag, bloque_inicial + i);
        }
        meta->tamaño = res.nuevo_tamanio;
    }

    // Reducir tamaño
    else if (bloques_nuevos < bloques_viejos)
    {
        int sobran = bloques_viejos - bloques_nuevos;
        for (int i = 0; i < sobran; i++)
        {
            int ultimo_indice = list_size(meta->blocks) - 1;
            if (ultimo_indice < 0) break;
            int* pphys = list_get(meta->blocks, ultimo_indice);
            int phys = *pphys;

            // Construir path del hard link lógico a eliminar
            char logical_path[1024];
            snprintf(logical_path, sizeof(logical_path), "%s/%s/%s/logical_blocks/%06d.dat",
                     fs->files_path, res.nombre_archivo, res.tag, ultimo_indice);

            // Contar referencias ANTES de eliminar el hard link
            int referencias = contar_referencias_bloque(fs, phys, estado->logger);

            // Eliminar el hard link del sistema de archivos
            if (unlink(logical_path) == 0)
            {
                log_info(estado->logger,
                         "##%d - %s:%s Se eliminó el hard link del bloque lógico %d al bloque físico %d",
                         solicitud->query_id, res.nombre_archivo, res.tag, ultimo_indice, phys);
            }

            // Si era la única referencia al bloque físico, marcarlo como libre
            if (referencias == 1)
            {
                marcar_bloque_libre(fs, phys);
                log_info(estado->logger, "##%d - Bloque Físico Liberado - Número de Bloque: %d", solicitud->query_id,
                         phys);
            }

            // Eliminar de la lista de bloques de la metadata
            list_remove_and_destroy_element(meta->blocks, ultimo_indice, free);
            res.bloques_liberados++;
        }
        meta->tamaño = res.nuevo_tamanio;
    }

    // Igual tamaño: nada que hacer

    // Guardar metadata actualizada
    if (guardar_metadatos_archivo(fs, meta, estado->logger) != 0)
    {
        log_error(estado->logger, "##%d - Error guardando metadatos tras TRUNCATE para %s:%s", solicitud->query_id,
                  res.nombre_archivo, res.tag);
        destruir_metadatos_archivo(meta);
        pthread_mutex_unlock(&estado->mutex_file_system);
        res.exito = 0;
        return res;
    }

    // Asegurar hard links lógicos correctos para el nuevo conjunto
    if (crear_hard_links_logicos(fs, meta, estado->logger) != 0)
    {
        log_error(estado->logger, "##%d - Error recreando hard links lógicos tras TRUNCATE %s:%s", solicitud->query_id,
                  res.nombre_archivo, res.tag);
    }

    destruir_metadatos_archivo(meta);
    pthread_mutex_unlock(&estado->mutex_file_system);

    res.exito = 1;
    return res;
}

t_tag_file taggear_file(const t_solicitud_storage* solicitud, t_storage_estado* estado)
{
    t_tag_file result;
    memset(&result, 0, sizeof(t_tag_file));
    result.error_code = NINGUN_ERROR;
    result.error_msg[0] = '\0';

    // Aplicar retardo al inicio de la operación
    if (estado && estado->retardo_operacion > 0) usleep(estado->retardo_operacion * 1000);

    if (!estado || !estado->fs)
    {
        log_error(estado ? estado->logger : NULL, "Estado o FS nulo en taggear_file");
        result.exito = 0;
        result.error_code = ERROR_INTERNO;
        snprintf(result.error_msg, sizeof(result.error_msg), "ERROR: Fallo interno al taggear File:Tag");
        return result;
    }

    t_filesystem* fs = estado->fs;
    t_log* logger = estado->logger;

    // Separar tabla y tag origen
    separar_tabla_y_tag(solicitud->tabla_version, result.nombre_archivo, sizeof(result.nombre_archivo),
                        result.tag_origen, sizeof(result.tag_origen));

    // Tag destino: parsear para extraer solo el tag (después del ':')
    char tabla_destino_dummy[128];
    separar_tabla_y_tag(solicitud->tag_destino, tabla_destino_dummy, sizeof(tabla_destino_dummy), result.tag_destino,
                        sizeof(result.tag_destino));

    // Validar que File:Tag origen existe
    if (!existe_file_tag(fs, result.nombre_archivo, result.tag_origen))
    {
        log_warning(logger, "##%d - TAG rechazado: File:Tag origen inexistente - %s:%s",
                    solicitud->query_id, result.nombre_archivo, result.tag_origen);
        result.exito = 0;
        result.error_code = ERROR_FILE_TAG_INEXISTENTE;
        strcpy(result.error_msg, obtener_mensaje_error(result.error_code));
        return result;
    }

    // Validar que File:Tag destino NO existe
    if (existe_file_tag(fs, result.nombre_archivo, result.tag_destino))
    {
        log_warning(logger, "##%d - TAG rechazado: File:Tag destino preexistente - %s:%s",
                    solicitud->query_id, result.nombre_archivo, result.tag_destino);
        result.exito = 0;
        result.error_code = ERROR_FILE_TAG_PREEXISTENTE;
        strcpy(result.error_msg, obtener_mensaje_error(result.error_code));
        return result;
    }

    // Copiar directorio completo del tag origen al destino
    if (copiar_tag_completo(fs, result.nombre_archivo, result.tag_origen, result.tag_destino, solicitud->query_id, logger) != 0)
    {
        log_error(logger, "Error al copiar tag completo: %s:%s -> %s:%s",
                  result.nombre_archivo, result.tag_origen, result.nombre_archivo, result.tag_destino);
        result.exito = 0;
        return result;
    }

    strcpy(result.estado, "WORK_IN_PROGRESS");
    result.exito = 1;

    return result;
}

t_commit_file commit_file(const t_solicitud_storage* solicitud, t_storage_estado* estado)
{
    t_commit_file result;
    memset(&result, 0, sizeof(t_commit_file));
    result.error_code = NINGUN_ERROR;
    result.error_msg[0] = '\0';

    // Aplicar retardo al inicio de la operación
    if (estado && estado->retardo_operacion > 0) usleep(estado->retardo_operacion * 1000);

    if (!estado || !estado->fs)
    {
        log_error(estado ? estado->logger : NULL, "Estado o FS nulo en commit_file");
        result.exito = 0;
        result.error_code = ERROR_INTERNO;
        snprintf(result.error_msg, sizeof(result.error_msg), "ERROR: Fallo interno al commit File:Tag");
        return result;
    }

    t_filesystem* fs = estado->fs;
    t_log* logger = estado->logger;

    // Separar tabla y tag
    separar_tabla_y_tag(solicitud->tabla_version, result.nombre_archivo, sizeof(result.nombre_archivo), result.tag,
                        sizeof(result.tag));

    // Cargar metadatos del File:Tag
    t_file_metadata* metadata = cargar_metadatos_archivo(fs, result.nombre_archivo, result.tag, logger);
    if (metadata == NULL)
    {
        log_warning(logger, "##%d - COMMIT rechazado: File:Tag inexistente - %s:%s",
                    solicitud->query_id, result.nombre_archivo, result.tag);
        result.exito = 0;
        result.error_code = ERROR_FILE_TAG_INEXISTENTE;
        strcpy(result.error_msg, obtener_mensaje_error(result.error_code));
        return result;
    }

    // Si ya está en estado COMMITED, retornar sin hacer nada
    if (metadata->estado == ESTADO_COMMITED)
    {
        log_debug(logger, "File:Tag %s:%s ya está en estado COMMITED, no se requiere acción",
                  result.nombre_archivo, result.tag);
        strcpy(result.estado, "COMMITED");
        result.bloques_deduplicados = 0;
        result.exito = 1;
        destruir_metadatos_archivo(metadata);
        return result;
    }

    // Buffer para leer contenido de bloques
    void* buffer = malloc(fs->superblock->block_size);
    if (buffer == NULL)
    {
        log_error(logger, "Error al asignar memoria para buffer de lectura");
        destruir_metadatos_archivo(metadata);
        result.exito = 0;
        return result;
    }

    int bloques_deduplicados = 0;

    // Para cada bloque lógico del File:Tag
    for (int i = 0; i < list_size(metadata->blocks); i++)
    {
        int* bloque_fisico_actual = list_get(metadata->blocks, i);

        // Aplicar retardo de acceso a bloque antes de leer
        if (estado && estado->retardo_acceso_bloque > 0) usleep(estado->retardo_acceso_bloque * 1000);

        // Leer contenido del bloque físico actual
        if (leer_bloque_fisico(fs, *bloque_fisico_actual, buffer, fs->superblock->block_size, logger) < 0)
        {
            log_error(logger, "Error al leer bloque físico %d", *bloque_fisico_actual);
            continue;
        }

        // Calcular hash MD5 del contenido
        char hash[33];
        if (calcular_hash_md5(buffer, fs->superblock->block_size, hash) != 0)
        {
            log_error(logger, "Error al calcular hash MD5 para bloque %d", *bloque_fisico_actual);
            continue;
        }

        // Buscar si existe un bloque con el mismo hash
        int bloque_existente = buscar_bloque_por_hash(fs, hash);

        if (bloque_existente >= 0 && bloque_existente != *bloque_fisico_actual)
        {
            // Encontró un bloque con el mismo contenido (deduplicación)

            // Guardar bloque físico actual antes de modificarlo (para el log)
            int bloque_fisico_anterior = *bloque_fisico_actual;

            // Contar referencias del bloque físico actual
            int referencias = contar_referencias_bloque(fs, *bloque_fisico_actual, logger);

            // Eliminar hard link actual
            char logical_path[1024];
            snprintf(logical_path, sizeof(logical_path), "%s/%s/%s/logical_blocks/%06d.dat",
                     fs->files_path, result.nombre_archivo, result.tag, i);

            if (unlink(logical_path) != 0)
            {
                log_error(logger, "Error al eliminar hard link: %s", logical_path);
                continue;
            }
            
            // Log obligatorio: Hard Link Eliminado
            log_info(logger, "##%d - %s:%s Se eliminó el hard link del bloque lógico %d al bloque físico %d",
                     solicitud->query_id, result.nombre_archivo, result.tag, i, bloque_fisico_anterior);

            // Si era la única referencia, marcar el bloque como libre
            if (referencias == 1)
            {
                marcar_bloque_libre(fs, *bloque_fisico_actual);
                log_info(logger, "##%d - Bloque Físico Liberado - Número de Bloque: %d",
                         solicitud->query_id, bloque_fisico_anterior);
            }

            // Crear hard link al bloque físico pre-existente
            char physical_path[1024];
            snprintf(physical_path, sizeof(physical_path), "%s/block%04d.dat",
                     fs->physical_blocks_path, bloque_existente);

            if (link(physical_path, logical_path) != 0)
            {
                log_error(logger, "Error al crear hard link de deduplicación: %s -> %s",
                          physical_path, logical_path);
                continue;
            }
            
            // Log obligatorio: Hard Link Agregado
            log_info(logger, "##%d - %s:%s Se agregó el hard link del bloque lógico %d al bloque físico %d",
                     solicitud->query_id, result.nombre_archivo, result.tag, i, bloque_existente);

            // Actualizar metadata con el nuevo bloque físico
            *bloque_fisico_actual = bloque_existente;

            // Log de deduplicación
            log_info(logger, "##%d - %s:%s Bloque Lógico %d se reasigna de %d a %d",
                     solicitud->query_id, result.nombre_archivo, result.tag,
                     i, bloque_fisico_anterior, bloque_existente);

            bloques_deduplicados++;
        }
        else if (bloque_existente < 0)
        {
            // No encontró bloque con mismo hash, agregar al índice
            if (asociar_hash_bloque(fs, hash, *bloque_fisico_actual) != 0)
            {
                log_error(logger, "Error al asociar hash con bloque %d", *bloque_fisico_actual);
            }
            else
            {
                log_debug(logger, "Hash asociado al bloque físico %d", *bloque_fisico_actual);
            }
        }
        // Si bloque_existente == bloque_fisico_actual, ya está en el índice, no hacer nada
    }

    free(buffer);

    // Cambiar estado a COMMITED
    metadata->estado = ESTADO_COMMITED;

    // Guardar metadatos actualizados
    if (guardar_metadatos_archivo(fs, metadata, logger) != 0)
    {
        log_error(logger, "Error al guardar metadatos después de COMMIT");
        destruir_metadatos_archivo(metadata);
        result.exito = 0;
        return result;
    }

    strcpy(result.estado, "COMMITED");
    result.bloques_deduplicados = bloques_deduplicados;
    result.exito = 1;

    destruir_metadatos_archivo(metadata);

    log_debug(logger, "COMMIT completado para %s:%s - %d bloques deduplicados",
              result.nombre_archivo, result.tag, bloques_deduplicados);

    return result;
}

t_escritura_bloque escribir_bloque(const t_solicitud_storage* solicitud, t_storage_estado* estado)
{
    t_escritura_bloque res;
    memset(&res, 0, sizeof(t_escritura_bloque));
    res.error_code = NINGUN_ERROR;
    res.error_msg[0] = '\0';
    separar_tabla_y_tag(solicitud->tabla_version, res.nombre_archivo, sizeof(res.nombre_archivo), res.tag,
                        sizeof(res.tag));

    // Aplicar retardo al inicio de la operación
    if (estado && estado->retardo_operacion > 0) usleep(estado->retardo_operacion * 1000);

    if (!estado || !estado->fs)
    {
        log_error(estado ? estado->logger : NULL, "WRITE: estado o fs nulo");
        res.exito = 0;
        res.error_code = ERROR_INTERNO;
        snprintf(res.error_msg, sizeof(res.error_msg), "ERROR: Fallo interno al escribir File:Tag");
        return res;
    }

    t_filesystem* fs = estado->fs;
    const int block_size = fs->superblock->block_size;

    // Proteger acceso al FS
    pthread_mutex_lock(&estado->mutex_file_system);

    // Cargar metadatos
    t_file_metadata* meta = cargar_metadatos_archivo(fs, res.nombre_archivo, res.tag, estado->logger);
    if (meta == NULL)
    {
        pthread_mutex_unlock(&estado->mutex_file_system);
        log_warning(estado->logger, "##%d - WRITE rechazado: File:Tag inexistente %s:%s", solicitud->query_id,
                    res.nombre_archivo, res.tag);
        res.exito = 0;
        res.error_code = ERROR_FILE_TAG_INEXISTENTE;
        strcpy(res.error_msg, obtener_mensaje_error(res.error_code));
        return res;
    }

    // Validar estado
    if (meta->estado == ESTADO_COMMITED)
    {
        pthread_mutex_unlock(&estado->mutex_file_system);
        log_warning(estado->logger, "##%d - WRITE rechazado: Escritura no permitida - %s:%s en estado COMMITED",
                    solicitud->query_id, res.nombre_archivo, res.tag);
        res.exito = 0;
        res.error_code = ERROR_ESCRITURA_NO_PERMITIDA;
        strcpy(res.error_msg, obtener_mensaje_error(res.error_code));
        destruir_metadatos_archivo(meta);
        return res;
    }

    // Validar que posición < tamaño
    if (solicitud->posicion < 0 || solicitud->posicion >= meta->tamaño)
    {
        pthread_mutex_unlock(&estado->mutex_file_system);
        log_warning(estado->logger,
                    "##%d - WRITE rechazado: Escritura fuera de limite - posición %d >= tamaño %d para %s:%s",
                    solicitud->query_id, solicitud->posicion, meta->tamaño, res.nombre_archivo, res.tag);
        res.exito = 0;
        res.error_code = ERROR_ESCRITURA_FUERA_LIMITE;
        strcpy(res.error_msg, obtener_mensaje_error(res.error_code));
        destruir_metadatos_archivo(meta);
        return res;
    }

    // Longitud de la escritura
    const int longitud_escritura = strlen(solicitud->contenido);

    // Si no hay nada que escribir, retornar OK sin modificar nada
    if (longitud_escritura == 0)
    {
        pthread_mutex_unlock(&estado->mutex_file_system);
        destruir_metadatos_archivo(meta);
        res.exito = 1;
        return res;
    }

    // Validar que no se escriba más allá del tamaño actual del archivo
    if (solicitud->posicion + longitud_escritura > meta->tamaño)
    {
        pthread_mutex_unlock(&estado->mutex_file_system);
        log_warning(estado->logger,
                    "##%d - WRITE rechazado: Escritura fuera de limite - rango [%d, %d) excede tamaño %d para %s:%s",
                    solicitud->query_id,
                    solicitud->posicion,
                    solicitud->posicion + longitud_escritura,
                    meta->tamaño,
                    res.nombre_archivo,
                    res.tag);
        res.exito = 0;
        res.error_code = ERROR_ESCRITURA_FUERA_LIMITE;
        strcpy(res.error_msg, obtener_mensaje_error(res.error_code));
        destruir_metadatos_archivo(meta);
        return res;
    }

    // Calcular el rango de bloques lógicos afectados
    const int inicio_archivo = solicitud->posicion;
    const int fin_archivo_excl = solicitud->posicion + longitud_escritura; // no inclusivo

    int bloque_inicio = inicio_archivo / block_size;
    int bloque_fin = (fin_archivo_excl - 1) / block_size; // al menos bloque_inicio

    res.numero_bloque = bloque_inicio;

    // Verificar que los bloques lógicos están asignados
    if (bloque_inicio < 0 || bloque_fin >= list_size(meta->blocks))
    {
        pthread_mutex_unlock(&estado->mutex_file_system);
        log_error(estado->logger,
                  "##%d - WRITE fuera de límite lógico: bloques [%d, %d] no asignados completamente en %s:%s",
                  solicitud->query_id, bloque_inicio, bloque_fin, res.nombre_archivo, res.tag);
        res.exito = 0;
        destruir_metadatos_archivo(meta);
        return res;
    }

    // Buffer temporal para leer/modificar/escribir bloques físicos completos
    char* bloque_buffer = malloc(block_size);
    if (bloque_buffer == NULL)
    {
        pthread_mutex_unlock(&estado->mutex_file_system);
        log_error(estado->logger, "##%d - WRITE error al asignar buffer temporal de bloque para %s:%s",
                  solicitud->query_id, res.nombre_archivo, res.tag);
        res.exito = 0;
        res.error_code = ERROR_INTERNO;
        snprintf(res.error_msg, sizeof(res.error_msg), "ERROR: Fallo interno al escribir File:Tag");
        destruir_metadatos_archivo(meta);
        return res;
    }

    // Escribir sobre todos los bloques lógicos afectados
    for (int bloque_logico = bloque_inicio; bloque_logico <= bloque_fin; bloque_logico++)
    {
        int* pphys = list_get(meta->blocks, bloque_logico);
        int phys = *pphys;

        // Calcular el rango de bytes de archivo que corresponden a este bloque
        int bloque_inicio_archivo = bloque_logico * block_size;
        int bloque_fin_archivo = bloque_inicio_archivo + block_size;

        // Intersección del rango de escritura con el rango del bloque
        int write_start_archivo = inicio_archivo > bloque_inicio_archivo ? inicio_archivo : bloque_inicio_archivo;
        int write_end_archivo = fin_archivo_excl < bloque_fin_archivo ? fin_archivo_excl : bloque_fin_archivo;

        int bytes_a_escribir_en_bloque = write_end_archivo - write_start_archivo;
        if (bytes_a_escribir_en_bloque <= 0)
        {
            continue; // Nada para este bloque
        }

        int offset_en_bloque = write_start_archivo - bloque_inicio_archivo;
        int offset_en_buffer = write_start_archivo - inicio_archivo;

        // Contar referencias globales al bloque físico
        int referencias = contar_referencias_bloque(fs, phys, estado->logger);
        if (referencias < 0)
        {
            log_error(estado->logger,
                      "##%d - WRITE error al contar referencias del bloque físico %d para %s:%s (bloque lógico %d)",
                      solicitud->query_id, phys, res.nombre_archivo, res.tag, bloque_logico);
            free(bloque_buffer);
            pthread_mutex_unlock(&estado->mutex_file_system);
            destruir_metadatos_archivo(meta);
            res.exito = 0;
            return res;
        }

        // Si es única referencia -> modificar bloque físico in-place
        if (referencias <= 1)
        {
            if (estado && estado->retardo_acceso_bloque > 0) usleep(estado->retardo_acceso_bloque * 1000);

            // Leer contenido actual del bloque
            if (leer_bloque_fisico(fs, phys, bloque_buffer, block_size, estado->logger) < 0)
            {
                log_error(estado->logger,
                          "##%d - WRITE error al leer bloque físico %d para %s:%s (bloque lógico %d)",
                          solicitud->query_id, phys, res.nombre_archivo, res.tag, bloque_logico);
                free(bloque_buffer);
                pthread_mutex_unlock(&estado->mutex_file_system);
                destruir_metadatos_archivo(meta);
                res.exito = 0;
                return res;
            }

            // Sobrescribir la porción correspondiente
            memcpy(bloque_buffer + offset_en_bloque,
                   solicitud->contenido + offset_en_buffer,
                   bytes_a_escribir_en_bloque);

            // Escribir bloque completo actualizado
            if (escribir_bloque_fisico(fs, phys, bloque_buffer, block_size, estado->logger) != 0)
            {
                log_error(estado->logger,
                          "##%d - WRITE error al escribir bloque físico %d para %s:%s (bloque lógico %d)",
                          solicitud->query_id, phys, res.nombre_archivo, res.tag, bloque_logico);
                free(bloque_buffer);
                pthread_mutex_unlock(&estado->mutex_file_system);
                destruir_metadatos_archivo(meta);
                res.exito = 0;
                return res;
            }

            log_debug(estado->logger,
                      "##%d - %s:%s Bloque lógico %d escrito en bloque físico %d (bytes %d-%d del archivo)",
                      solicitud->query_id,
                      res.nombre_archivo,
                      res.tag,
                      bloque_logico,
                      phys,
                      write_start_archivo,
                      write_end_archivo - 1);
        }
        // Si múltiples referencias -> Copy-On-Write a un nuevo bloque físico
        else
        {
            int nuevo = encontrar_bloque_libre(fs);
            if (nuevo < 0)
            {
                log_warning(estado->logger,
                            "##%d - WRITE rechazado: Espacio insuficiente - no hay bloques libres para COW en %s:%s",
                            solicitud->query_id, res.nombre_archivo, res.tag);
                free(bloque_buffer);
                pthread_mutex_unlock(&estado->mutex_file_system);
                destruir_metadatos_archivo(meta);
                res.exito = 0;
                res.error_code = ERROR_ESPACIO_INSUFICIENTE;
                strcpy(res.error_msg, obtener_mensaje_error(res.error_code));
                return res;
            }

            // Marcar ocupado y log
            marcar_bloque_ocupado(fs, nuevo);
            log_info(estado->logger,
                     "##%d - Bloque Físico Reservado - Número de Bloque: %d (COW de bloque lógico %d, físico %d)",
                     solicitud->query_id, nuevo, bloque_logico, phys);

            if (estado && estado->retardo_acceso_bloque > 0) usleep(estado->retardo_acceso_bloque * 1000);

            // Leer contenido actual del bloque original
            if (leer_bloque_fisico(fs, phys, bloque_buffer, block_size, estado->logger) < 0)
            {
                log_error(estado->logger,
                          "##%d - WRITE error al leer bloque físico original %d para %s:%s (bloque lógico %d)",
                          solicitud->query_id, phys, res.nombre_archivo, res.tag, bloque_logico);
                marcar_bloque_libre(fs, nuevo);
                free(bloque_buffer);
                pthread_mutex_unlock(&estado->mutex_file_system);
                destruir_metadatos_archivo(meta);
                res.exito = 0;
                return res;
            }

            // Sobrescribir la porción correspondiente en el buffer
            memcpy(bloque_buffer + offset_en_bloque,
                   solicitud->contenido + offset_en_buffer,
                   bytes_a_escribir_en_bloque);

            // Escribir contenido en nuevo bloque físico
            if (escribir_bloque_fisico(fs, nuevo, bloque_buffer, block_size, estado->logger) != 0)
            {
                log_error(estado->logger,
                          "##%d - WRITE error al escribir nuevo bloque físico %d para %s:%s (bloque lógico %d)",
                          solicitud->query_id, nuevo, res.nombre_archivo, res.tag, bloque_logico);
                // rollback marca libre
                marcar_bloque_libre(fs, nuevo);
                free(bloque_buffer);
                pthread_mutex_unlock(&estado->mutex_file_system);
                destruir_metadatos_archivo(meta);
                res.exito = 0;
                return res;
            }

            // Actualizar metadata para apuntar al nuevo bloque
            *pphys = nuevo;

            // Actualizar hard links: recrear enlaces y logear cambio
            if (crear_hard_links_logicos(fs, meta, estado->logger) != 0)
            {
                log_error(estado->logger, "##%d - Error recreando hard links tras COW %s:%s",
                          solicitud->query_id, res.nombre_archivo, res.tag);
            }
            else
            {
                log_info(estado->logger,
                         "##%d - %s:%s Se agregó el hard link del bloque lógico %d al bloque físico %d",
                         solicitud->query_id, res.nombre_archivo, res.tag, bloque_logico, nuevo);
                log_info(estado->logger,
                         "##%d - %s:%s Se eliminó el hard link del bloque lógico %d al bloque físico %d",
                         solicitud->query_id, res.nombre_archivo, res.tag, bloque_logico, phys);
            }

            // Verificar si el bloque viejo quedó sin referencias después del COW
            int referencias_after = contar_referencias_bloque(fs, phys, estado->logger);
            if (referencias_after == 0)
            {
                marcar_bloque_libre(fs, phys);
                log_info(estado->logger,
                         "##%d - Bloque Físico Liberado - Número de Bloque: %d",
                         solicitud->query_id, phys);
            }
        }
    }

    free(bloque_buffer);

    // Guardar metadata actualizada
    if (guardar_metadatos_archivo(fs, meta, estado->logger) != 0)
    {
        log_error(estado->logger, "##%d - WRITE error guardando metadata para %s:%s", solicitud->query_id,
                  res.nombre_archivo, res.tag);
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

t_lectura_bloque leer_bloque(const t_solicitud_storage* solicitud, t_storage_estado* estado)
{
    t_lectura_bloque res;
    memset(&res, 0, sizeof(t_lectura_bloque));
    res.error_code = NINGUN_ERROR;
    res.error_msg[0] = '\0';
    separar_tabla_y_tag(solicitud->tabla_version, res.nombre_archivo, sizeof(res.nombre_archivo), res.tag,
                        sizeof(res.tag));

    // Aplicar retardo al inicio de la operación
    if (estado && estado->retardo_operacion > 0) usleep(estado->retardo_operacion * 1000);

    if (!estado || !estado->fs)
    {
        log_error(estado ? estado->logger : NULL, "READ: estado o fs nulo");
        res.exito = 0;
        res.error_code = ERROR_INTERNO;
        snprintf(res.error_msg, sizeof(res.error_msg), "ERROR: Fallo interno al leer File:Tag");
        return res;
    }

    t_filesystem* fs = estado->fs;
    const int block_size = fs->superblock->block_size;

    pthread_mutex_lock(&estado->mutex_file_system);

    t_file_metadata* meta = cargar_metadatos_archivo(fs, res.nombre_archivo, res.tag, estado->logger);
    if (meta == NULL)
    {
        pthread_mutex_unlock(&estado->mutex_file_system);
        log_warning(estado->logger, "##%d - READ rechazado: File:Tag inexistente %s:%s", solicitud->query_id,
                    res.nombre_archivo, res.tag);
        res.exito = 0;
        res.error_code = ERROR_FILE_TAG_INEXISTENTE;
        strcpy(res.error_msg, obtener_mensaje_error(res.error_code));
        return res;
    }

    // Validar posición dentro del tamaño
    if (solicitud->posicion < 0 || solicitud->posicion >= meta->tamaño)
    {
        pthread_mutex_unlock(&estado->mutex_file_system);
        log_warning(estado->logger,
                    "##%d - READ rechazado: Lectura fuera de limite - posición %d >= tamaño %d para %s:%s",
                    solicitud->query_id, solicitud->posicion, meta->tamaño, res.nombre_archivo, res.tag);
        res.exito = 0;
        res.error_code = ERROR_LECTURA_FUERA_LIMITE;
        strcpy(res.error_msg, obtener_mensaje_error(res.error_code));
        destruir_metadatos_archivo(meta);
        return res;
    }

    // Calcular bloque lógico
    int bloque_logico = solicitud->posicion / block_size;
    res.numero_bloque = bloque_logico;

    if (bloque_logico < 0 || bloque_logico >= list_size(meta->blocks))
    {
        pthread_mutex_unlock(&estado->mutex_file_system);
        log_error(estado->logger, "##%d - READ fuera de límite lógico: bloque lógico %d no asignado en %s:%s",
                  solicitud->query_id, bloque_logico, res.nombre_archivo, res.tag);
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
    if (leidos < 0)
    {
        pthread_mutex_unlock(&estado->mutex_file_system);
        log_error(estado->logger, "##%d - READ error leyendo bloque físico %d para %s:%s", solicitud->query_id, phys,
                  res.nombre_archivo, res.tag);
        res.exito = 0;
        destruir_metadatos_archivo(meta);
        return res;
    }

    // Copiar contenido retornado al struct (asegurar no overflow)
    size_t copy_len = (size_t)leidos < sizeof(res.contenido) - 1 ? (size_t)leidos : sizeof(res.contenido) - 1;
    memcpy(res.contenido, buffer, copy_len);
    res.contenido[copy_len] = '\0';

    destruir_metadatos_archivo(meta);
    pthread_mutex_unlock(&estado->mutex_file_system);

    res.exito = 1;
    return res;
}

t_eliminacion_tag eliminar_tag(const t_solicitud_storage* solicitud, t_storage_estado* estado)
{
    t_eliminacion_tag result;
    memset(&result, 0, sizeof(t_eliminacion_tag));
    result.error_code = NINGUN_ERROR;
    result.error_msg[0] = '\0';

    // Aplicar retardo al inicio de la operación
    if (estado && estado->retardo_operacion > 0) usleep(estado->retardo_operacion * 1000);

    if (!estado || !estado->fs)
    {
        log_error(estado ? estado->logger : NULL, "DELETE: estado o fs nulo");
        result.exito = 0;
        result.error_code = ERROR_INTERNO;
        snprintf(result.error_msg, sizeof(result.error_msg), "ERROR: Fallo interno al eliminar File:Tag");
        return result;
    }

    t_filesystem* fs = estado->fs;
    t_log* logger = estado->logger;

    // Separar tabla y tag
    separar_tabla_y_tag(solicitud->tabla_version, result.nombre_archivo, sizeof(result.nombre_archivo), result.tag,
                        sizeof(result.tag));

    // Validar que File:Tag existe
    if (!existe_file_tag(fs, result.nombre_archivo, result.tag))
    {
        log_warning(logger, "##%d - DELETE rechazado: File:Tag inexistente - %s:%s",
                    solicitud->query_id, result.nombre_archivo, result.tag);
        result.exito = 0;
        result.error_code = ERROR_FILE_TAG_INEXISTENTE;
        strcpy(result.error_msg, obtener_mensaje_error(result.error_code));
        return result;
    }

    // Validar que NO es el archivo inicial protegido
    if (es_archivo_inicial_protegido(result.nombre_archivo, result.tag))
    {
        log_error(logger, "Error DELETE: No se puede eliminar el archivo inicial protegido - %s:%s",
                  result.nombre_archivo, result.tag);
        result.exito = 0;
        return result;
    }

    // Cargar metadatos del archivo
    t_file_metadata* metadata = cargar_metadatos_archivo(fs, result.nombre_archivo, result.tag, logger);
    if (metadata == NULL)
    {
        log_error(logger, "Error al cargar metadatos para DELETE: %s:%s", result.nombre_archivo, result.tag);
        result.exito = 0;
        return result;
    }

    // Para cada bloque lógico
    for (int i = 0; i < list_size(metadata->blocks); i++)
    {
        int* bloque_fisico = list_get(metadata->blocks, i);

        // Obtener path del hard link
        char logical_path[1024];
        snprintf(logical_path, sizeof(logical_path), "%s/%s/%s/logical_blocks/%06d.dat",
                 fs->files_path, result.nombre_archivo, result.tag, i);

        // Contar referencias al bloque físico ANTES de eliminar el hard link
        int referencias = contar_referencias_bloque(fs, *bloque_fisico, logger);

        // Eliminar hard link
        if (unlink(logical_path) == 0)
        {
            log_info(logger, "##%d - %s:%s Se eliminó el hard link del bloque lógico %d al bloque físico %d",
                     solicitud->query_id, result.nombre_archivo, result.tag, i, *bloque_fisico);
        }

        // Si no hay otras referencias (solo quedaba este hard link), marcar libre en bitmap
        if (referencias == 1)
        {
            if (marcar_bloque_libre(fs, *bloque_fisico) == 0)
            {
                log_info(logger, "##%d - Bloque Físico Liberado - Número de Bloque: %d",
                         solicitud->query_id, *bloque_fisico);
            }
        }
    }

    // Eliminar directorio del tag completo
    char tag_path[1024];
    snprintf(tag_path, sizeof(tag_path), "%s/%s/%s", fs->files_path, result.nombre_archivo, result.tag);

    if (eliminar_directorios(tag_path, logger) != 0)
    {
        log_error(logger, "Error al eliminar directorio del tag: %s", tag_path);
        destruir_metadatos_archivo(metadata);
        result.exito = 0;
        return result;
    }

    // Verificar si no quedan más tags del file
    int tags_restantes = contar_tags_de_file(fs, result.nombre_archivo, logger);
    if (tags_restantes == 0)
    {
        // Eliminar directorio del file
        char file_path[1024];
        snprintf(file_path, sizeof(file_path), "%s/%s", fs->files_path, result.nombre_archivo);

        if (eliminar_directorios(file_path, logger) != 0)
        {
            log_error(logger, "Error al eliminar directorio del file: %s", file_path);
        }
        else
        {
            log_debug(logger, "Directorio del file eliminado (no quedan tags): %s", file_path);
        }
    }

    destruir_metadatos_archivo(metadata);
    result.exito = 1;

    return result;
}
