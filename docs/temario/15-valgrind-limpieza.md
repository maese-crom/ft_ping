# Capítulo 15 — Revisión de memoria (valgrind) y limpieza final

## `valgrind` no es viable en este Mac

`brew install valgrind` falla en Apple Silicon: es una configuración
"Tier 3" de Homebrew (sin binario precompilado, solo build desde
fuente), y el soporte de Valgrind para ARM64 macOS es históricamente muy
limitado — no merece la pena perseguirlo en esta máquina. La validación
completa con `valgrind` de verdad queda pendiente para cuando haya acceso
a la VM Debian (necesaria de todas formas para la entrega final, según
el subject: *"You have to be in a VM with a Linux kernel > 3.14"*).

## El terreno real de "fugas de memoria" es casi inexistente

Antes de buscar alternativas, se comprobó con un `grep` sobre todo
`srcs/`/`includes/` que **no hay ningún** `malloc`/`calloc`/`realloc`/
`free`/`strdup` en el código propio del proyecto. El único par
reserva/liberación de todo el programa es `getaddrinfo()`/
`freeaddrinfo()` en `resolve_destination()` (ya verificado emparejado
correctamente desde el capítulo 3). Con `resolved_ip` convertido a un
array fijo en el capítulo 13, ni siquiera queda ese tipo de gestión
manual. El riesgo real a vigilar no son fugas, sino **accesos
inválidos** (lecturas/escrituras fuera de los buffers de paquete al
parsear cabeceras).

## Alternativa usada: `AddressSanitizer`

Sí funciona en este Mac (viene integrado en `clang`). Compilado aparte,
sin tocar el `Makefile` de entrega:

```
cc -Wall -Wextra -Werror -fsanitize=address -Iincludes srcs/*.c -o ft_ping_asan -lm
```

Probado con tráfico real en dos escenarios:
- Sesión normal (`sudo ./ft_ping_asan google.com`, varias respuestas
  válidas) — limpio, sin avisos de ASan.
- Rama `ICMP_ERROR` (`sudo ./ft_ping_asan -v 8.8.8.8`, con el truco del
  `IP_TTL=1` temporal de la tarea 13) — la parte del código con más
  cálculos de offsets anidados (cabecera IP + ICMP + IP embebida + ICMP
  embebido en `validate_packet()`/`print_verbose()`) — también limpio,
  sin accesos inválidos detectados.

(El aviso `malloc: nano zone abandoned due to inability to reserve vm
space` que aparece al ejecutar con `sudo` es un mensaje benigno del
asignador de memoria de macOS en combinación con `sudo`+ASan, no un
fallo del programa.)

El binario `ft_ping_asan` es solo de prueba, no se añade al repositorio.

## Limpieza de los dos pendientes de baja prioridad del capítulo 12

- **`gettimeofday()` sin comprobar** en `build_packet()`/
  `get_rtt_from_packet()`: se decide dejarlo así. Comprobar una llamada
  que en la práctica no puede fallar en un sistema normal añadiría ruido
  sin beneficio real — no es una llamada de red ni depende de recursos
  externos que puedan agotarse.
- **`send_packet()` devolvía siempre `1`**, un valor que nadie
  comprobaba en ningún sitio: era código muerto. Cambiada la firma a
  `void`, tanto en `packet_manager.c` como en el prototipo de
  `ft_ping.h`. La llamada en `main()` (`send_packet(&config, packet);`)
  no necesitaba cambios, ya que nunca usaba el valor de retorno.

## Auditoría final de los cinco archivos + cabecera

Repaso completo de `main.c`, `setup.c`, `packet_manager.c`, `printers.c`,
`stats.c` y `ft_ping.h` de arriba a abajo, sin hallazgos nuevos más allá
de lo ya documentado en capítulos anteriores: offsets de
`validate_packet()` acotados de forma segura, orden correcto de
`memset`/`memcpy`/cálculo de checksum en `build_packet()`, y manejo de
`SIGINT` sin fugas de estado en `receival_loop()`/`main()`. Compilación
final limpia con `-Wall -Wextra -Werror`, sin avisos.
