# Capítulo 4 — Raw socket ICMP y permisos

## `socket()`: comparación con TCP (ft_irc / mini_serv)

```c
socket(AF_INET, SOCK_STREAM, 0)              // ft_irc / mini_serv
socket(AF_INET, SOCK_RAW, IPPROTO_ICMP)       // ft_ping
```

| | `SOCK_STREAM` | `SOCK_RAW` |
|---|---|---|
| `protocol` | `0` (único posible: TCP) | `IPPROTO_ICMP` (obligatorio, sin "por defecto") |
| Privilegios | ninguno | root / `CAP_NET_RAW` |
| Conexión | `connect()`/`accept()`, con estado | sin conexión, cada paquete suelto |
| Puertos | sí (`bind()` a un puerto) | no existen en ICMP |
| Enviar/recibir | `read()`/`write()`/`send()`/`recv()` | `sendto()`/`recvfrom()`, dirección explícita cada vez |
| Qué se ve al recibir | solo los bytes de aplicación (el kernel esconde TCP/IP) | el paquete IP completo, cabecera incluida |

`SOCK_STREAM` delega en el kernel absolutamente todo el trabajo de red
(segmentación, orden, retransmisión, checksums). `SOCK_RAW` es lo
contrario: acceso directo, hay que construir la cabecera ICMP a mano
(tarea #5), y al recibir llega el paquete IP sin limpiar (de ahí la
necesidad de saltarse la cabecera IP usando `ihl`, visto en el Cap. 1).

`protocol = 0` no vale para `SOCK_RAW` porque, a diferencia de
`SOCK_STREAM` + `AF_INET` (que solo puede significar TCP), un raw socket es
genérico — sirve para ICMP o para otros protocolos crudos sobre IP, así que
hay que indicarlo explícitamente.

## Por qué requiere privilegios

`SOCK_RAW` permite construir paquetes a mano (incluida, en teoría, la
falsificación de la IP origen) y ver tráfico ICMP que no es propio, no solo
el dirigido al proceso — una capacidad potente que el sistema restringe.

## Cómo se comprueba: Linux vs macOS

- **Linux**: no es un simple "¿root sí/no?" — usa **capabilities**, en
  concreto `CAP_NET_RAW`. Se puede conceder solo esa capability a un
  binario sin dar root completo:
  ```bash
  sudo setcap cap_net_raw+ep ./ft_ping
  ./ft_ping google.com   # ya sin sudo
  ```
  Hay que reaplicar `setcap` tras cada recompilación (un binario nuevo no
  hereda la capability del anterior).
- **macOS**: no tiene ese sistema granular para este caso — es "¿uid 0 o
  no?", sin término medio. `sudo` es necesario siempre durante el
  desarrollo en Mac.

### El `ping` del sistema no necesita `sudo` — por qué

Comprobado con `ls -la $(which ping)` en macOS: **no** tiene el bit
`setuid` clásico (`-r-xr-xr-x`, sin `s`). En su lugar, usa **entitlements
de firma de código** (`codesign -d --entitlements :- $(which ping)`),
un mecanismo propietario de Apple para binarios del sistema protegidos por
SIP — no replicable por un binario propio compilado sin firma de
desarrollador Apple.

En Debian, el mecanismo es distinto y sí es autoservicio:
- **Clásico**: bit `setuid` root en el archivo (`-rwsr-xr-x`) — el mismo
  patrón que usa `inetutils` internamente: crea el socket con privilegios
  elevados y enseguida los suelta con `setuid(getuid())` ("Reset root
  privileges", visto literalmente en su `main()`).
- **Moderno**: solo `CAP_NET_RAW` vía `setcap` (más seguro, principio de
  mínimo privilegio) — `getcap $(which ping)` para comprobar cuál usa la
  VM en concreto.

Para `ft_ping`, el camino accesible es aplicarlo uno mismo con `chmod u+s`
o (mejor) `setcap cap_net_raw+ep` sobre el propio binario — aunque para la
defensa también es perfectamente normal ejecutar con `sudo` delante.

## Manejo del error de `socket()`

`socket()` devuelve `-1` y pone `errno = EPERM` ("Operation not permitted")
si faltan privilegios. Con `-Wall -Wextra -Werror`, no comprobar esto
explota más adelante al intentar usar un fd inválido — hay que capturarlo:

```c
config->sockfd = socket(AF_INET, SOCK_RAW, IPPROTO_ICMP);
if (config->sockfd == -1)
    print_error(MISC_ERROR, strerror(errno));
```

Bug real encontrado y corregido: el primer intento imprimía un mensaje fijo
("Fatal error") sin usar `strerror(errno)` en el formato (`fprintf` sin
`%s` en el string, así que el argumento se ignoraba silenciosamente) y
mostraba la línea de `Usage:` — que no tiene sentido para un error que no
es de argumentos. Arreglado añadiendo el `%s` al formato y un `exit()`
propio dentro del `case` para saltarse el `Usage:` compartido (mismo
patrón que ya se usaba en el error de `getaddrinfo`).

## Decisión de diseño: dónde va la creación del socket

Se decidió (a propósito, con el trade-off entendido) meter la creación del
socket **dentro de `setup()`**, al final, tras el parsing de argumentos —
en vez de como función separada llamada aparte desde `main()`. Ventaja de
la alternativa (función separada) que se dejó de lado conscientemente:
mantiene `setup()` fiel a su nombre (solo argv) y permite testear el
parsing sin necesitar privilegios de root en cada prueba. Se mantiene
igualmente documentado aquí porque es una decisión de diseño válida — no
hay una única forma correcta, es una preferencia de organización.

## Nota sobre alternativas (no usadas, por fidelidad al subject)

Linux moderno permite "ping sockets" (`socket(AF_INET, SOCK_DGRAM,
IPPROTO_ICMP)`) para mandar ICMP echo sin privilegios, si
`net.ipv4.ping_group_range` lo permite. No se usa en `ft_ping` porque la
referencia (inetutils-2.0) usa `SOCK_RAW` de toda la vida con su propio
chequeo de `is_root` — más fiel al subject quedarse con ese enfoque.
