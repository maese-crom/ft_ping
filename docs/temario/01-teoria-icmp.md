# Capítulo 1 — Teoría: protocolo ICMP y formato de paquete

## ¿Qué es ICMP?

Un protocolo de **nivel de red** (no de transporte: no tiene puertos), que va
directamente encapsulado en IP con número de protocolo 1 (`IPPROTO_ICMP`).
Sirve para mensajes de control/diagnóstico: host inalcanzable, TTL agotado,
echo request/reply, etc.

- Definido en **RFC 792**.
- Todo host debe soportar ICMP echo (RFC 1122).

## ¿Cómo es el paquete completo en el cable?

```
[ Cabecera IP ] [ Cabecera ICMP ] [ Payload/datos ]
```

- **Al enviar** con un raw socket, el kernel construye la cabecera IP por ti;
  tú solo entregas ICMP + payload.
- **Al recibir**, te llega el paquete IP completo (cabecera incluida) — hay
  que saltársela para llegar al ICMP. La longitud real de la cabecera IP se
  calcula con el campo `ihl` de `struct iphdr` (`ihl * 4` bytes, porque puede
  llevar opciones y no medir siempre 20 bytes).

## ¿Qué contiene la cabecera ICMP de Echo Request/Reply?

8 bytes fijos:

| Campo | Tamaño | Echo Request/Reply |
|---|---|---|
| type | 1 byte | `8` = Echo Request, `0` = Echo Reply |
| code | 1 byte | `0` para echo |
| checksum | 2 bytes | checksum del mensaje ICMP completo (cabecera + payload, **no** incluye la IP) |
| identifier | 2 bytes | normalmente el PID del proceso |
| sequence | 2 bytes | se incrementa en cada paquete enviado |

Después van los **datos/payload** (tamaño configurable; el `ping` real suele
meter un timestamp para calcular el RTT sin necesitar estado externo).

## ¿Cómo se calcula el checksum?

Cubre **solo el mensaje ICMP** (a diferencia de TCP/UDP, que usan un
pseudo-header con la IP). Algoritmo (RFC 1071):

1. Poner el campo `checksum` a 0 durante el cálculo.
2. Sumar todos los bytes del mensaje agrupados de 2 en 2 (enteros de 16 bits).
3. Si el número de bytes es impar, rellenar el último con un byte a 0.
4. Si la suma desborda 16 bits, sumar el acarreo de vuelta al resultado
   ("carry folding"; puede repetirse más de una vez).
5. El checksum final es el **complemento a uno** (NOT bit a bit) de esa suma.

Al validar una respuesta recibida: si aplicas el mismo algoritmo sobre el
mensaje completo (incluyendo el checksum recibido), el resultado debe dar
`0xFFFF`.

## `struct icmphdr` según el manual (Linux/glibc, `<netinet/ip_icmp.h>`)

```c
struct icmphdr
{
  uint8_t  type;
  uint8_t  code;
  uint16_t checksum;
  union
  {
    struct
    {
      uint16_t id;
      uint16_t sequence;
    } echo;              /* Echo Request/Reply */
    uint32_t gateway;     /* Redirect */
    struct
    {
      uint16_t __unused;
      uint16_t mtu;
    } frag;               /* Fragmentation Needed / path MTU discovery */
  } un;
};
```

`sizeof(struct icmphdr) == 8` (1+1+2+4), sin padding.

⚠️ En BSD/macOS el equivalente se llama `struct icmp` con nombres de campo
distintos (`icmp_type`, `icmp_id`, `icmp_seq`...). El código real se compila
y corre en la VM Debian, así que la referencia válida es la de Linux — conviene
comprobarlo directamente con `less /usr/include/netinet/ip_icmp.h` en la VM.

## ¿Por qué es una `union` y no campos sueltos?

- En un **struct**, cada campo tiene su propio espacio de memoria.
- En un **union**, todos los campos **comparten el mismo espacio** — el
  tamaño es el del miembro más grande, y todos se solapan.

