#include "../include/memoria.h"
#include <stdlib.h>
#include <string.h>
#include <commons/collections/dictionary.h>
#include <commons/collections/list.h>
#include "../include/operaciones.h"

void destruir_entrada_pagina(t_entrada_pagina* entrada)
{
    if (entrada == NULL)
    {
        return;
    }
    if (entrada->file_tag != NULL)
    {
        free(entrada->file_tag);
    }
    free(entrada);
}

void destruir_tabla_paginas(t_tabla_paginas* tabla)
{
    if (tabla == NULL)
    {
        return;
    }

    // Liberar el file_tag
    if (tabla->file_tag != NULL)
    {
        free(tabla->file_tag);
    }

    // Destruir la lista de páginas y sus elementos
    if (tabla->paginas != NULL)
    {
        list_destroy_and_destroy_elements(tabla->paginas, (void(*)(void*))destruir_entrada_pagina);
    }

    free(tabla);
}

/**
 * @brief Parsea un file_tag en sus componentes file y tag
 * @param file_tag String con formato "file:tag"
 * @param file_out Buffer para almacenar el nombre del archivo (debe tener al menos 128 bytes)
 * @param tag_out Buffer para almacenar el tag (debe tener al menos 128 bytes)
 */
static void parsear_file_tag(const char* file_tag, char* file_out, char* tag_out)
{
    if (file_tag == NULL || file_out == NULL || tag_out == NULL)
    {
        if (file_out) strcpy(file_out, "UNKNOWN");
        if (tag_out) strcpy(tag_out, "UNKNOWN");
        return;
    }

    char file_tag_copia[256];
    strncpy(file_tag_copia, file_tag, sizeof(file_tag_copia) - 1);
    file_tag_copia[sizeof(file_tag_copia) - 1] = '\0';

    char* file = strtok(file_tag_copia, ":");
    char* tag = strtok(NULL, ":");

    if (file != NULL)
    {
        strncpy(file_out, file, 127);
        file_out[127] = '\0';
    }
    else
    {
        strcpy(file_out, "UNKNOWN");
    }

    if (tag != NULL)
    {
        strncpy(tag_out, tag, 127);
        tag_out[127] = '\0';
    }
    else
    {
        strcpy(tag_out, "UNKNOWN");
    }
}

t_memoria_interna* crear_memoria_interna(const int tam_memoria, const int tam_pagina, const char* algoritmo_reemplazo,
                                         t_log* logger)
{
    if (tam_memoria <= 0 || tam_pagina <= 0)
    {
        log_error(logger, "Tamaños de memoria inválidos");
        return NULL;
    }

    t_memoria_interna* memoria = malloc(sizeof(t_memoria_interna));
    if (memoria == NULL)
    {
        log_error(logger, "Error al asignar memoria para t_memoria_interna");
        return NULL;
    }

    // Asignar espacio de memoria física (como un array de bytes)
    memoria->memoria = calloc(tam_memoria, sizeof(char));
    if (memoria->memoria == NULL)
    {
        log_error(logger, "Error al asignar memoria física");
        free(memoria);
        return NULL;
    }

    // Calcular cantidad de páginas (marcos)
    const int cant_paginas = tam_memoria / tam_pagina;
    memoria->cant_paginas_libres = cant_paginas;
    memoria->tam_pagina = tam_pagina;

    // Inicializar tamaño total y estructuras auxiliares
    memoria->tamanio_memoria = tam_memoria;
    memoria->paginasOrdenadas = list_create();
    if (memoria->paginasOrdenadas == NULL)
    {
        log_error(logger, "Error al crear lista paginasOrdenadas");
        free(memoria->memoria);
        free(memoria);
        return NULL;
    }

    // Inicializar algoritmo de reemplazo desde configuración
    memoria->algoritmo = strdup(algoritmo_reemplazo);

    // Crear bitmap para rastrear páginas libres/ocupadas
    // true = libre, false = ocupada
    memoria->bitmap_libres = calloc(cant_paginas, sizeof(bool));
    if (memoria->bitmap_libres == NULL)
    {
        log_error(logger, "Error al asignar bitmap de páginas");
        free(memoria->memoria);
        free(memoria->algoritmo);
        free(memoria);
        return NULL;
    }

    // Inicializar todas las páginas como libres
    for (int i = 0; i < cant_paginas; i++)
    {
        memoria->bitmap_libres[i] = true;
    }

    // Crear diccionario para tablas de páginas
    // Key: file_tag (string "archivo:etiqueta")
    // Value: t_tabla_paginas*
    memoria->tabla_de_paginas = dictionary_create();
    if (memoria->tabla_de_paginas == NULL)
    {
        log_error(logger, "Error al crear diccionario de tablas de páginas");
        free(memoria->bitmap_libres);
        list_destroy(memoria->paginasOrdenadas);
        free(memoria->memoria);
        free(memoria->algoritmo);
        free(memoria);
        return NULL;
    }

    log_debug(logger, "Memoria interna inicializada: %d bytes, %d páginas de %d bytes cada una",
              tam_memoria, cant_paginas, tam_pagina);

    return memoria;
}

bool paginas_presentes_en_tabla(const t_memoria_interna* mem, char* file_tag, const int pagina)
{
    // Obtener la tabla correspondiente a ese file_tag
    const t_tabla_paginas* tabla = dictionary_get(mem->tabla_de_paginas, file_tag);
    if (tabla == NULL)
    {
        return false; // No existe esa tabla → no hay ninguna página
    }

    // Buscar si esa página está en la lista de la tabla
    for (int j = 0; j < list_size(tabla->paginas); j++)
    {
        const t_entrada_pagina* entrada = list_get(tabla->paginas, j);
        if (entrada->numero_pagina == pagina)
        {
            return true;
        }
    }

    return false;
}

