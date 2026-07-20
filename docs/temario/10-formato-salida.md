# Capítulo 10 — Formato de salida por paquete

## Formato exacto, sacado del código real de inetutils-2.0

Verificado directamente en `ping_echo.c`, no de memoria ni del `ping` de
macOS (que es BSD, formato distinto):

```c
// Cabecera inicial, una sola vez:
printf("PING %s (%s): %zu data bytes", hostname, ip, data_length);
printf("\n");

// Por cada respuesta válida:
printf("%d bytes from %s: icmp_seq=%u", datalen, ip, seq);
printf(" ttl=%d", ttl);
if (timing)
    printf(" time=%.3f ms", triptime);
printf("\n");
```

## `inet_ntoa()`: buffer estático compartido

`char *inet_ntoa(struct in_addr in)` no reserva memoria dinámica (nada que
liberar con `free()`), pero devuelve un puntero a un **buffer estático
compartido** por todas las llamadas del programa — cada llamada nueva
**sobreescribe** el resultado de la anterior. Guardar el puntero crudo en
algo que tenga que sobrevivir más allá del uso inmediato (como
`config->resolved_ip`, usado durante toda la sesión) es frágil: funciona
mientras no se vuelva a llamar a `inet_ntoa()` en ningún otro sitio del
programa, pero se rompe silenciosamente (sin crash, solo mostrando la IP
equivocada) en cuanto se añada otra llamada — algo bastante probable en la
tarea #13 (`-v`, mostrar la IP de origen de un mensaje de error). Protección
barata: `strdup()` justo tras la llamada, para tener una copia propia
independiente del buffer compartido. **Decisión tomada**: se pospuso el
`strdup()` a propósito hasta llegar a la tarea #13, cuando se sepa con
certeza si hace falta otra llamada a `inet_ntoa()` — es una decisión
consciente, no un olvido.

## `datalen`: por qué no es simplemente el tamaño fijo del paquete

Se consideró primero un atajo — hardcodear `64` directamente, ya que los
paquetes propios son siempre de ese tamaño. Objeción válida planteada: esa
suposición **no se sostiene en general**, aunque en este caso concreto
(dentro de la rama `VALID_REPLY`) no chocara con el ejemplo de 56 bytes de
`nintendo.es` (eso era un mensaje de error, con su propio formato de
impresión totalmente distinto, tarea #13 — no pasa por esta línea).

**El cálculo correcto, tal como hace la referencia**: `datalen = bytes
recibidos - longitud de la cabecera IP de la respuesta`. Bug real cazado
con datos de una ejecución real: sin restar `ip_header_len`, la línea
mostraba `84 bytes from...` en vez de `64 bytes from...` — el `recv_bytes`
real (incluyendo la cabecera IP, ~20 bytes) se estaba imprimiendo tal
cual, sin descontar esa cabecera. Con la resta añadida
(`datalen = recv_bytes - ip_header_len`), coincide exactamente con el
comportamiento real de `ping`.

## Diferencia con el tamaño del *payload* que se anuncia en la cabecera inicial

Dos números que "suenan parecido" pero miden cosas distintas:
- **Cabecera inicial** (`"N data bytes"`): el tamaño del **payload que se
  va a mandar**, `56` — un valor de configuración, decidido de antemano
  por el propio programa (no depende de lo que llegue por la red).
- **Línea por paquete** (`"N bytes from..."`): el tamaño del **mensaje
  ICMP recibido** (cabecera ICMP + payload, sin la IP), `64` — un valor
  medido dinámicamente a partir de lo que de verdad llegó en la respuesta.

Confundir los dos fue precisamente el primer error: usar `sent` (bytes
mandados por `sendto()`, que incluye la cabecera ICMP de 8 bytes) donde
tocaba el tamaño puro del payload.

## `PAYLOAD_LEN`: constante en vez de número mágico repetido

```c
#define PAYLOAD_LEN 56
```

Decisión de alcance parcial, a propósito: se introdujo la constante para
la cabecera inicial (`print_header()`), pero se dejó el `64` literal sin
tocar en `build_packet()`/`send_packet()` por ahora — con el compromiso de
revisarlo cuando llegue el bonus `-s` (que es exactamente donde este
número deja de ser fijo y pasa a depender de lo que pida el usuario). No
es dejar el trabajo a medias por descuido: es no resolver un problema que
todavía no existe (YAGNI) mientras se documenta la intención de volver a
por ello.

## `sleep(1)` añadido y quitado de `print_header()`

Se detectó (preguntando, no asumiendo) un `sleep(1)` añadido dentro de
`print_header()`, sin relación con lo que se estaba trabajando — retrasaba
un segundo el envío del primer paquete tras imprimir la cabecera, algo que
el `ping` real no hace (manda el primero inmediatamente). Resultó ser un
resto de alguna prueba, no intencionado — se quitó.

## Verificado con tráfico real, dos veces

Antes del arreglo de `datalen`: `"84 bytes from 172.217.171.46:
icmp_seq=1 ttl=118 time=55.685 ms"` — número incorrecto, confirmado con
una ejecución real contra `google.com`.

Después del arreglo: `"64 bytes from 172.217.171.46: icmp_seq=1 ttl=118
time=80.741 ms"` — coincide exactamente con el formato de la referencia,
confirmado de nuevo con tráfico real.