Los 4 bytes de `un` se interpretan de una forma u otra según el `type` del
mensaje:

```
offset:        4    5    6    7
como echo:   [ id      ][ sequence  ]
como gateway:[      gateway (32 bits)     ]
como frag:   [ __unused ][ mtu        ]
```

`un.echo.id` y `un.frag.__unused` son **los mismos dos bytes físicos**. El C
no impone qué interpretación es la "correcta" — eso lo decide el programador
mirando `type`. Para ft_ping, siempre se usa `un.echo.id` / `un.echo.sequence`,
porque solo construimos mensajes de tipo Echo Request.

### Error común: "union suma los tamaños" (no, eso es struct)

Confusión típica: pensar que un union, igual que un struct, "junta" todos sus
campos y el tamaño total es la suma de todos ellos. **Eso es lo que hace un
struct, no un union**:

- **struct**: cada campo tiene su propio hueco, uno detrás de otro → tamaño
  total = **suma** de todos los campos.
- **union**: todos los campos **comparten el mismo hueco**, se solapan →
  tamaño total = el del **campo más grande**, no la suma.

Aplicado al `un` de arriba: si fuera un struct, mediría `4 + 4 + 4 = 12`
bytes (echo + gateway + frag, cada uno en su sitio). Como es un union, mide
**4 bytes** — los tres campos ocupan las mismas 4 posiciones de memoria, y
solo se usa una interpretación a la vez, según el `type` de fuera. No es que
ICMP "ahorre sumando"; es que reutiliza el mismo hueco para significados
mutuamente excluyentes (un mensaje ICMP es de un solo `type`, nunca necesitas
`id+sequence` y `gateway` a la vez).

### En la práctica, ¿se usan varios miembros del union a la vez?

No, nunca — eso es justo la definición de union: **solo puede haber una
interpretación "viva" en cada momento**, porque todos los miembros comparten
el mismo hueco físico. Si escribes `un.echo.id` y luego lees `un.gateway`,
el compilador no protesta (compila y ejecuta sin error), pero lo que obtienes
son los mismos 4 bytes reinterpretados de otra forma — basura sin sentido en
ese contexto, no un segundo valor válido escondido.

Esto tiene nombre formal: **"tagged union" / unión discriminada** — un valor
que es *exactamente una* de varias alternativas posibles, nunca más de una a
la vez, y hace falta una etiqueta externa (aquí, `type`) para saber cuál es
la vigente. El union de C es la versión "cruda" (no te protege de nada, tú
llevas la cuenta a mano); lenguajes modernos como Rust (`enum`), Swift
(`enum` con valores asociados) o TypeScript (discriminated unions)
implementan la misma idea pero de forma segura, obligando a comprobar la
etiqueta antes de poder leer el valor.

### Analogía alternativa: el union como un Ditto

Otra forma de verlo, quizá más intuitiva que el agujero en el suelo: el
union es como **Ditto**, el Pokémon que se transforma.

- **Ditto = el union**: una única entidad, un único hueco de memoria.
- **Transformarse en Pikachu = escribir en `.echo`**. Transformarse en
  Charizard = escribir en `.gateway`. Ditto **nunca es dos Pokémon a la
  vez** — igual que el union nunca contiene dos interpretaciones válidas
  simultáneamente.
- **Al transformarse, la forma anterior desaparece por completo** — no
  queda "un poco de Pikachu" guardado en algún lado cuando pasa a ser
  Charizard. Igual que sobreescribir los bytes: lo de antes se ha ido.
- **Nadie sabe en qué se ha transformado solo con mirarlo "por fuera"** sin
  contexto — hace falta que algo externo lo diga (la Pokédex, el
  entrenador). Ese "algo externo" es exactamente el campo `type`, que vive
  fuera del union.
- **El tamaño encaja también**: para poder transformarse en cualquier cosa,
  Ditto necesita "reservar" de antemano el espacio de la transformación más
  grande posible (no puede hacerse Charizard si solo tiene sitio para ser
  Pichu). Eso es `sizeof(union) = tamaño del miembro más grande` — el hueco
  se reserva fijo desde el principio, y cuando "es" algo más pequeño, sobra
  espacio sin usar dentro de ese mismo hueco.

