#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include <commons/log.h>
#include <commons/config.h>
#include <utils/conexiones.h>
#include "worker.h"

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

int main(int argc, char* argv[]) {
    if (argc < 3) {
        printf("Faltan argumentos!! Estos son: [archivo_config] [ID Worker]");
        return EXIT_FAILURE;
    }

    const char* worker_id = argv[2];

    // Leer config
    char config_file[256];
    snprintf(config_file, sizeof(config_file), "configs/%s", argv[1]);

    t_config* config = config_create(config_file);
    char* log_level = config_get_string_value(config, "LOG_LEVEL");
    char* ip_master = config_get_string_value(config, "IP_MASTER");
    char* puerto_master = config_get_string_value(config, "PUERTO_MASTER");
    char* ip_storage = config_get_string_value(config, "IP_STORAGE");
    char* puerto_storage = config_get_string_value(config, "PUERTO_STORAGE");
    char* pathDeLosQueries = config_get_string_value(config, "PATH_SCRIPTS");
    int tam_memoria = config_get_int_value(config, "TAM_MEMORIA");





    // Logger
    t_log* logger = log_create("worker.log", "WORKER", 1, log_level_from_string(log_level));

    /*Al momento de iniciar el Worker, 
    el mismo deberá conectarse al módulo Storage 
    y una vez realizada la conexión deberá conectarse al módulo Master indicando su ID a fin de que el Master pueda identificarlo.
    */

    // Conectar a Storage
    /*const int storage_fd = conectar_a_servidor(ip_storage, puerto_storage, logger);
    if (storage_fd == -1) {
        config_destroy(config);
        log_destroy(logger);
        return EXIT_FAILURE;
    }

    // Log NO obligatorio
    log_debug(logger, "## Conexión al Storage exitosa. IP: %s, Puerto: %s", ip_storage, puerto_storage);

    // Enviar mensaje
    char mensaje[256];
    snprintf(mensaje, sizeof(mensaje), "{worker_id:%s}", worker_id);
    enviar_mensaje(storage_fd, mensaje, logger);

    // VER!!!

    char buffer[512];
    ssize_t bytes_recibidos;

    while ((bytes_recibidos = recibir_mensaje(storage_fd, buffer, sizeof(buffer), logger)) > 0) {
        log_debug(logger, "Mensaje recibido del Master: %s", buffer);

        // Si el mensaje indica finalización, salir del bucle
        if (strstr(buffer, "END") != NULL) {
            // Log obligatorio
            // TODO: Ver qué es el motivo ???
            log_info(logger, "## Query Finalizada - %s", buffer);
            break;
        }

        char archivo_recibido[128];
        char contenido[512];
        sscanf(buffer, "{\"archivo\":\"%127[^\"]\", \"contenido\":\"%511[^\"]\"}", archivo_recibido, contenido);

        // Log obligatorio
        log_info(logger, "## Lectura realizada: Archivo %s, contenido: %s", archivo_recibido, contenido);
    }

    if (bytes_recibidos == 0) {
        log_info(logger, "El Storage cerró la conexión.");
    } else if (bytes_recibidos < 0) {
        log_error(logger, "Error al recibir datos del Storage.");
    }


    //HACER CONEXION A MASTER CUANDO RECIBA 
    //CONFIRMACION DE STORAGE

    // Conectar a Master
    const int master_fd = conectar_a_servidor(ip_master, puerto_master, logger);
    if (master_fd == -1) {
        config_destroy(config);
        log_destroy(logger);
        return EXIT_FAILURE;
    }

    // Enviar mensaje
    char mensajeMaster[256];
    snprintf(mensajeMaster, sizeof(mensajeMaster), "{worker_id: %s}", worker_id);
    enviar_mensaje(master_fd, mensajeMaster, logger);

    // Después de enviar el mensaje al Master VER!!!

    char buffer_master[512];
    ssize_t bytes_recibidos_master;

    while ((bytes_recibidos_master = recibir_mensaje(master_fd, buffer_master, sizeof(buffer_master), logger)) > 0) {
        log_debug(logger, "Mensaje recibido del Master: %s", buffer_master);

        // Si el mensaje indica finalización, salir del bucle
        if (strstr(buffer_master, "END") != NULL) {
            // Log obligatorio
            // TODO: Ver qué es el motivo ???
            log_info(logger, "## Query Finalizada - %s", buffer_master);
            break;
        }

        char archivo_recibido[128];
        char contenido[512];
        sscanf(buffer_master, "{\"archivo\":\"%127[^\"]\", \"contenido\":\"%511[^\"]\"}", archivo_recibido, contenido);
        // deberiamos recibir el pc, pid y el query1.txt (path del query)

        // Log obligatorio
        log_info(logger, "## Lectura realizada: Archivo %s, contenido: %s", archivo_recibido, contenido);
    }

    if (bytes_recibidos_master == 0) {
        log_info(logger, "El Master cerró la conexión.");
    } else if (bytes_recibidos_master < 0) {
        log_error(logger, "Error al recibir datos del Master.");
    }*/

    //LOG OBLIGATORIO
    //Recepción de Query: “## Query <QUERY_ID>: Se recibe la Query. El path de operaciones es: <PATH_QUERY>”


    MemoriaInterna* memoria =  crear_memoria_interna(tam_memoria, 16 );



    t_query_worker* queryWorker = crear_query_worker(0 , 0, "/query1.txt");

    //comentar el storage_fd xq esta mas arriba!!!
    const int storage_fd = conectar_a_servidor(ip_storage, puerto_storage, logger);
    buscarPathDelQuery(logger,storage_fd,queryWorker,pathDeLosQueries, memoria);


    // Cerrar Socket de Storage
   // cerrar_socket(storage_fd, logger);
    // Cerrar Socket de master
  //  cerrar_socket(master_fd, logger);
    // Cerrar General
    config_destroy(config);
    log_destroy(logger);


    /*// Liberar al final la memoria!!!!
    free(memoria->memoria);
    free(memoria);*/

    return EXIT_SUCCESS;
}

