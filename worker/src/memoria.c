#include "memoria.h"
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include <commons/log.h>
#include <commons/config.h>
#include <utils/conexiones.h>

typedef struct {
    void* memoria;  //
    int cant_paginas_libres;  // Cantidad total de páginas libres
    bool* bitmap_libres;     
} MemoriaInterna;

void crear_memoria_interna(int tam_memoria, int tam_pagina) {
    MemoriaInterna* mem = malloc(sizeof(MemoriaInterna));
    if (!mem) {
        perror("Error al reservar estructura de MemoriaInterna");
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

    // Inicializo todas las páginas como libres (false)
    for (int i = 0; i < mem->cant_paginas_libres; i++) {
        mem->bitmap_libres[i] = false;
    }

    printf("Memoria interna inicializada (%d bytes)\n", tam_memoria);
    return mem;
}

typedef struct {
    int numero_pagina;    // número de página lógica (dentro del archivo)
    int bloque;           // número de marco (posición en memoria física)
} EntradaPagina;

typedef struct {
    char* file_tag;       // Ej: "archivo1:etiquetaA"
    t_list* paginas;      // Lista de EntradaPagina*
} TablaDePaginas;

//FUNCION DE BUSCAR
/* REVISAR!!
bool bloque_pertenece_a_filetag(char* file_tag, int bloque) {
    TablaDePaginas* tabla = dictionary_get(tablas_por_filetag, file_tag);
    if (tabla == NULL) {
        // No existe esa tabla
        return false;
    }

    for (int i = 0; i < list_size(tabla->paginas); i++) {
        EntradaPagina* entrada = list_get(tabla->paginas, i);
        if (entrada->bloque == bloque) {
            return true; // El bloque está presente en esta tabla
        }
    }

    return false; // No lo encontró
}
*/
//Funcion de PONER TODO EN CERO