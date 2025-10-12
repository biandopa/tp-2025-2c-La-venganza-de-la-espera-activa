#include "../include/memoria.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <commons/config.h>

t_memoria_interna* crear_memoria_interna(const int tam_memoria, const int tam_pagina, t_log* logger) {
    if (tam_memoria <= 0 || tam_pagina <= 0 || tam_memoria % tam_pagina != 0) {
        if (logger) {
            log_error(logger, "Parámetros inválidos para crear memoria interna: tam_memoria=%d, tam_pagina=%d", tam_memoria, tam_pagina);
        } else {
            fprintf(stderr, "Parámetros inválidos para crear memoria interna: tam_memoria=%d, tam_pagina=%d\n", tam_memoria, tam_pagina);
        }
        exit(EXIT_FAILURE);
    }

    t_memoria_interna* mem = malloc(sizeof(t_memoria_interna));
    if (!mem) {
        perror("Error al reservar estructura de t_memoria_interna");
        exit(EXIT_FAILURE);
    }

    mem->cant_paginas_libres = tam_memoria / tam_pagina;
    mem->memoria = malloc(tam_memoria);
    if (!mem->memoria) {
        perror("Error al reservar la memoria interna");
        free(mem);
        exit(EXIT_FAILURE);
    }

    //INicializacion para evitar basura
    memset(mem->memoria, 0, tam_memoria);

    mem->bitmap_libres = malloc(sizeof(bool) * mem->cant_paginas_libres);
    if (!mem->bitmap_libres) {
        perror("Error al reservar el bitmap");
        free(mem->memoria);
        free(mem);
        exit(EXIT_FAILURE);
    }

    mem->tam_pagina = tam_pagina;
    // Inicializo todas las páginas como libres (false)
    for (int i = 0; i < mem->cant_paginas_libres; i++) {
        mem->bitmap_libres[i] = false;
    }

    log_debug(logger, "Memoria interna inicializada (%d bytes)\n", tam_memoria);

    return mem;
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