# fujinet-network for the TI-99/4A + TIPI

> **Made with AI:** most of this project was built together with Claude, Anthropic's AI assistant:
> much of the code, the documentation and the texts. The idea, the testing and the decisions about
> what goes in are mine. If you'd rather not spend your time on AI-assisted work, that's completely
> fine - thanks for stopping by!

> **Not an official FujiNet project, and not one of TIPI.** This is a private experiment, not made or endorsed by
> the FujiNet team or by the makers of the TIPI.

The network functions of FujiNet's [fujinet-lib](https://github.com/FujiNetWIFI/fujinet-lib) for the **TI-99/4A** with
a [TIPI](https://github.com/jedimatt42/tipi) (a Raspberry Pi on the TI), in C for GCC. A program written for the
FujiNet on the Atari, C64 or Apple II uses the same calls on the TI:

```c
#include "fujinet-network.h"

network_init();
network_open("N1:TCP://bbs.example.org:6502/", OPEN_MODE_RW, OPEN_TRANS_NONE);
network_write("N1:", "HELLO\r\n", 7);
network_status("N1:", &waiting, &connected, &err);
n = network_read_nb("N1:", buf, waiting);
network_close("N1:");
```

It is own code with the same names, constants and behaviour, and contains no fujinet-lib code; the sister of
[fujinet-network-cpc](https://github.com/joergr72idb/fujinet-network-cpc) and
[fujinet-network-zx-spectrum](https://github.com/joergr72idb/fujinet-network-zx-spectrum).

**First version, 2026-12-31: tested in the emulator only, not on a real TI with a TIPI.**

## What works

| | |
|---|---|
| `network_init` | finds the TIPI (`FN_ERR_NO_DEVICE` without one) and its plugin |
| `network_open` | `Nx:TCP://host:port/`, host name or address, waits for the connection |
| `network_status` | bytes waiting (up to 256 per unit), connected, error (136 = end of data) |
| `network_read_nb`, `network_read` | wait for at least one byte / for all of them |
| `network_write`, `network_close`, `network_unit`, `nw_status` / `fn_network_*` | |
| Translation | `OPEN_TRANS_CR`, `_LF`, `_CRLF`: line ends to and from the TI's CR (not `_PET`) |

Units `N1:`-`N4:` (`N:` = `N1:`). Not yet: TCP server, HTTP, JSON, UDP, TLS: `FN_ERR_BAD_CMD` with
`NETWORK_ERROR_NOT_IMPLEMENTED`.

## The plugin: when the other side closes

A TIPI does not tell the TI that the other side has closed the connection: it looks the same as "no data yet".
[plugin/26.py](plugin/26.py) adds that answer. **Copy it to the TIPI's disk as `PLUGINS/26.py`**
(`/home/tipi/tipi_disk/PLUGINS` on the Raspberry Pi) and restart the TIPI. TIPI itself is not changed.

| | with the plugin | without |
|---|---|---|
| `fn_tipi_eof` | 1 | 0 |
| the other side has closed | seen at once: error 136, `connected` = 0 | `connected` stays 1 until a write fails, often the second one |
| waiting reads | until data or the end | give up after `fn_tipi_timeout` seconds without a byte (15), error 138, the unit stays open |
| unknown host name | error 201 | error 200, as for a refused connection |
| connection broken off (reset) | the end | may give one extra byte 0 first |

A program that knows how much to expect works without it, too. Chat and telnet want the plugin.

## Building

It needs the kit `development-kit-ti99-4a-and-tipi` next to this folder, with its `tools/setup-tipi.sh`.

```sh
../development-kit-ti99-4a-and-tipi/tools/ticc.sh GAME1 "MY GAME" main.c src/fujinet-network.c -Iinclude
make test       # the tests in the kit's MAME, without and with the plugin, about half a minute
```

A program with one connection saves 800 bytes of variables with `-DFN_UNITS=1`.

The tests are the TCP client tests of the Spectrum version (reading and writing in pieces, waiting reads, host
names, line ends, error cases), and a server that closes and three connections at the same time.

[PLAN.md](PLAN.md) has the notes on the TIPI's messages and the next steps.

## Licence

GPL-3.0-or-later, see [LICENSE](LICENSE).
