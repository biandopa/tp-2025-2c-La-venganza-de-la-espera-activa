#ifndef MEMORIA_H_
#define MEMORIA_H_

#include <commons/log.h>
typedef struct {
    void* memoria;  //
    int cant_paginas_libres;  // Cantidad total de páginas libres
    bool* bitmap_libres;    
    TablaDePaginas* tabla_de_paginas; 
    int tam_pagina
} MemoriaInterna;

typedef struct {
    int numero_pagina;    // número de página lógica (dentro del archivo)
    int bloque;           // número de marco (posición en memoria física)
} EntradaPagina;

typedef struct {
    char* file_tag;       // Ej: "archivo1:etiquetaA"
    t_list* paginas;      // Lista de EntradaPagina*
} TablaDePaginas;

/**
 * @brief Crea la memoria interna
 * @param archivo_query Nombre del archivo de query
 * @param archivo_query Nombre del archivo de query
 */
MemoriaInterna* crear_memoria_interna(int tam_memoria, int tam_pagina);


#endif /* MEMORIA_H_ */