//Funcion de PONER TODO EN CERO

t_list* obtener_paginas_y_bloques(t_memoria_interna* mem, char* file_tag)
{
    const t_tabla_paginas* tabla = dictionary_get(mem->tabla_de_paginas, file_tag);
    if (tabla == NULL) return NULL;

    t_list* resultado = list_create();

    for (int i = 0; i < list_size(tabla->paginas); i++)
    {
        t_entrada_pagina* entrada = list_get(tabla->paginas, i);
        list_add(resultado, entrada);
    }

    return resultado;
}

t_list* paginas_modificadas_por_file(t_memoria_interna* memoria, const char* file_tag, t_log* logger)
{
    if (memoria == NULL || file_tag == NULL)
        return NULL;

    t_tabla_paginas* tabla = dictionary_get(memoria->tabla_de_paginas, (char*)file_tag);
    if (tabla == NULL)
    {
        log_error(logger, "No se encontró el file_tag: %s\n", file_tag);
        // No existe tabla para ese file_tag -> retornar lista vacía
        return list_create();
    }

    t_list* resultado = list_create();
    if (resultado == NULL)
        return NULL; // fallo al crear lista

    for (int i = 0; i < list_size(tabla->paginas); i++)
    {
        t_entrada_pagina* entrada = list_get(tabla->paginas, i);
        if (entrada && entrada->bit_modificado)
        {
            list_add(resultado, entrada);
        }
    }

    return resultado;
}

// TODO: Implementar escritura en memoria con sistema de paginación
int escribir_en_memoria(t_memoria_interna* memoria, const char* file_tag, const int direccion, const char* datos,
                        const int query_id, t_log* logger)
{
    if (memoria == NULL || file_tag == NULL || datos == NULL || logger == NULL)
    {
        log_error(logger, "Parámetros inválidos para escribir_en_memoria");
        return -1;
    }

    // Calcular número de página y offset desde dirección lógica
    int numero_pagina = direccion / memoria->tam_pagina;
    int offset = direccion % memoria->tam_pagina;

    // Buscar tabla de páginas del file_tag
    t_tabla_paginas* tabla = dictionary_get(memoria->tabla_de_paginas, (char*)file_tag);
    if (tabla == NULL)
    {
        log_error(logger, "No se encontró tabla de páginas para file_tag: %s", file_tag);
        return -1;
    }

    // Buscar la página dentro de la lista
    t_entrada_pagina* entrada_encontrada = NULL;
    for (int i = 0; i < list_size(tabla->paginas); i++)
    {
        t_entrada_pagina* entrada = list_get(tabla->paginas, i);
        if (entrada->numero_pagina == numero_pagina)
        {
            entrada_encontrada = entrada;
            break;
        }
    }

    if (entrada_encontrada == NULL)
    {
        log_error(logger, "No se encontró la página %d en memoria para %s", numero_pagina, file_tag);
        return -1;
    }

    // Obtener el bloque (marco) físico
    int bloque = entrada_encontrada->bloque;

    // Calcular dirección física en memoria: base del marco + offset
    int direccion_fisica = (bloque * memoria->tam_pagina) + offset;
    void* destino = memoria->memoria + direccion_fisica;

    // Copiar los datos a la memoria física
    int bytes_a_escribir = strlen(datos);
    if (offset + bytes_a_escribir > memoria->tam_pagina)
    {
        bytes_a_escribir = memoria->tam_pagina - offset;
    }

    memcpy(destino, datos, bytes_a_escribir);

    // Actualizar algoritmo de reemplazo
    //checkear si es LRU o Clock
    if (strcmp(memoria->algoritmo, "LRU") == 0)
    {
        actualizar_LRU(memoria, entrada_encontrada);
    }

    // Marcar página como modificada y usada
    entrada_encontrada->bit_modificado = true;

    //Bit de uso para CLOCK_M no afecta el funcionamiento de LRU asi que puede quedar aca
    entrada_encontrada->bit_uso = true;

    // Log obligatorio - Escritura Memoria
    log_info(logger, "Query %d: Acción: ESCRIBIR - Dirección Física: %d - Valor: %.*s",
             query_id, direccion_fisica, bytes_a_escribir, datos);

    return bytes_a_escribir; // Retornar cantidad de bytes escritos
}

int leer_de_memoria(t_memoria_interna* memoria, const char* file_tag, const int direccion, char* buffer, int tamanio,
                    const int query_id, t_log* logger)
{
    if (memoria == NULL || file_tag == NULL || buffer == NULL || logger == NULL)
    {
        log_error(logger, "Parámetros inválidos para leer_de_memoria");
        return -1;
    }

    // Calcular número de página y offset desde dirección lógica
    int numero_pagina = direccion / memoria->tam_pagina;
    int offset = direccion % memoria->tam_pagina;

    // Buscar tabla de páginas del file_tag
    t_tabla_paginas* tabla = dictionary_get(memoria->tabla_de_paginas, (char*)file_tag);
    if (tabla == NULL)
    {
        log_error(logger, "No se encontró tabla de páginas para file_tag: %s", file_tag);
        return -1;
    }

    // Buscar la página dentro de la lista
    t_entrada_pagina* entrada_encontrada = NULL;
    for (int i = 0; i < list_size(tabla->paginas); i++)
    {
        t_entrada_pagina* entrada = list_get(tabla->paginas, i);
        if (entrada->numero_pagina == numero_pagina)
        {
            entrada_encontrada = entrada;
            break;
        }
    }

    if (entrada_encontrada == NULL)
    {
        log_error(logger, "No se encontró la página %d en memoria para %s", numero_pagina, file_tag);
        return -1;
    }

    // Obtener el bloque (marco) físico
    int bloque = entrada_encontrada->bloque;

    // Calcular dirección física en memoria: base del marco + offset
    int direccion_fisica = (bloque * memoria->tam_pagina) + offset;
    void* origen = memoria->memoria + direccion_fisica;

    // Limitar la lectura al espacio disponible en la página desde el offset
    int bytes_disponibles_en_pagina = memoria->tam_pagina - offset;
    int bytes_a_copiar = (tamanio <= bytes_disponibles_en_pagina) ? tamanio : bytes_disponibles_en_pagina;

    memcpy(buffer, origen, bytes_a_copiar);

    // Actualizar algoritmo de reemplazo
    if (memoria->algoritmo && strcmp(memoria->algoritmo, "LRU") == 0)
    {
        actualizar_LRU(memoria, entrada_encontrada);
    }

    // Marcar página como usada
    entrada_encontrada->bit_uso = true;

    // Log obligatorio - Lectura Memoria
    log_info(logger, "Query %d: Acción: LEER - Dirección Física: %d - Valor: %.*s",
             query_id, direccion_fisica, bytes_a_copiar, (char*)buffer);

    return bytes_a_copiar; // Retornar cantidad de bytes leídos
}


