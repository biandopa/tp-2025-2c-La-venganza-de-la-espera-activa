#include "../include/memoria.h"
#include <stdlib.h>
#include <string.h>
#include <commons/collections/dictionary.h>
#include <commons/collections/list.h>

t_memoria_interna* crear_memoria_interna(const int tam_memoria, const int tam_pagina, t_log* logger)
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

    // Test LRU (BORRAR DESPUES)
    memoria->algoritmo = strdup("LRU");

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

t_list* paginas_modificadas_por_file(t_memoria_interna* memoria, const char* file_tag)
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

    for (int i = 0; i < list_size(tabla->paginas); i++) {
        t_entrada_pagina* entrada = list_get(tabla->paginas, i);
        if (entrada && entrada->bit_modificado) {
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

    // TODO: Implementar lógica de paginación:
    // 1. Buscar tabla de páginas del file_tag en memoria->tabla_de_paginas
    // 2. Traducir dirección lógica a dirección física
    // 3. Escribir datos en los marcos correspondientes
    // 4. Marcar páginas como modificadas

    t_tabla_paginas* tabla = dictionary_get(memoria->tabla_de_paginas, file_tag);
    if (tabla == NULL)
    {
        printf("No se encontró el file_tag: %s\n", file_tag);
        return -1;
    }

    int numero_pagina = direccion / memoria->tam_pagina ;
    int offset = direccion % memoria->tam_pagina;
    // 2. Buscar la página dentro de la lista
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
        printf("No se encontró la página %d en %s\n", direccion, file_tag);
        return -1;
    }

    // 3. Obtener el bloque físico
    int bloque = entrada_encontrada->bloque;

    // 4. Calcular la dirección en memoria

    void* origen = memoria->memoria + (bloque * memoria->tam_pagina);
    void* buffer = malloc(memoria->tam_pagina);

    memcpy(buffer, origen, memoria->tam_pagina);

    void* destino = memoria->memoria + (bloque * memoria->tam_pagina) + offset;

    memcpy(destino, datos, memoria->tam_pagina);


    //checkear si es LRU o Clock
    if (strcmp(memoria->algoritmo, "LRU") == 0)
    {
        actualizar_LRU(memoria, entrada_encontrada);
    }
    //Modificar bit de Modificado
    entrada_encontrada->bit_modificado = true;

    //Bit de uso para CLOCK_M no afecta el funcionamiento de LRU asi que puede quedar aca
    entrada_encontrada->bit_uso = true;

    // Log obligatorio - Escritura Memoria
    log_info(logger, "Query %d: Acción: ESCRIBIR - Dirección Física: %d - Valor: %s",
             query_id, (numero_pagina+offset), datos);

    log_warning(logger, "STUB: escribir_en_memoria - Implementación pendiente para %s en dirección %d", file_tag,
                direccion);

    // Aplicar retardo de memoria solo si hay más instrucciones
    usleep(estado->retardo_memoria * 1000);

    return 0; // Retornar OK temporalmente
}

