#ifndef WORKER_H_
#define WORKER_H_

#include <commons/log.h>

typedef struct {
    int pid;
    char* archivo_query;
    int pc;
} t_query_worker;

typedef struct {
    void* memoria;  //
    int cant_paginas_libres;  // Cantidad total de páginas libres
    bool* bitmap_libres;    
    TablaDePaginas* tabla_de_paginas; 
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
 * @brief Crea una query en el worker
 * @param archivo_query Nombre del archivo de query
 * @return Puntero a la query
 */
t_query_worker* crear_query_worker(int pid, int pc, char* archivo_query);

/**
 * @brief 
 * @param logger Logger para registrar errores
 */
void buscarPathDelQuery(t_log* logger, int storage_fd, t_query_worker* queryWorker, char* pathDeLosQueries, MemoriaInterna* mem);


#endif /* WORKER_H_ */