void actualizar_LRU(t_memoria_interna* memoria, t_entrada_pagina* entrada)
{
    // Ya existe entonces la busco
    //bool encontrada = false; CREO QUE NO HACE FALTA
    for (int i = 0; i < list_size(memoria->paginasOrdenadas); i++)
    {
        t_entrada_pagina* pag = list_get(memoria->paginasOrdenadas, i);
        if (pag == entrada)
        {
            // encontrada = true;
            // Sacar la página de su posición actual
            list_remove(memoria->paginasOrdenadas, i);
            break;
        }
    }

    // Agregarla al frente (posición 0)
    list_add_in_index(memoria->paginasOrdenadas, 0, entrada);
}

int algoritmo_clock_mejorado(t_memoria_interna* memoria)
{
    int total_marcos = memoria->tamanio_memoria / memoria->tam_pagina;
    int vueltas = 1;

    while (1)
    {
        t_entrada_pagina* pagina_actual = list_get(memoria->paginasOrdenadas, memoria->puntero_clock);

        // Paso 1 y 3: U=0, M=0
        if (!pagina_actual->bit_uso && !pagina_actual->bit_modificado)
        {
            if (vueltas <= total_marcos || vueltas > (total_marcos*2))
                return memoria->puntero_clock;
        }
        // Paso 2 y 4: U=0, M=1
        if (!pagina_actual->bit_uso && pagina_actual->bit_modificado)
        {
            // si después de recorrer una vuelta completa no hay (0,0), devolvemos esta
            if ( (vueltas > total_marcos && vueltas <= (total_marcos*2) ) || vueltas > (total_marcos*3))
                return memoria->puntero_clock;
        }

        // Paso 2: U=1 → limpiar bit_uso y seguir
        if(vueltas >  total_marcos)
            pagina_actual->bit_uso = false;

        // avanzar puntero circularmente
        memoria->puntero_clock = (memoria->puntero_clock + 1) % total_marcos;
        vueltas++;
    }
}

/* Otra version del Clock Mejorado
int algoritmo_clock_mejoradoV2(t_memoria_interna* memoria) {
    int total_marcos = memoria->tamanio_memoria / memoria->tam_pagina;

    // Primera vuelta: buscar (U=0, M=0)
    int inicio = memoria->puntero_clock;
    for (int i = 0; i < total_marcos; i++) {
        int pos = (inicio + i) % total_marcos;
        t_entrada_pagina* pagina = list_get(memoria->paginasOrdenadas, pos);

        if (!pagina->bit_uso && !pagina->bit_modificado) {
            memoria->puntero_clock = pos;
            return pos;
        }
    }

    // Segunda vuelta: buscar (U=0, M=1) y limpiar bits de uso
    for (int i = 0; i < total_marcos; i++) {
        int pos = (inicio + i) % total_marcos;
        t_entrada_pagina* pagina = list_get(memoria->paginasOrdenadas, pos);

        if (!pagina->bit_uso && pagina->bit_modificado) {
            memoria->puntero_clock = pos;
            return pos;
        }
        pagina->bit_uso = false;  // Limpiar bit de uso
    }

    // Tercera vuelta: buscar nuevamente (U=0, M=0)
    for (int i = 0; i < total_marcos; i++) {
        int pos = (inicio + i) % total_marcos;
        t_entrada_pagina* pagina = list_get(memoria->paginasOrdenadas, pos);

        if (!pagina->bit_uso && !pagina->bit_modificado) {
            memoria->puntero_clock = pos;
            return pos;
        }
    }

    // Cuarta vuelta: buscar nuevamente (U=0, M=1)
    for (int i = 0; i < total_marcos; i++) {
        int pos = (inicio + i) % total_marcos;
        t_entrada_pagina* pagina = list_get(memoria->paginasOrdenadas, pos);

        if (!pagina->bit_uso && pagina->bit_modificado) {
            memoria->puntero_clock = pos;
            return pos;
        }
    }

    // Si llegamos aquí, tomamos la primera página
    memoria->puntero_clock = (memoria->puntero_clock + 1) % total_marcos;
    return memoria->puntero_clock;
}
*/

