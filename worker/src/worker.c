#include "worker.h"
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include <commons/log.h>
#include <commons/config.h>
#include <utils/conexiones.h>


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
void buscarPathDelQuery(t_log* logger,t_query_worker* queryWorker, char* pathDeLosQueries)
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


    cicloInstruccion(instrucciones, queryWorker,logger);
    //free(linea);
    //fclose(archivo);


    // PC EMPEZAMOS EN LA QUE CORRESPONDE [2]

    //CICLO INSTRUCCION(PC,LISTA DE INSTRUCCIONES)

}


//CICLO INSTRUCCION 
void cicloInstruccion(char** instrucciones,t_query_worker* queryWorker, t_log* logger){

    while(instrucciones){
        ejecutarInstruccion(logger,instrucciones[queryWorker->pc], queryWorker);
        queryWorker->pc++;

        // Verificar interrupciones después de cada instrucción

    }

}
// VA ITERANDO CADA INSTRUCCION  EN INTEPRTAR INSTRUCCION (INSTRUCCION)
// DEBE CHECKEAR SI HAY ALGUNA INTERRUPCION



//INTEPRTAR INSTRUCCION (INSTRUCCION)
void ejecutarInstruccion(t_log* logger, char* instruccion, int queryId, t_query_worker* queryWorker){

    log_info(logger, "## entre al worker.c2 %s",instruccion);
    //LOG OBLIGATORIO Instrucción realizada: “## Query <QUERY_ID>: - Instrucción realizada: <INSTRUCCIÓN>”


}