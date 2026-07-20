# Capítulo 12 — Manejo robusto de errores (sin crashes)

## Enfoque: auditoría, no código nuevo

La mayoría del manejo de errores ya se había ido cubriendo sobre la marcha
en tareas anteriores (comprobaciones de `errno` tras cada llamada al
sistema, guardas contra división entera por cero, el caso `EINTR`...). Esta
tarea consistió en un **repaso sistemático de todo el código ya escrito**,
archivo por archivo, buscando específicamente:
- Llamadas que puedan fallar sin comprobar su valor de retorno.
- Riesgo de desbordamiento de buffer.
- Casos límite no cubiertos (paquetes vacíos, cero respuestas recibidas).

## El hallazgo real: división entre cero en las estadísticas finales

```c
float avg = config->stats.rtt_sum / config->stats.rcv_packets;
float stddev = sqrt((config->stats.rtt_sum_sq / config->stats.rcv_packets) - (avg * avg));
```

Si se pulsa `Ctrl+C` **antes de recibir ninguna respuesta válida** (host
caído, o simplemente cortando muy rápido), `rcv_packets` vale `0`.

**Matiz importante sobre por qué esto no es técnicamente un "crash"**: en
C, dividir un `float`/`double` entre cero **no genera un fallo** (a
diferencia de la división **entera**, que sí causaría un crash real,
`SIGFPE`) — el resultado es `nan`/`inf`, valores "no es un número" bien
definidos por el estándar IEEE 754. Así que, en sentido estricto, no viola
la regla del subject de "nunca crashees" — pero el resultado visible sí es
basura:

```
round-trip min/avg/max/stddev = 999999.000/nan/0.000/nan ms
```

(el `999999.000` es además el centinela de `rtt_min` sin sustituir nunca,
por la misma razón: no llegó ninguna respuesta real que lo actualizara).

Confirmado con dos ejecuciones reales: con 1 respuesta válida, la línea
sale bien; con 0 respuestas (pingueando un host que no contesta,
cortando con `Ctrl+C` antes de la primera respuesta), sale el `nan` +
centinela exactamente como se predijo.

**Arreglo**: salida anticipada si no hubo ninguna respuesta válida, antes
de calcular nada:

```c
if (config->stats.rcv_packets == 0)
    return;
// ... resto del cálculo y el printf del round-trip
```

Con esto, si no hubo respuestas, la línea de `round-trip` simplemente no
se imprime — ni `nan`, ni el centinela asomando. Verificado de nuevo con
tráfico real (`nintendo.com`, sin respuesta, varios `Ctrl+C` seguidos):
solo aparecen las dos primeras líneas del resumen, sin la tercera.

## Otras dos notas de la auditoría, de prioridad baja

- **`gettimeofday()` sin comprobar su valor de retorno** (en
  `build_packet()` y `get_rtt_from_packet()`) — puede fallar en teoría,
  pero es extremadamente improbable en un sistema normal. Anotado, no
  urgente.
- **`send_packet()` siempre devuelve `1`**, incluso en el camino de éxito
  genuino — no es un bug real (si `sendto()` falla, `print_error()` ya
  hace `exit()` antes de llegar a ese `return`), pero el valor de retorno
  no lo usa nadie actualmente — código muerto sin impacto.

## Por qué el resto del código ya estaba a salvo (verificado, no asumido)

- **Los offsets de `validate_packet()` nunca pueden salirse del buffer**,
  incluso con una cabecera IP corrupta/maliciosa: `ihl` son 4 bits (máximo
  `15`), así que el offset máximo posible (`ihl*4 + 8 + ihl*4`) sigue muy
  por debajo de los 1024 bytes reservados — ya razonado y confirmado en
  capítulos anteriores.
- **Múltiples `SIGINT` seguidos no causan problema**: tras el primero,
  `g_running` pasa a `0` y el programa ya está en camino de salir — el
  resto de señales recibidas mientras tanto no tienen ningún efecto
  observable. Confirmado con una prueba real pulsando `Ctrl+C` siete veces
  seguidas.
