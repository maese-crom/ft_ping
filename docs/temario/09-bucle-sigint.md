# Capítulo 9 — Bucle principal y manejo de SIGINT

## Diseño elegido: secuencial, no desacoplado

El `ping` real desacopla completamente envío y recepción (temporizador propio
para mandar, multiplexado con `select()`/`poll()` para leer lo que vaya
llegando, pudiendo tener varios paquetes "en el aire" sin resolver a la
vez). Para el mandatory se eligió a propósito un diseño más simple:
**secuencial** — mandas un paquete, esperas su resolución (válido, error, o
timeout) antes de pasar al siguiente. Ninguna cláusula del subject exige el
modelo más complejo; es una simplificación consciente, no una carencia.

```
sequence = 1
mientras (g_running):
    build_packet(packet, sequence)
    send_packet(...)

    repetir:
        receive_packet(...)   -> TIMEOUT si se agota el tiempo
        si TIMEOUT -> salir con TIMEOUT
        validate_packet(...) -> VALID_REPLY / NOT_MINE / ICMP_ERROR
    mientras (g_running y resultado == NOT_MINE)

    según resultado: mostrar / contar (tareas #10, #11)
    sequence++
    sleep(1)
```

`receive_packet()`+`validate_packet()` se sacaron a su propia función
(`receival_loop()`) — nombrarla explícitamente deja mucho más claro qué
hace ese bucle interno que anidarlo directamente dentro de `main()`.

## `SIGINT`: variable global + `volatile sig_atomic_t`

`ft_ping` (según este subject, que no incluye `-c` en su lista de bonus) no
tiene forma de pararse a los N paquetes — corre indefinidamente, igual que
el `ping` real sin flags, hasta `Ctrl+C`. Fuera de `SIGINT`, la única otra
vía de parada es un error fatal irrecuperable (la misma red de seguridad
general de `print_error()`/`exit()` que ya existía). El timeout **no** es
una barrera que detiene el programa — al contrario, es lo que le permite
seguir funcionando indefinidamente sin quedarse colgado en un paquete
perdido.

```c
volatile sig_atomic_t g_running = 1;

void sigcatch(int sig)
{
    (void)sig;
    g_running = 0;
}
...
signal(SIGINT, sigcatch);
while (g_running) { ... }
```

- **Por qué variable global**: el manejador de señal es una función aparte
  que el sistema invoca de forma asíncrona, sin parámetros propios más allá
  del número de señal — no tiene acceso a variables locales de `main()`. Una
  global es la única vía de comunicación entre ambos.
- **`volatile`**: evita que el compilador optimice el bucle asumiendo que
  `g_running` no cambia entre lecturas (desde el punto de vista del propio
  bucle, nada dentro de él la modifica — pero una señal sí puede, de forma
  asíncrona, y el compilador no lo sabe).
- **`sig_atomic_t`**: tipo que el estándar de C garantiza leer/escribir de
  forma segura aunque una señal interrumpa el programa a mitad de tocarlo.

### Bug de firma encontrado dos veces

1. Primer intento: `signal(SIGINT, print_error)` — función equivocada
   (`print_error` tiene dos parámetros, no coincide con la firma exigida).
2. La propia `sigcatch` estaba declarada `void sigcatch(void)` — tampoco
   vale, un manejador de señal tiene que ser exactamente `void nombre(int)`,
   con ese único parámetro `int` aunque no se use dentro (de ahí el
   `(void)sig;`, mismo truco que se usó al principio del proyecto para
   silenciar parámetros no usados).

## `SO_RCVTIMEO`: timeout de lectura en el propio socket

```c
struct timeval timeout = {1, 0};
setsockopt(config->sockfd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
```

Se configura **una sola vez**, en `setup()`, junto a la creación del
socket — no hace falta repetirlo en cada vuelta del bucle, queda aplicado
mientras el socket exista. A partir de ahí, cualquier `recvfrom()` en ese
socket espera como mucho ese tiempo; si no llega nada, devuelve `-1` con
`errno` puesto a `EWOULDBLOCK` (o `EAGAIN`, mismo valor en la mayoría de
sistemas — comprobado en macOS: literalmente `35` los dos).

`setsockopt()` sigue el mismo patrón genérico ya visto con `sockaddr`: un
`void *optval` + `optlen` cuyo formato depende de qué opción concreta se
esté configurando (`SO_RCVTIMEO` espera un `struct timeval *`, el mismo
tipo que ya se usa para los timestamps).

## Bug real: timeout mal clasificado como `NOT_MINE`

