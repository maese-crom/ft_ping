# Capítulo 5 — Construcción del paquete Echo Request + checksum

## Piezas para construir el paquete

- Nuevo include: `<netinet/ip_icmp.h>` — trae `struct icmphdr` y las
  constantes de tipo (`ICMP_ECHO` = 8).
- Buffer del mensaje completo: por defecto, 56 bytes de payload + 8 bytes
  de cabecera fija = 64 bytes de mensaje ICMP (el tamaño por defecto real
  de `ping`, confirmado viendo `"56 data bytes"` / `"64 bytes from..."` en
  una ejecución real). Patrón habitual: un array de bytes, y los primeros 8
  se interpretan como `struct icmphdr *` vía cast.
- Campos a rellenar: `type = ICMP_ECHO`, `code = 0`, `un.echo.id` (PID
  truncado a 16 bits), `un.echo.sequence` (contador incremental),
  `checksum` (se calcula al final, con el campo a `0` durante el cálculo).

## Qué es un checksum, y por qué el de ICMP mide solo 16 bits

Un checksum es un valor pequeño derivado de unos datos, tal que si los
datos cambian, el checksum (probablemente) también cambia — sirve para
detectar corrupción, no para prevenirla.

**Diferencia con los hashes criptográficos** (MD5/SHA-256 de las páginas de
descarga): esos están diseñados para hacer prácticamente imposible que dos
datos distintos den el mismo resultado, **incluso a propósito** (defensa
contra manipulación deliberada) — de ahí que sean largos (128-256 bits) y
caros de calcular.

El checksum de ICMP resuelve un problema mucho más modesto: detectar
**corrupción accidental** (ruido eléctrico) en paquetes pequeños, diseñado
en los 80 para calcularse en cada paquete que cruza cada router, con
procesadores muy limitados. 16 bits (65.536 valores posibles) es de sobra
para ese trabajo y ese tamaño de dato — no hace falta ni se justifica más.
Además no es la única defensa: Ethernet ya lleva su propio CRC-32 a nivel
de enlace por debajo.

## El algoritmo (RFC 1071), paso a paso

1. Cabecera + payload, con `checksum` a `0` durante el cálculo.
2. Trocear en palabras de 16 bits.
3. Sumar todas las palabras en un acumulador de **32 bits** (para no perder
   el desbordamiento mientras se acumula).
4. Si el número de bytes es impar, el último byte se suma solo (como si
   tuviera una pareja implícita de valor `0`).
5. "Carry folding": plegar los 16 bits altos del acumulador sobre los 16
   bajos — **dos veces**, por si el propio plegado genera un nuevo acarreo.
6. Complemento a uno (`~`) del resultado final.

Verificación: si se aplica el mismo algoritmo sobre el mensaje completo
**incluyendo** su propio checksum ya insertado (en su posición fija, no
pegado al final), el resultado antes del complemento final da `0xFFFF`
(todo unos). **Ojo**: si se reutiliza una función que ya incluye el
complemento final (como `ft_checksum` aquí), el resultado de esa
autoverificación es `0x0000`, no `0xFFFF` — el `0xFFFF` del RFC se refiere
al resultado *antes* de complementar.

## Byte order: por qué esta función NO usa `htons()`/`ntohs()`

