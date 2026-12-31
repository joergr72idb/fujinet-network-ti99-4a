/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 joergr72idb - see LICENSE */
/* fntest - tests fujinet-network on the TI-99/4A + TIPI against test/testserver.py: the TCP client
 * tests of fujinet-network-zx-spectrum, the same code apart from the screen output, and what is
 * different on a TIPI without the plugin (fn_tipi_eof = 0). Each result goes to the screen and over a second
 * connection (N2:) to the test server, which prints a summary. Build and run: make test
 */
#include <conio.h>
#include <stdarg.h>
#include <string.h>
#include <vdp.h>
#include "fujinet-network.h"

#ifndef SERVER_HOST
#define SERVER_HOST "127.0.0.1"
#endif
#ifndef SERVER_PORT
#define SERVER_PORT 6510
#endif
#ifndef PLUGIN
#define PLUGIN 1                        /* what fn_tipi_eof should be */
#endif
#ifndef TEST_NAME
#define TEST_NAME "localhost"           /* T4: a name the Raspberry Pi knows */
#endif

static char spec[64], rspec[64], line[80];
static uint8_t buf[1500];
static uint8_t failed;
static uint8_t at_end;                  /* the err at the end of a connection */

#define show(s) cprintf("%s", s)

/* libti99ALL has no sprintf(): %s %u %d are enough here */
static void sprintf(char *to, const char *f, ...)
{
    const char *s;
    va_list a;

    va_start(a, f);
    for (; *f; ++f) {
        if (*f != '%') {
            *to++ = *f;
            continue;
        }
        ++f;
        s = *f == 's' ? va_arg(a, const char *) : *f == 'u' ? uint2str(va_arg(a, unsigned)) : int2str(va_arg(a, int));
        while (*s)
            *to++ = *s++;
    }
    va_end(a);
    *to = 0;
}

static void report(const char *name, uint8_t ok, const char *detail)
{
    sprintf(line, "%s %s %s\n", ok ? "PASS" : "FAIL", name, detail);
    show(line);
    network_write(rspec, line, strlen(line));
    if (!ok)
        failed = 1;
}

static uint8_t pattern(uint16_t i, uint8_t seed)
{
    return (uint8_t)(i * 7 + seed);
}

static FN_ERR open_test(const char *unit, const char *cmd)
{
    FN_ERR e;

    sprintf(spec, "%s:TCP://%s:%u/", unit, SERVER_HOST, SERVER_PORT);
    e = network_open(spec, OPEN_MODE_RW, OPEN_TRANS_NONE);
    if (e == FN_ERR_OK)
        network_write(spec, cmd, strlen(cmd));
    return e;
}

/* T1: 3000 bytes from the server, read the RGB way (status, then read_nb), then EOF */
static void t1(void)
{
    uint16_t bw, n = 0, maxbw = 0;
    uint8_t c, err, ok = 1;
    int16_t r, i;
    char d[40];

    if (open_test("N1", "T1\n") != FN_ERR_OK) {
        report("T1", 0, "open");
        return;
    }
    for (;;) {
        if (network_status(spec, &bw, &c, &err) != FN_ERR_OK) {
            ok = 0;
            break;
        }
        if (bw > maxbw)
            maxbw = bw;
        if (!bw) {
            if (!c || (!fn_tipi_eof && n >= 3000))
                break;
            continue;
        }
        r = network_read_nb(spec, buf, bw > 100 ? 100 : bw);
        for (i = 0; i < r; ++i, ++n)
            if (buf[i] != pattern(n, 3))
                ok = 0;
    }
    sprintf(d, "bytes=%u maxbw=%u err=%u", n, maxbw, err);
    report("T1", ok && n == 3000 && err == at_end && maxbw <= 256, d);
    network_close(spec);
}

/* T2: 2000 bytes to the server in pieces of different sizes, it answers OK2 */
static void t2(void)
{
    static const uint16_t sizes[] = { 1, 99, 1400, 500 };
    uint16_t i, n = 0, k;
    int16_t r;
    char d[40];

    if (open_test("N1", "T2\n") != FN_ERR_OK) {
        report("T2", 0, "open");
        return;
    }
    for (k = 0; k < 4; ++k) {
        for (i = 0; i < sizes[k]; ++i)
            buf[i] = pattern(n + i, 5);
        if (network_write(spec, buf, sizes[k]) != FN_ERR_OK) {
            sprintf(d, "write %u bytes failed after %u", sizes[k], n);
            report("T2", 0, d);
            network_close(spec);
            return;
        }
        n += sizes[k];
    }
    r = network_read(spec, buf, 4);
    buf[r > 0 ? r : 0] = 0;
    sprintf(d, "sent=%u answer=%d", n, r);
    report("T2", n == 2000 && r == 4 && !memcmp(buf, "OK2\n", 4), d);
    network_close(spec);
}

