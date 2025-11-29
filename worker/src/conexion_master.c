#include "../include/conexion_master.h"
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/time.h>
#include "../../utils/include/conexiones.h"
#include "../include/query_interpreter.h"
#include "../include/serializacion.h"

t_conexion_master* conectar_a_master(const char* ip_master, const char* puerto_master, const char* worker_id,
                                     t_log* logger)
{
    if (ip_master == NULL || puerto_master == NULL || worker_id == NULL || logger == NULL)
    {
        return NULL;
    }

    // Conectar al servidor Master
    const int master_fd = conectar_a_servidor((char*)ip_master, (char*)puerto_master, logger);
    if (master_fd == -1)
    {
        log_error(logger, "Error al conectar al Master - IP: %s, Puerto: %s", ip_master, puerto_master);
        return NULL;
    }

    // Crear estructura de conexión
    t_conexion_master* conexion = malloc(sizeof(t_conexion_master));
    if (conexion == NULL)
    {
        log_error(logger, "Error al asignar memoria para conexión con Master");
        cerrar_socket(master_fd, logger);
        return NULL;
    }

    conexion->master_fd = master_fd;
    strncpy(conexion->worker_id, worker_id, sizeof(conexion->worker_id) - 1);
    conexion->worker_id[sizeof(conexion->worker_id) - 1] = '\0';
    conexion->activa = 1;

    // Enviar tipo de cliente para que Master lo identifique
    if (enviar_tipo_cliente(master_fd, NEW_WORKER, logger) != 0)
    {
        log_error(logger, "Error al enviar tipo de cliente al Master");
        cerrar_socket(master_fd, logger);
        free(conexion);
        return NULL;
    }

    // Enviar ID del Worker al Master
    t_mensaje_worker_id worker_id_msg = {0};
    strncpy(worker_id_msg.worker_id, worker_id, sizeof(worker_id_msg.worker_id) - 1);
    worker_id_msg.worker_id[sizeof(worker_id_msg.worker_id) - 1] = '\0';

    // Serializar mensaje
    t_buffer* buffer = serializar_mensaje_worker_id(&worker_id_msg);
    if (buffer == NULL)
    {
        log_error(logger, "Error al serializar worker_id para Master");
        cerrar_socket(master_fd, logger);
        free(conexion);
        return NULL;
    }

    // Enviar buffer
    if (enviar_buffer(master_fd, buffer, logger) != 0)
    {
        log_error(logger, "Error al enviar ID del Worker al Master");
        buffer_destroy(buffer);
        cerrar_socket(master_fd, logger);
        free(conexion);
        return NULL;
    }

    buffer_destroy(buffer);
    log_debug(logger, "Worker %s conectado exitosamente a Master", worker_id);
    return conexion;
}

void cerrar_conexion_master(t_conexion_master* conexion, t_log* logger)
{
    if (conexion == NULL)
    {
        return;
    }

    if (conexion->activa)
    {
        cerrar_socket(conexion->master_fd, logger);
        conexion->activa = 0;
        log_debug(logger, "Conexión con Master cerrada para Worker %s", conexion->worker_id);
    }

    free(conexion);
}

int recibir_mensaje_de_master(const int socket_fd, t_mensaje_de_master* mensaje, t_log* logger)
{
    if (mensaje == NULL || logger == NULL)
    {
        return -1;
    }

    // Recibir buffer
    t_buffer* buffer = recibir_buffer(socket_fd, logger);
    if (buffer == NULL)
    {
        return -1;
    }

    // Deserializar mensaje
    t_mensaje_de_master* msg = deserializar_mensaje_de_master(buffer);
    buffer_destroy(buffer);

    if (msg == NULL)
    {
        log_error(logger, "Error al deserializar mensaje de master");
        return -1;
    }

    // Copiar al mensaje destino
    memcpy(mensaje, msg, sizeof(t_mensaje_de_master));
    free(msg);

    return 0;
}

int enviar_resultado_a_master(t_conexion_master* conexion, t_mensaje_resultado_worker* resultado, t_log* logger)
{
    if (conexion == NULL || resultado == NULL || logger == NULL)
    {
        return -1;
    }

    if (!conexion->activa)
    {
        log_error(logger, "Conexión con Master no está activa");
        return -1;
    }

    // Serializar mensaje de resultado
    t_buffer* buffer = serializar_resultado_worker(resultado);
    if (buffer == NULL)
    {
        log_error(logger, "Error al serializar resultado para Master");
        return -1;
    }

    // Enviar buffer
    const int resultado_envio = enviar_buffer(conexion->master_fd, buffer, logger);
    buffer_destroy(buffer);

    if (resultado_envio != 0)
    {
        log_error(logger, "Error al enviar resultado al Master");
        return -1;
    }

    log_debug(logger, "Resultado de Query %d enviado al Master - Estado: %s", resultado->query_id, resultado->estado);
    return 0;
}

