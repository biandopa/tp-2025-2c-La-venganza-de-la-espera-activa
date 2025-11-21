#ifndef MEMORIA_H_
#define MEMORIA_H_

#include <commons/log.h>
#include "tipos.h"

/**
 * @brief Inicializa la estructura de memoria interna con sistema de paginación
 * 
 * Reserva y configura la memoria física junto con las estructuras necesarias
 * para el manejo de paginación:
 * - Asigna el espacio de memoria física (inicializado en cero)
 * - Calcula la cantidad de páginas disponibles según los parámetros
 * - Crea un bitmap para rastrear páginas libres/ocupadas
 * - Inicializa todas las páginas como libres
 * 
 * @param tam_memoria Tamaño total de la memoria en bytes
 * @param tam_pagina Tamaño de cada página en bytes
 * @param logger Logger para registrar información y errores
 * @return Puntero a la estructura t_memoria_interna inicializada, o NULL en caso de error
 * @note La función termina el programa si falla la asignación de memoria
 */
t_memoria_interna* crear_memoria_interna(int tam_memoria, int tam_pagina, t_log* logger);

/*
 * Obtiene una lista con todas las entradas de página (número de página y bloque)
 * asociadas a un file_tag específico.
 * 
 * @param mem Memoria interna
 * @param file_tag Identificador del archivo (formato "archivo:etiqueta")
 * @return Lista de t_entrada_pagina*, o NULL si no existe la tabla
 */
t_list* obtener_paginas_y_bloques(t_memoria_interna* mem, char* file_tag);

/*
 * Devuelve una lista con las entradas de página (t_entrada_pagina*)
 * que están marcadas como modificadas (dirty) para el `file_tag` dado.
 * Retorna una lista (puede estar vacía) o NULL si `mem` o `file_tag` son NULL.
 */
t_list* paginas_modificadas_por_file(t_memoria_interna* memoria, const char* file_tag);

/**
 * @brief Escribe datos en la memoria interna utilizando el sistema de paginación
 * 
 * Realiza una operación de escritura sobre la memoria física, traduciendo direcciones
 * lógicas a físicas mediante la tabla de páginas asociada al file_tag especificado.
 * 
 * Proceso:
 * - Busca la tabla de páginas correspondiente al file_tag (formato "archivo:etiqueta")
 * - Traduce la dirección lógica a dirección física usando el mapeo de páginas
 * - Verifica que las páginas necesarias estén presentes en memoria
 * - Escribe los datos en los marcos de memoria correspondientes
 * - Registra la operación en el logger para auditoría
 * 
 * @param memoria Puntero a la estructura de memoria interna
 * @param file_tag Identificador del archivo y etiqueta (formato "archivo:etiqueta")
 * @param direccion Dirección lógica de inicio donde escribir
 * @param datos Cadena de caracteres a escribir en memoria
 * @param tamanio Cantidad de bytes a escribir
 * @param query_id ID de la query para logging
 * @param logger Logger para registrar operaciones y errores
 * @return 0 si la escritura fue exitosa, -1 en caso de error (file_tag no existe, 
 *         páginas no presentes, direcciones inválidas, etc.)
 */
int escribir_en_memoria(t_memoria_interna* memoria, const char* file_tag, int direccion, const char* datos,
                        int query_id, t_log* logger);

/**
 * @brief Lee datos de la memoria interna utilizando el sistema de paginación
 * 
 * Realiza una operación de lectura sobre la memoria física, traduciendo direcciones
 * lógicas a físicas mediante la tabla de páginas asociada al file_tag especificado.
 * 
 * Proceso:
 * - Busca la tabla de páginas correspondiente al file_tag (formato "archivo:etiqueta")
 * - Traduce la dirección lógica a dirección física usando el mapeo de páginas
 * - Verifica que las páginas necesarias estén presentes en memoria
 * - Lee los datos desde los marcos de memoria correspondientes
 * - Copia los datos al buffer proporcionado
 * - Registra la operación en el logger para auditoría
 * 
 * @param memoria Puntero a la estructura de memoria interna
 * @param file_tag Identificador del archivo y etiqueta (formato "archivo:etiqueta")
 * @param direccion Dirección lógica de inicio desde donde leer
 * @param buffer Buffer de destino donde se copiarán los datos leídos
 * @param tamanio Cantidad de bytes a leer
 * @param query_id ID de la query para logging
 * @param logger Logger para registrar operaciones y errores
 * @return 0 si la lectura fue exitosa, -1 en caso de error (file_tag no existe,
 *         páginas no presentes, direcciones inválidas, buffer insuficiente, etc.)
 * @note El buffer debe tener capacidad suficiente para almacenar 'tamanio' bytes
 */
int leer_de_memoria(t_memoria_interna* memoria, const char* file_tag, int direccion, char* buffer, int tamanio,
                    int query_id, t_log* logger);

/*
*/
bool paginas_presentes_en_tabla(const t_memoria_interna* mem, char* file_tag, const int pagina);

void actualizar_LRU(t_memoria_interna* memoria, t_entrada_pagina* entrada);

#endif /* MEMORIA_H_ */