/* T3: network_read waits for 500 bytes sent in slow pieces, then 0 at EOF */
static void t3(void)
{
    uint16_t i;
    int16_t r, r2;
    uint8_t ok = 1;
    char d[40];

    if (open_test("N1", "T3\n") != FN_ERR_OK) {
        report("T3", 0, "open");
        return;
    }
    r = network_read(spec, buf, 500);
    for (i = 0; i < 500; ++i)
        if (buf[i] != pattern(i, 9))
            ok = 0;
    r2 = network_read(spec, buf, 10);
    sprintf(d, "read=%d then=%d err=%u", r, r2, fn_network_error);
    report("T3", ok && r == 500 && r2 == 0
           && fn_network_error == (fn_tipi_eof ? NETWORK_ERROR_END_OF_FILE : NETWORK_ERROR_GENERAL_TIMEOUT), d);
    network_close(spec);
}

/* T4: a host name instead of an address (TEST_NAME, through the Raspberry Pi), unit N3 */
static void t4(void)
{
    int16_t r = -1;
    char d[40];

    sprintf(spec, "N3:TCP://%s:%u/", TEST_NAME, SERVER_PORT);
    if (network_open(spec, OPEN_MODE_RW, OPEN_TRANS_NONE) == FN_ERR_OK) {
        network_write(spec, "T4\n", 3);
        r = network_read(spec, buf, 3);
    }
    sprintf(d, "read=%d", r);
    report("T4", r == 3 && !memcmp(buf, "HI\n", 3), d);
    network_close(spec);
}

/* T6/T7: translation of line ends - LF, and CR LF (one split over two sends) */
static void trans_test(const char *name, uint8_t trans, const char *cmd, const char *want,
                       const char *send)
{
    uint16_t bw;
    uint8_t c, err, ok;
    int16_t r, n = strlen(want);
    char d[60];

    sprintf(spec, "N1:TCP://%s:%u/", SERVER_HOST, SERVER_PORT);
    if (network_open(spec, OPEN_MODE_RW, trans) != FN_ERR_OK) {
        report(name, 0, "open");
        return;
    }
    network_write(spec, cmd, strlen(cmd));      /* "T6\r" goes as "T6\n" (T7: "T7\r\n") */
    r = network_read(spec, buf, n);
    buf[r > 0 ? r : 0] = 0;
    ok = r == n && !strcmp((char *)buf, want);
    network_status(spec, &bw, &c, &err);
    ok &= bw == 0;                      /* nothing more waiting: the count was exact */
    ok &= network_write(spec, send, strlen(send)) == FN_ERR_OK;
    r = network_read(spec, buf + 100, 3);
    ok &= r == 3 && !memcmp(buf + 100, "OK\r", 3);
    sprintf(d, "r=%d bw=%u", r, bw);
    report(name, ok, d);
    network_close(spec);
}

/* T8: the server closes after BYE. Writing then fails: at once with the plugin, without it after some writes. */
static void t8(void)
{
    uint16_t bw, i;
    uint8_t c, err;
    int16_t r;
    char d[40];

    if (open_test("N1", "T8\n") != FN_ERR_OK) {
        report("T8", 0, "open");
        return;
    }
    r = network_read(spec, buf, 4);
    network_read(spec, buf + 10, 1);    /* waits for the end (or the time limit) */
    for (i = 0; i < 200 && network_write(spec, "x", 1) == FN_ERR_OK; ++i)
        ;
    network_status(spec, &bw, &c, &err);
    sprintf(d, "r=%d writes=%u c=%u err=%u", r, i, c, err);
    report("T8-closed", r == 4 && !memcmp(buf, "BYE\n", 4) && !c && err == NETWORK_ERROR_END_OF_FILE
           && (fn_tipi_eof ? i == 0 : i < 200), d);
    network_close(spec);
}

/* T9: four units at the same time, every one gets its own bytes (N2: is the report) */
static void t9(void)
{
    static const char *const unit[3] = { "N1:", "N3:", "N4:" };
    uint8_t i, ok = 1;
    char d[40];

    for (i = 0; i < 3; ++i) {
        sprintf(spec, "%sTCP://%s:%u/", unit[i], SERVER_HOST, SERVER_PORT);
        ok &= network_open(spec, OPEN_MODE_RW, OPEN_TRANS_NONE) == FN_ERR_OK;
    }
    for (i = 0; i < 3; ++i) {
        d[0] = 'T'; d[1] = '9'; d[2] = ' '; d[3] = 'a' + i; d[4] = '\n';
        ok &= network_write(unit[i], d, 5) == FN_ERR_OK;
    }
    for (i = 3; i--; ) {                /* read in another order */
        ok &= network_read(unit[i], buf, 300) == 300;
        ok &= buf[0] == 'a' + i && buf[299] == 'a' + i;
        network_close(unit[i]);
    }
    report("T9-units", ok, "");
}

