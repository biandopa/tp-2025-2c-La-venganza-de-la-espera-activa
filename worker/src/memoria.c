#include "../include/memoria.h"
#include <stdlib.h>
#include <string.h>
#include <commons/collections/dictionary.h>
#include <commons/collections/list.h>

t_memoria_interna* crear_memoria_interna(const int tam_memoria, const int tam_pagina, t_log* logger) {
    if (tam_memoria <= 0 || tam_pagina <= 0) {
        log_error(logger, "Tamaños de memoria inválidos");
        return NULL;
    }

    t_memoria_interna* memoria = malloc(sizeof(t_memoria_interna));
    if (memoria == NULL) {
        log_error(logger, "Error al asignar memoria para t_memoria_interna");
        return NULL;
    }

    // Asignar espacio de memoria física (como un array de bytes)
    memoria->memoria = calloc(tam_memoria, sizeof(char));
    if (memoria->memoria == NULL) {
        log_error(logger, "Error al asignar memoria física");
        free(memoria);
        return NULL;
    }

    // Calcular cantidad de páginas (marcos)
    const int cant_paginas = tam_memoria / tam_pagina;
    memoria->cant_paginas_libres = cant_paginas;
    memoria->tam_pagina = tam_pagina;

    // Crear bitmap para rastrear páginas libres/ocupadas
    // true = libre, false = ocupada
    memoria->bitmap_libres = calloc(cant_paginas, sizeof(bool));
    if (memoria->bitmap_libres == NULL) {
        log_error(logger, "Error al asignar bitmap de páginas");
        free(memoria->memoria);
        free(memoria);
        return NULL;
    }

    // Inicializar todas las páginas como libres
    for (int i = 0; i < cant_paginas; i++) {
        memoria->bitmap_libres[i] = true;
    }

    // Crear diccionario para tablas de páginas
    // Key: file_tag (string "archivo:etiqueta")
    // Value: t_tabla_paginas*
    memoria->tabla_de_paginas = dictionary_create();
    if (memoria->tabla_de_paginas == NULL) {
        log_error(logger, "Error al crear diccionario de tablas de páginas");
        free(memoria->bitmap_libres);
        free(memoria->memoria);
        free(memoria);
        return NULL;
    }

    log_debug(logger, "Memoria interna inicializada: %d bytes, %d páginas de %d bytes cada una",
             tam_memoria, cant_paginas, tam_pagina);

    return memoria;
}

bool paginas_presentes_en_tabla(const t_memoria_interna* mem, char* file_tag, const int* paginas, const int cantidad_paginas) {
    // Obtener la tabla correspondiente a ese file_tag
    const t_tabla_paginas* tabla = dictionary_get(mem->tabla_de_paginas, file_tag);
    if (tabla == NULL) {
        return false; // No existe esa tabla → no hay ninguna página
    }

    // Verificamos cada número de página del array
    for (int i = 0; i < cantidad_paginas; i++) {
        int nro_pag = paginas[i];
        bool encontrada = false;

        // Buscar si esa página está en la lista de la tabla
        for (int j = 0; j < list_size(tabla->paginas); j++) {
            const t_entrada_pagina* entrada = list_get(tabla->paginas, j);
            if (entrada->numero_pagina == nro_pag) {
                encontrada = true;
                break;
            }
        }

        if (!encontrada) {
            return false; // Si una falta, devolvemos false directamente
        }
    }

    // Si todas se encontraron
    return true;
}
//Funcion de PONER TODO EN CERO

t_list* obtener_paginas_y_bloques(t_memoria_interna* mem, char* file_tag) {
    const t_tabla_paginas* tabla = dictionary_get(mem->tabla_de_paginas, file_tag);
    if (tabla == NULL) return NULL;

    t_list* resultado = list_create();

    for (int i = 0; i < list_size(tabla->paginas); i++) {
        t_entrada_pagina* entrada = list_get(tabla->paginas, i);
        list_add(resultado, entrada);
    }

    return resultado;
}

// TODO: Implementar escritura en memoria con sistema de paginación
int escribir_en_memoria(t_memoria_interna* memoria, const char* file_tag, const int direccion, const char* datos, const int tamanio, const int query_id, t_log* logger) {
    if (memoria == NULL || file_tag == NULL || datos == NULL || logger == NULL) {
        log_error(logger, "Parámetros inválidos para escribir_en_memoria");
        return -1;
    }
    
    // TODO: Implementar lógica de paginación:
    // 1. Buscar tabla de páginas del file_tag en memoria->tabla_de_paginas
    // 2. Traducir dirección lógica a dirección física
    // 3. Escribir datos en los marcos correspondientes
    // 4. Marcar páginas como modificadas
    
    // Buscar la tabla de páginas del file_tag
    const t_tabla_paginas* tabla = dictionary_get(memoria->tabla_de_paginas, (char*)file_tag);
    if (tabla != NULL) {
        // Calcular qué páginas lógicas se están afectando
        int pagina_inicio = direccion / memoria->tam_pagina;
        int pagina_fin = (direccion + tamanio - 1) / memoria->tam_pagina;
        
        // Marcar todas las páginas afectadas como modificadas
        for (int i = 0; i < list_size(tabla->paginas); i++) {
            t_entrada_pagina* entrada = list_get(tabla->paginas, i);
            if (entrada != NULL && entrada->numero_pagina >= pagina_inicio && entrada->numero_pagina <= pagina_fin) {
                entrada->modificada = true;
                log_debug(logger, "Página %d de %s marcada como modificada", entrada->numero_pagina, file_tag);
            }
        }
    }
    
    // Log obligatorio - Escritura Memoria
    log_info(logger, "Query %d: Acción: ESCRIBIR - Dirección Física: %d - Valor: %s", 
             query_id, direccion, datos);
    
    log_warning(logger, "STUB: escribir_en_memoria - Implementación pendiente para %s en dirección %d", file_tag, direccion);
    return 0; // Retornar OK temporalmente
}

// TODO: Implementar lectura de memoria con sistema de paginación
int leer_de_memoria(t_memoria_interna* memoria, const char* file_tag, const int direccion, char* buffer, const int tamanio, const int query_id, t_log* logger) {
    if (memoria == NULL || file_tag == NULL || buffer == NULL || logger == NULL) {
        log_error(logger, "Parámetros inválidos para leer_de_memoria");
        return -1;
    }
    
    // TODO: Implementar lógica de paginación:
    // 1. Buscar tabla de páginas del file_tag en memoria->tabla_de_paginas
    // 2. Traducir dirección lógica a dirección física
    // 3. Leer datos desde los marcos correspondientes
    // 4. Copiar al buffer de salida
    
    log_warning(logger, "STUB: leer_de_memoria - Implementación pendiente para %s desde dirección %d", file_tag, direccion);
    // Temporalmente llenar buffer con datos de prueba
    snprintf(buffer, tamanio, "STUB_DATA");
    
    // Log obligatorio - Lectura Memoria
    log_info(logger, "Query %d: Acción: LEER - Dirección Física: %d - Valor: %.*s", 
             query_id, direccion, tamanio, buffer);
    
    return 0; // Retornar OK temporalmente
}
