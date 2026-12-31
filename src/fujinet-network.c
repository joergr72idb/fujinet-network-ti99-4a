/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 joergr72idb - see LICENSE */
/* fujinet-network for the TI-99/4A + TIPI: see include/fujinet-network.h
 *
 * One TIPI socket per unit (its handle is the unit's number). A request is a message to the
 * Raspberry Pi and its answer: >22, handle, command, data (services/TiSocket.py in TIPI). The TIPI card's
 * ROM has the two routines for it, @>4012 send and @>4010 receive; they work in the GPL workspace.
 *
 * Nothing says how many bytes are waiting, and a program wants to know that before it reads: so
 * fill() takes what is there into the unit's buffer. The buffer's fill is the "bytes waiting".
 *
 * TIPI's "read" answers with nothing both when nothing has arrived and when the other side has
 * closed. The plugin (plugin/26.py) adds the command 8 to >22: 'S', connected, bytes waiting. A TIPI without
 * it answers with one byte 0, as to every command it does not know.
 *
 * Same behaviour as fujinet-network-zx-spectrum, whose TCP client tests (test/fntest.c) run here too.
 */
#include <string.h>
#include "fujinet-network.h"

#ifndef FN_RXBUF
#define FN_RXBUF 256            /* receive buffer per unit */
#endif
#ifndef FN_TXBUF
#define FN_TXBUF 128            /* bytes sent with one message */
#endif
#ifndef FN_UNITS
#define FN_UNITS 4              /* N1: to N4:; a program with one connection saves memory with -DFN_UNITS=1 */
#endif
#define UNITS    FN_UNITS
#define FN_HOST  64             /* longest host name + 1 */

#define T_TCP    0x22           /* TIPI's messages: TCP */
#define T_OPEN   1
#define T_CLOSE  2
#define T_WRITE  3
#define T_READ   4
#define T_STATUS 8              /* only with the plugin */

typedef struct {
    uint8_t open;               /* the unit is open */
    uint8_t closed;             /* the other side has closed (what it sent can still be read) */
    uint8_t trans;              /* OPEN_TRANS_*: line ends translated (CR is the TI's) */
    uint8_t lastcr;             /* OPEN_TRANS_CRLF: the last byte received was a CR */
    uint16_t start, len;        /* buffered bytes: rx[start .. start+len) */
    uint8_t rx[FN_RXBUF];
} Unit;

NetworkStatus nw_status;
uint8_t fn_tipi_eof;
uint16_t fn_tipi_timeout = 15;

static Unit units[UNITS];
static uint16_t crubase;        /* the TIPI card; 0 = not found (yet) */
static uint8_t msg[3 + FN_TXBUF];

/* ---- the TIPI card --------------------------------------------------------------------- */

#define WORD(a) (*(volatile uint16_t *)(a))
#define BYTE(a) (*(volatile uint8_t *)(a))

static void card_on(uint16_t base)
{
    __asm__ volatile("mov %0,r12\n\tsbo 0" : : "r"(base) : "r12", "cc", "memory");
}

static void card_off(uint16_t base)
{
    __asm__ volatile("mov %0,r12\n\tsbz 0" : : "r"(base) : "r12", "cc", "memory");
}

/* sends n bytes and takes the answer to `in`: its length. The caller asks for no more than fits. */
static uint16_t talk(const uint8_t *out, uint16_t n, uint8_t *in)
{
    uint16_t mask;

    /* the console's interrupt routine uses the same workspace and may not run now */
    __asm__ volatile("stst %0\n\tlimi 0" : "=r"(mask) : : "cc", "memory");
    card_on(crubase);
    WORD(0x83E0) = n;
    WORD(0x83E2) = (uint16_t)out;
    __asm__ volatile("lwpi >83E0\n\tmov @>4012,r4\n\tbl *r4\n\tlwpi >8300" : : : "cc", "memory");
    WORD(0x83E0) = 0;
    WORD(0x83E2) = (uint16_t)in;
    __asm__ volatile("lwpi >83E0\n\tmov @>4010,r4\n\tbl *r4\n\tlwpi >8300" : : : "cc", "memory");
    n = WORD(0x83E0);
    card_off(crubase);
    if ((mask & 15) >= 2)
        __asm__ volatile("limi 2" : : : "cc", "memory");
    return n;
}