static void expect(const char *name, const char *s, uint8_t mode, uint8_t trans, FN_ERR want, uint8_t code)
{
    FN_ERR e = network_open(s, mode, trans);
    char d[40];

    sprintf(d, "e=%u err=%u", e, fn_network_error);
    report(name, e == want && (!code || fn_network_error == code), d);
    network_close(s);
}


int main(void)
{
    uint16_t bw;
    uint8_t c, err;
    char d[40];

    set_text();
    charsetlc();
    VDP_SET_REGISTER(VDP_REG_COL, COLOR_WHITE << 4 | COLOR_DKBLUE);
    clrscr();
    show("FNTEST - fujinet-network + TIPI\n");
    if (network_init() != FN_ERR_OK) {
        show("FAIL init: no TIPI\n");
        for (;;);
    }
    fn_tipi_timeout = 2;
    at_end = fn_tipi_eof ? NETWORK_ERROR_END_OF_FILE : NETWORK_SUCCESS;
    sprintf(rspec, "N2:TCP://%s:%u/", SERVER_HOST, SERVER_PORT);
    if (network_open(rspec, OPEN_MODE_RW, OPEN_TRANS_NONE) != FN_ERR_OK) {
        cprintf("FAIL no test server at %s:%u\n", SERVER_HOST, SERVER_PORT);
        for (;;);
    }
    network_write(rspec, "REPORT\n", 7);
    report("init", fn_tipi_eof == PLUGIN, fn_tipi_eof ? "with the plugin" : "without the plugin");

    t1();
    t2();
    t3();
    t4();
    trans_test("T6-trans-lf", OPEN_TRANS_LF, "T6\r", "L1\rL2\r", "X\rY\r");
    trans_test("T7-trans-crlf", OPEN_TRANS_CRLF, "T7\r", "A\rB\rC\rD\n", "Q\r");
    t8();
    t9();
    sprintf(spec, "N1:TCP://127.0.0.1:%u/", SERVER_PORT + 1);   /* nobody listens there */
    expect("refused", spec, OPEN_MODE_RW, OPEN_TRANS_NONE, FN_ERR_IO_ERROR, NETWORK_ERROR_CONNECTION_REFUSED);
    expect("no-host", "N1:TCP://nosuch.invalid:80/", OPEN_MODE_RW, OPEN_TRANS_NONE,
           FN_ERR_IO_ERROR, fn_tipi_eof ? NETWORK_ERROR_NETWORK_UNREACHABLE : NETWORK_ERROR_CONNECTION_REFUSED);
    expect("unit5", "N5:TCP://127.0.0.1:80/", OPEN_MODE_RW, OPEN_TRANS_NONE,
           FN_ERR_BAD_CMD, NETWORK_ERROR_INVALID_DEVICESPEC);
    expect("no-http", "N1:HTTP://127.0.0.1/", OPEN_MODE_HTTP_GET, OPEN_TRANS_NONE,
           FN_ERR_BAD_CMD, NETWORK_ERROR_NOT_IMPLEMENTED);
    expect("no-port", "N1:TCP://127.0.0.1/", OPEN_MODE_RW, OPEN_TRANS_NONE,
           FN_ERR_BAD_CMD, NETWORK_ERROR_INVALID_DEVICESPEC);
    expect("no-server", "N1:TCP://:6514/", OPEN_MODE_RW, OPEN_TRANS_NONE,
           FN_ERR_BAD_CMD, NETWORK_ERROR_NOT_IMPLEMENTED);
    expect("trans-pet", "N1:TCP://127.0.0.1:80/", OPEN_MODE_RW, OPEN_TRANS_PET,
           FN_ERR_BAD_CMD, NETWORK_ERROR_NOT_IMPLEMENTED);
    sprintf(d, "r=%d", network_read_nb("N4:", buf, 10));
    report("not-open", network_read_nb("N4:", buf, 10) < 0
           && network_status("N4:", &bw, &c, &err) != FN_ERR_OK, d);

    sprintf(line, "DONE %s\n", failed ? "FAIL" : "PASS");
    show(line);
    network_write(rspec, line, strlen(line));
    network_close(rspec);
    for (;;);
}
