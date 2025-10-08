#include "worker.h"
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include <commons/log.h>
#include <commons/config.h>
#include <utils/conexiones.h>
#include "memoria.h"


t_query_worker* crear_query_worker(int pid, int pc, char* archivo_query) {
    t_query_worker* nueva_query = malloc(sizeof(t_query_worker));
    if (nueva_query == NULL) {
        return NULL;
    }
    
    // Asignar pid
    nueva_query->pid = pid;
    //malloc(strlen(pid) + 1);
   // strcpy(nueva_query->pid, pid);
    
    // Asignar archivo de query
    nueva_query->archivo_query = malloc(strlen(archivo_query) + 1);
    strcpy(nueva_query->archivo_query, archivo_query);
    
    // Asignar prioridad
    nueva_query->pc = pc;
    // malloc(strlen(pc) + 1);
    //strcpy(nueva_query->pc, pc);
        
    return nueva_query;
}

/*Para esto, el Worker tendrá un path indicado en el archivo de configuración donde se encontrarán todas las Queries. 
Al recibir del Master la solicitud de ejecutar una nueva Query, deberá buscar el archivo en este Path para parsearlo a partir del PC indicado. 
De ahí en más, se deberán ejecutar una por una las instrucciones, respetando el retardo configurado.*/


//Basicamente busca el pathDelQuery y lo deja disponibilizado para usar
//Inicia el ciclo de instruccion
void buscarPathDelQuery(t_log* logger,int storage_fd,t_query_worker* queryWorker, char* pathDeLosQueries)
{
    log_info(logger, "## entre al worker.c");

    log_info(logger, "## entre al worker.c2 %s  string2  %s",queryWorker->archivo_query, pathDeLosQueries);

    char* pathCompleto = malloc(strlen(queryWorker->archivo_query) + strlen(pathDeLosQueries) + 1);

    strcpy(pathCompleto, pathDeLosQueries);  
    strcat(pathCompleto, "/");
    strcat(pathCompleto, queryWorker->archivo_query);

    log_info(logger, "## entre al worker.c2 %s  ",pathCompleto);

    FILE* archivo = fopen("/home/utnso/tp-2025-2c-La-venganza-de-la-espera-activa/utils/queries/query1.txt" , "r");
    if (!archivo) {
        perror("Error abriendo el archivo");
        exit(EXIT_FAILURE);
    }

    char** instrucciones = NULL;
    char* linea = NULL;
    size_t len = 0;
    ssize_t read;
    int cantidad = 0;

    while ((read = getline(&linea, &len, archivo)) != -1) {
        instrucciones = realloc(instrucciones, (cantidad + 1) * sizeof(char*));
        if (!instrucciones) {
            perror("realloc fallo");
            exit(EXIT_FAILURE);
        }

        instrucciones[cantidad] = strdup(linea);
        cantidad++;
    }


    log_info(logger, "## entre al worker.c2 %s",instrucciones[0]);
    log_info(logger, "## entre al worker.c2 %s",instrucciones[5]);


    cicloInstruccion(instrucciones,storage_fd, queryWorker,logger);
    //free(linea);
    //fclose(archivo);


    // PC EMPEZAMOS EN LA QUE CORRESPONDE [2]

    //CICLO INSTRUCCION(PC,LISTA DE INSTRUCCIONES)

}


//CICLO INSTRUCCION 
void cicloInstruccion(char** instrucciones,int storage_fd,t_query_worker* queryWorker, t_log* logger){

    while(instrucciones){
        ejecutarInstruccion(logger,storage_fd,instrucciones[queryWorker->pc], queryWorker);
        queryWorker->pc++;

        // Verificar interrupciones después de cada instrucción

    }

}
// VA ITERANDO CADA INSTRUCCION  EN INTEPRTAR INSTRUCCION (INSTRUCCION)
// DEBE CHECKEAR SI HAY ALGUNA INTERRUPCION



