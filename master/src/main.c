#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <commons/config.h>
#include <commons/log.h>
#include <utils/conexiones.h>
#include "../include/estados.h"
#include "../include/planificador.h"
#include <pthread.h>
#include "../include/aging.h" 

#define BACKLOG 10
#define MAX_BUFFER 1024


int main(const int argc, char* argv[]) {

    if (argc < 1) {
        printf("Falta el argumento!! Este es: [archivo_config]");
        return EXIT_FAILURE;
    }

    // Leer config
    char config_file[256];
    // Variable global para el algoritmo de planificación
    char algoritmo[32];
    snprintf(config_file, sizeof(config_file), "configs/%s", argv[1]);

    t_config* config = config_create(config_file);
    const int puerto_escucha = config_get_int_value(config, "PUERTO");
    char* log_level = config_get_string_value(config, "LOG_LEVEL");
    int tiempo_aging = config_get_int_value(config, "TIEMPO_AGING");
    strcpy(algoritmo, config_get_string_value(config, "ALGORITMO_PLANIFICACION"));

    // Logger
    t_log* logger = log_create("master.log", "MASTER", 1, log_level_from_string(log_level));

    // Socket servidor
    const int server_fd = crear_servidor(puerto_escucha, BACKLOG, logger);
    if (server_fd == -1) {
        config_destroy(config);
        log_destroy(logger);
        return EXIT_FAILURE;
    }
    
    // Log obligatorio
    log_info(logger, "## Master escuchando en puerto %d", puerto_escucha);

    // Inicializar la cola FIFO de queries
    cola_init();

    // Lanzar hilo de planificación
    pthread_t planificador_thread;
    pthread_create(&planificador_thread, NULL, loop_planificacion, logger);

 // Lanzar hilo de aging solo si corresponde
    if (strcmp(algoritmo, "PRIORIDADES") == 0 && tiempo_aging > 0) {
        intervalo_aging_ms = tiempo_aging;  // variable global
        pthread_t aging_thread;
        pthread_create(&aging_thread, NULL, loop_aging, NULL);
        log_info(logger, "## Aging activado cada %d ms", tiempo_aging);
    } else {
        log_info(logger, "## Aging desactivado");
    }


    // Aceptar conexión
    const int cliente_fd = aceptar_conexion(server_fd, logger);

    // Recibir mensaje
    char buffer[MAX_BUFFER];
    recibir_mensaje(cliente_fd, buffer, sizeof(buffer), logger);
    char archivo_query[128];
    char prioridad[64];
    sscanf(buffer, "{archivo_query:%127[^,], prioridad: %63[^}]}", archivo_query, prioridad);

    // Crear query y asignar estado READY
    t_query* nueva_query = crear_query(archivo_query, prioridad);
    if (nueva_query == NULL) {
        log_error(logger, "Error al crear la query");
        cerrar_socket(cliente_fd, logger);
        cerrar_socket(server_fd, logger);
        config_destroy(config);
        log_destroy(logger);
        return EXIT_FAILURE;
    }
    //Encolo la query en READY
    cola_push(nueva_query);

    // TODO: Implementar conteo de workers conectados para nivel de multiprocesamiento
    int num_workers = 1; // Placeholder - implementar detección real de workers
    
    // Log obligatorio - Query en estado READY
    log_info(logger, "## Se conecta un Query Control para ejecutar la Query %s con prioridad %s - "
                     "Id asignado: %d. Nivel multiprocesamiento %d", archivo_query, prioridad, nueva_query->id, num_workers);
    
    log_debug(logger, "## Query ID %d en estado %s, esperando asignación de Worker", 
             nueva_query->id, obtener_estado_query(nueva_query));

    // TODO: Implementar algoritmo de planificación para seleccionar worker
    // Por ahora simulamos la asignación al worker 1
    //int worker_seleccionado = 1;
    
    // Asignar worker y cambiar estado a EXEC
    //if (asignar_worker_a_query(nueva_query, worker_seleccionado, logger) == 0) {
    //    log_debug(logger, "## Query ID %d pasa de READY a EXEC - Worker asignado: %d", 
    //             nueva_query->id, worker_seleccionado);
    //} else {
    //    log_error(logger, "Error al asignar worker a la query ID %d", nueva_query->id);
    //}

    // Probamos mandar el archivo de query y el contenido a Query Control
    char* contenido_query = "SELECT * FROM tabla WHERE campo = 'valor';"; // Simulamos el contenido
    char mensaje_envio[512];
    snprintf(mensaje_envio, sizeof(mensaje_envio), "{\"archivo\":\"%s\", \"contenido\":\"%s\"}",
             archivo_query, contenido_query);
    enviar_mensaje(cliente_fd, mensaje_envio, logger);

    // Log de test
    log_debug(logger, "## Enviando al Query Control el archivo %s con contenido: %s", archivo_query,
             contenido_query);


    // Probamos mandar el "END" para que finalice
    const char* mensaje_end = "END";
    enviar_mensaje(cliente_fd, mensaje_end, logger);
    log_debug(logger, "## Enviando al Query Control el mensaje de finalización: %s", mensaje_end);


    // Cerrar
    cerrar_socket(cliente_fd, logger);
    cerrar_socket(server_fd, logger);
    
    // Liberar memoria de la query
    destruir_query(nueva_query);
    
    config_destroy(config);
    log_destroy(logger);

    return EXIT_SUCCESS;
}
