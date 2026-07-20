# Capítulo 14 — Validación cruzada con ping/inetutils-2.0

## Punto de partida: leer el subject real, no de memoria

Se descargó y leyó el PDF del subject completo (`en.subject.pdf`) antes de
seguir adelante, en vez de fiarse de lo recordado de sesiones anteriores.
Dos frases resultaron clave:

> *"Except for the RTT line and the reverse DNS resolution, the result
> must have an indentation identical to the implementation from
> inetutils-2.0."*

Confirma que la fidelidad de formato a inetutils-2.0 es requisito de
corrección, no un extra de estilo.

> *"The -v option here will also allow us to see the results in case of a
> problem or an error linked to the packets... (**the modification of the
> TTL value can help to force an error**)."*

El propio subject sugiere explícitamente el truco del TTL usado en el
capítulo 13 para forzar un `ICMP_ERROR` de prueba — no fue una
improvisación, era la pista dada por el enunciado.

También aclara el alcance de argumentos: *"a **simple** IPv4
(address/hostname) as parameters"* (singular) — a diferencia del
inetutils real, que acepta varios hosts seguidos (`args_doc[] = "HOST
..."`, con un `while (argc--)` en `ping.c` que pinga cada uno). El
rechazo de un segundo argumento (`EXTRA_OPERAND`) en `ft_ping` es, por
tanto, una decisión de diseño correcta dentro del alcance reducido que
pide el subject — no una discrepancia frente a la referencia completa.

## Divergencias de texto encontradas y corregidas, verificadas contra el código fuente real

### Host no resuelto

`ping_address.c` de inetutils-2.0:
```c
if (ping_set_dest (ping, hostname))
    error (EXIT_FAILURE, 0, "unknown host");
```
Mensaje **fijo**, siempre `"unknown host"` — descarta el motivo técnico
específico de `getaddrinfo()`. Nuestro código imprimía el texto de
`gai_strerror()` (variable según la causa exacta). Corregido a un mensaje
fijo, mismo estilo:
```c
print_error(GAI_STRERROR, "unknown host");
```

### Sin privilegios para crear el socket raw

`libping.c`, `ping_init()`: si `socket(AF_INET, SOCK_RAW, ...)` falla con
`EPERM`/`EACCES` (tras también fallar un `SOCK_DGRAM` sin privilegios,
una característica extra de Linux fuera de alcance aquí), imprime:
```
ping: Lacking privilege for icmp socket.
```
Añadido un nuevo caso `NO_PRIVILEGE` a `t_errcode`, comprobando `errno`
justo después del `socket()` fallido en `set_socket()`:
```c
config->sockfd = socket(AF_INET, SOCK_RAW, IPPROTO_ICMP);
if (config->sockfd == -1)
{
    if (errno == EPERM || errno == EACCES)
        print_error(NO_PRIVILEGE, "");
    else
        print_error(MISC_ERROR, "");
}
```
Verificado con tráfico real: `./ft_ping google.com` sin `sudo` da
`"ft_ping: Lacking privilege for icmp socket."`; con `sudo`, sigue
funcionando con normalidad — sin regresión.

### Bug real introducido durante este mismo cambio

Al añadir la comprobación de `errno`, se borró por accidente la línea
`config->sockfd = socket(AF_INET, SOCK_RAW, IPPROTO_ICMP);` — como
`config` se pone a cero en `setup()` justo antes, `sockfd` valía `0`
(no `-1`), así que la comprobación nunca saltaba y el programa habría
seguido usando el descriptor `0` (`stdin`) como si fuera el socket ICMP.
No llegó a probarse en ese estado (se detectó leyendo el código antes de
compilar); corregido devolviendo la línea de creación del socket.

### `-?` / ayuda: sin cambios

El subject exige *manejar* `-?`, no replicar el texto completo de ayuda
de inetutils (que además usa el framework `argp`, con su propio formato
multipágina). Se interpreta que la cláusula de "indentación idéntica"
aplica a la sesión de ping en sí (cabecera/líneas/resumen), no al texto
de ayuda — se deja como está.

## Hallazgo confirmado, no corregido: `sendto()` fatal a mitad de sesión coincide con la referencia

Durante una prueba real (`-v google.com`, con el Wi-Fi apagado a mitad de
sesión para intentar forzar una pérdida), `sendto()` falló con
`"No route to host"` y el programa terminó sin imprimir el resumen final
de estadísticas.

Verificado si esto es un bug: en `ping.c` de inetutils-2.0, `ping_finish()`
(la función que imprime `"--- ... ping statistics ---"`) solo se llama
explícitamente al final del bucle normal (`ping_echo.c:631`) — no hay
ningún `atexit()` ni gancho global que la proteja. Cuando `sendto()`
falla, `ping.c:520` hace `error (EXIT_FAILURE, errno, "sending packet")`,
saliendo directamente sin pasar por `ping_finish()`. Es decir: **la
referencia también pierde el resumen final** en este escenario exacto.
Coincide con nuestro `print_error(MISC_ERROR, ...)` actual — nada que
corregir, es fidelidad a la referencia, aunque el comportamiento sea
brusco.

También se descartó como camino de prueba el apagar el Wi-Fi para forzar
una pérdida aislada: corta la conexión entera (fallo de `sendto()`,
código distinto), no genera un timeout aislado de un único paquete
(ese pasa por `recvfrom()`, código totalmente distinto).

## Caso de prueba controlado para la pérdida parcial: timeout ajustado

Para verificar el truncado del `%` de pérdida con un valor no probado
antes, sin depender de la red física: se redujo temporalmente el
`SO_RCVTIMEO` de `set_socket()` a un margen ajustado (`tv_usec = 20000`,
20ms) contra `google.com` (RTT normal ~15-30ms) — el jitter propio de la
red hace que algunas respuestas lleguen justo a tiempo y otras no, sin
tocar la conectividad. Mismo tipo de andamio desechable que el `IP_TTL`
del capítulo 13; revertido a `tv_sec = 1` en cuanto se confirmó el caso.

Verificado con tráfico real:
```
14 packets transmitted, 13 packets received, 7% packet loss
```
`icmp_seq=3` ausente de la secuencia impresa (el paquete perdido real).
Cálculo: `(14-13)*100/14 = 100/14 = 7` (división entera, trunca
`7.142...`) — coincide exactamente.

## Resto de casos verificados con tráfico real, sin hallazgos nuevos

- Sesión normal completa (host que responde, varias respuestas, resumen
  con estadísticas de RTT) — sin discrepancias.
- Host que no responde (timeout puro, `nintendo.es`/`nintendo.com`) —
  `0 packets received`, sin `nan`, sin líneas de más.
- `-v` sin ningún error (sesión normal contra `google.com`) — sin
  impresión adicional respecto a la sesión sin `-v`, como debe ser.
