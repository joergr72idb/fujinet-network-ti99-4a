# Plan: fujinet-network for the TI-99/4A + TIPI (idea of 2026-12-31)

The TCP client is built; the notes at the end say what is done and what comes next.

The same calls as fujinet-lib (`network_open`, `network_read_nb`, ...), carried out by a TIPI
(Raspberry Pi on the TI). Third of its kind after fujinet-network-cpc (M4) and
fujinet-network-zx-spectrum (Spectranet): own code, same names, constants and behaviour.
A program written for FujiNet would then also run on a TI with a TIPI.

Read in the source of github.com/jedimatt42/tipi, b813d19 (29 Nov 2026).

## How a TI program talks to the TIPI

- Find the card: CRU >1000 to >1F00, switch each card's ROM on, look for the device name `TIPI`.
- The card's ROM has two entry points: `@>4010` receive a message, `@>4012` send one
  (examples/telnet/tipi_msg.c; examples/ is UNLICENSE). Workspace >83E0, length in R0, address in R1.
- TCP = message `>22, handle, command, data` (services/TiSocket.py):

| Command | Data | Answer |
|---|---|---|
| 1 open | `host:port` | 255 or 0 |
| 2 close | - | 255 |
| 3 write | bytes | 255 or 0 |
| 4 read | maximum, 2 bytes | what is there, maybe nothing |
| 5 bind, 6 unbind, 7 accept | `*:port` | 255 or 0; accept: the new handle |

- `>23` is the same for UDP, `>24` for TLS. HTTP exists as a file (`PI.HTTP://...`).

## What maps easily

open, write, close, units N1: to N4:, host names, TCP server (accept), line end translation.
UDP and TLS would be new compared with the CPC and Spectrum versions.

## Problems found while reading

1. **End of connection is invisible.** Read answers "nothing" both when no data is there and when the other
   side has closed (`recv` gives an empty result, treated like EAGAIN). `network_status` could not report
   "disconnected" (error 136). Ways out: a write that fails; a time limit; a small extension on the Pi
   (CustomExtensions.py loads plugins); or a change offered to the TIPI project.
2. **A read error looks like data:** the answer is one byte 0, the same as a received 0.
3. **No "how many bytes are waiting":** the library has to read ahead into a buffer per unit
   (the Spectrum version has 256 bytes per unit) and that costs scarce RAM.
4. open waits until the connection stands or fails; the TI stands still meanwhile.
5. The ROM calls use GPL workspace >83E0 and set the workspace back to >8300; interrupts have to be off.

## Testing without hardware

MAME has a TIPI card (`-ioport:peb:slotN tipi -conn rpi.localhost`), and TIPI's services run on a normal
Linux PC (`emulation/local/setup.sh`, `run.sh`, websocket on port 9901). So: program in MAME -> TIPI service on this
PC -> test server, the same closed loop as `make test` in the other two. The card needs its ROM: buildable
from hardware/dsr with xdt99 (UNLICENSE). To check: does the build match what MAME expects, and does
MAME's card work without a window. The Pi's services listen on the network: bind to this PC only.

## Steps

1. TIPI's own telnet example in MAME against a local server: does the chain work?
2. TCP client: init, open, status, read, write, close. Tests T1 to T3 of the CPC version.
3. Problem 1, then server and translation, tests T4 to T7.
4. HTTP (own, over TCP, from the CPC version), JSON. 5. Quest of the Four client.

## Licences

TI side of TIPI (hardware, examples, clients): UNLICENSE. Pi side: GPL-3. This library: GPL-3 like its siblings.

## Proof from outside (31 Dec 2026)

A FujiNet game already runs on a TI-99/4A with a TIPI: Battleship, posted on AtariAge (topic 391461), EA5 program files
without source or licence, so nothing is copied from it. Its machine code uses the same way as planned here:
`@>4010` / `@>4012`, message `>22` for TCP and `>24` for TLS, one connection (handle 1), at most 122 bytes per write,
and its own HTTP/1.0 on top. How it notices the end of an answer (problem 1) was not looked at.

## Step 1 done (31 Dec 2026): TIPI's telnet runs in MAME

TIPI's ready-made program (`setup/bin/NET/TELNET`, EA5) in the kit's MAME, through the emulated TIPI card and TIPI's own
service on this PC, to a TCP server on this PC: connect, text in both directions, refused connection ("Error connecting").
The kit does the same now with `TIPI=1`: `tools/setup-tipi.sh`, `tools/tipi.sh` (only 127.0.0.1, `TIPI_BIND_LOCAL=1`).

- The card's ROM is built from hardware/dsr with xdt99. MAME reports a wrong checksum (the build date is in the ROM), and runs.
- `-conn rpi.localhost` needs an empty file `rpi.localhost` in the current folder.
- Problem 1 is confirmed: after the server closed, every read is an ordinary empty answer. The first write after that
  still succeeds, the next one fails; the telnet program notices only then.

Ways out, best first: (a) offer TIPI a small "status" command for `>22` (look at the socket with MSG_PEEK);
(b) a plugin: one Python file in the TIPI's `PLUGINS` folder with its own sockets and a status command, needs no change to TIPI;
(c) without both: Content-Length in HTTP and a time limit.

## Step 2 done (31 Dec 2026): TCP client

`src/fujinet-network.c` + `plugin/26.py`, `make test` passes without and with the plugin. The plugin adds command 8 to TIPI's
own message `>22` and does not use a message type of its own: a TIPI takes an unknown type for the start of a file request
and waits for a second message, so a TI could not ask safely whether the plugin is there. The same command could be
offered to TIPI itself; then nobody needs the plugin.

Found on the way: libti99ALL's `memcpy` and `memset` lose the last byte (even address, odd length); repaired in the kit.

The Quest of the Four client runs on it in MAME (31 Dec 2026, `quest-of-the-four/clients/ti99`).

Next: TCP server (TIPI's commands 5 to 7), HTTP and JSON from the CPC version.
