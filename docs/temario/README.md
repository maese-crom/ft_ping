# Temario ft_ping

Índice de capítulos de teoría, uno por tarea del roadmap. Cada archivo se va
rellenando con lo interesante que sale en la conversación, en formato Q&A,
a medida que avanzamos por esa tarea.

1. [Teoría: protocolo ICMP y formato de paquete](01-teoria-icmp.md)
2. [Parsing de argumentos (-v, -?, destino)](02-parsing-argumentos.md)
3. [Resolución de dirección (IPv4/hostname)](03-resolucion-direccion.md)
4. [Raw socket ICMP y permisos](04-raw-socket-permisos.md)
5. [Construcción del paquete Echo Request + checksum](05-paquete-echo-checksum.md)
6. [Envío del paquete y timestamp de salida](06-envio-timestamp.md)
7. [Recepción y parsing de la respuesta](07-recepcion-parsing.md)
8. [Validación de respuesta y cálculo del RTT](08-validacion-rtt.md)
9. [Bucle principal y manejo de SIGINT](09-bucle-sigint.md)
10. [Formato de salida por paquete](10-formato-salida.md)
11. [Estadísticas finales (resumen al terminar)](11-estadisticas-finales.md)
12. [Manejo robusto de errores (sin crashes)](12-manejo-errores.md)
13. [Opción -v en detalle (verbose)](13-verbose.md)
14. [Validación cruzada con ping/inetutils-2.0](14-validacion-cruzada.md)
15. [Revisión de memoria (valgrind) y limpieza final](15-valgrind-limpieza.md)
16. [Bonus: -n y -s (numeric only, packet size)](16-bonus-n-s.md)
17. [Bonus: -w y -W (deadline, timeout)](17-bonus-w-W.md)
18. [Bonus: -l y -f (preload, flood)](18-bonus-l-f.md)
19. [Bonus: -p, -T y --ttl (pattern, timestamp option, TTL)](19-bonus-p-T-ttl.md)
20. [Bonus: -r y --ip-timestamp (bypass routing, ip timestamp)](20-bonus-r-ip-timestamp.md)
