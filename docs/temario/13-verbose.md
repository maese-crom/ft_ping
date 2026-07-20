# Capítulo 13 — Opción -v en detalle (verbose)

## Objetivo, según el subject

> *"The -v option here will also allow us to see the results in case of a
> problem or an error linked to the packets, which logically shouldn't
> force the program to stop."*

Tres requisitos: mostrar detalle del error **solo** si `-v` está activo,
**nunca** ser fatal, y seguir contando el paquete como perdido en las
estadísticas — este último ya venía gratis desde la tarea #9, porque
`case ICMP_ERROR:` nunca llama a `update_stats()`.

## `print_verbose()`: diseño final

```c
void print_verbose(t_ping *config, char *packet, int recv_bytes)
{
    if (config->opt_v == false)
        return;

    ft_iphdr *ip_hdr = (ft_iphdr *)packet;
    int ip_header_len = (ip_hdr->version_ihl & 0x0F) * 4;
    ft_icmphdr *icmp_hdr = (ft_icmphdr *)(packet + ip_header_len);
    struct in_addr addr;
    addr.s_addr = ip_hdr->saddr;

    int datalen = recv_bytes - ip_header_len;
    printf("%d bytes from %s: ", datalen, inet_ntoa(addr));

    bool found = false;
    for (int i = 0; i < 5; i++)
    {
        t_icmp_msg msg = icmp_messages[i];
        if (msg.type == icmp_hdr->type && msg.code == icmp_hdr->code)
        {
            printf("%s\n", msg.msg);
            found = true;
            break;
        }
    }
    if (!found)
        printf(/* fallback con type/code crudos */);
}
```

Llamada desde `main()`: `case ICMP_ERROR: print_verbose(&config, packet,
recv_bytes); break;` — la propia función decide si imprime algo o no según
`opt_v`, así que la llamada en `main()` no necesita ningún `if` adicional.

## Por qué el `%s` de "bytes from" NO es `config->resolved_ip`

Es la primera vez que se necesita una segunda dirección IP en el
programa: la de origen del **paquete de error concreto que acaba de
llegar** (normalmente un router intermedio), sacada de `ip_hdr->saddr` —
no la del host al que se le hizo ping originalmente. Confirmado
verificando el propio `print_icmp_header()` de inetutils-2.0, que usa el
`from` del `recvfrom()` (equivalente a nuestro `ip_hdr->saddr`, ya que
ambos leen la cabecera IP externa del paquete recibido), no la IP de
destino guardada al principio.

## `type` + `code`: por qué hace falta el par, no uno solo

`type` da la categoría general (`3` = Destination Unreachable, `11` =
Time Exceeded); `code` afina el motivo dentro de esa categoría — y el
mismo número de `code` significa cosas distintas según el `type`. Tabla
final (valores fijados por RFC, no por macros del sistema):

```c
static const t_icmp_msg icmp_messages[] = {
    {3, 0, "Net Unreachable"},
    {3, 1, "Host Unreachable"},
    {3, 2, "Protocol Unreachable"},
    {3, 3, "Port Unreachable"},
    {11, 0, "Time to live exceeded"},
};
```

### Portabilidad: los nombres de macro de `type`/`code` NO son iguales entre sistemas

Mismo problema de fondo que `struct icmphdr`/`iphdr` (capítulo temprano),
esta vez con las constantes de error. Verificado leyendo los headers
reales de ambos sistemas:

- **macOS/BSD** (`/usr/include/netinet/ip_icmp.h`): `ICMP_UNREACH` (3),
  `ICMP_UNREACH_HOST` (1), `ICMP_TIMXCEED` (11), `ICMP_TIMXCEED_INTRANS` (0).
- **Linux/glibc** (visto en el propio código de inetutils-2.0, que corre
  en la VM Debian de corrección): `ICMP_DEST_UNREACH`,
  `ICMP_HOST_UNREACH`, `ICMP_TIME_EXCEEDED`, `ICMP_EXC_TTL`.

Mismos valores numéricos, símbolos distintos — código escrito con los
nombres de una familia no compila en la otra. Solución: números literales
directamente en la tabla (portables por definición, ya que están fijados
por RFC/IANA), sin depender de ninguna de las dos.

## Bugs reales encontrados y corregidos

1. **`for (int i = 0; i < 4; i++)`** con una tabla de 5 filas — la última
   entrada (`{11, 0, "Time to live exceeded"}`, la más fácil de
   reproducir en pruebas reales) nunca se comparaba. Corregido a `< 5`.
2. **Falta de separador**: `printf("%d bytes from %s", ...)` sin `": "`
   al final pegaba el mensaje directamente a la IP
   (`...204.206Host Unreachable`). Corregido añadiendo `": "`.
3. **Sin caso por defecto**: si el bucle no encontraba coincidencia (por
   el bug del punto 1, o por un `type`/`code` no cubierto en la tabla),
   la función se quedaba muda a medio imprimir, sin `\n` ni mensaje.
   Arreglado con una bandera `found`, comprobada tras el bucle.
