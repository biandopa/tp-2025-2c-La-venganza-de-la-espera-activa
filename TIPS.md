# TP Tips
Este documento contiene una serie de tips y recomendaciones para el desarrollo del TP de Sistemas Operativos de la UTN FRBA.

## Ejecución de módulos
Para ejecutar el trabajo práctico de forma correcta, es necesario iniciar los módulos en el orden adecuado y con la configuración correcta. 
A continuación, se detalla el orden de ejecución recomendado:

1. Compilar con el comando `make` en cada módulo.
2. Iniciar el módulo de **Master** pasándole por parámetro el nombre del archivo de configuración:
   ```bash
   cd master
   ./bin/master cliente.config
   ```
3. Iniciar el módulo de **Query Control** pasándole por parámetro el nombre del archivo de configuración, 
el nombre del archivo de queries a ejecutar y la prioridad:
   ```bash
    cd query_control
    ./bin/query_control cliente.config queries.txt 1
    ```
4. 
   