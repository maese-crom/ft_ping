# Capítulo 7 — Recepción y parsing de la respuesta

## `recvfrom()` y el parámetro `src_addr`/`addrlen`

```c
ssize_t recvfrom(int sockfd, void *buf, size_t len, int flags,
                  struct sockaddr *src_addr, socklen_t *addrlen);
```

`src_addr` se rellena **automáticamente por el kernel** durante la llamada
(no hace falta inicializarlo antes) con la dirección de quien mandó el
paquete. `addrlen`, en cambio, es entrada **y** salida a la vez: hay que
ponerlo a `sizeof(src_addr)` **antes** de llamar (le dice al kernel el
límite del buffer), y el kernel lo actualiza después con el tamaño real
escrito.

```c
struct sockaddr_in src_addr;
socklen_t src_addr_len = sizeof(src_addr);
ssize_t recv = recvfrom(config.sockfd, buffer, sizeof(buffer), 0,
                         (struct sockaddr *)&src_addr, &src_addr_len);
```

**Mismo patrón de siempre para el cast**: la variable se declara con el
tipo concreto (`struct sockaddr_in`, para poder leer `sin_addr` después —
necesario para la tarea #10) y se castea a `struct sockaddr *` solo en el
momento de la llamada, sin cambiar el tipo real de la variable.

## `from`/`src_addr` NO va en `t_ping`

Mismo razonamiento que con el timestamp (Cap. 6): es dato de un único
paquete recibido, no estado de toda la sesión — se sobrescribe en cada
llamada a `recvfrom()`, así que vive como variable local en la función que
recibe, no como campo del struct de config.

## Tamaño del buffer de recepción: por qué NO son 64 bytes

Trampa esperable tras la teoría del Cap. 1: en un raw socket ICMP, lo que
llega **incluye la cabecera IP completa**, no solo el mensaje ICMP de 64
bytes que se mandó. Lo que muestra `ping` en pantalla (`"64 bytes
from..."`) es lo que el propio programa calcula **después** de descontar
la cabecera IP — no es lo que `recvfrom()` devuelve en crudo.

**Buffer fijo, no `malloc`**: decisión consciente, no dogma. El tamaño
máximo de "cabecera IP + mensaje ICMP" está acotado por el propio
protocolo (cabecera IP entre 20 y 60 bytes según `ihl`; el mensaje ICMP,
fijo o acotado según `-s`) — no es un caso de tamaño desconocido en tiempo
de ejecución como en `get_next_line` del common core (donde el malloc era
la única solución **correcta** frente a un tamaño de línea genuinamente
no acotado). El subject de `ft_ping` no exige memoria dinámica en ningún
sitio — solo pide no crashear nunca. Un buffer fijo generoso (`char
buffer[1024];`) es simple, evita el riesgo de leaks (relevante en la
tarea #15), y es más rápido al no reservar/liberar en cada vuelta del
futuro bucle (tarea #9).

**Por qué es seguro sobredimensionar el buffer:**
- `recvfrom()` nunca escribe más de lo que le dices en `len` — no hay
  riesgo de desbordamiento por su parte.
- `ihl` son solo 4 bits — el offset máximo posible (`ihl * 4`) es `60`,
  muy dentro de cualquier buffer de 1024 bytes, incluso con una cabecera
  corrupta o maliciosa.
- El único riesgo real no es de memoria, es de **lógica**: si `received`
  (lo que de verdad llegó) es menor de lo esperado y se leen los campos
  del ICMP sin comprobarlo antes, no hay crash (se sigue dentro del propio
  buffer), pero sí se estarían tratando bytes sin inicializar como si
  fueran datos reales de la respuesta. Comprobación recomendada:
  `received >= ip_header_len + sizeof(ft_icmphdr)` antes de leer los
  campos del ICMP.

## `struct iphdr` tampoco existe (tal cual) en macOS

Mismo problema que con `icmphdr` (Cap. 5) — solución igual: struct propio,
más simple que el de Linux (evitando los bitfields de `ihl`/`version`, que
dependen del endianness del sistema):

```c
typedef struct s_iphdr
{
    uint8_t     version_ihl;   // 4 bits altos = version, 4 bajos = ihl
    uint8_t     tos;
    uint16_t    tot_len;
    uint16_t    id;
    uint16_t    frag_off;
    uint8_t     ttl;
    uint8_t     protocol;
    uint16_t    check;
    uint32_t    saddr;
    uint32_t    daddr;
} ft_iphdr;
```

`ihl` se extrae con una máscara, no con bitfields: `ihl = hdr->version_ihl
& 0x0F;`.

## El parsing completo

```c
ft_iphdr *ip_hdr = (ft_iphdr *)buffer;
int ip_header_len = (ip_hdr->version_ihl & 0x0F) * 4;
ft_icmphdr *icmp_hdr = (ft_icmphdr *)(buffer + ip_header_len);
```

## Bug real encontrado: `%s` sobre datos binarios

Primer intento de depuración imprimía el buffer recibido con
`printf("...%s...", buffer)` — tratando bytes binarios como si fueran un
string terminado en `\0`. Resultado: siempre se veía la letra `"E"` y nada
más, para cualquier host. Explicación: el primer byte de cualquier
cabecera IPv4 estándar (sin opciones) es `version_ihl = 0x45` (versión 4,
`ihl` 5), que en ASCII es la letra `E` — y el segundo byte (`tos`) suele
valer `0x00` en tráfico normal, así que `%s` se corta ahí mismo, en el
primer byte cero que encuentra. Mismo principio que el parámetro `len` de
`ft_checksum`: un `0x00` en datos binarios no significa "fin", pero `%s`
sí lo interpreta así. Arreglo: imprimir los campos ya parseados como
números (`%d`), no el buffer crudo como texto.

## Verificación con tráfico real

Probado contra varios hosts reales, con resultados coherentes con la
teoría:

| Host | bytes | ip_header_len | type | code | Interpretación |
|---|---|---|---|---|---|
| `nasa.gov` | 84 | 20 | 0 | 0 | Echo Reply real — 20 (IP) + 64 (ICMP) = 84 ✅ |
| `google.com` | 84 | 20 | 0 | 0 | Echo Reply real ✅ |
| `nintendo.es` | 56 | 20 | 3 | 3 | Destination Unreachable / Port Unreachable — probablemente un firewall rechazando el Echo Request explícitamente, en vez de ignorarlo en silencio |

El caso de `nintendo.es` confirma en tráfico real la estructura de los
mensajes de error ICMP vista en el Cap. 1: en vez de un eco completo,
llevan de vuelta cabecera IP externa (20) + cabecera del error (8) + copia
de la IP original (20) + copia de los primeros 8 bytes del ICMP original
(8) = 56 bytes — sin necesidad de fabricar un caso de prueba sintético,
salió solo al probar contra un host real.