4. **Prototipo de `print_verbose()` ausente en `ft_ping.h`** — no
   rompía la compilación de `printers.c` solo (se define y no se usa en
   el mismo archivo), pero habría roto la compilación de `main.c` en
   cuanto lo llamara, por el "implicit declaration" bajo `-Werror`.
   Añadido junto a los demás prototipos.

## El pendiente del capítulo 10 se resolvió aquí: `resolved_ip` deja de ser un puntero

Al necesitar una **segunda** llamada a `inet_ntoa()` (para la IP del
router del error), el riesgo de aliasing sobre el buffer estático
compartido, señalado como pendiente en el capítulo 10, se volvió real:
cualquier llamada a `inet_ntoa()` después de guardar `resolved_ip`
sobreescribiría silenciosamente esa IP.

Solución elegida (mejor que el `strdup()` que se había planteado
originalmente): cambiar `char *resolved_ip` por `char resolved_ip[128]`
directamente en `t_ping`, y copiar con `strcpy()` en vez de asignar el
puntero:

```c
strcpy(config->resolved_ip, inet_ntoa(config->dest_addr.sin_addr));
```

Sin reserva dinámica, sin `free()` que gestionar, sin puntero colgante —
memoria propia, embebida en el struct, que vive mientras vive `config`.
Se detectaron y corrigieron dos intentos previos fallidos antes de llegar
aquí: un `memcpy(&config->resolved_ip, buf, sizeof(config->resolved_ip))`
que copiaba bytes del *contenido* de la cadena sobre el propio *puntero*
(confundiendo `sizeof(char *)` con la longitud de la cadena), y un
`memcpy(config->resolved_ip, buf, 128)` sobre un puntero aún sin reservar
(destino inválido, undefined behavior).

## Verificación de que `strdup()` sí respeta el `\0` (aclarado a petición expresa)

Se pidió confirmar, sin dar nada por sentado, que `strdup()` de verdad
calcula la longitud real de la cadena de origen antes de reservar
memoria (y no algo más ingenuo). Confirmado con el manual real del
sistema (`man strdup`): *"allocates **sufficient** memory for a copy of
the string s1"* — la única forma de saber cuánta memoria es "suficiente"
para una cadena en C es recorrerla hasta el `\0`, es la propia definición
de longitud de una cadena en C. Reserva exactamente `strlen(s1) + 1`
bytes, ni uno más.

## Caso de prueba real para el `ICMP_ERROR`, y dos descubrimientos por el camino

Encontrar un error ICMP reproducible fue más difícil de lo esperado:

- **`nintendo.es` dejó de generar el error** que se había visto en
  sesiones anteriores — ahora se queda en timeout puro. Confirmado
  que **no es un bug**: el `ping` real del sistema, contra el mismo
  host, hace exactamente lo mismo. El comportamiento de la red/host
  cambió con el tiempo, fuera de nuestro control.
- **Pingear una IP libre de la subred local** (`192.168.1.250`) no
  genera ningún ICMP recibido en esta red concreta — el router descarta
  en silencio. Con el `ping` real del sistema sí se observó
  `"sendto: Host is down"` / `"sendto: No route to host"` — pero eso es
  un fallo del propio `sendto()` (resolución ARP fallida), **antes** de
  mandar nada por la red, no un paquete ICMP recibido. Ese camino pasa
  por `send_packet()`, no por `validate_packet()`/`print_verbose()`.
  Verificado contra el código real de inetutils-2.0 (`libping.c`,
  `ping_xmit()`): si `sendto()` falla, la referencia también sale con
  `error(EXIT_FAILURE, errno, "sending packet")` — fatal, igual que
  nuestro `print_error(MISC_ERROR, ...)` actual. Confirma que el manejo
  de `sendto()` en `send_packet()` ya era correcto (nada que arreglar),
  y que el aviso-sin-cortar de `ping` de macOS es una particularidad de
  BSD que no había que imitar.
- **Caso que sí funciona, reproducible y fuera del control de terceros**:
  forzar el TTL de salida a `1` con un `setsockopt(IPPROTO_IP, IP_TTL,
  &ttl, sizeof(ttl))` temporal en `set_socket()` — el primer salto de
  la propia red (router del ISP) responde de forma consistente con
  `Time Exceeded`, sin depender de que un host de terceros decida
  contestar.

## Verificado con tráfico real, las dos ramas

Con el `ttl=1` temporal, contra `8.8.8.8`:
```
92 bytes from 104.28.0.0: Time to live exceeded
```
(×7, una por paquete) — coincide exactamente con la salida del `ping`
real capturada para comparar, mismo tamaño y mismo texto. Estadísticas
finales correctas: `7 packets transmitted, 0 packets received, 100%
packet loss` (el error nunca cuenta como recibido).

Tras quitar el `ttl` temporal, contra `google.com`, para confirmar que
`print_response()`/las estadísticas no se rompieron por el camino:
```
64 bytes from 216.58.204.206: icmp_seq=1 ttl=117 time=16.922 ms
...
round-trip min/avg/max/stddev = 16.968/20.967/25.149/2.621 ms
```
Sin regresiones.
