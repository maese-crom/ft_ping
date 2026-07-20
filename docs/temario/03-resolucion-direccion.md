# Capítulo 3 — Resolución de dirección (IPv4/hostname)

## `getaddrinfo()`: una sola función para IP literal y hostname

```c
int getaddrinfo(const char *node, const char *service,
                 const struct addrinfo *hints, struct addrinfo **res);
```

- `node` → el string del usuario (IP o hostname).
- `service` → `NULL` para ICMP (no tiene puertos).
- `hints` → cómo filtrar el resultado.
- `res` → puntero a puntero: devuelve una **lista enlazada** de resultados
  posibles; para un host + IPv4 forzado, basta con el primer nodo.

Comprobado en el código real de inetutils-2.0 (`libping.c`), en el camino
moderno (sistemas con `getaddrinfo` disponible, que es el caso de
Linux/Debian):

```c
struct addrinfo hints;
memset(&hints, 0, sizeof(hints));
hints.ai_family = AF_INET;      // fuerza IPv4, descarta IPv6
hints.ai_flags = AI_CANONNAME;  // opcional: nombre canónico resuelto
rc = getaddrinfo(host, NULL, &hints, &res);
```

Una sola llamada resuelve los dos casos: si `node` ya es una IP válida,
`getaddrinfo` la reconoce y la convierte sin tocar la red; si es un
hostname, hace la resolución real. Con `ai_family = AF_INET` se descarta
cualquier resultado IPv6 (el subject solo pide manejar IPv4 simple).

En sistemas *sin* `getaddrinfo` (rama antigua de compatibilidad, no
relevante para Debian moderno), inetutils cae a `inet_aton()` +
`gethostbyname()` como alternativa.

## Cómo extraer la IP del resultado

`res->ai_addr` es un `struct sockaddr *` genérico (puede ser IPv4 o IPv6).
Con `ai_family = AF_INET` forzado, se sabe que en realidad apunta a un
`struct sockaddr_in` completo, y `res->ai_addrlen` vale exactamente
`sizeof(struct sockaddr_in)`.

## Dónde guardar la dirección resuelta: `struct sockaddr_in` completo

Decisión de diseño: guardar en el struct de config un `struct sockaddr_in
dest_addr` **completo** (no solo la IP pelada), porque `sendto()` (tarea #6)
pide directamente ese tipo — `sendto(fd, buf, len, flags, (struct sockaddr *)&dest_addr, sizeof(dest_addr))`.
Guardarlo ya en ese formato evita reconstruirlo más adelante.

```c
memcpy(&config->dest_addr, res->ai_addr, res->ai_addrlen);
freeaddrinfo(res);
```

- `&config->dest_addr` necesita el `&` (es un struct por valor, no puntero).
- `res->ai_addr` **ya** es un puntero, no hace falta `&`.
- Se copian los bytes en vez de guardarse el puntero porque `res` es memoria
  prestada por `getaddrinfo` — un puntero a `res->ai_addr` quedaría colgante
  (use-after-free) en cuanto se llame a `freeaddrinfo`.
- Se mantiene también el string original (`host_addr`) sin pisarlo — hace
  falta más adelante para el formato de salida (tarea #10), que muestra
  tanto el nombre escrito como la IP resuelta.

## `freeaddrinfo()`: liberar la lista

`getaddrinfo` reserva memoria dinámicamente (la lista de nodos, cada
`ai_addr`, y `ai_canonname` si se pidió). `freeaddrinfo(res)` libera **toda**
la lista de una sola llamada, sobre la cabeza. Necesario en el camino de
éxito antes de salir de la función — si no, Valgrind lo marca como leak
("definitely lost") en la tarea #15.

## Errores: `gai_strerror()`, no `errno`/`strerror()`

`getaddrinfo` **no** usa `errno` de la forma estándar — tiene sus propios
códigos de error, traducidos con `gai_strerror(rc)`. Mezclar esto con
`strerror(errno)` es un fallo clásico.

Bug real encontrado y corregido: código inicial llamaba a `getaddrinfo` dos
veces (una vez tirando el resultado, otra anidada dentro de
`gai_strerror()`), e imprimía el mensaje de error **siempre**, incluso en
éxito — porque `gai_strerror(0)` no tiene mensaje real y da `"Unknown
error"`. Arreglo: una sola llamada, guardar el código de retorno en una
variable, comprobar `if (rc != 0)` antes de tratarlo como error.

Mensaje de referencia real (`ping_echo.c` de inetutils): `error (EXIT_FAILURE, 0, "unknown host");`.

## `AI_CANONNAME`

`hints.ai_flags = AI_CANONNAME;` pide que `getaddrinfo` rellene también
`res->ai_canonname` con el nombre "oficial" resuelto. Solo válido en el
primer nodo de la lista, y su memoria también pertenece a `res` — si se
quiere conservar tras `freeaddrinfo`, hay que copiarlo con `strdup()`
**antes** de liberar.

## `inet_ntoa()`: para verificar visualmente (debug, no producción)

```c
inet_ntoa(config->dest_addr.sin_addr)   // <arpa/inet.h>
```

Convierte el `struct in_addr` binario a texto (`"142.250.x.x"`) — útil como
`printf` temporal para comprobar que `dest_addr` tiene lo que debería, se
borra una vez verificado.

## DNS real: qué pasa por debajo, y una trampa del sandbox de pruebas

Resolver un hostname implica una consulta de red real: `getaddrinfo`
consulta un servidor DNS configurado a nivel de sistema (en Linux,
`/etc/resolv.conf`), manda un paquete UDP al puerto 53 por la interfaz de
red real, y recibe la IP de vuelta. En macOS, la mayoría de programas
delegan esto a un demonio del sistema (`mDNSResponder`) en vez de hablar
DNS directamente.

Esto es una operación de red **normal, sin privilegios** — cualquier
programa puede hacer resolución DNS sin ser root (a diferencia del raw
socket ICMP de la tarea #4).

Trampa detectada durante las pruebas: en el sandbox donde se ejecutaban los
comandos de verificación, `getaddrinfo("google.com", ...)` fallaba con
`"nodename nor servname provided, or not known"` — pero el **`ping` real
del sistema fallaba exactamente igual**, mientras que `dig`/`host` sí
resolvían bien. Diagnóstico: el sandbox bloqueaba específicamente el acceso
a `mDNSResponder` (que es lo que usa `getaddrinfo` en macOS), pero permitía
consultas DNS "en crudo" (UDP directo, que es lo que usan `dig`/`host`). No
era un bug del código — confirmado ejecutando el mismo comando en una
terminal real, sin sandbox, donde sí resolvía correctamente y coincidía
con la IP que devolvía el `ping` real del sistema.