Encontrado al razonar sobre qué pasa cuando `recvfrom()` agota el tiempo:
`receive_packet()` hace `memset(packet, 0, 1024)` **antes** de
`recvfrom()` — si no llega nada, el buffer se queda todo a cero.
`validate_packet()` sobre un buffer así interpreta `type == 0` (coincide
con Echo Reply) y `id`/`sequence` a cero (no coincide con el PID real) →
**devuelve `NOT_MINE`**, no un valor distinto para "timeout".

Consecuencia: en el `do...while (g_running && resultado == NOT_MINE)`, un
timeout genuino se confundía con "paquete ajeno, sigue esperando" — el
bucle interno **nunca salía por timeout**, se quedaba reintentando para
siempre (esperando otro segundo entero, y otro...) en vez de dar el
paquete por perdido y avanzar al siguiente `sequence`. Verificado con un
test aislado: validar un buffer puesto a cero da `NOT_MINE`, no un caso
de timeout.

**Arreglo**: `receive_packet()` pasa a devolver `int` (antes `void`), para
poder comunicar "no llegó nada" de forma explícita, y `receival_loop()`
comprueba ese resultado **antes** de llamar a `validate_packet()`:

```c
int receive_packet(t_ping *config, char *packet)
{
    memset(packet, 0, 1024);
    ...
    int recv = recvfrom(...);
    if (recv == -1)
    {
        if (errno != EWOULDBLOCK && errno != EAGAIN)
            print_error(MISC_ERROR, strerror(errno));
        return (TIMEOUT);
    }
    return (0);
}

int receival_loop(t_ping *config, char *packet, int sequence)
{
    int packet_status;
    do
    {
        if (receive_packet(config, packet) == TIMEOUT)
            return (TIMEOUT);
        packet_status = validate_packet(packet, sequence);
    }
    while (g_running && packet_status == NOT_MINE);
    return (packet_status);
}
```

Se añadió `TIMEOUT` al `enum e_validation` — cuatro resultados posibles en
total, no tres.

## Bug de lógica: `||` en vez de `&&` al comprobar `errno`

Error clásico de traducir mal a código la frase "no es ninguno de los
dos":

```c
if (errno != EWOULDBLOCK || errno != EAGAIN)   // MAL
```

Por la Ley de De Morgan, "NO (A o B)" es "(NO A) Y (NO B)" — nunca
"(NO A) O (NO B)". Con `||`, la condición es **casi siempre verdadera**
para cualquier valor de `errno`: como `errno` es un único número, nunca
puede ser igual a `EWOULDBLOCK` y a `EAGAIN` a la vez, así que al menos
una de las dos comparaciones `!=` sale verdadera casi siempre — con `||`
(basta una) la condición entera apenas filtra nada.

Demostrado con números concretos: si `EWOULDBLOCK=35` y `errno=35` (un
timeout real, que se quiere dejar pasar sin error), `errno != EWOULDBLOCK`
da falso pero `errno != EAGAIN` (con `EAGAIN` de otro valor) da verdadero
→ `falso || verdadero` = verdadero → se dispara `print_error()` **aunque
fuera un timeout legítimo**. En macOS este bug queda enmascarado porque
`EWOULDBLOCK == EAGAIN` (literalmente `35` los dos) — no falla visiblemente
aquí, pero seguía siendo lógicamente incorrecto e implementación-dependiente.

Arreglo: `&&` en vez de `||`.

```c
if (errno != EWOULDBLOCK && errno != EAGAIN)
    print_error(MISC_ERROR, strerror(errno));
```

## Sobre la tolerancia de "+/- 30ms" del subject

Aclaración importante tras ver variación real entre pings consecutivos
(68-98ms, con un valor suelto de 21ms): esa cláusula del subject
(*"A delay of +/- 30ms is tolerated on the reception of a packet"*) **no
exige que los propios RTT consecutivos sean parecidos entre sí** — se
refiere a la tolerancia al **comparar** el RTT de `ft_ping` contra el del
`ping` real de inetutils-2.0 durante la evaluación (tarea #14), dos
mediciones independientes de una red real que nunca van a coincidir
exactamente. La variación entre paquetes propios consecutivos es
comportamiento normal y esperado de una medición de red honesta — no es
un incumplimiento de nada.

## Verificado con tráfico real

Ejecutado `sudo ./ft_ping google.com` en terminal real: respuestas válidas
consecutivas con RTT variable (comportamiento correcto), y `Ctrl+C`
terminando el programa limpiamente sin colgarse ni crashear.