## ¿Quién "rellena" cada paquete, remitente y destinatario?

1. **Tu programa (remitente):** rellena una variable `icmphdr` con
   `type=ICMP_ECHO(8)`, `code=0`, `id=PID`, `sequence=N`, calcula el checksum,
   y lo manda con `sendto()`.
2. **El kernel remoto (destinatario):** al ver `type==8`, responde
   **automáticamente** (no hay ningún programa "ping-server" — es una
   funcionalidad del propio stack IP de cualquier sistema, salvo que un
   firewall lo bloquee). Construye un **nuevo** mensaje: `type=ICMP_ECHOREPLY(0)`,
   mismo `id`/`sequence`, normalmente copiando el mismo payload, y lo devuelve.
3. **Tu programa otra vez (al recibir la respuesta):** reinterpreta los bytes
   recibidos con el mismo layout `icmphdr`, comprueba que `id`/`sequence`
   coinciden con lo que esperabas, y calcula el RTT con el timestamp que
   guardaste al enviar.

Es la misma plantilla de bytes en ambos lados (porque el estándar ICMP la
define), pero **dos instancias distintas**: una que tú rellenas para
preguntar, otra que el kernel remoto rellena para responder.

## ¿El valor `type==8` es exclusivo de `ping`?

No. Es un valor definido a nivel de **protocolo** (como los códigos de estado
HTTP), no algo propio de la herramienta `ping`. Cualquier programa que abra un
raw socket y mande `type=8` recibirá el mismo Echo Reply automático.

Otros tipos ICMP y quién los usa:

- `0` Echo Reply
- `3` Destination Unreachable (usado también por Path MTU Discovery, código 4:
  "Fragmentation Needed")
- `5` Redirect (un router indica un gateway mejor a un host)
- `8` Echo Request
- `9`/`10` Router Advertisement/Solicitation
- `11` Time Exceeded (usado por `traceroute`/`tracert`, subiendo el TTL en
  cada intento y recogiendo los "Time Exceeded" de cada router intermedio —
  el mismo mecanismo que se usa para forzar errores con `-v` bajando el TTL)

Otras herramientas que construyen/leen estos mismos valores: `nmap -PE`,
`hping3`, `scapy`, `fping`, `mtr`, plugins de monitorización tipo
`check_icmp` (Nagios/Zabbix), y los propios firewalls (que filtran/limitan
por estos type/code, p. ej. bloqueando `type 8` entrante por seguridad o
mitigando ataques tipo Smurf).

## ¿Tiene ft_irc algo que ver con todo esto?

No directamente. **ft_irc usa sockets TCP normales** (`SOCK_STREAM`) a nivel
de aplicación, sobre una conexión ya establecida — sin raw sockets, sin
construir cabeceras IP/ICMP a mano, sin privilegios especiales.

Fuente de confusión: el protocolo IRC (RFC 2812) define un comando que se
llama literalmente `PING`/`PONG`, pero es un concepto **de aplicación**, no
de red:

| | ft_ping (ICMP echo) | IRC PING/PONG |
|---|---|---|
| Capa | Red (IP), directamente | Aplicación, sobre TCP ya conectado |
| Transporte | Raw socket, cabecera construida a mano | Texto plano dentro del stream TCP |
| Privilegios | Root / `CAP_NET_RAW` | Ninguno especial |
| Quién responde | El kernel remoto, automáticamente | Tu propio código de servidor/cliente IRC |
| Objetivo | ¿Responde el host a nivel de red? | ¿Sigue viva esta sesión/conexión de aplicación? |

