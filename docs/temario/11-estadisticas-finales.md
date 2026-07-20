# Capítulo 11 — Estadísticas finales (resumen al terminar)

## Corrección a una guía anterior: las estadísticas NO necesitan vivir en `t_ping` por culpa de `SIGINT`

En el Cap. 9 se dijo que las estadísticas necesitarían más alcance que una
variable local porque el manejador de `SIGINT` tendría que leerlas. Con el
diseño finalmente implementado (`sigcatch()` solo pone `g_running = 0`, sin
imprimir nada él mismo — es `main()` quien imprime el resumen **después**
de que el `while` termine), eso deja de ser necesario: el manejador nunca
toca las estadísticas directamente, así que técnicamente podrían ser
variables locales de `main()`. Se decidió agruparlas en su propio struct
(`t_stats`, embebido dentro de `t_ping`) por organización, no por
necesidad — decisión válida, pero corrigiendo el motivo original.

## Qué mide cada estadística de la línea final

```
round-trip min/avg/max/stddev = 13.719/17.264/26.502/4.291 ms
```

- `min`/`avg`/`max`: el RTT más rápido, la media, y el más lento de toda
  la sesión.
- `stddev` (`mdev` en la nomenclatura de `inetutils`): **cuánto varían**
  los RTT entre sí, no su valor — un `stddev` pequeño indica conexión
  estable (todos los pings tardan parecido); uno grande indica altibajos
  (justo lo que se observó en pruebas reales anteriores, con RTT saltando
  entre 21ms y 300ms en la misma sesión).

## Por qué hace falta `rtt_sum_sq` (suma de cuadrados) y no solo `rtt_sum`

La fórmula intuitiva de la desviación estándar exige conocer la media
primero, y luego volver a repasar cada valor individual para calcular su
diferencia con la media — lo que obligaría a guardar el historial completo
de RTT, algo que no encaja con un programa que recibe valores uno a uno,
indefinidamente. Existe una fórmula matemáticamente equivalente que solo
necesita **dos totales acumulados**, sin guardar el historial:

```
varianza = (suma_de_cuadrados / n) - (media)²
stddev = raíz_cuadrada(varianza)
```

De ahí que `t_stats` lleve `rtt_sum` (para la media) **y** `rtt_sum_sq`
(para la varianza) como acumulados independientes, actualizados paquete a
paquete.

## Struct final

```c
typedef struct s_stats
{
    int    rcv_packets;
    double rtt_sum;
    double rtt_sum_sq;
    double rtt_min;
    double rtt_max;
} t_stats;
```

`rtt_min` se inicializa a un valor "infinito" de partida (`999999.0`) en
`setup()`, para que la primera respuesta real, sea cual sea su RTT, lo
sustituya sin falta. No hace falta un contador de "transmitidos" en el
struct — ese dato ya es derivable de `sequence - 1` (visto en el Cap. 9),
evitando duplicar información que ya existe en otro sitio.

## Formato exacto de la línea de recuento, verificado en el código real

```c
printf ("--- %s ping statistics ---\n", ping->ping_hostname);
printf ("%zu packets transmitted, ", ping->ping_num_xmit);
printf ("%zu packets received, ", ping->ping_num_recv);
if (ping->ping_num_xmit)
    printf ("%d%% packet loss",
        (int) (((ping->ping_num_xmit - ping->ping_num_recv) * 100) / ping->ping_num_xmit));
printf ("\n");
```

Dos detalles verificados directamente en `ping.c` que no eran obvios a
simple vista:
- **El porcentaje es un entero (`%d%%`), sin decimales** — distinto del
  `ping` de macOS/BSD usado como comparación inicial, que sí muestra un
  decimal (`"0.0%"`). El subject pide fidelidad a `inetutils`, no a BSD,
  así que el formato correcto es sin decimales.
- **División entera que trunca, no redondea** — `(7-6)*100/7` dan `14`,
  no `14.3` ni un `14` "redondeado", por construcción de la división
  entera en C.
- El `if (ping->ping_num_xmit)` evita dividir entre cero si `SIGINT`
  llegara antes de mandar ningún paquete.

## Bugs reales encontrados y corregidos

1. **`avg` calculado con `rtt_max` en vez de `rtt_sum`** — típico despiste
   de copiar-pegar (se usó `rtt_max` dos veces, una correcta para `max` y
   otra donde tocaba `rtt_sum`).
2. **`%3f` en vez de `%.3f`** — sin el punto, `%3f` significa "ancho
   mínimo de 3 caracteres" (con 6 decimales por defecto), no "3
   decimales". Habría dado `63.765000` en vez de `63.765`.
3. **`float stddev = ;`** — error de sintaxis, faltaba la fórmula entera
   (no compilaba).
4. **`<math.h>` sin enlazar con `-lm`**: `sqrt()` compilaba y enlazaba
   bien en macOS (donde las funciones matemáticas van incluidas en
   `libSystem`), pero en Linux/glibc (la VM Debian) enlazar sin `-lm`
   explícito habría dado "undefined reference to `sqrt`" — un fallo que
   no se habría visto hasta compilar en el entorno real de corrección.
   Añadido a la regla de enlace del Makefile.
5. **Off-by-one real en "packets transmitted"**: `print_stats(&config,
   sequence)` en vez de `print_stats(&config, sequence - 1)`. Como el
   bucle hace `sequence++` incondicionalmente antes de volver a comprobar
   `g_running`, al salir del bucle `sequence` ya vale uno más de lo que
   se llegó a mandar de verdad — mismo principio que "transmitidos =
   `sequence - 1`" visto en el Cap. 9, esta vez olvidado en el sitio
   donde se usa. Confirmado con una ejecución real: 5 líneas de respuesta
   mostradas, pero el resumen decía "6 packets transmitted" antes del
   arreglo; "8 transmitted, 8 received" cuadrando exacto con 8 líneas
   mostradas, después.
6. **Error tipográfico sistemático**: "recieve"/"recieval" en vez de
   "receive"/"receival" (la clásica trampa de "i before e except after
   c") — corregido en todos los sitios donde aparecía, incluyendo el
   texto impreso `"packets received"` (obligatorio, es texto visible al
   usuario) y los nombres de función internos (`receive_packet`,
   `receival_loop` — cosméticos, no afectaban al funcionamiento, pero se
   limpiaron también por consistencia).

## Verificado con tráfico real, antes y después del arreglo del off-by-one

Antes: 5 líneas de respuesta válida mostradas, resumen decía `"6 packets
transmitted, 5 packets received"` — desajuste de 1.

Después: 8 líneas de respuesta válida mostradas, resumen decía `"8
packets transmitted, 8 packets received, 0% packet loss"` — coincide
exacto.
