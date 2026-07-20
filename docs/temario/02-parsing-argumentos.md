# Capítulo 2 — Parsing de argumentos (-v, -?, destino)

## ¿Cómo funciona `getopt()`?

`getopt()` (`<unistd.h>`) es la función POSIX estándar para parsear flags cortas
de línea de comandos.

```c
int getopt(int argc, char * const argv[], const char *optstring);
```

- `optstring` lista las letras válidas: `"v"` = flag simple; `"s:"` = `-s`
  requiere un argumento (el `:` lo indica).
- Uso típico: `while ((opt = getopt(argc, argv, optstring)) != -1) { switch (opt) {...} }`.
- No es una búsqueda libre por todo `argv` — es secuencial y con estado:
  mantiene un índice interno y, dentro de un mismo `argv[i]`, la posición
  exacta en el string, para poder devolver letra a letra un grupo como `-va`
  en llamadas sucesivas.

### Las variables globales asociadas (todas en `<unistd.h>`, ya declaradas, no hay que declararlas)

- **`optarg`** (`char *`): el valor de una opción que requiere argumento.
- **`optind`** (`int`): índice del siguiente elemento de `argv` a procesar.
  Empieza en `1` (se salta `argv[0]`, el nombre del programa). Cuando el
  bucle termina (`getopt` devuelve `-1`), `optind` apunta al primer
  argumento no-opción — **no es un índice fijo** (`argv[2]`, por ejemplo):
  varía según cuántas flags haya antes, y hay que leerlo siempre vía
  `argv[optind]`, nunca asumir una posición.
- **`optopt`** (`int`): solo relevante en la rama de error — el carácter que
  no se reconoció.
- **`opterr`** (`int`): si se pone a `0`, `getopt` deja de imprimir sus
  propios mensajes de error automáticos por `stderr`.

### La permutación GNU

En glibc (Linux), `getopt` reordena `argv` internamente para encontrar todas
las opciones aunque no estén juntas al principio: `./prog host -v` y
`./prog -v host` se comportan igual. No es el comportamiento POSIX estricto
(que pararía de buscar opciones en el primer argumento no-`-`) — se puede
forzar el modo estricto con `+` al principio del optstring o con
`POSIXLY_CORRECT`.

## La trampa de `-?`: colisiona con el propio centinela de `getopt`

`getopt` devuelve `'?'` tanto si el usuario escribe `-?` **como** si escribe
cualquier opción realmente desconocida (`-x`). Si se incluye `'?'` en el
`optstring`, un `-?` real se trata como opción reconocida (encontrada por
`strchr`), y esa rama **no** garantiza tocar `optopt` de forma consistente
entre sistemas — comprobado empíricamente con un programa de prueba:

```
libc de macOS (BSD): optopt se actualiza SIEMPRE, incluso en opciones válidas
  -? con '?' en optstring → optopt='?'  (funciona "por casualidad")
  -v con 'v' en optstring → optopt='v'
glibc (Linux, la VM): solo se garantiza tocar optopt en la rama de "no reconocida"
```

**La solución robusta y portable: NO incluir `'?'` en el optstring.** Con
`optstring = "v"` (sin `?`), tanto `-?` real como cualquier opción inválida
caen siempre por la única rama de "no reconocida" — la única que ambas
implementaciones garantizan rellenar `optopt` de forma fiable. Dentro de
`case '?':`, comprobar `optopt == '?'` para distinguir ayuda real de error:

```c
case '?':
    if (optopt == '?')
        print_help();                 // ayuda real, exit(EXIT_SUCCESS)
    else
    {
        fprintf(stderr, "ft_ping: invalid option -- '%c'\n", optopt);
        exit(EXIT_FAILURE);
    }
    break;
```

Nota de bug real encontrado: al aplicar este cambio la primera vez, se quitó
por error `'v'` en vez de `'?'` (dejando `optstring = "?"`) — eso rompía
`-v` (pasaba a tratarse como opción inválida). El optstring correcto es
`"v"` (queda `v`, se quita `?`), no al revés.

## `errno`: otra variable global de la libc

Declarada en `<errno.h>`, la rellenan automáticamente las funciones de
sistema cuando fallan. Solo es válida **justo después** de comprobar que la
llamada falló (no se resetea a 0 en los éxitos, puede quedar con un valor
viejo). `strerror(errno)` la traduce a texto legible.

## Convenciones de mensajes de error

- **Orden**: el mensaje de error específico primero, la línea de `Usage:`
  después — nunca al revés.
- **Streams**: la ayuda explícita (`-?`) va a `stdout` con exit `0`; los
  errores van a `stderr` con exit distinto de `0`.
- **Qué se imprime en cada caso**: `-?` imprime el bloque de ayuda completo
  (todas las opciones con descripción). Un error de argumentos imprime solo
  la línea corta de `Usage:`, no la lista completa de opciones — es ruido
  innecesario para alguien que ya sabe cómo va el programa.
- **Exit codes**: el subject no exige números concretos. Convención usada:
  `EXIT_SUCCESS`/`EXIT_FAILURE` (`<stdlib.h>`) — comprobado que es lo que usa
  la propia inetutils-2.0 en **todos** sus puntos de error (no usa
  `sysexits.h`/`EX_USAGE`, a pesar de existir y encajar semánticamente).
- **Mensaje de referencia para host ausente**: verificado en el código real
  de `ping.c` (`case ARGP_KEY_NO_ARGS: argp_error (state, "missing host operand");`)
  — el texto literal de la referencia es `"missing host operand"`.
- **Host de más**: convención GNU (`mkdir`, `cp`...) es citar solo el
  **primer** argumento sobrante (`argv[optind + 1]`), no enumerar todos los
  que sobren.

## El argumento posicional (host)

Tras el bucle de `getopt`, `argv[optind]` es el primer argumento no-opción.
Comprobaciones necesarias, en este orden:

1. `if (!argv[optind])` → falta el host → error.
2. `if (argv[optind + 1])` → sobra algo → error (el subject solo pide
   gestionar un único host, no como el `ping` real que sí acepta varios).

`argv[optind]` es seguro de leer incluso cuando no hay más argumentos,
porque el estándar de C garantiza `argv[argc] == NULL` — de ahí que
comprobar `argv[optind + 1]` después de confirmar que `argv[optind]` existe
sea siempre un acceso dentro de rango.

## `getopt()` vs `argp` (GNU)

`inetutils` usa `argp` (con auto-generación de `--help`/`--usage`/`-V`) en
vez de `getopt` a secas. Se descartó para `ft_ping` por varias razones:

- `argp.h` es una extensión de glibc — no existe en macOS, bloquearía
  compilar/probar en local mientras no hay VM Debian lista.
- Desproporcionado para solo `-v`/`-?`.
- Se come el aprendizaje que se busca (formato de ayuda generado
  automáticamente, en vez de controlado a mano).
- Más fácil de defender en la evaluación: se puede explicar cada línea
  propia, en vez de depender del comportamiento de una librería.
