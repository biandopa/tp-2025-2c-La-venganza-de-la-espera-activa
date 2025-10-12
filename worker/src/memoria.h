#ifndef MEMORIA_H_
#define MEMORIA_H_

#include <commons/log.h>
#include <commons/collections/list.h>

typedef struct {
    char* file_tag;       // Ej: "archivo1:etiquetaA"
    t_list* paginas;      // Lista de t_entrada_pagina*
} t_tabla_paginas;

typedef struct {
    void* memoria;  //
    int cant_paginas_libres;  // Cantidad total de páginas libres
    bool* bitmap_libres;    
    t_tabla_paginas* tabla_de_paginas;
    int tam_pagina;
} t_memoria_interna;

typedef struct {
    int numero_pagina;    // número de página lógica (dentro del archivo)
    int bloque;           // número de marco (posición en memoria física)
} t_entrada_pagina;

/**
 * @brief Crea la memoria interna
 * @param tam_memoria Tamaño total de la memoria
 * @param tam_pagina Tamaño de cada página
 */
MemoriaInterna* crear_memoria_interna(int tam_memoria, int tam_pagina);


#endif /* MEMORIA_H_ */