A diferencia del resto del proyecto (donde todo campo multi-byte se
convierte con `htons`/`ntohl`), el algoritmo del checksum es, por
diseño, **independiente del orden de bytes** (RFC 1071, "Byte Order
Independence") — el resultado es matemáticamente correcto sin importar el
endianness del host, siempre que se sea consistente (todas las "palabras"
tratadas igual, incluido el propio campo checksum). Añadir conversiones
aquí rompería el resultado en vez de mejorarlo.

## Implementación en C

```c
uint16_t ft_checksum(void *data, int len)
{
    uint32_t sum = 0;
    uint16_t *p = (uint16_t *)data;

    while (len > 1)
    {
        sum += *p;
        sum = (sum >> 16) + (sum & 0xFFFF);
        sum = (sum >> 16) + (sum & 0xFFFF);
        p++;
        len -= 2;
    }
    if (len == 1)
    {
        sum += *(uint8_t *)p;
        sum = (sum >> 16) + (sum & 0xFFFF);
        sum = (sum >> 16) + (sum & 0xFFFF);
    }
    return (~sum);
}
```

Notas de la implementación:
- `void *data` no admite aritmética de punteros directa — de ahí el cast a
  `uint16_t *`.
- `sum += *p` es suma normal (el `+` de C ya hace el acarreo binario por
  hardware) — no hay que "sumar bits a mano" en ningún punto de esta
  función salvo en las operaciones explícitas de bits (`&`, `>>`, `~`).
- `sum & 0xFFFF` = quedarse con los 16 bits bajos (máscara). `sum >> 16` =
  traer los bits que se salieron por arriba a la posición baja.
- El parámetro `len` es necesario porque un puntero **solo** es una
  dirección — no sabe cuántos bytes hay a partir de ahí ni dónde para. A
  diferencia de los strings de C (que usan `\0` como centinela), un byte
  `0x00` puede ser dato binario válido dentro de un paquete ICMP, así que
  no sirve como marca de "fin" — de ahí que funciones sobre memoria binaria
  genérica (`memcpy`, `memset`, y esta) necesiten la longitud explícita.

## Ejemplos trabajados a mano

### `"hola"` (4 bytes, longitud par)

```
bytes: 68 6F 6C 61
palabras: 0x686F, 0x6C61
suma:  686F + 6C61 = D4D0   (no desborda 16 bits aquí, el plegado no cambia nada)
complemento: ~D4D0 = 0x2B2F
```

### `"¡hola!"` (longitud impar — y una trampa de encoding)

`¡` (U+00A1) en UTF-8 ocupa **2 bytes** (`0xC2 0xA1`), no 1 — un carácter
"visualmente uno" puede ser más de un byte en C. Total real: 7 bytes, no 6.

```
bytes: C2 A1 68 6F 6C 61 21
palabras: 0xC2A1, 0x686F, 0x6C61, + byte suelto 0x21
suma: C2A1+686F+6C61+0021 = 19792   (desborda 16 bits)
plegado: 9792 + 1 = 9793
complemento: 0xFFFF - 0x9793 = 0x686C
```

Nota: el número exacto que devuelve el programa real en una máquina
little-endian (como un Mac o un PC normal) no va a coincidir con estos
valores calculados a mano (agrupados aquí como "primer byte = más
significativo" por claridad) — la lectura real en memoria empareja los
bytes al revés. Eso no es un error: es la independencia de orden de bytes
del RFC. Lo que sí tiene que cumplirse siempre, sea cual sea el valor
exacto, es la autoverificación (dato + su propio checksum → `0x0000`).

## Metodología de prueba: sin sockets, con casos construidos a mano

La función se puede probar completamente aislada, sin red ni sockets:

1. **Autoverificación con el checksum en su posición real** (no pegado al
   final de datos de longitud impar — eso desalinea las parejas de bytes y
   da una verificación falsa; el checksum real vive en una posición fija
   dentro de una cabecera de tamaño par, así que este problema no existe en
   la práctica del protocolo real).
2. **Comparar dos implementaciones** con el mismo input (plegando dentro
   del bucle vs. plegando solo al final) — confirmado empíricamente que dan
   el mismo resultado exacto: la posición del plegado no afecta a la
   corrección, es una propiedad matemática del algoritmo.
3. **Forzar el caso del doble plegado** con un input construido a
   propósito (varias palabras cerca del máximo `0xFFFF`) — confirmado que
   un solo plegado puede dar un resultado distinto (e incorrecto) del de
   doble plegado: `0xfffe` vs `0xfffd` con el mismo input.

## Bugs reales encontrados y corregidos durante la implementación

1. **`res` sin inicializar**: la función declaraba `uint16_t res;` y hacía
   `return (~res)` sin haber asignado nunca `res = sum`. Comportamiento
   indefinido, además de `-Werror` bloqueando la compilación
   (`-Wuninitialized`). Arreglo: devolver `~sum` directamente, sin
   variable intermedia.
2. **Caso del byte suelto no sumado en absoluto** (primera versión):
   simplemente no existía el `if (len == 1)`.
3. **Byte suelto sumado pero sin plegar después**: tras simplificar el
   manejo del byte suelto (de una construcción con variable intermedia y
   cast de puntero, a la línea directa `sum += *(uint8_t *)p;`), se perdió
   el plegado que debía ir justo después. Confirmado con un caso
   construido a mano (`0xFFFF` + byte suelto `0x01`) que sin plegar da
   `0xffff` y con plegado da `0xfffe` — resultados distintos, bug real, no
   solo cosmético.

## `struct icmphdr` no existe en macOS — hay que definirlo a mano

Descubierto al compilar `build_packet()`: en macOS, `<netinet/ip_icmp.h>`
**no define `struct icmphdr`** en absoluto — solo `struct icmp` (el de BSD,
con nombres de campo distintos, como ya se avisó en el Capítulo 1).
Comprobado directamente en el header del SDK de Xcode
(`grep -n "icmphdr" .../netinet/ip_icmp.h` → sin resultados; solo aparece
`struct icmp`). La constante `ICMP_ECHO` (valor `8`) sí existe en los dos
sistemas.

**Solución: definir el struct propio**, con el layout exacto de Linux/glibc
ya estudiado, en `ft_ping.h`. Importante: **no llamarlo `struct icmphdr`**
— en la VM Debian, `<netinet/ip_icmp.h>` sí lo define (con glibc), y un
nombre duplicado chocaría. Se usó un tag distinto (`s_icmphdr`) con typedef
`ft_icmphdr`, así nunca colisiona con el header del sistema en ningún
sistema operativo, y el comportamiento es idéntico en Linux al del
`struct icmphdr` real (mismo layout de bytes).

```c
typedef struct s_icmphdr
{
    uint8_t     type;
    uint8_t     code;
    uint16_t    checksum;
    union
    {
        struct { uint16_t id; uint16_t sequence; } echo;
        uint32_t gateway;
        struct { uint16_t unused; uint16_t mtu; } frag;
    } un;
} ft_icmphdr;
```

### Dos bugs de sintaxis encontrados al usar este struct propio

1. **`__unused` como nombre de campo** (el nombre que usa Linux/glibc de
   verdad en su propio `struct icmphdr`) **no es portable**: en macOS/Clang,
   `__unused` es una macro reservada que expande a un atributo del
   compilador, así que declarar un campo con ese nombre literal da
   `error: declaration does not declare anything`. Regla general de C:
   **los identificadores que empiezan por doble guión bajo están
   reservados para la implementación**, en cualquier ámbito — no deberían
   usarse nunca en código propio. Arreglo: renombrar a `unused` (sin los
   dos guiones).
2. **Cast mezclando `struct` con el nombre del typedef**: escribir
   `(struct ft_icmphdr *)packet` cuando `ft_icmphdr` es el nombre del
   *typedef* (el tag real es `s_icmphdr`) no da error de "no existe" —
   **crea silenciosamente un tipo nuevo y vacío** llamado `struct
   ft_icmphdr`, sin relación con el struct real. El error resultante
   ("incompatible pointer types... struct s_icmphdr * / struct ft_icmphdr
   *") confirma que son dos tipos distintos de verdad. Arreglo: usar el
   typedef sin la palabra `struct` delante: `(ft_icmphdr *)packet`.

## `build_packet()`: rellenar el paquete a través de un puntero

```c
void build_packet(char *packet, int sequence)
{
    memset(packet, 0, 64);
    ft_icmphdr *hdr = (ft_icmphdr *)packet;
    hdr->type = ICMP_ECHO;
    hdr->code = 0;
    hdr->un.echo.id = htons(getpid() & 0xFFFF);
    hdr->un.echo.sequence = htons(sequence);
    hdr->checksum = ft_checksum(packet, 64);
}
```

- **Por qué no devuelve nada (`void`)**: al pasar `packet` (un array, que
  se convierte en puntero), la función recibe la dirección real del buffer
  del llamador, no una copia — escribir en `hdr->campo` (que es lo mismo
  que escribir en `packet[offset]`, solo que con nombre) modifica
  directamente la memoria del llamador. Es el mismo patrón que
  `setup(t_ping *config, ...)`.
- **`memset(packet, 0, 64)` al principio, no al final**: sin esto, los 56
  bytes de payload quedan con lo que hubiera antes en la pila (memoria sin
  inicializar) — comportamiento indefinido, y algo que Valgrind marcaría en
  la tarea #15. El checksum en sí seguiría siendo "correcto" (se calcula
  sobre lo que haya), pero el contenido del paquete sería basura.
- **`id`/`sequence` sí llevan `htons()`** — son campos de protocolo
  normales, sujetos a la conversión de orden de bytes de siempre. La
  excepción de "no usar `htons`" es únicamente para el propio algoritmo del
  checksum (visto antes en este capítulo) y para el resultado que devuelve,
  no para el resto de campos.
- El payload, de momento, se deja a cero — válido y suficiente para esta
  tarea. El contenido real que usa `ping` (timestamp + patrón de relleno
  incremental) se decide en la tarea #6, que es también donde se decide si
  el timestamp va embebido en el payload o se lleva aparte en el programa.

## Verificación final con un paquete real

Ejecutado `sudo ./ft_ping google.com` con un volcado hexadecimal temporal
del buffer tras `build_packet()`. Resultado real obtenido:

```
08 00 84 20 73 de 00 01 00 00 ... (resto ceros hasta 64 bytes)
```

Verificado campo a campo:
- `08` → `type` = `ICMP_ECHO` ✅
- `00` → `code` = 0 ✅
- `84 20` → checksum — **verificado matemáticamente**: recalculando
  `ft_checksum()` sobre estos 64 bytes exactos (con el checksum real ya
  embebido, tal como salió del programa) da `0x0000` ✅
- `73 de` → `id` (PID truncado) — estructuralmente correcto
- `00 01` → `sequence` — coincide exactamente con `htons(1)` almacenado en
  memoria little-endian (bytes `00, 01`) ✅
- resto → payload a cero, tal como se esperaba ✅

Confirmación con datos reales de principio a fin, no solo con casos de
prueba sintéticos.