int flush_victima_a_storage(t_memoria_interna* memoria, t_entrada_pagina* victima,
                            const char* file_tag, t_conexion_storage* conexion_storage,
                            int query_id, t_log* logger)
{
    if (memoria == NULL || victima == NULL || file_tag == NULL || conexion_storage == NULL)
    {
        return -1;
    }

    // Parsear file_tag para obtener nombre y tag por separado
    char file_tag_copia[256];
    strncpy(file_tag_copia, file_tag, sizeof(file_tag_copia) - 1);
    file_tag_copia[sizeof(file_tag_copia) - 1] = '\0';

    char* nombre_archivo = strtok(file_tag_copia, ":");
    char* tag = strtok(NULL, ":");

    if (nombre_archivo == NULL || tag == NULL)
    {
        log_error(logger, "Error al parsear file_tag de víctima: %s", file_tag);
        return -1;
    }

    // Leer el contenido de la página víctima desde memoria física
    int bloque = victima->bloque;
    void* origen = memoria->memoria + (bloque * memoria->tam_pagina);

    char contenido_victima[memoria->tam_pagina];
    memcpy(contenido_victima, origen, memoria->tam_pagina);

    // Calcular la dirección base de esta página en el archivo
    int direccion_base = victima->numero_pagina * memoria->tam_pagina;

    log_info(logger, "Query %d: Enviando víctima modificada al Storage - File: %s - Tag: %s - Pagina: %d",
             query_id, nombre_archivo, tag, victima->numero_pagina);

    // Enviar WRITE al Storage con el contenido de la víctima
    parametros_operacion_t params = {
        .query_id = query_id,
        .nombre_archivo = nombre_archivo,
        .tag = tag,
        .direccion_base = direccion_base,
        .tamanio = memoria->tam_pagina,
        .contenido = contenido_victima
    };

    char buffer_error[256];
    if (ejecutar_operacion_en_storage(conexion_storage, OP_WRITE, &params, logger, "WRITE_VICTIMA",
                                      buffer_error, sizeof(buffer_error), NULL, 0) != 0)
    {
        log_error(logger, "Error al enviar víctima al Storage: %s", buffer_error);
        return -1;
    }

    log_debug(logger, "Víctima enviada exitosamente al Storage");
    return 0;
}

void remover_victima_de_tablas(t_memoria_interna* memoria, t_entrada_pagina* victima)
{
    if (memoria == NULL || victima == NULL || victima->file_tag == NULL)
    {
        return;
    }

    // Obtener SOLO la tabla correspondiente al file_tag de la víctima
    t_tabla_paginas* tabla = dictionary_get(memoria->tabla_de_paginas, victima->file_tag);
    if (tabla == NULL || tabla->paginas == NULL)
    {
        return;
    }

    // Remover la entrada específica (por puntero) de la lista de páginas
    for (int i = 0; i < list_size(tabla->paginas); i++)
    {
        t_entrada_pagina* entrada = list_get(tabla->paginas, i);
        if (entrada == victima)
        {
            list_remove(tabla->paginas, i);
            break;
        }
    }
}

