# ft_ping

### Description

**ft_ping** is a 42 School project that consists of recoding the `ping`
command from scratch in C, using raw ICMP sockets. The reference
implementation is [inetutils-2.0](https://ftp.gnu.org/gnu/inetutils/),
and the output format is expected to match it closely (except for the
RTT line and reverse DNS resolution).

Through this project, the following skills can be acquired:
- **Raw sockets**: opening and using an `AF_INET`/`SOCK_RAW` ICMP
  socket, which requires elevated privileges.
- **ICMP protocol (RFC 792)**: building and parsing Echo Request/Reply
  packets, as well as ICMP error messages (Destination Unreachable,
  Time Exceeded...) and the original packet copy embedded in them.
- **Internet checksum (RFC 1071)**: implementing the 16-bit one's
  complement checksum algorithm used by both IP and ICMP.
- **Network byte order & portability**: handling endianness (`htons`/
  `ntohs`) and working around the differences between the BSD
  (`struct icmp`/`struct ip`, macOS) and glibc (`struct icmphdr`/
  `struct iphdr`, Linux) header layouts by defining portable custom
  structs.
- **Address resolution**: using `getaddrinfo()`/`gai_strerror()` to
  accept both a plain IPv4 address and a hostname (FQDN) as target.
- **Signal handling**: catching `SIGINT` with a `volatile sig_atomic_t`
  flag so the program can print a final summary and exit cleanly
  instead of being killed abruptly.
- **Round-trip time & statistics**: measuring RTT with `gettimeofday()`
  and computing min/avg/max/stddev incrementally (running sum and sum
  of squares), without storing the full history of samples.

> [!IMPORTANT]
> Per the subject's rules, using the system `ping` or the source code of
> any standard `ping` implementation is forbidden. This project only
> uses libc.

### Prerequisites

Creating a raw ICMP socket requires elevated privileges. Run the binary
with `sudo`, or grant it the capability directly on Linux instead:

```bash
sudo setcap cap_net_raw+ep ./ft_ping
```

The project targets a Debian VM (kernel > 3.14), but it also builds and
runs on macOS for local development.

### Usage

Compile with the provided Makefile:

```bash
make
```

Then run it against an IPv4 address or a hostname:

```bash
sudo ./ft_ping <destination>
```

Available options:

| Option | Description |
|--------|--------------|
| `-v`   | Verbose: also print details about ICMP errors linked to a packet (e.g. Destination Unreachable, Time Exceeded), without stopping the program. |
| `-?`   | Print usage/help and exit. |

### Examples of Execution

**Normal session**, interrupted with `Ctrl+C`:

```
$ sudo ./ft_ping google.com
PING google.com (216.58.206.14): 56 data bytes
64 bytes from 216.58.206.14: icmp_seq=1 ttl=118 time=17.989 ms
64 bytes from 216.58.206.14: icmp_seq=2 ttl=118 time=18.431 ms
64 bytes from 216.58.206.14: icmp_seq=3 ttl=118 time=17.391 ms
^C
--- google.com ping statistics ---
3 packets transmitted, 3 packets received, 0% packet loss
round-trip min/avg/max/stddev = 17.419/17.963/18.467/0.429 ms
```

**Verbose mode (`-v`)**, showing a genuine ICMP error (forced here by
lowering the outgoing TTL, as the subject itself suggests):

```
$ sudo ./ft_ping -v 8.8.8.8
PING 8.8.8.8 (8.8.8.8): 56 data bytes
92 bytes from 104.28.0.0: Time to live exceeded
92 bytes from 104.28.0.0: Time to live exceeded
^C
--- 8.8.8.8 ping statistics ---
2 packets transmitted, 0 packets received, 100% packet loss
```

**Host that never replies**, no crash, no `nan` in the summary:

```
$ sudo ./ft_ping nintendo.es
PING nintendo.es (52.58.23.29): 56 data bytes
^C
--- nintendo.es ping statistics ---
2 packets transmitted, 0 packets received, 100% packet loss
```

**Running without privileges**:

```
$ ./ft_ping google.com
ft_ping: Lacking privilege for icmp socket.
```

**Unresolvable hostname**:

```
$ sudo ./ft_ping this-does-not-exist.invalid
ft_ping: unknown host
```

### Project status

- [x] Mandatory part: argument parsing (`-v`, `-?`), IPv4/hostname
      resolution, raw ICMP socket, packet building and checksum, send/
      receive loop with `SIGINT` handling, per-packet and summary
      output matching inetutils-2.0, verbose ICMP error reporting,
      robust error handling.
- [ ] Bonus part (`-n`, `-s`, `-w`, `-W`, `-l`, `-f`, `-p`, `-T`,
      `--ttl`, `-r`, `--ip-timestamp`) — only evaluated once the
      mandatory part is deemed perfect.