Comparten la idea ("manda algo, espera el eco, si no llega asumes que está
muerto") pero son mecanismos completamente distintos, en capas distintas.

ICMP puede aparecer *indirectamente* por debajo de una conexión TCP de
ft_irc (p. ej. un router devolviendo Destination Unreachable si no puede
entregar un paquete), pero eso lo procesa el kernel — el código de ft_irc
nunca lo ve ni lo maneja.

## Recapitulando: ¿qué hace `ping` exactamente?

En una frase: **manda un "¿hola?" a un host por la red, y mide cuánto tarda en
devolverte el "¿hola?" de vuelta** — sin establecer ninguna conexión ni sesión
(a diferencia de TCP, aquí no hay handshake ni estado compartido; cada
intento es independiente).

El ciclo completo, paso a paso:

1. Resuelve el destino a una IPv4 (si se le da un hostname).
2. Abre un raw socket ICMP.
3. En bucle, cada ~1 segundo: construye un Echo Request con `id`+`sequence`,
   anota el instante exacto de envío, lo manda, y espera una respuesta que
   encaje con ese `id`+`sequence`.
4. Si llega a tiempo → calcula el RTT (diferencia entre el instante de envío
   y el de recepción) y lo imprime.
5. Si no llega (timeout) → se cuenta como paquete perdido, pero **no se
   detiene ni casca**, sigue con el siguiente.
6. Al recibir SIGINT (Ctrl+C) → deja de mandar y muestra el resumen: cuántos
   mandó, cuántos recibió, % de pérdida, y min/avg/max/mdev del RTT.

### El símil de "palos y piedras"

De pie frente a un cañón/barranco, gritas algo bien distintivo — tu propio
nombre — y en el mismo instante arrancas un cronómetro.

- Si oyes tu propio grito repetido de vuelta (el eco), paras el cronómetro.
  Ese tiempo dice, indirectamente, "hay pared ahí enfrente, a tal distancia"
  — cuanto más tarda el eco, más lejos está (o más vueltas ha dado el
  sonido).
- Si no oyes nada tras un rato razonable, concluyes "no hay pared, o está
  demasiado lejos, o algo se ha tragado el sonido" — pero no te quedas
  plantado para siempre: das ese intento por perdido y gritas otra vez.
- Gritas **tu propio nombre**, no cualquier cosa, para distinguir tu eco del
  de otra persona gritando al mismo cañón a la vez — eso es exactamente el
  papel de `id` (PID) + `sequence` en el paquete ICMP.
- Repites el grito cada pocos segundos llevando la cuenta: "grité 10 veces,
  oí el eco 8" → eso es el `% packet loss` final.
- Al cansarte y parar (Ctrl+C), haces cuentas: cuántas veces hubo eco, cuánto
  tardó de media, la vez más rápida y la más lenta → el resumen final de
  estadísticas.

No es una metáfora forzada: es literalmente por lo que el mensaje se llama
**"echo"** request/reply en el RFC — los propios autores del protocolo
pensaron en ello en esos términos.

## Repaso adicional: protocolo y formato completos

### El paquete completo, de fuera hacia dentro

```
┌─────────────────────────────────────────────────────┐
│ Cabecera IP (20+ bytes)                              │
│  ┌───────────────────────────────────────────────┐  │
│  │ Cabecera ICMP (8 bytes)                        │  │
│  │  type | code | checksum | id | sequence        │  │
│  │  ┌───────────────────────────────────────────┐ │  │
│  │  │ Payload (datos, tamaño configurable)       │ │  │
│  │  └───────────────────────────────────────────┘ │  │
│  └───────────────────────────────────────────────┘  │
└─────────────────────────────────────────────────────┘
```

Con raw socket ICMP: al **enviar**, el kernel construye la capa más externa
(IP) automáticamente. Al **recibir**, llega todo el bloque de una vez — hay
que atravesar la cabecera IP para llegar al ICMP.

### La cabecera IP que hay que saltarse

No se construye (eso lo hace el kernel al enviar), pero sí hay que **leerla**
al recibir, para saber cuántos bytes saltarse. Campos relevantes de
`struct iphdr` (`<netinet/ip.h>`):

| Campo | Tamaño | Para qué sirve en ft_ping |
|---|---|---|
| `ihl` (Internet Header Length) | 4 bits | Longitud de la cabecera IP **en palabras de 32 bits**. Multiplicado por 4 da los bytes a saltar antes de llegar al ICMP. Normalmente vale 5 (= 20 bytes), pero puede ser mayor si hay opciones IP. |
| `protocol` | 1 byte | Qué protocolo va dentro (1 = ICMP, 6 = TCP, 17 = UDP...). Sirve para comprobar que lo recibido es efectivamente ICMP. |
| `ttl` | 1 byte | El TTL con el que llegó **la respuesta** (no el que se mandó) — dato interesante para mostrar, y relevante para el bonus `--ttl`. |
| `saddr` / `daddr` | 4 bytes cada uno | Direcciones IP origen/destino — confirman que la respuesta viene de quien se esperaba. |

Nota: dentro de un raw socket ICMP en Linux, al recibir con `recvfrom()`, el
kernel **sí** entrega la cabecera IP completa en el buffer (a diferencia de
otros protocolos donde el kernel la retira). Es particular de `SOCK_RAW` con
ICMP — conviene verificarlo directamente al llegar a la tarea #7.

### Orden de bytes: por qué existe `htons()`

Los campos multi-byte (`checksum`, `identifier`, `sequence`, direcciones
IP...) tienen un **orden de bytes** concreto en la red: **big-endian**
("network byte order"), byte más significativo primero. La CPU habitual
(x86/ARM en modo normal) trabaja en **little-endian** internamente ("host
byte order"), byte menos significativo primero.

Si se escribe directamente `uint16_t sequence = 1;` en memoria y se manda tal
cual en una máquina little-endian, en la red viajaría como `256`, no `1` —
de ahí las funciones de conversión:

- `htons()` — *host to network, short* (16 bits): para `sequence`, `id`,
  `checksum`, puertos...
- `htonl()` — *host to network, long* (32 bits): para direcciones IP, por
  ejemplo.
- `ntohs()` / `ntohl()` — la conversión inversa, al leer datos que llegan de
  la red.

Nada de esto es opcional — si no se convierte, el checksum sale mal o el
`sequence` no coincide con lo que espera el receptor, y son horas de debug
por un problema que en realidad es solo de endianness. A tener en cuenta en
la tarea #5.

### Tabla ampliada de tipos ICMP

| type | Nombre | code relevante | Cuándo aparece |
|---|---|---|---|
| 0 | Echo Reply | 0 | Respuesta normal a un ping |
| 3 | Destination Unreachable | 0 = net unreachable, 1 = host unreachable, 3 = port unreachable, 4 = fragmentation needed (DF activado) | El host o la red no es alcanzable, o el paquete era demasiado grande |
| 5 | Redirect | 0-3 (variantes) | Un router sugiere otro gateway — no se genera, pero se puede recibir |
| 8 | Echo Request | 0 | Lo que manda ft_ping |
| 11 | Time Exceeded | 0 = TTL agotado en tránsito, 1 = tiempo de reensamblado de fragmentos agotado | Al bajar el TTL a propósito (prueba de `-v`), o si un host está genuinamente muy lejos |

### Lo que `ping` NO garantiza (relevante para la tarea #12)

ICMP no tiene reintentos, ni confirmación de entrega, ni orden garantizado —
es "best effort", igual que IP. Consecuencia práctica: **si no llega
respuesta a tiempo, no se sabe *por qué*.** Puede ser:

- El paquete se perdió por el camino (congestión, error físico...).
- La respuesta se perdió de vuelta.
- El host está apagado o no existe.
- Un firewall descarta silenciosamente el Echo Request (lo más común hoy en
  día).

A diferencia de un **Destination Unreachable/Time Exceeded explícito** (señal
activa, con información), un simple timeout es **silencio total** — no hay
forma de distinguir estos casos solo con ICMP. Es una limitación real del
protocolo, no un fallo de implementación — por eso `ping` solo puede
reportar "% packet loss", no "por qué se perdió".