int cargar_lectura_en_memoria(t_memoria_interna* memoria, const char* file_tag, const int pagina, char* buffer,
                              const int query_id, t_log* logger, char* valor_leido,
                              t_conexion_storage* conexion_storage)
{
    // Parsear file_tag para logs
    char file[128], tag[128];
    parsear_file_tag(file_tag, file, tag);

    //checkear si es LRU o Clock
    if (strcmp(memoria->algoritmo, "LRU") == 0)
    {
        //si hay espacio solo la agrega primera
        if ((memoria->tamanio_memoria / memoria->tam_pagina) == list_size(memoria->paginasOrdenadas))
        {
            //Si no hay espacio hace esto - necesitamos reemplazar una víctima
            int ultima_pos = list_size(memoria->paginasOrdenadas) - 1;
            t_entrada_pagina* victima = list_get(memoria->paginasOrdenadas, ultima_pos);

            const char* file_tag_victima = victima->file_tag;

            //Verificar si fue modificada y enviarla al Storage
            if (victima->bit_modificado)
            {
                if (file_tag_victima != NULL && conexion_storage != NULL)
                {
                    if (flush_victima_a_storage(memoria, victima, file_tag_victima, conexion_storage,
                                                query_id, logger) != 0)
                    {
                        log_error(logger, "Error al enviar víctima modificada al Storage");
                        // No liberamos file_tag_victima porque es un puntero a victima->file_tag
                        return -1;
                    }
                }
                else
                {
                    log_warning(logger, "No se pudo enviar víctima modificada - file_tag: %s, conexion: %p",
                                file_tag_victima ? file_tag_victima : "NULL", (void*)conexion_storage);
                }
            }

            // Log obligatorio - Liberación de Marco
            // El file_tag viene con el formato NOMBRE_ARCHIVO:TAG, lo separamos para loguear correctamente.
            char file_tag_victima_copia[256];
            const char* file_tag_para_parseo = file_tag_victima ? file_tag_victima : "UNKNOWN";
            strncpy(file_tag_victima_copia, file_tag_para_parseo, sizeof(file_tag_victima_copia) - 1);
            file_tag_victima_copia[sizeof(file_tag_victima_copia) - 1] = '\0';

            char* nombre_archivo_victima = strtok(file_tag_victima_copia, ":");
            char* tag_victima = strtok(NULL, ":");

            if (nombre_archivo_victima == NULL || tag_victima == NULL)
            {
                nombre_archivo_victima = file_tag_para_parseo;
                tag_victima = "UNKNOWN";
            }

            log_info(logger,
                     "Query %d: Se libera el Marco: %d perteneciente al - File: %s - Tag: %s",
                     query_id, victima->bloque, nombre_archivo_victima, tag_victima);

            //Sacar la ultima pagina de la lista, y sacarla tambien de la tablaDePaginas y del bitmap y de memoria
            victima = list_remove(memoria->paginasOrdenadas, ultima_pos);

            // Remover la víctima de su tabla de páginas
            remover_victima_de_tablas(memoria, victima);

            memoria->bitmap_libres[victima->bloque] = true;
            memoria->cant_paginas_libres++;

            void* direccion_bloque = memoria->memoria + (victima->bloque * memoria->tam_pagina);
            memset(direccion_bloque, 0, memoria->tam_pagina);

            // Log obligatorio - Reemplazo Algoritmo
            if (file_tag_victima != NULL)
            {
                log_info(logger, "## Query %d: Se reemplaza la página %s/%d por la %s/%d",
                         query_id, file_tag_victima, victima->numero_pagina, file_tag, pagina);
            }

            if (victima->file_tag) free(victima->file_tag);
            free(victima);
        }

        t_tabla_paginas* tabla;

        if (!dictionary_has_key(memoria->tabla_de_paginas, (char*)file_tag))
        {
            printf(" No existe una tabla de páginas para el file_tag '%s'\n", file_tag);

            tabla = malloc(sizeof(t_tabla_paginas));
            tabla->file_tag = strdup(file_tag);
            tabla->paginas = list_create();

            dictionary_put(memoria->tabla_de_paginas, tabla->file_tag, tabla);
            printf(" Creada nueva tabla de páginas para '%s'\n", file_tag);
        }

        tabla = dictionary_get(memoria->tabla_de_paginas, (char*)file_tag);

        //buysco un bloque libre
        int bloque_libre = -1;
        for (int i = 0; i < (memoria->tamanio_memoria / memoria->tam_pagina); i++)
        {
            if (memoria->bitmap_libres[i])
            {
                bloque_libre = i;
                break;
            }
        }

        t_entrada_pagina* nueva = malloc(sizeof(t_entrada_pagina));
        nueva->numero_pagina = pagina;
        nueva->bloque = bloque_libre;
        nueva->bit_modificado = false;
        nueva->bit_uso = true;
        nueva->file_tag = strdup(file_tag); // Guardar el file_tag en la entrada

        void* destino = memoria->memoria + (bloque_libre * memoria->tam_pagina);
        memcpy(destino, valor_leido, memoria->tam_pagina); // copiar contenido

        list_add(tabla->paginas, nueva);
        list_add_in_index(memoria->paginasOrdenadas, 0, nueva); // al frente (más reciente)

        memoria->bitmap_libres[bloque_libre] = false;
        memoria->cant_paginas_libres--;

        // Log obligatorio - Asignar Marco
        log_info(logger,
                 "Query %d: Se asigna el Marco: %d a la Página: %d perteneciente al - File: %s - Tag: %s",
                 query_id, bloque_libre, pagina, file, tag);

        // Log obligatorio - Bloque ingresado en Memoria
        log_info(logger, "Query %d: - Memoria Add - File: %s - Tag: %s - Pagina: %d - Marco: %d",
                 query_id, file, tag, pagina, bloque_libre);
    }


    if (strcmp(memoria->algoritmo, "CLOCK-M") == 0)
    {
        //CLOCK-M

        // 2 CASOS CON ESPACIO                  SIN ESPACIO
        //CON ESPACIO:
        //LO AGREGA ULTIMO paginasOrdenadas
        //Actualiza el puntero para que apunte a esa nueva posicion

        //si hay espacio la agrega y apunta el puntero a esa posicion
        if ((memoria->tamanio_memoria / memoria->tam_pagina) > list_size(memoria->paginasOrdenadas))
        {
            t_tabla_paginas* tabla;

            if (!dictionary_has_key(memoria->tabla_de_paginas, (char*)file_tag))
            {
                printf(" No existe una tabla de páginas para el file_tag '%s'\n", file_tag);

                tabla = malloc(sizeof(t_tabla_paginas));
                tabla->file_tag = strdup(file_tag);
                tabla->paginas = list_create();

                dictionary_put(memoria->tabla_de_paginas, tabla->file_tag, tabla);
                printf(" Creada nueva tabla de páginas para '%s'\n", file_tag);
            }

            tabla = dictionary_get(memoria->tabla_de_paginas, (char*)file_tag);

            //busco un bloque libre
            int bloque_libre = -1;
            for (int i = 0; i < (memoria->tamanio_memoria / memoria->tam_pagina); i++)
            {
                if (memoria->bitmap_libres[i])
                {
                    bloque_libre = i;
                    break;
                }
            }

            t_entrada_pagina* nueva = malloc(sizeof(t_entrada_pagina));
            nueva->numero_pagina = pagina;
            nueva->bloque = bloque_libre;
            nueva->bit_modificado = false;
            nueva->bit_uso = true;
            nueva->file_tag = strdup(file_tag);

            //Calculo el puntero para que apunte directo en cual debe arrancar osea seria puntero +1
            memoria->puntero_clock = (bloque_libre + 1) % (memoria->tamanio_memoria / memoria->tam_pagina);


            void* destino = memoria->memoria + (bloque_libre * memoria->tam_pagina);
            memcpy(destino, valor_leido, memoria->tam_pagina); // copiar contenido

            list_add(tabla->paginas, nueva);
            list_add(memoria->paginasOrdenadas, nueva); // al frente (más reciente)

            memoria->bitmap_libres[bloque_libre] = false;
            memoria->cant_paginas_libres--;

            /*Query <QUERY_ID>: Se asigna el Marco: <NUMERO_MARCO> a la Página: <NUMERO_PAGINA> perteneciente al - File: <FILE> - Tag: <TAG>*/
            // Log obligatorio - Asignar Marco
            log_info(logger, "Query %d: Se asigna el Marco: %d a la Página: %d perteneciente al - File: %s - Tag: %s",
                     query_id, nueva->bloque, nueva->numero_pagina, file, tag);

            //Query <QUERY_ID>: - Memoria Add - File: <FILE> - Tag: <TAG> - Pagina: <NUMERO_PAGINA> - Marco: <NUMERO_MARCO>"
            log_info(logger, "Query %d: - Memoria Add - File: %s - Tag: %s - Pagina: %d - Marco: %d",
                     query_id, file, tag, nueva->numero_pagina, nueva->bloque);
        }
        else
        {
            // SIN ESPACIO
            //Corre algoritmo
            //LO REEMPLAZA (verificar si va a memoria)
            //LO agrega
            //Modifica puntero para disparar al agregado

            int victima_idx = algoritmo_clock_mejorado(memoria);

            t_entrada_pagina* victima = list_get(memoria->paginasOrdenadas, victima_idx);

            const char* file_tag_victima = victima->file_tag;

            if (victima->bit_modificado)
            {
                // Enviar víctima modificada al Storage
                if (file_tag_victima != NULL && conexion_storage != NULL)
                {
                    if (flush_victima_a_storage(memoria, victima, file_tag_victima, conexion_storage,
                                                query_id, logger) != 0)
                    {
                        log_error(logger, "Error al enviar víctima modificada al Storage");
                        return -1;
                    }
                }
                else
                {
                    log_warning(logger, "No se pudo enviar víctima modificada - file_tag: %s",
                                file_tag_victima ? file_tag_victima : "NULL");
                }
            }

            // Log obligatorio - Liberación de Marco
            // El file_tag viene con el formato NOMBRE_ARCHIVO:TAG, lo separamos para loguear correctamente.
            char file_tag_victima_copia[256];
            const char* file_tag_para_parseo = file_tag_victima ? file_tag_victima : "UNKNOWN";
            strncpy(file_tag_victima_copia, file_tag_para_parseo, sizeof(file_tag_victima_copia) - 1);
            file_tag_victima_copia[sizeof(file_tag_victima_copia) - 1] = '\0';

            char* nombre_archivo_victima = strtok(file_tag_victima_copia, ":");
            char* tag_victima = strtok(NULL, ":");

            if (nombre_archivo_victima == NULL || tag_victima == NULL)
            {
                nombre_archivo_victima = file_tag_para_parseo;
                tag_victima = "UNKNOWN";
            }

            log_info(logger,
                     "Query %d: Se libera el Marco: %d perteneciente al - File: %s - Tag: %s",
                     query_id, victima->bloque, nombre_archivo_victima, tag_victima);

            // Log obligatorio - Reemplazo Algoritmo
            if (file_tag_victima != NULL)
            {
                log_info(logger, "## Query %d: Se reemplaza la página %s/%d por la %s/%d",
                         query_id, file_tag_victima, victima->numero_pagina, file_tag, pagina);
            }

            // Remover la víctima de la tabla de páginas a la que pertenece
            remover_victima_de_tablas(memoria, victima);

            // Liberar el bloque de la víctima en el bitmap para poder reutilizarlo
            int bloque_libre = victima->bloque;
            memoria->bitmap_libres[bloque_libre] = true;
            memoria->cant_paginas_libres++;

            // Obtener o crear la tabla de páginas para el file_tag actual
            t_tabla_paginas* tabla;
            if (!dictionary_has_key(memoria->tabla_de_paginas, (char*)file_tag))
            {
                tabla = malloc(sizeof(t_tabla_paginas));
                tabla->file_tag = strdup(file_tag);
                tabla->paginas = list_create();
                dictionary_put(memoria->tabla_de_paginas, tabla->file_tag, tabla);
            }
            else
            {
                tabla = dictionary_get(memoria->tabla_de_paginas, (char*)file_tag);
            }

            t_entrada_pagina* nueva = malloc(sizeof(t_entrada_pagina));
            nueva->numero_pagina = pagina;
            nueva->bloque = bloque_libre;
            nueva->bit_modificado = false;
            nueva->bit_uso = true;
            nueva->file_tag = strdup(file_tag);

            void* destino = memoria->memoria + (bloque_libre * memoria->tam_pagina);
            memcpy(destino, valor_leido, memoria->tam_pagina); // copiar contenido

            list_add(tabla->paginas, nueva);
            list_replace(memoria->paginasOrdenadas, victima_idx, nueva);

            //Calculo el puntero para que apunte directo en cual debe arrancar osea seria puntero +1
            memoria->puntero_clock = (victima_idx + 1) % (memoria->tamanio_memoria / memoria->tam_pagina);

            // Log obligatorio - Asignar Marco
            log_info(logger,
                     "Query %d: Se asigna el Marco: %d a la Página: %d perteneciente al - File: %s - Tag: %s",
                     query_id, bloque_libre, pagina, file, tag);

            // Log obligatorio - Bloque ingresado en Memoria
            log_info(logger, "Query %d: - Memoria Add - File: %s - Tag: %s - Pagina: %d - Marco: %d",
                     query_id, file, tag, pagina, bloque_libre);

            if (victima->file_tag) free(victima->file_tag);
            free(victima);
        }
    }

    return 0; // Retorno exitoso
}

