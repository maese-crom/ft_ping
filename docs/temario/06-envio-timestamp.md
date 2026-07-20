# Capítulo 6 — Envío del paquete y timestamp de salida

## Cómo mide el tiempo la referencia real (verificado en el código)

Comprobado directamente en `send_echo()` (`ping.c` de inetutils-2.0):

```c
int send_echo(PING * ping)
{
    struct timeval tv;
    gettimeofday(&tv, NULL);
    ping_set_data(ping, &tv, 0, sizeof(tv), USE_IPV6);   // al principio del payload
    ...
    rc = ping_xmit(ping);
}
```

- **`gettimeofday()`**, no `clock_gettime`/`CLOCK_MONOTONIC` — es lo que usa
  la referencia en absolutamente todos sus puntos de medición de tiempo.
- El timestamp **va embebido en el payload**, justo después de la cabecera
  ICMP (byte 8 en adelante de un buffer de 64) — no se guarda aparte en
  ninguna estructura de estado del programa.

En la recepción (`print_echo()`), leen ese mismo `struct timeval` de vuelta
desde el payload recibido y restan con la hora actual para el RTT — visto
también en el código real:

```c
struct timeval tv, tv1;
gettimeofday(&tv, NULL);
tp = (struct timeval *) icmp->icmp_data;
memcpy(&tv1, tp, sizeof(tv1));
tvsub(&tv, &tv1);
triptime = tv.tv_sec * 1000.0 + tv.tv_usec / 1000.0;   // RTT en milisegundos
```

## Por qué el timestamp NO va en `t_ping`

Es una diferencia importante frente a `dest_addr`/`sockfd` (que sí viven en
`t_ping`, porque son estado de toda la sesión). El timestamp es dato **por
paquete** — solo tiene sentido mientras ese paquete concreto viaja de ida y
vuelta. Va como variable local (`struct timeval tv;`) dentro de la función
que construye/manda el paquete, copiada directamente al buffer con
`memcpy(packet + 8, &tv, sizeof(tv));`.

**Ventaja de diseño**: como el Echo Reply normalmente copia el mismo
payload que se le mandó, el timestamp "viaja" con el paquete de ida y
vuelta — el programa no necesita mantener una tabla propia de "a qué hora
mandé el paquete N", el propio paquete lleva esa información consigo al
volver.

## `ft_icmphdr` no incluye el timestamp — y no debería

El struct de la cabecera (Cap. 5) modela únicamente los 8 bytes fijos del
protocolo (`type`, `code`, `checksum`, `un`). El timestamp es parte del
**payload**, que vive fuera de ese struct — en el buffer plano, a partir de
`packet + 8` (o `packet + sizeof(ft_icmphdr)`), sin ningún campo con nombre
que lo represente.

## La pregunta del millón: ¿un struct combinado (cabecera + timestamp)?

Se consideró la alternativa de definir un struct que englobara los dos:

```c
typedef struct s_icmp_packet
{
    ft_icmphdr      hdr;
    struct timeval  timestamp;
} t_icmp_packet;
```

**Por qué el orden de los miembros no es un detalle menor aquí**: en la
mayoría de structs de C, el orden de los campos solo afecta al tamaño total
(por el padding) — aquí, en cambio, el layout en memoria del struct **es
literalmente el paquete que sale por `sendto()`**. Poner `timestamp` antes
que `hdr` desplazaría la cabecera real más allá del byte 0, y cualquier
receptor interpretaría los bytes del timestamp como si fueran
`type`/`code` — un paquete deforme según el protocolo, no solo un detalle
de estilo.

**El problema adicional, incluso con el orden correcto**: el compilador
puede insertar bytes de relleno (padding) entre `hdr` y `timestamp` para
alinear este último a su tamaño natural (`struct timeval` suele pedir
alineación a 8 bytes). En este caso concreto no pasaría (`ft_icmphdr` mide
8 bytes exactos, ya alineado), pero es casualidad de estos tamaños
concretos — no algo que el struct garantice por diseño si cambiara algún
tamaño. La solución sería forzar `__attribute__((packed))` para eliminar
cualquier relleno, a costa de una capa extra de complejidad.

**Decisión final**: quedarse con el **buffer plano + offset manual**
(`packet + 8`) en vez del struct combinado — evita el problema del padding
por completo (no hay ningún struct combinado del que el compilador pueda
decidir nada), a cambio de perder el acceso por nombre (`pkt->timestamp`)
que sí daría el struct combinado. Para código que se serializa tal cual a
la red, esta es la opción más robusta y la que menos sorpresas esconde.

## Verificación de `build_packet()` con timestamp (sin necesitar root)

`build_packet()` no toca el socket — es pura manipulación de memoria, así
que se puede probar aislada sin privilegios, igual que `ft_checksum()`.
Verificado con datos reales:

```
autoverificación = 0x0000 (OK, con el timestamp ya incluido en el cálculo)
timestamp embebido: 1784410325.911769
hora actual (justo después): 1784410325.911782
```

Diferencia de ~13 microsegundos entre ambas medidas — coherente con el
tiempo real transcurrido entre construir el paquete y comprobar la hora
justo después, confirmando que `gettimeofday()` captura un instante válido
y no basura.

## `sendto()`: el envío en sí

```c
ssize_t sendto(int sockfd, const void *buf, size_t len, int flags,
               const struct sockaddr *dest_addr, socklen_t addrlen);
```

```c
ssize_t sent = sendto(config.sockfd, packet, 64, 0,
                       (struct sockaddr *)&config.dest_addr,
                       sizeof(config.dest_addr));
if (sent == -1)
    print_error(MISC_ERROR, "");
```

Mismo patrón de comprobación de error que el resto del proyecto
(`socket()`, `getaddrinfo()`): capturar el valor de retorno, comprobar
`-1`, tratar el fallo con `errno`/`strerror`. `print_error(MISC_ERROR, "")`
reutiliza el mismo camino que ya existía para el error de `socket()` — ese
`case` lee `errno` internamente, no necesita el parámetro `context`.

**Verificado end-to-end con `sudo` en terminal real** (no reproducible
desde el sandbox de pruebas, que no puede dar privilegios de forma
interactiva): `sendto()` devuelve `64` — los 64 bytes completos del
paquete (cabecera + payload con timestamp) se mandan correctamente por el
socket raw.

Nota de tipos, menor: `sendto()` devuelve `ssize_t`, no `int` — para
paquetes de este tamaño nunca se nota la diferencia en la práctica, pero
es el tipo correcto según la firma real de la función.

## Dónde vive `sendto()` por ahora

De momento, en `main()` directamente, para poder probar rápido. La
organización definitiva (¿función `send_packet()` aparte? ¿parte del
bucle principal?) se decide con más contexto en la tarea #9, una vez esté
claro qué forma toma el bucle de envío/recepción repetido — reorganizar
antes de tener esa forma clara sería adivinar a ciegas.