/* a request without data to a unit: the first byte of the answer. Not for T_READ. */
static uint8_t ask(uint8_t unit, uint8_t command)
{
    msg[0] = T_TCP;
    msg[1] = unit;
    msg[2] = command;
    talk(msg, 3, msg);
    return msg[0];
}

/* the card at this CRU address is a TIPI: the first device in its ROM's list has this name */
static uint8_t is_tipi(uint16_t base)
{
    static const uint8_t name[5] = { 4, 'T', 'I', 'P', 'I' };
    uint16_t at;
    uint8_t i = 0;

    card_on(base);
    if (BYTE(0x4000) == 0xAA) {
        at = WORD(0x4008);
        if (at >= 0x4000 && at < 0x5F00)
            while (i < 5 && BYTE(at + 4 + i) == name[i])
                ++i;
    }
    card_off(base);
    return i == 5;
}

FN_ERR network_init(void)
{
    uint16_t base;

    for (base = 0x1000; !crubase && base < 0x2000; base += 0x100)
        if (is_tipi(base)) {
            crubase = base;
            fn_tipi_eof = ask(0, T_STATUS) == 'S';
        }
    return crubase ? FN_ERR_OK : FN_ERR_NO_DEVICE;
}

uint8_t network_unit(const char *devicespec)
{
    if (devicespec[0] != 'N' && devicespec[0] != 'n')
        return 0;
    if (devicespec[1] == ':')
        return 1;
    if (devicespec[1] >= '1' && devicespec[1] <= '9' && devicespec[2] == ':')
        return devicespec[1] - '0';
    return 0;
}

/* behind the next ':' (there is one); libti99ALL has no strchr() */
static const char *behind_colon(const char *s)
{
    while (*s++ != ':')
        ;
    return s;
}

static FN_ERR fail(FN_ERR e, uint8_t code)
{
    nw_status.avail = 0;
    nw_status.status = 0;
    nw_status.errcode = code;
    return e;
}

/* the open unit of a devicespec, or 0 (nw_status says why) */
static Unit *open_unit(const char *devicespec)
{
    uint8_t n = network_unit(devicespec);

    if (n == 0 || n > UNITS || !units[n - 1].open) {
        fail(FN_ERR_IO_ERROR, NETWORK_ERROR_NOT_CONNECTED);
        return 0;
    }
    return &units[n - 1];
}

/* ---- receiving ------------------------------------------------------------------------ */

/* translates the line ends of the n bytes just added at the end of the buffer */
static void translate(Unit *u, uint16_t n)
{
    uint8_t *p, *q, *end, c, t, cr;

    t = u->trans;
    if (t != OPEN_TRANS_LF && t != OPEN_TRANS_CRLF)
        return;
    end = u->rx + u->start + u->len;
    p = q = end - n;
    cr = u->lastcr;
    while (p != end) {
        c = *p++;
        if (c == '\n') {
            if (t == OPEN_TRANS_LF)
                c = '\r';
            else if (cr) {              /* CR LF -> CR (also split over two reads) */
                cr = 0;
                continue;
            }
        }
        cr = c == '\r';
        *q++ = c;
    }
    u->lastcr = cr;
    u->len -= (uint16_t)(end - q);
}

/* takes what has arrived into the unit's buffer, without waiting */
static void fill(Unit *u)
{
    uint8_t unit = (uint8_t)(u - units) + 1, *p;
    uint16_t room, n;

    if (u->closed || u->len == FN_RXBUF)
        return;
    if (u->start) {
        memmove(u->rx, u->rx + u->start, u->len);
        u->start = 0;
    }
    room = FN_RXBUF - u->len;
    if (fn_tipi_eof) {                  /* first ask: is something there, or the end? */
        ask(unit, T_STATUS);
        if (!msg[2] && !msg[3]) {
            u->closed = !msg[1];
            return;
        }
    }
    msg[0] = T_TCP;
    msg[1] = unit;
    msg[2] = T_READ;
    msg[3] = room >> 8;
    msg[4] = room & 0xFF;
    p = u->rx + u->len;
    n = talk(msg, 5, p);
    u->len += n;
    translate(u, n);
}

static void set_status(const Unit *u)
{
    nw_status.avail = u->len;
    nw_status.status = !u->closed;
    nw_status.errcode = u->closed && !u->len ? NETWORK_ERROR_END_OF_FILE : NETWORK_SUCCESS;
}

