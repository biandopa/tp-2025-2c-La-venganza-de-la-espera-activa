#ifndef ERROR_CODES_H_
#define ERROR_CODES_H_

// Códigos de error para aceptar_conexion()
#define ACCEPT_ERROR_UNKNOWN          -1
#define ACCEPT_ERROR_NO_PENDING       -2
#define ACCEPT_ERROR_CONN_ABORTED     -3
#define ACCEPT_ERROR_INTERRUPTED      -4
#define ACCEPT_ERROR_TOO_MANY_FILES   -5
#define ACCEPT_ERROR_SYSTEM_FILES     -6
#define ACCEPT_ERROR_NOT_SOCKET       -7
#define ACCEPT_ERROR_WRONG_TYPE       -8
#define ACCEPT_ERROR_SOCKET_CLOSED    -9

// Códigos de error para recibir_mensaje_mejorado()
#define RECV_ERROR_GENERAL            -1
#define RECV_ERROR_CONN_CLOSED        -2

#endif /* ERROR_CODES_H_ */
