# Capítulo 8 — Validación de respuesta y cálculo del RTT

## ¿Por qué hay que validar si "es mía" — si yo la pedí?

Un raw socket ICMP **no está filtrado por proceso** como sí lo están los
sockets TCP/UDP (que usan el puerto para demultiplexar automáticamente).
ICMP no tiene puertos — así que tu socket puede recibir **cualquier**
tráfico ICMP que llegue a la máquina, no solo "respuestas a lo que tú
mandaste":

- Otro proceso pingueando al mismo tiempo (el símil del cañón del Cap. 1:
  gritas tu propio nombre para reconocer tu eco entre el de otros).
- Mensajes de error que no tienen nada que ver contigo.
- Respuestas tardías/duplicadas de una secuencia anterior.

Por eso `id` (tu PID) + `sequence` (tu contador) son imprescindibles para
confirmar pertenencia — no hay ninguna garantía automática del sistema.

## Qué hacer con cada tipo de fallo de validación (no es lo mismo)

- **`id` no coincide** → no es tuyo en absoluto → ignorar en silencio, sin
  contar, sin imprimir nada.
- **`type != 0`** (mensaje de error, p. ej. Destination Unreachable) → sí
  puede ser tuyo → no ignorar, pero tampoco parar el programa. El propio
  subject lo dice explícitamente sobre `-v`: *"allow us to see the results
  in case of a problem or an error linked to the packets, which logically
  shouldn't force the program to stop"*. Mostrar con `-v` (tarea #13),
  contar como perdido en las estadísticas (tarea #11), nunca `exit()`.
- **`sequence` no coincide pero `id` sí** → probablemente respuesta tardía
  de un paquete anterior → para el mandatory, ignorar razonablemente.

## El bug de orden más persistente de esta tarea: `type` antes que `id`/`sequence`

Error cometido (y corregido) varias veces seguidas: comprobar `id`/`sequence`
**antes** de comprobar `type`. Por qué falla siempre, no a veces:

`un` es un **union** (Cap. 1) — los mismos 4 bytes significan cosas
distintas según `type`. Si `type == 0` (Echo Reply), esos bytes son de
verdad `id`+`sequence`. Si `type != 0` (mensaje de error), esos mismos
bytes son la zona "no usada" del mensaje de error — **normalmente ceros**,
no id/sequence de nada.

**Símil del sobre de correos** (el que finalmente hizo click): un sobre
tiene un sello (`type`) que dice qué tipo de carta es, y una casilla fija
dentro que se rellena distinto según el sello — para "RESPUESTA DE ECO"
esa casilla dice "ID/SECUENCIA" de verdad; para "ERROR" está vacía, y el
ID/secuencia real está doblado dentro de un sobre más pequeño, más adentro.
Si compruebas esa casilla sin mirar antes el sello, para cualquier sobre de
tipo "ERROR" vas a comparar "vacío" contra tu ID real, **nunca va a
coincidir**, y vas a tirar el sobre entero a la basura (`return NOT_MINE`)
**antes de llegar a mirar el sello siquiera**.

**Consecuencia demostrada, no solo teórica**: con un caso construido a
mano replicando el layout real de `nintendo.es` (type=3, con una copia
embebida que sí correspondía a nuestro propio paquete), la versión con el
orden incorrecto devolvía `NOT_MINE` — el código para el caso de error
nunca llegaba a ejecutarse, aunque estuviera bien escrito, porque la
función ya había salido antes.

**Regla general que deja esto**: no puedes decidir cómo interpretar un
`union` sin saber antes, por su "etiqueta" externa (aquí, `type`), cuál de
sus formas está vigente. No es una preferencia de estilo, es una
dependencia obligatoria en ese orden.

## Estructura final correcta

```c
int validate_packet(char *packet, int expected_seq, double *rtt)
{
    ft_iphdr *ip_hdr = (ft_iphdr *)packet;
    int ip_header_len = (ip_hdr->version_ihl & 0x0F) * 4;
    ft_icmphdr *icmp_hdr = (ft_icmphdr *)(packet + ip_header_len);

    if (icmp_hdr->type != 0)
    {
        // caso riguroso: mirar dentro de la copia embebida del paquete original
        ft_iphdr *embedded_ip = (ft_iphdr *)(packet + ip_header_len + 8);
        int embedded_ip_len = (embedded_ip->version_ihl & 0x0F) * 4;
        ft_icmphdr *embedded_icmp =
            (ft_icmphdr *)(packet + ip_header_len + 8 + embedded_ip_len);

        if (ntohs(embedded_icmp->un.echo.id) != (getpid() & 0xFFFF)
            || ntohs(embedded_icmp->un.echo.sequence) != expected_seq)
            return NOT_MINE;
        return ICMP_ERROR;
    }

    if (ntohs(icmp_hdr->un.echo.id) != (getpid() & 0xFFFF)
        || ntohs(icmp_hdr->un.echo.sequence) != expected_seq)
        return NOT_MINE;

    // RTT — ver sección siguiente
    return VALID_REPLY;
}
```

## Validación rigurosa del caso de error: la copia embebida

Layout exacto de un mensaje de error ICMP (confirmado con los 56 bytes
reales de `nintendo.es`, Cap. 7):

```
[Cabecera IP externa: 20 bytes]
[Cabecera ICMP del error: 8 bytes]        type=3, code=X, checksum, 4 bytes no usados
[Copia de TU cabecera IP original: 20 bytes]
[Copia de TU cabecera ICMP original: 8 bytes]   type=8, code=0, checksum, id, sequence — el id/sequence real
```

El `id`/`sequence` que de verdad quieres comparar para un mensaje de error
no está en la cabecera del error en sí — está en esa copia embebida, dos
niveles más adentro. Alternativa más simple, descartada aquí a propósito:
asumir que cualquier mensaje de error que llega es relevante, sin verificar
— válida para el mandatory, pero menos rigurosa.

## Cálculo del RTT: la resta de `struct timeval`

Restar dos `timeval` no es una resta directa — tiene segundos y
microsegundos por separado, y si los microsegundos del segundo operando
son mayores, hay que "pedir prestado" un segundo entero (igual que restar
a mano `502 - 398` en la columna de las unidades):

```c
struct timeval sent_tv, now_tv;
memcpy(&sent_tv, packet + ip_header_len + 8, sizeof(sent_tv));
gettimeofday(&now_tv, NULL);

long sec = now_tv.tv_sec - sent_tv.tv_sec;
long usec = now_tv.tv_usec - sent_tv.tv_usec;
if (usec < 0)
{
    sec -= 1;
    usec += 1000000;
}
double rtt = sec * 1000.0 + usec / 1000.0;   // milisegundos, con decimales
```

`double`, no `long long` ni `int` — la referencia real muestra RTT con
decimales (`time=63.765 ms`, visto en una ejecución real de `ping`), un
entero perdería esa precisión.

## El `enum` de resultado, y por qué `VALID_REPLY = 0` es una buena elección

```c
typedef enum e_validation
{
    VALID_REPLY,   // = 0
    NOT_MINE,      // = 1
    ICMP_ERROR     // = 2
} t_validation;
```

Como en todo el código se usan los nombres simbólicos (nunca los números a
pelo), reordenar el enum no rompe nada. Poner `VALID_REPLY = 0` aprovecha
la convención habitual de C ("`0` = caso bueno/éxito", como en los códigos
de salida de `main()` o muchas funciones de la libc) y permite escribir
`if (validate_packet(...))` para preguntar "¿algo no fue un Echo Reply
válido?" sin tener que comparar explícitamente contra cada constante.

## Diseño de la firma: `enum` de estado + RTT por puntero de salida

La función necesita comunicar tres resultados distintos, no solo un
número — de ahí `int validate_packet(char *packet, int expected_seq,
double *rtt)`, devolviendo el estado y rellenando `rtt` **solo** cuando el
resultado es `VALID_REPLY`. Sigue el mismo patrón de "puntero de salida"
ya usado en `setup()`/`resolve()`.

## Dos comprobaciones de `id`/`sequence`, no una duplicada

Hay dos bloques que comparan `id`/`sequence` (uno para el caso simple,
otro para el embebido) — no es la misma comprobación repetida sin motivo,
son dos verificaciones distintas sobre **posiciones de memoria distintas**,
y para un paquete concreto solo se ejecuta una de las dos (nunca las dos a
la vez, porque `type == 0`/`type != 0` son ramas mutuamente excluyentes).
Se puede extraer a una función auxiliar (`ids_match(hdr, expected_seq)`)
para no repetir el texto de la comparación, aplicada a punteros distintos
según la rama — optimización pendiente, dejada a propósito para después.