/* ---- open/close ----------------------------------------------------------------------- */

static uint8_t lower(uint8_t c)
{
    return c >= 'A' && c <= 'Z' ? c + 32 : c;
}

/* length of a case-insensitive prefix of s, or 0 */
static uint8_t prefix(const char *s, const char *pre)
{
    uint8_t i;

    for (i = 0; pre[i]; ++i)
        if (lower(s[i]) != pre[i])
            return 0;
    return i;
}

/* "host[:port][/path]": the host (FN_HOST bytes) and the port; 0 if it is not like that */
static const char *host_port(const char *p, char *host, uint16_t *port)
{
    uint8_t i;

    for (i = 0; *p && *p != ':' && *p != '/'; ++p) {
        if (i == FN_HOST - 1)
            return 0;
        host[i++] = *p;
    }
    host[i] = 0;                        /* "" = listening */
    if (*p == ':') {
        if (*++p < '0' || *p > '9')
            return 0;
        for (*port = 0; *p >= '0' && *p <= '9'; ++p)
            *port = *port * 10 + (*p - '0');
    }
    return *p && *p != '/' ? 0 : p;
}

/* connects the unit; 0 or the error */
static uint8_t connect_to(uint8_t unit, const char *host, const char *port)
{
    uint8_t n = 3;

    msg[0] = T_TCP;
    msg[1] = unit;
    msg[2] = T_OPEN;
    while (*host)                       /* host_port() has checked the length */
        msg[n++] = *host++;
    msg[n++] = ':';
    while (*port >= '0' && *port <= '9' && n < 3 + FN_HOST + 6)
        msg[n++] = *port++;
    talk(msg, n, msg);
    if (msg[0] == 255)
        return 0;
    /* a TIPI says 0 whatever the reason; the plugin says 2 for a name nobody knows */
    return msg[0] == 2 ? NETWORK_ERROR_NETWORK_UNREACHABLE : NETWORK_ERROR_CONNECTION_REFUSED;
}

FN_ERR network_open(const char *devicespec, uint8_t mode, uint8_t trans)
{
    char host[FN_HOST];
    uint8_t n, i, e;
    uint16_t port;
    const char *p;
    Unit *u;

    n = network_unit(devicespec);
    if (n == 0 || n > UNITS)
        return fail(FN_ERR_BAD_CMD, NETWORK_ERROR_INVALID_DEVICESPEC);
    if (network_init() != FN_ERR_OK)
        return fail(FN_ERR_NO_DEVICE, NETWORK_ERROR_NO_DEVICE_AVAILABLE);
    if (trans > OPEN_TRANS_CRLF)        /* PETSCII: not on the TI */
        return fail(FN_ERR_BAD_CMD, NETWORK_ERROR_NOT_IMPLEMENTED);

    p = behind_colon(devicespec);
    if ((i = prefix(p, "tcp://")) == 0
        || (mode != OPEN_MODE_READ && mode != OPEN_MODE_WRITE && mode != OPEN_MODE_RW))
        return fail(FN_ERR_BAD_CMD, NETWORK_ERROR_NOT_IMPLEMENTED);
    p += i;
    port = 0;                           /* TCP needs a port */
    if (host_port(p, host, &port) == 0 || port == 0)
        return fail(FN_ERR_BAD_CMD, NETWORK_ERROR_INVALID_DEVICESPEC);
    if (!host[0])                       /* "TCP://:port/": a server */
        return fail(FN_ERR_BAD_CMD, NETWORK_ERROR_NOT_IMPLEMENTED);

    network_close(devicespec);
    u = &units[n - 1];
    if ((e = connect_to(n, host, behind_colon(p))) != 0)
        return fail(FN_ERR_IO_ERROR, e);
    u->open = 1;
    u->closed = 0;
    u->trans = trans;
    u->lastcr = 0;
    u->start = u->len = 0;
    set_status(u);
    return FN_ERR_OK;
}

FN_ERR network_close(const char *devicespec)
{
    uint8_t n = network_unit(devicespec);

    if (n == 0 || n > UNITS)
        return fail(FN_ERR_BAD_CMD, NETWORK_ERROR_INVALID_DEVICESPEC);
    if (units[n - 1].open) {
        ask(n, T_CLOSE);
        units[n - 1].open = 0;
    }
    return FN_ERR_OK;
}