int cargar_escritura_en_memoria(t_memoria_interna* memoria, const char* file_tag, const int pagina, char* buffer,
                                const int query_id, t_log* logger, char* valor_leido, char* valor_write,
                                t_conexion_storage* conexion_storage)
{
    // Parsear file_tag para logs
    char file[128], tag[128];
    parsear_file_tag(file_tag, file, tag);

    //checkear si es LRU o Clock
    if (strcmp(memoria->algoritmo, "LRU") == 0)
    {
        //si hay espacio solo la agrega primera
        //el if esta para ver cuando no hay espacio
        if ((memoria->tamanio_memoria / memoria->tam_pagina) == list_size(memoria->paginasOrdenadas))
        {
            //Si no hay espacio hace esto - necesitamos reemplazar una víctima
            int ultima_pos = list_size(memoria->paginasOrdenadas) - 1;
            t_entrada_pagina* victima = list_get(memoria->paginasOrdenadas, ultima_pos);

            const char* file_tag_victima = victima->file_tag;

            //Verificar si fue modificada y enviarla al Storage
            if (victima->bit_modificado)
            {
                if (file_tag_victima != NULL && conexion_storage != NULL)
                {
                    if (flush_victima_a_storage(memoria, victima, file_tag_victima, conexion_storage,
                                                query_id, logger) != 0)
                    {
                        log_error(logger, "Error al enviar víctima modificada al Storage");
                        // No liberamos file_tag_victima porque es un puntero a victima->file_tag
                        return -1;
                    }
                }
            }

            // Log obligatorio - Liberación de Marco
            log_info(logger, "Query %d: Se libera el Marco: %d perteneciente al - File: %s - Tag: %s",
                     query_id, victima->bloque, file, tag);

            //Sacar la ultima pagina de la lista, y sacarla tambien de la tablaDePaginas y del bitmap y de memoria
            victima = list_remove(memoria->paginasOrdenadas, ultima_pos);

            // Remover la víctima de la tabla de páginas a la que pertenece
            remover_victima_de_tablas(memoria, victima);

            memoria->bitmap_libres[victima->bloque] = true;
            memoria->cant_paginas_libres++;

            void* direccion_bloque = memoria->memoria + (victima->bloque * memoria->tam_pagina);
            memset(direccion_bloque, 0, memoria->tam_pagina);

            // Log obligatorio - Reemplazo Algoritmo
            if (file_tag_victima != NULL)
            {
                log_info(logger, "## Query %d: Se reemplaza la página %s/%d por la %s/%d",
                         query_id, file_tag_victima, victima->numero_pagina, file_tag, pagina);
            }

            if (victima->file_tag) free(victima->file_tag);
            free(victima);
        }

        t_tabla_paginas* tabla;

        if (!dictionary_has_key(memoria->tabla_de_paginas, (char*)file_tag))
        {
            printf(" No existe una tabla de páginas para el file_tag '%s'\n", file_tag);

            tabla = malloc(sizeof(t_tabla_paginas));
            tabla->file_tag = strdup(file_tag);
            tabla->paginas = list_create();

            dictionary_put(memoria->tabla_de_paginas, tabla->file_tag, tabla);
            printf(" Creada nueva tabla de páginas para '%s'\n", file_tag);
        }

        tabla = dictionary_get(memoria->tabla_de_paginas, (char*)file_tag);

        //busco un bloque libre
        int bloque_libre = -1;
        for (int i = 0; i < (memoria->tamanio_memoria / memoria->tam_pagina); i++)
        {
            if (memoria->bitmap_libres[i])
            {
                bloque_libre = i;
                break;
            }
        }

        t_entrada_pagina* nueva = malloc(sizeof(t_entrada_pagina));
        nueva->numero_pagina = pagina;
        nueva->bloque = bloque_libre;
        nueva->bit_modificado = true;
        nueva->bit_uso = true;
        nueva->file_tag = strdup(file_tag);

        void* destino = memoria->memoria + (bloque_libre * memoria->tam_pagina);
        memcpy(destino, valor_leido, memoria->tam_pagina); // copiar contenido
        memcpy(destino, valor_write, memoria->tam_pagina); // copiar contenido

        list_add(tabla->paginas, nueva);
        list_add_in_index(memoria->paginasOrdenadas, 0, nueva); // al frente (más reciente)

        memoria->bitmap_libres[bloque_libre] = false;
        memoria->cant_paginas_libres--;


        /*Query <QUERY_ID>: Se asigna el Marco: <NUMERO_MARCO> a la Página: <NUMERO_PAGINA> perteneciente al - File: <FILE> - Tag: <TAG>*/
        // Log obligatorio - Asignar Marco
        log_info(logger, "Query %d: Se asigna el Marco: %d a la Página: %d perteneciente al - File: %s - Tag: %s",
                 query_id, nueva->bloque, nueva->numero_pagina, file, tag);

        //Query <QUERY_ID>: - Memoria Add - File: <FILE> - Tag: <TAG> - Pagina: <NUMERO_PAGINA> - Marco: <NUMERO_MARCO>"
        log_info(logger, "Query %d: - Memoria Add - File: %s - Tag: %s - Pagina: %d - Marco: %d",
                 query_id, file, tag, nueva->numero_pagina, nueva->bloque);

        //agregar la nueva primera
        //agregarla en la memoria en el bloque correspondiente
        //y en el bitmap
    }

    if (strcmp(memoria->algoritmo, "CLOCK-M") == 0)
    {
        //CLOCK-M

        // 2 CASOS CON ESPACIO                  SIN ESPACIO
        //CON ESPACIO:
        //LO AGREGA ULTIMO paginasOrdenadas
        //Actualiza el puntero para que apunte a esa nueva posicion

        //si hay espacio la agrega y apunta el puntero a esa posicion
        if ((memoria->tamanio_memoria / memoria->tam_pagina) > list_size(memoria->paginasOrdenadas))
        {
            t_tabla_paginas* tabla;

            if (!dictionary_has_key(memoria->tabla_de_paginas, (char*)file_tag))
            {
                printf(" No existe una tabla de páginas para el file_tag '%s'\n", file_tag);

                tabla = malloc(sizeof(t_tabla_paginas));
                tabla->file_tag = strdup(file_tag);
                tabla->paginas = list_create();

                dictionary_put(memoria->tabla_de_paginas, tabla->file_tag, tabla);
                printf(" Creada nueva tabla de páginas para '%s'\n", file_tag);
            }

            tabla = dictionary_get(memoria->tabla_de_paginas, (char*)file_tag);

            //busco un bloque libre
            int bloque_libre = -1;
            for (int i = 0; i < (memoria->tamanio_memoria / memoria->tam_pagina); i++)
            {
                if (memoria->bitmap_libres[i])
                {
                    bloque_libre = i;
                    break;
                }
            }

            t_entrada_pagina* nueva = malloc(sizeof(t_entrada_pagina));
            nueva->numero_pagina = pagina;
            nueva->bloque = bloque_libre;
            nueva->bit_modificado = true;
            nueva->bit_uso = true;
            nueva->file_tag = strdup(file_tag);

            //Calculo el puntero para que apunte directo en cual debe arrancar osea seria puntero +1
            memoria->puntero_clock = (bloque_libre + 1) % (memoria->tamanio_memoria / memoria->tam_pagina);


            void* destino = memoria->memoria + (bloque_libre * memoria->tam_pagina);
            memcpy(destino, valor_leido, memoria->tam_pagina); // copiar contenido

            list_add(tabla->paginas, nueva);
            list_add(memoria->paginasOrdenadas, nueva); // al frente (más reciente)

            memoria->bitmap_libres[bloque_libre] = false;
            memoria->cant_paginas_libres--;

            /*Query <QUERY_ID>: Se asigna el Marco: <NUMERO_MARCO> a la Página: <NUMERO_PAGINA> perteneciente al - File: <FILE> - Tag: <TAG>*/
            // Log obligatorio - Asignar Marco
            log_info(logger, "Query %d: Se asigna el Marco: %d a la Página: %d perteneciente al - File: %s - Tag: %s",
                     query_id, nueva->bloque, nueva->numero_pagina, file, tag);

            //Query <QUERY_ID>: - Memoria Add - File: <FILE> - Tag: <TAG> - Pagina: <NUMERO_PAGINA> - Marco: <NUMERO_MARCO>"
            log_info(logger, "Query %d: - Memoria Add - File: %s - Tag: %s - Pagina: %d - Marco: %d",
                     query_id, file, tag, nueva->numero_pagina, nueva->bloque);
        }
        else
        {
            // SIN ESPACIO
            //Corre algoritmo
            //LO REEMPLAZA (verificar si va a memoria)
            //LO agrega
            //Modifica puntero para disparar al agregado

            int victima_idx = algoritmo_clock_mejorado(memoria);

            t_entrada_pagina* victima = list_get(memoria->paginasOrdenadas, victima_idx);

            const char* file_tag_victima = victima->file_tag;

            if (victima->bit_modificado)
            {
                // Enviar víctima modificada al Storage
                if (file_tag_victima != NULL && conexion_storage != NULL)
                {
                    if (flush_victima_a_storage(memoria, victima, file_tag_victima, conexion_storage,
                                                query_id, logger) != 0)
                    {
                        log_error(logger, "Error al enviar víctima modificada al Storage");
                        return -1;
                    }
                }
            }

            // Log obligatorio - Liberación de Marco
            log_info(logger, "Query %d: Se libera el Marco: %d perteneciente al - File: %s - Tag: %s",
                     query_id, victima->bloque, file, tag);

            // Log obligatorio - Reemplazo Algoritmo
            if (file_tag_victima != NULL)
            {
                log_info(logger, "## Query %d: Se reemplaza la página %s/%d por la %s/%d",
                         query_id, file_tag_victima, victima->numero_pagina, file_tag, pagina);
            }

            // Remover la víctima de la tabla de páginas a la que pertenece
            remover_victima_de_tablas(memoria, victima);

            // Liberar el bloque de la víctima en el bitmap para poder reutilizarlo
            int bloque_libre = victima->bloque;
            memoria->bitmap_libres[bloque_libre] = true;
            memoria->cant_paginas_libres++;

            // Obtener o crear la tabla de páginas para el file_tag actual
            t_tabla_paginas* tabla;
            if (!dictionary_has_key(memoria->tabla_de_paginas, (char*)file_tag))
            {
                tabla = malloc(sizeof(t_tabla_paginas));
                tabla->file_tag = strdup(file_tag);
                tabla->paginas = list_create();
                dictionary_put(memoria->tabla_de_paginas, tabla->file_tag, tabla);
            }
            else
            {
                tabla = dictionary_get(memoria->tabla_de_paginas, (char*)file_tag);
            }

            t_entrada_pagina* nueva = malloc(sizeof(t_entrada_pagina));
            nueva->numero_pagina = pagina;
            nueva->bloque = bloque_libre;
            nueva->bit_modificado = true;
            nueva->bit_uso = true;
            nueva->file_tag = strdup(file_tag);

            void* destino = memoria->memoria + (bloque_libre * memoria->tam_pagina);
            memcpy(destino, valor_leido, memoria->tam_pagina); // copiar contenido

            list_add(tabla->paginas, nueva);
            list_replace(memoria->paginasOrdenadas, victima_idx, nueva);

            //Calculo el puntero para que apunte directo en cual debe arrancar osea seria puntero +1
            memoria->puntero_clock = (victima_idx + 1) % (memoria->tamanio_memoria / memoria->tam_pagina);

            // Log obligatorio - Asignar Marco (en cargar_escritura_en_memoria)
            log_info(logger,
                     "Query %d: Se asigna el Marco: %d a la Página: %d perteneciente al - File: %s - Tag: %s",
                     query_id, bloque_libre, pagina, file, tag);

            // Log obligatorio - Bloque ingresado en Memoria (en cargar_escritura_en_memoria)
            log_info(logger, "Query %d: - Memoria Add - File: %s - Tag: %s - Pagina: %d - Marco: %d",
                     query_id, file, tag, pagina, bloque_libre);

            if (victima->file_tag) free(victima->file_tag);
            free(victima);
        }
    }

    return 0; // Retorno exitoso
}
