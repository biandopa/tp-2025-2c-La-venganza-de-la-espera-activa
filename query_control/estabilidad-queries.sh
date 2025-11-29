#!/usr/bin/env bash

set -euo pipefail

# Script para lanzar 25 instancias de cada Query de Aging (AGING_1..AGING_4)
# Cada instancia se ejecuta con prioridad 20: ./bin/query_control cliente.config <QUERY> 20

DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$DIR" || exit 1

QUERIES=(AGING_1 AGING_2 AGING_3 AGING_4)
PRIORITY=20
INSTANCES=25

# Directorio para logs de salida de cada instancia
LOG_DIR="$DIR/logs"
mkdir -p "$LOG_DIR"

pids=()
for q in "${QUERIES[@]}"; do
  for i in $(seq 1 $INSTANCES); do
    printf '[%s] Lanzando %s instancia %d\n' "$(date +"%Y-%m-%d %H:%M:%S")" "$q" "$i"
    # Ejecutar en background, redirigir salida a un log por instancia y guardar el PID
    "./bin/query_control" cliente.config "$q" "$PRIORITY" >"$LOG_DIR/${q}_${i}.log" 2>&1 &
    pids+=("$!")
    # Pequeña espera para no saturar el sistema al lanzar muchos procesos al mismo tiempo
    sleep 0.05
  done
done

printf 'Lanzados %d procesos. Esperando finalización...\n' "${#pids[@]}"

# Esperar a que terminen todos los procesos
for pid in "${pids[@]}"; do
  if wait "$pid"; then
    printf 'Proceso %s finalizó correctamente\n' "$pid"
  else
    printf 'Proceso %s terminó con error\n' "$pid"
  fi
done

printf 'Todos los procesos finalizados.\n'
