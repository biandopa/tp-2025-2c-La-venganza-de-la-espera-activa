#ifndef AGING_H
#define AGING_H

#include <pthread.h>


// Variable global para el intervalo de aging en ms
extern int intervalo_aging_ms;

// Prototipo del hilo de aging
void* loop_aging(void* arg);

#endif