// TODO: Implementar lectura de memoria con sistema de paginación
int leer_de_memoria(t_memoria_interna* memoria, const char* file_tag, const int pagina, char* buffer, int tamanio,
                    const int query_id, t_log* logger)
{
    if (memoria == NULL || file_tag == NULL || buffer == NULL || logger == NULL)
    {
        log_error(logger, "Parámetros inválidos para leer_de_memoria");
        return -1;
    }

    // TODO: Implementar lógica de paginación:
    // 1. Buscar tabla de páginas del file_tag en memoria->tabla_de_paginas
    // 2. Traducir dirección lógica a dirección física
    // 3. Leer datos desde los marcos correspondientes
    // 4. Copiar al buffer de salida


    t_tabla_paginas* tabla = dictionary_get(memoria->tabla_de_paginas, file_tag);
    if (tabla == NULL)
    {
        printf("No se encontró el file_tag: %s\n", file_tag);
        return -1;
    }

    // 2. Buscar la página dentro de la lista
    int numero_pagina = pagina / memoria->tam_pagina ;
    int offset = pagina % memoria->tam_pagina;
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
        printf("No se encontró la página %d en %s\n", pagina, file_tag);
        return -1;
    }

    // 3. Obtener el bloque físico
    int bloque = entrada_encontrada->bloque;

    // 4. Calcular la dirección en memoria

    void* origen = memoria->memoria + (bloque * memoria->tam_pagina) + offset;
    void* buffer1 = malloc(memoria->tam_pagina);

    memcpy(buffer1, origen, memoria->tam_pagina);

    //checkear si es LRU o Clock
    if (memoria->algoritmo && strcmp(memoria->algoritmo, "LRU") == 0)
    {
        actualizar_LRU(memoria, entrada_encontrada);
    }

    //El puntero entiendo queda igual entonces no hace falta actualizar nada aca mas q el bit
    //Bit de uso para CLOCK_M no afecta el funcionamiento de LRU asi que puede quedar aca
    entrada_encontrada->bit_uso = true;


    log_warning(logger, "STUB: leer_de_memoria - Implementación pendiente para %s desde dirección %d", file_tag,
                pagina);
    // Temporalmente llenar buffer con datos de prueba
    snprintf(buffer, pagina, "STUB_DATA");

    // Log obligatorio - Lectura Memoria
    /*log_info(logger, "Query %d: Acción: LEER - Dirección Física: %d - Valor: %.*s",
             query_id, direccion, tamanio, buffer);*/

    // Aplicar retardo de memoria solo si hay más instrucciones
    usleep(estado->retardo_memoria * 1000);
    

    return 0; // Retornar OK temporalmente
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
    int vueltas = 0;

    while (1)
    {
        t_entrada_pagina* pagina_actual = list_get(memoria->paginasOrdenadas, memoria->puntero_clock);

        // Clase 0: R=0, M=0
        if (!pagina_actual->bit_uso && !pagina_actual->bit_modificado)
        {
            return memoria->puntero_clock;
        }

        // Clase 1: R=0, M=1 (marcar para posible víctima si no hay mejores)
        if (!pagina_actual->bit_uso && pagina_actual->bit_modificado)
        {
            // si después de recorrer una vuelta completa no hay (0,0), devolvemos esta
            if (vueltas > total_marcos)
                return memoria->puntero_clock;
        }

        // Clase 2 o 3: R=1 → limpiar bit_uso y seguir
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

// Variable auxiliar para list_remove_by_condition
static int numero_pagina_a_remover;

// Función auxiliar para comparar páginas por número
bool es_pagina_a_remover(void* elemento)
{
    t_entrada_pagina* entrada = (t_entrada_pagina*)elemento;
    return entrada->numero_pagina == numero_pagina_a_remover;
}

// Función auxiliar para iterar sobre las tablas y remover la página
static void remover_en_tabla(char* key, void* value)
{
    (void)key; // Suprimir warning de parámetro no utilizado
    t_tabla_paginas* tabla = (t_tabla_paginas*)value;
    list_remove_by_condition(tabla->paginas, es_pagina_a_remover);
}

// Función auxiliar para remover una víctima de todas las tablas de páginas
void remover_victima_de_tablas(t_memoria_interna* memoria, t_entrada_pagina* victima)
{
    numero_pagina_a_remover = victima->numero_pagina;
    
    // Iterar sobre todas las tablas de páginas para encontrar y remover la víctima
    dictionary_iterator(memoria->tabla_de_paginas, remover_en_tabla);
}

int cargar_lectura_en_memoria(t_memoria_interna* memoria, const char* file_tag, const int pagina, char* buffer,
                              const int query_id, t_log* logger, char* valor_leido)
{
    //“Query <QUERY_ID>: - Memoria Miss - File: <FILE> - Tag: <TAG> - Pagina: <NUMERO_PAGINA>
    log_info(logger, "Query %d: - - Memoria Miss - File - Tag:: %s - Pagina: %s",
        query_id, file_tag ,pagina);
    //checkear si es LRU o Clock
    if (strcmp(memoria->algoritmo, "LRU") == 0)
    {
        //si hay espacio solo la agrega primera
        if ((memoria->tamanio_memoria / memoria->tam_pagina) == list_size(memoria->paginasOrdenadas))
        {
            //Si no hay espacio hace esto
            int ultima_pos = list_size(memoria->paginasOrdenadas) - 1;
            t_entrada_pagina* victima = list_get(memoria->paginasOrdenadas, ultima_pos);

            //Verificar si fue modificada
            if (victima->bit_modificado)
            {
                printf("💾 La página %d (bloque %d) está modificada. Debe escribirse a disco.\n",
                       victima->numero_pagina, victima->bloque);
                //MANDARLA A MEMORIA!!!
            }

            //Sacar la ultima pagina de la lista, y sacarla tambien de la tablaDePaginas y del bitmap y de memoria
            victima = list_remove(memoria->paginasOrdenadas, ultima_pos);

            t_tabla_paginas* tablaDePaginas = dictionary_get(memoria->tabla_de_paginas, file_tag);

            numero_pagina_a_remover = victima->numero_pagina;
            list_remove_by_condition(tablaDePaginas->paginas, es_pagina_a_remover);

            memoria->bitmap_libres[victima->bloque] = true;
            memoria->cant_paginas_libres++;

            void* direccion_bloque = memoria->memoria + (victima->bloque * memoria->tam_pagina);
            memset(direccion_bloque, 0, memoria->tam_pagina);

            //“Query <QUERY_ID>: Se libera el Marco: <NUMERO_MARCO> perteneciente al - File: <FILE> - Tag: <TAG>”.
           /* log_info(logger, "Query %d: Se libera el Marco: %d perteneciente al - File-Tag:%s  ",
             query_id, ultima_pos , file_tag);*/

            //## Query <QUERY_ID>: Se reemplaza la página <File1:Tag1>/<NUM_PAG1> por la <File2:Tag2><NUM_PAG2>”
            // Log obligatorio 
            log_info(logger, "Query %d: Se reemplaza la página  %s/%s por la  %s/%s ",
                query_id, 'fileTag', victima->numero_pagina,file_tag , pagina);

            free(victima);
        }

        t_tabla_paginas* tabla;

        if (!dictionary_has_key(memoria->tabla_de_paginas, file_tag))
        {
            printf(" No existe una tabla de páginas para el file_tag '%s'\n", file_tag);

            tabla = malloc(sizeof(t_tabla_paginas));
            tabla->file_tag = strdup(file_tag);
            tabla->paginas = list_create();

            dictionary_put(memoria->tabla_de_paginas, tabla->file_tag, tabla);
            printf(" Creada nueva tabla de páginas para '%s'\n", file_tag);
        }

        tabla = dictionary_get(memoria->tabla_de_paginas, file_tag);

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


        void* destino = memoria->memoria + (bloque_libre * memoria->tam_pagina);
        memcpy(destino, valor_leido, memoria->tam_pagina); // copiar contenido

        list_add(tabla->paginas, nueva);
        list_add_in_index(memoria->paginasOrdenadas, 0, nueva); // al frente (más reciente)

        memoria->bitmap_libres[bloque_libre] = false;
        memoria->cant_paginas_libres--;

        /*Query <QUERY_ID>: Se asigna el Marco: <NUMERO_MARCO> a la Página: <NUMERO_PAGINA> perteneciente al - File: <FILE> - Tag: <TAG>*/
        // Log obligatorio - Escritura Memoria
        log_info(logger, "Query %d: Se asigna el Marco: %d a la Página: %s perteneciente al - File-Tag:%s  ",
             query_id, nueva->bloque ,nueva->numero_pagina, file_tag);

        //Query <QUERY_ID>: - Memoria Add - File: <FILE> - Tag: <TAG> - Pagina: <NUMERO_PAGINA> - Marco: <NUMERO_MARCO>”
        log_info(logger, "Query %d: - Memoria Add - File - Tag:: %s - Pagina: %s - Marco: %s  ",
             query_id, file_tag ,nueva->numero_pagina, nueva->bloque);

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

            if (!dictionary_has_key(memoria->tabla_de_paginas, file_tag))
            {
                printf(" No existe una tabla de páginas para el file_tag '%s'\n", file_tag);

                tabla = malloc(sizeof(t_tabla_paginas));
                tabla->file_tag = strdup(file_tag);
                tabla->paginas = list_create();

                dictionary_put(memoria->tabla_de_paginas, tabla->file_tag, tabla);
                printf(" Creada nueva tabla de páginas para '%s'\n", file_tag);
            }

            tabla = dictionary_get(memoria->tabla_de_paginas, file_tag);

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

            //Calculo el puntero para que apunte directo en cual debe arrancar osea seria puntero +1
            memoria->puntero_clock = (bloque_libre + 1) % (memoria->tamanio_memoria / memoria->tam_pagina);


            void* destino = memoria->memoria + (bloque_libre * memoria->tam_pagina);
            memcpy(destino, valor_leido, memoria->tam_pagina); // copiar contenido

            list_add(tabla->paginas, nueva);
            list_add(memoria->paginasOrdenadas, nueva); // al frente (más reciente)

            memoria->bitmap_libres[bloque_libre] = false;
            memoria->cant_paginas_libres--;

            /*Query <QUERY_ID>: Se asigna el Marco: <NUMERO_MARCO> a la Página: <NUMERO_PAGINA> perteneciente al - File: <FILE> - Tag: <TAG>*/
            // Log obligatorio - Escritura Memoria
            log_info(logger, "Query %d: Se asigna el Marco: %d a la Página: %s perteneciente al - File-Tag:%s  ",
                query_id, nueva->bloque ,nueva->numero_pagina, file_tag);
                
            //Query <QUERY_ID>: - Memoria Add - File: <FILE> - Tag: <TAG> - Pagina: <NUMERO_PAGINA> - Marco: <NUMERO_MARCO>”
            log_info(logger, "Query %d: - Memoria Add - File - Tag:: %s - Pagina: %s - Marco: %s  ",
                query_id, file_tag ,nueva->numero_pagina, nueva->bloque);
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

            if (victima->bit_modificado)
            {
                //escribir_pagina_a_disco(victima);
                //Envia pagina a memoria
            }

            // Remover la víctima de la tabla de páginas a la que pertenece
            remover_victima_de_tablas(memoria, victima);

            int bloque_libre = -1;
            for (int i = 0; i < (memoria->tamanio_memoria / memoria->tam_pagina); i++)
            {
                if (memoria->bitmap_libres[i])
                {
                    bloque_libre = i;
                    break;
                }
            }
            
            // Obtener o crear la tabla de páginas para el file_tag actual
            t_tabla_paginas* tabla;
            if (!dictionary_has_key(memoria->tabla_de_paginas, file_tag))
            {
                tabla = malloc(sizeof(t_tabla_paginas));
                tabla->file_tag = strdup(file_tag);
                tabla->paginas = list_create();
                dictionary_put(memoria->tabla_de_paginas, tabla->file_tag, tabla);
            }
            else
            {
                tabla = dictionary_get(memoria->tabla_de_paginas, file_tag);
            }
            
            t_entrada_pagina* nueva = malloc(sizeof(t_entrada_pagina));
            nueva->numero_pagina = pagina;
            nueva->bloque = bloque_libre;
            nueva->bit_modificado = false;
            nueva->bit_uso = true;

            void* destino = memoria->memoria + (bloque_libre * memoria->tam_pagina);
            memcpy(destino, valor_leido, memoria->tam_pagina); // copiar contenido

            list_add(tabla->paginas, nueva);
            list_replace(memoria->paginasOrdenadas, victima_idx, nueva);


            //Calculo el puntero para que apunte directo en cual debe arrancar osea seria puntero +1
            memoria->puntero_clock = (victima_idx + 1) % (memoria->tamanio_memoria / memoria->tam_pagina);

            /*Query <QUERY_ID>: Se asigna el Marco: <NUMERO_MARCO> a la Página: <NUMERO_PAGINA> perteneciente al - File: <FILE> - Tag: <TAG>*/
            // Log obligatorio - Escritura Memoria
            log_info(logger, "Query %d: Se asigna el Marco: %d a la Página: %s perteneciente al - File-Tag:%s  ",
                query_id, nueva->bloque ,nueva->numero_pagina, file_tag);
                
            //Query <QUERY_ID>: - Memoria Add - File: <FILE> - Tag: <TAG> - Pagina: <NUMERO_PAGINA> - Marco: <NUMERO_MARCO>”
            log_info(logger, "Query %d: - Memoria Add - File - Tag:: %s - Pagina: %s - Marco: %s  ",
                query_id, file_tag ,nueva->numero_pagina, nueva->bloque);

            //## Query <QUERY_ID>: Se reemplaza la página <File1:Tag1>/<NUM_PAG1> por la <File2:Tag2><NUM_PAG2>”
            // Log obligatorio 
            log_info(logger, "Query %d: Se reemplaza la página  %s/%s por la  %s/%s ",
                query_id, 'fileTag', victima->numero_pagina,file_tag , pagina);

            //“Query <QUERY_ID>: Se libera el Marco: <NUMERO_MARCO> perteneciente al - File: <FILE> - Tag: <TAG>”.
           /* log_info(logger, "Query %d: Se libera el Marco: %d perteneciente al - File-Tag:%s  ",
             query_id, ultima_pos , file_tag);*/

            free(victima);
        }
    }
    
    return 0; // Retorno exitoso
}