FN_ERR network_accept(const char *devicespec)
{
    (void)devicespec;
    return fail(FN_ERR_BAD_CMD, NETWORK_ERROR_NOT_IMPLEMENTED);
}

FN_ERR network_close_client(const char *devicespec)
{
    (void)devicespec;
    return fail(FN_ERR_BAD_CMD, NETWORK_ERROR_NOT_IMPLEMENTED);
}

/* ---- status, read, write -------------------------------------------------------------- */

FN_ERR network_status(const char *devicespec, uint16_t *bw, uint8_t *c, uint8_t *err)
{
    Unit *u = open_unit(devicespec);

    if (u) {
        fill(u);
        set_status(u);
    }
    *bw = nw_status.avail;
    *c = nw_status.status;
    *err = nw_status.errcode;
    return u ? FN_ERR_OK : FN_ERR_IO_ERROR;
}

/* copies up to len buffered bytes */
static uint16_t take(Unit *u, uint8_t *buf, uint16_t len)
{
    if (len > u->len)
        len = u->len;
    memcpy(buf, u->rx + u->start, len);
    u->start += len;
    u->len -= len;
    if (!u->len)
        u->start = 0;
    return len;
}

/* waits until there is something in the buffer: 1, or 0 at the end or after fn_tipi_timeout */
static uint8_t wait_data(Unit *u)
{
    uint16_t seconds = 0;
    uint8_t frames = 0;

    for (;;) {
        fill(u);
        if (u->len)
            return 1;
        if (u->closed)
            return 0;
        if (!fn_tipi_eof && fn_tipi_timeout && BYTE(0x8802) & 0x80 && ++frames >= 60) {
            frames = 0;                 /* the video chip's 60 (50) pictures per second */
            if (++seconds >= fn_tipi_timeout)
                return 0;
        }
    }
}

static int16_t read_done(const Unit *u, uint16_t n, uint8_t complete)
{
    set_status(u);
    if (!complete && !u->closed)
        nw_status.errcode = NETWORK_ERROR_GENERAL_TIMEOUT;
    return (int16_t)n;
}

int16_t network_read_nb(const char *devicespec, void *buf, uint16_t len)
{
    Unit *u = open_unit(devicespec);
    uint8_t some;

    if (!u)
        return -(int16_t)FN_ERR_IO_ERROR;
    some = wait_data(u);                /* at least one byte, or the end */
    return read_done(u, take(u, buf, len), some);
}

int16_t network_read(const char *devicespec, void *buf, uint16_t len)
{
    Unit *u = open_unit(devicespec);
    uint16_t n = 0;

    if (!u)
        return -(int16_t)FN_ERR_IO_ERROR;
    while (n < len && wait_data(u))
        n += take(u, (uint8_t *)buf + n, len - n);
    return read_done(u, n, n == len);
}

/* sends the n bytes at msg + 3 */
static FN_ERR send_msg(Unit *u, uint8_t n)
{
    msg[0] = T_TCP;
    msg[1] = (uint8_t)(u - units) + 1;
    msg[2] = T_WRITE;
    talk(msg, 3 + n, msg);
    if (msg[0] == 255)
        return FN_ERR_OK;
    u->closed = 1;                      /* TIPI has closed its socket now, too */
    return fail(FN_ERR_IO_ERROR, NETWORK_ERROR_CONNECTION_RESET);
}

/* sends all of it, with the CRs as LF or CR LF where the unit translates */
FN_ERR network_write(const char *devicespec, const void *buf, uint16_t len)
{
    Unit *u = open_unit(devicespec);
    const uint8_t *p = buf;
    uint8_t n = 0, c;

    if (!u)
        return FN_ERR_IO_ERROR;
    if (u->closed)
        return fail(FN_ERR_IO_ERROR, NETWORK_ERROR_NOT_CONNECTED);
    while (len--) {
        c = *p++;
        if (c == '\r' && (u->trans == OPEN_TRANS_LF || u->trans == OPEN_TRANS_CRLF)) {
            if (u->trans == OPEN_TRANS_CRLF)
                msg[3 + n++] = '\r';
            c = '\n';
        }
        msg[3 + n++] = c;
        if (n >= FN_TXBUF - 1 || !len) {
            if (send_msg(u, n) != FN_ERR_OK)
                return FN_ERR_IO_ERROR;
            n = 0;
        }
    }
    return FN_ERR_OK;
}