//INTEPRTAR INSTRUCCION (INSTRUCCION)
void ejecutarInstruccion(t_log* logger,int storage_fd, char* instruccion, t_query_worker* queryWorker) {
    
    log_info(logger, "## entre al worker.c2 %s",instruccion);

    char comando[32];
    sscanf(instruccion, "%31s", comando);

    if (strcmp(comando, "TAG") == 0) {
        //Formato: TAG <NOMBRE_FILE_ORIGEN>:<TAG_ORIGEN> <NOMBRE_FILE_DESTINO>:<TAG_DESTINO>

        char nombre_origen[64], tag_origen[64];
        char nombre_destino[64], tag_destino[64];
        sscanf(instruccion, "TAG %63[^:]:%63s %63[^:]:%63s", 
            nombre_origen, tag_origen, nombre_destino, tag_destino);

        enviar_tag(storage_fd, nombre_origen, tag_origen, nombre_destino, tag_destino, logger);
    } else if (strcmp(comando, "COMMIT") == 0) {
        //Formato: COMMIT <NOMBRE_FILE>:<TAG>
        char nombre[64], tag[64];
        sscanf(instruccion, "COMMIT %63[^:]:%63s", nombre, tag);

        // Primero hacer flush
        ejecutar_flush(storage_fd, nombre, tag, logger);

        enviar_commit(storage_fd, nombre, tag, logger);
    } else if (strcmp(comando, "FLUSH") == 0) {
        //Formato: FLUSH <NOMBRE_FILE>:<TAG>
        char nombre[64], tag[64];
        sscanf(instruccion, "FLUSH %63[^:]:%63s", nombre, tag);

        ejecutar_flush(storage_fd, nombre, tag, logger);
    } else if (strcmp(comando, "DELETE") == 0) {
        //Formato: DELETE <NOMBRE_FILE>:<TAG>
       char nombre[64], tag[64];
        sscanf(instruccion, "DELETE %63[^:]:%63s", nombre, tag);

       enviar_delete(storage_fd, nombre, tag, logger);
    } else if (strcmp(comando, "END") == 0) {
        //Formato: END
        log_debug(logger, "## Query %d ha finalizado.", queryWorker->pid);

    } else if (strcmp(instruccion, "CREATE") == 0) {

    } else if (strcmp(instruccion, "TRUNCATE") == 0) {
        printf("Mostrando ayuda...\n");

    } else if (strcmp(instruccion, "WRITE") == 0) {
        printf("Opción no reconocida.\n");
    } else if (strcmp(instruccion, "READ") == 0) {
        printf("Opción no reconocida.\n");
    }else {
        log_debug(logger, "Instrucción no reconocida: %s", instruccion);
    }

    //LOG OBLIGATORIO Instrucción realizada: “## Query <QUERY_ID>: - Instrucción realizada: <INSTRUCCIÓN>”
    log_info(logger, "## Query %d: - Instrucción realizada: %s", queryWorker->pid, instruccion);

}

void enviar_tag(int storage_fd,
                          const char* nombre_origen, const char* tag_origen,
                          const char* nombre_destino, const char* tag_destino, t_log* logger) {
    char mensaje[256];
    snprintf(mensaje, sizeof(mensaje), "TAG %s:%s %s:%s", nombre_origen, tag_origen, nombre_destino, tag_destino);
    enviar_mensaje(storage_fd, mensaje, logger);
}

void enviar_commit(int storage_fd,
                             const char* nombre, const char* tag, t_log* logger) {
    char mensaje[128];
    snprintf(mensaje, sizeof(mensaje), "COMMIT %s:%s", nombre, tag);
    enviar_mensaje(storage_fd, mensaje, logger);
}

void enviar_delete(int storage_fd,
                             const char* nombre, const char* tag, t_log* logger) {
    char mensaje[128];
    snprintf(mensaje, sizeof(mensaje), "DELETE %s:%s", nombre, tag);
    enviar_mensaje(storage_fd, mensaje, logger);
}