int cargar_escritura_en_memoria(t_memoria_interna* memoria, const char* file_tag, const int pagina, char* buffer,
                                const int query_id, t_log* logger, char* valor_leido, char* valor_write)
{

    //“Query <QUERY_ID>: - Memoria Miss - File: <FILE> - Tag: <TAG> - Pagina: <NUMERO_PAGINA>
    log_info(logger, "Query %d: - - Memoria Miss - File - Tag:: %s - Pagina: %s",
        query_id, file_tag ,pagina);

    //checkear si es LRU o Clock
    if (strcmp(memoria->algoritmo, "LRU") == 0)
    {
        //si hay espacio solo la agrega primera
        //el if esta para ver cuando no hay espacio
        if ((memoria->tamanio_memoria / memoria->tam_pagina) == list_size(memoria->paginasOrdenadas))
        {
            //Si no hay espacio hace esto
            int ultima_pos = list_size(memoria->paginasOrdenadas) - 1;
            t_entrada_pagina* victima = list_get(memoria->paginasOrdenadas, ultima_pos);

            //Verificar si fue modificada
            if (victima->bit_modificado)
            {
                printf("💾 La página %d (bloque %d) está modificada. Debe escribirse a disco.\n",
                       victima->numero_pagina, victima->bloque);
                //MANDARLA A MEMORIA!!!
            }

            //Sacar la ultima pagina de la lista, y sacarla tambien de la tablaDePaginas y del bitmap y de memoria
            victima = list_remove(memoria->paginasOrdenadas, ultima_pos);

            // Remover la víctima de la tabla de páginas a la que pertenece
            remover_victima_de_tablas(memoria, victima);

            memoria->bitmap_libres[victima->bloque] = true;
            memoria->cant_paginas_libres++;

            void* direccion_bloque = memoria->memoria + (victima->bloque * memoria->tam_pagina);
            memset(direccion_bloque, 0, memoria->tam_pagina);

            
            //“Query <QUERY_ID>: Se libera el Marco: <NUMERO_MARCO> perteneciente al - File: <FILE> - Tag: <TAG>”.
           /* log_info(logger, "Query %d: Se libera el Marco: %d perteneciente al - File-Tag:%s  ",
             query_id, ultima_pos , file_tag);*/

            //## Query <QUERY_ID>: Se reemplaza la página <File1:Tag1>/<NUM_PAG1> por la <File2:Tag2><NUM_PAG2>”
            // Log obligatorio 
            log_info(logger, "Query %d: Se reemplaza la página  %s/%s por la  %s/%s ",
                query_id, 'fileTag', victima->numero_pagina,file_tag , pagina);

            free(victima);
        }

        t_tabla_paginas* tabla;

        if (!dictionary_has_key(memoria->tabla_de_paginas, file_tag))
        {
            printf(" No existe una tabla de páginas para el file_tag '%s'\n", file_tag);

            tabla = malloc(sizeof(t_tabla_paginas));
            tabla->file_tag = strdup(file_tag);
            tabla->paginas = list_create();

            dictionary_put(memoria->tabla_de_paginas, tabla->file_tag, tabla);
            printf(" Creada nueva tabla de páginas para '%s'\n", file_tag);
        }

        tabla = dictionary_get(memoria->tabla_de_paginas, file_tag);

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


        void* destino = memoria->memoria + (bloque_libre * memoria->tam_pagina);
        memcpy(destino, valor_leido, memoria->tam_pagina); // copiar contenido
        memcpy(destino, valor_write, memoria->tam_pagina); // copiar contenido


        list_add(tabla->paginas, nueva);
        list_add_in_index(memoria->paginasOrdenadas, 0, nueva); // al frente (más reciente)

        memoria->bitmap_libres[bloque_libre] = false;
        memoria->cant_paginas_libres--;


        /*Query <QUERY_ID>: Se asigna el Marco: <NUMERO_MARCO> a la Página: <NUMERO_PAGINA> perteneciente al - File: <FILE> - Tag: <TAG>*/
        // Log obligatorio - Escritura Memoria
        log_info(logger, "Query %d: Se asigna el Marco: %d a la Página: %s perteneciente al - File-Tag:%s  ",
             query_id, nueva->bloque ,nueva->numero_pagina, file_tag);

        //Query <QUERY_ID>: - Memoria Add - File: <FILE> - Tag: <TAG> - Pagina: <NUMERO_PAGINA> - Marco: <NUMERO_MARCO>”
        log_info(logger, "Query %d: - Memoria Add - File - Tag:: %s - Pagina: %s - Marco: %s  ",
             query_id, file_tag ,nueva->numero_pagina, nueva->bloque);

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

            if (!dictionary_has_key(memoria->tabla_de_paginas, file_tag))
            {
                printf(" No existe una tabla de páginas para el file_tag '%s'\n", file_tag);

                tabla = malloc(sizeof(t_tabla_paginas));
                tabla->file_tag = strdup(file_tag);
                tabla->paginas = list_create();

                dictionary_put(memoria->tabla_de_paginas, tabla->file_tag, tabla);
                printf(" Creada nueva tabla de páginas para '%s'\n", file_tag);
            }

            tabla = dictionary_get(memoria->tabla_de_paginas, file_tag);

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

            //Calculo el puntero para que apunte directo en cual debe arrancar osea seria puntero +1
            memoria->puntero_clock = (bloque_libre + 1) % (memoria->tamanio_memoria / memoria->tam_pagina);


            void* destino = memoria->memoria + (bloque_libre * memoria->tam_pagina);
            memcpy(destino, valor_leido, memoria->tam_pagina); // copiar contenido

            list_add(tabla->paginas, nueva);
            list_add(memoria->paginasOrdenadas, nueva); // al frente (más reciente)

            memoria->bitmap_libres[bloque_libre] = false;
            memoria->cant_paginas_libres--;

            /*Query <QUERY_ID>: Se asigna el Marco: <NUMERO_MARCO> a la Página: <NUMERO_PAGINA> perteneciente al - File: <FILE> - Tag: <TAG>*/
            // Log obligatorio - Escritura Memoria
            log_info(logger, "Query %d: Se asigna el Marco: %d a la Página: %s perteneciente al - File-Tag:%s  ",
                query_id, nueva->bloque ,nueva->numero_pagina, file_tag);
                
            //Query <QUERY_ID>: - Memoria Add - File: <FILE> - Tag: <TAG> - Pagina: <NUMERO_PAGINA> - Marco: <NUMERO_MARCO>”
            log_info(logger, "Query %d: - Memoria Add - File - Tag:: %s - Pagina: %s - Marco: %s  ",
                query_id, file_tag ,nueva->numero_pagina, nueva->bloque);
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

            if (victima->bit_modificado)
            {
                //escribir_pagina_a_disco(victima);
                //Envia pagina a memoria
            }

            // Remover la víctima de la tabla de páginas a la que pertenece
            remover_victima_de_tablas(memoria, victima);

            int bloque_libre = -1;
            for (int i = 0; i < (memoria->tamanio_memoria / memoria->tam_pagina); i++)
            {
                if (memoria->bitmap_libres[i])
                {
                    bloque_libre = i;
                    break;
                }
            }
            
            // Obtener o crear la tabla de páginas para el file_tag actual
            t_tabla_paginas* tabla;
            if (!dictionary_has_key(memoria->tabla_de_paginas, file_tag))
            {
                tabla = malloc(sizeof(t_tabla_paginas));
                tabla->file_tag = strdup(file_tag);
                tabla->paginas = list_create();
                dictionary_put(memoria->tabla_de_paginas, tabla->file_tag, tabla);
            }
            else
            {
                tabla = dictionary_get(memoria->tabla_de_paginas, file_tag);
            }
            
            t_entrada_pagina* nueva = malloc(sizeof(t_entrada_pagina));
            nueva->numero_pagina = pagina;
            nueva->bloque = bloque_libre;
            nueva->bit_modificado = true;
            nueva->bit_uso = true;

            void* destino = memoria->memoria + (bloque_libre * memoria->tam_pagina);
            memcpy(destino, valor_leido, memoria->tam_pagina); // copiar contenido

            list_add(tabla->paginas, nueva);
            list_replace(memoria->paginasOrdenadas, victima_idx, nueva);


            //Calculo el puntero para que apunte directo en cual debe arrancar osea seria puntero +1
            memoria->puntero_clock = (victima_idx + 1) % (memoria->tamanio_memoria / memoria->tam_pagina);

            /*Query <QUERY_ID>: Se asigna el Marco: <NUMERO_MARCO> a la Página: <NUMERO_PAGINA> perteneciente al - File: <FILE> - Tag: <TAG>*/
            // Log obligatorio - Escritura Memoria
            log_info(logger, "Query %d: Se asigna el Marco: %d a la Página: %s perteneciente al - File-Tag:%s  ",
                query_id, nueva->bloque ,nueva->numero_pagina, file_tag);
                
            //Query <QUERY_ID>: - Memoria Add - File: <FILE> - Tag: <TAG> - Pagina: <NUMERO_PAGINA> - Marco: <NUMERO_MARCO>”
            log_info(logger, "Query %d: - Memoria Add - File - Tag:: %s - Pagina: %s - Marco: %s  ",
                query_id, file_tag ,nueva->numero_pagina, nueva->bloque);

            //## Query <QUERY_ID>: Se reemplaza la página <File1:Tag1>/<NUM_PAG1> por la <File2:Tag2><NUM_PAG2>”
            // Log obligatorio 
            log_info(logger, "Query %d: Se reemplaza la página  %s/%s por la  %s/%s ",
                query_id, 'fileTag', victima->numero_pagina,file_tag , pagina);

            //“Query <QUERY_ID>: Se libera el Marco: <NUMERO_MARCO> perteneciente al - File: <FILE> - Tag: <TAG>”.
           /* log_info(logger, "Query %d: Se libera el Marco: %d perteneciente al - File-Tag:%s  ",
             query_id, ultima_pos , file_tag);*/

            free(victima);
        }
    }
    
    return 0; // Retorno exitoso
}