// Thread que escucha mensajes de desalojo del Master durante la ejecución
// Usa select() SIN timeout - se bloquea hasta que haya actividad en el socket
// Esto NO es espera activa: el thread se suspende completamente
void* listener_desalojos_master(void* arg)
{
    t_listener_args* args = arg;
    t_conexion_master* conexion = args->conexion;
    t_query_worker* query = args->query_actual;
    t_log* logger = args->logger;
    t_worker_estado* estado = args->estado;

    // Monitorear el socket del Master con select() sin timeout
    fd_set readfds;
    char buffer[1];

    while (1)
    {
        // Configurar el conjunto de descriptores
        FD_ZERO(&readfds);
        FD_SET(conexion->master_fd, &readfds);

        // Select SIN timeout - se bloquea hasta que haya actividad en el socket
        // Esto NO es espera activa: el thread se suspende completamente
        int resultado = select(conexion->master_fd + 1, &readfds, NULL, NULL, NULL);

        if (resultado < 0)
        {
            // Error en select (puede ser EINTR si se interrumpió por señal)
            if (errno == EINTR)
            {
                continue; // Señal recibida, reintentar
            }
            log_error(logger, "Error en select() del listener: %s", strerror(errno));
            break;
        }

        if (resultado > 0 && FD_ISSET(conexion->master_fd, &readfds))
        {
            // Hay actividad en el socket - verificar qué es
            // Usar recv con MSG_PEEK para no consumir datos si no es lo que esperamos
            const ssize_t bytes = recv(conexion->master_fd, buffer, 1, MSG_PEEK | MSG_DONTWAIT);

            if (bytes == 0)
            {
                // Conexión cerrada por el Master (desconexión)
                log_warning(logger, "Master cerró la conexión durante ejecución de Query %d", query->pid);

                // Marcar query como interrumpida
                pthread_mutex_lock(&query->mutex_interrupcion);
                query->interrumpida = 1;
                pthread_mutex_unlock(&query->mutex_interrupcion);
                break;
            }

            if (bytes < 0)
            {
                // Error al leer
                if (errno != EAGAIN && errno != EWOULDBLOCK)
                {
                    log_error(logger, "Error al leer socket: %s", strerror(errno));
                    break;
                }

                continue;
            }

            // Hay datos para leer - recibir el mensaje completo
            t_mensaje_de_master mensaje;
            if (recibir_mensaje_de_master(conexion->master_fd, &mensaje, logger) != 0)
            {
                log_error(logger, "Error al recibir mensaje del Master");
                break;
            }

            // Verificar si es desalojo
            if (mensaje.es_desalojo == 1)
            {
                // Ejecutar FLUSH implícito para TODOS los File:Tag modificados
                log_debug(logger, "## Query %d: Ejecutando FLUSH implícito antes de desalojo", query->pid);
                if (flush_todos_archivos_modificados(estado, query->pid) != 0)
                {
                    log_warning(logger, "## Query %d: Errores al ejecutar FLUSH implícito durante desalojo",
                                query->pid);
                }

                // Marcar query como interrumpida
                pthread_mutex_lock(&query->mutex_interrupcion);
                query->interrumpida = 1;
                pthread_mutex_unlock(&query->mutex_interrupcion);

                // Enviar respuesta inmediata con el PC actual
                t_mensaje_resultado_worker respuesta_desalojo = {
                    .query_id = query->pid,
                    .pc = query->pc
                };
                strncpy(respuesta_desalojo.estado, "DESALOJADO", sizeof(respuesta_desalojo.estado) - 1);
                snprintf(respuesta_desalojo.resultado, sizeof(respuesta_desalojo.resultado), "%d", query->pc);

                if (enviar_resultado_a_master(conexion, &respuesta_desalojo, logger) != 0)
                {
                    log_error(logger, "Error al enviar respuesta de desalojo al Master");
                }

                break;
            }

            // Si no es desalojo, se trata de una nueva asignación de Query.
            // Guardamos el mensaje para que lo procese el hilo principal y terminamos el listener.
            estado->mensaje_pendiente = mensaje;
            estado->hay_mensaje_pendiente = 1;

            log_debug(logger, "Mensaje de asignación recibido por listener; se delega al hilo principal");
            break;
        }
    }

    log_debug(logger, "Thread listener finalizado para Query %d", query->pid);
    free(args);
    return NULL;
}
