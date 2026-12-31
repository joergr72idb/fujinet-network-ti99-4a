/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 joergr72idb - see LICENSE */
/* fujinet-network.h for the TI-99/4A with a TIPI (GCC for the TMS9900).
 *
 * The same function names, constants and behaviour as the network part of FujiNet's
 * fujinet-lib (github.com/FujiNetWIFI/fujinet-lib), so that a program written for the
 * FujiNet on the Atari, C64 or Apple II builds for the TI too. Underneath it sends TIPI's
 * TCP messages (github.com/jedimatt42/tipi). Own code, not taken from fujinet-lib; the sister of
 * fujinet-network-cpc (CPC + M4) and fujinet-network-zx-spectrum (Spectrum + Spectranet).
 *
 * Supported so far: TCP client connections ("N:TCP://host:port/"), translation of line ends
 * (OPEN_TRANS_CR, _LF, _CRLF; the TI's end of line is CR) and units N1:-N4: (N: = N1:).
 * Everything else (TCP server, HTTP, HTTPS, UDP, TNFS, JSON, PETSCII translation, ...) returns
 * FN_ERR_BAD_CMD with fn_network_error = NETWORK_ERROR_NOT_IMPLEMENTED.
 *
 * The end of a connection: a TIPI does not say when the other side has closed, unless the
 * plugin of this library (plugin/26.py) is in its folder TIPI.PLUGINS. See fn_tipi_eof below.
 */
#ifndef FUJINET_NETWORK_H
#define FUJINET_NETWORK_H

#include <stdint.h>

/* return values of the network_* functions */
enum {
    FN_ERR_OK        = 0x00,
    FN_ERR_IO_ERROR  = 0x01,
    FN_ERR_BAD_CMD   = 0x02,
    FN_ERR_OFFLINE   = 0x03,
    FN_ERR_WARNING   = 0x04,
    FN_ERR_NO_DEVICE = 0x05,
    FN_ERR_UNKNOWN   = 0xff
};
typedef uint8_t FN_ERR;

/* device error codes (fn_network_error, the err of network_status) */
enum {
    NETWORK_SUCCESS                             = 1,
    NETWORK_ERROR_WRITE_ONLY                    = 131,
    NETWORK_ERROR_INVALID_COMMAND               = 132,
    NETWORK_ERROR_READ_ONLY                     = 135,
    NETWORK_ERROR_END_OF_FILE                   = 136,
    NETWORK_ERROR_GENERAL_TIMEOUT               = 138,
    NETWORK_ERROR_GENERAL                       = 144,
    NETWORK_ERROR_NOT_IMPLEMENTED               = 146,
    NETWORK_ERROR_INVALID_DEVICESPEC            = 165,
    NETWORK_ERROR_ACCESS_DENIED                 = 167,
    NETWORK_ERROR_FILE_NOT_FOUND                = 170,
    NETWORK_ERROR_CONNECTION_REFUSED            = 200,
    NETWORK_ERROR_NETWORK_UNREACHABLE           = 201,
    NETWORK_ERROR_CONNECTION_RESET              = 204,
    NETWORK_ERROR_CONNECTION_ALREADY_IN_PROGRESS = 205,
    NETWORK_ERROR_NOT_CONNECTED                 = 207,
    NETWORK_ERROR_SERVER_NOT_RUNNING            = 208,
    NETWORK_ERROR_NO_CONNECTION_WAITING         = 209,
    NETWORK_ERROR_INVALID_USERNAME_OR_PASSWORD  = 212,
    NETWORK_ERROR_COULD_NOT_PARSE_JSON          = 213,
    NETWORK_ERROR_CLIENT_GENERAL                = 214,
    NETWORK_ERROR_SERVER_GENERAL                = 215,
    NETWORK_ERROR_NO_DEVICE_AVAILABLE           = 216,
    NETWORK_ERROR_COULD_NOT_ALLOCATE_BUFFERS    = 255
};

#define OPEN_MODE_READ          (0x04)
#define OPEN_MODE_WRITE         (0x08)
#define OPEN_MODE_RW            (0x0C)

/* HTTP (not implemented on the TIPI yet: network_open returns FN_ERR_BAD_CMD with
   NETWORK_ERROR_NOT_IMPLEMENTED). The constants are here so that FujiNet programs compile. */
#define OPEN_MODE_HTTP_GET      (0x04)  /* GET */
#define OPEN_MODE_HTTP_PUT      (0x08)  /* PUT of everything written (up to FN_RXBUF bytes),
                                           sent with the first read or at close */
#define OPEN_MODE_HTTP_GET_H    (0x0C)  /* GET, request headers can be added */
#define OPEN_MODE_HTTP_POST     (0x0D)  /* POST */
#define OPEN_MODE_HTTP_PUT_H    (0x0E)  /* PUT, like POST */
#define OPEN_MODE_HTTP_DELETE   (0x05)  /* DELETE */
#define OPEN_MODE_HTTP_DELETE_H (0x09)  /* DELETE, request headers can be added */

/* HTTP channel modes (network_http_set_channel_mode) */
#define HTTP_CHAN_MODE_BODY             (0) /* reads give the response body */
#define HTTP_CHAN_MODE_COLLECT_HEADERS  (1) /* before the request: each write is a response
                                               header name to keep ("Content-Type") */
#define HTTP_CHAN_MODE_GET_HEADERS      (2) /* each read gives the next kept value + 0x9B */
#define HTTP_CHAN_MODE_SET_HEADERS      (3) /* writes add request headers ("Name: value") */
#define HTTP_CHAN_MODE_POST_SET_DATA    (4) /* writes add to the POST/PUT data */

#define OPEN_TRANS_NONE         (0x00)
#define OPEN_TRANS_CR           (0x01)
#define OPEN_TRANS_LF           (0x02)
#define OPEN_TRANS_CRLF         (0x03)
#define OPEN_TRANS_PET          (0x04)

/* the status of the most recent poll (network_status, network_read, network_read_nb) */
typedef struct {
    uint16_t avail;     /* bytes waiting */
    uint8_t status;     /* 1 = connected, 0 = closed */
    uint8_t errcode;    /* NETWORK_SUCCESS, NETWORK_ERROR_END_OF_FILE, ... */
} NetworkStatus;

extern NetworkStatus nw_status;

#define fn_network_bw    (nw_status.avail)
#define fn_network_conn  (nw_status.status)
#define fn_network_error (nw_status.errcode)

/* Looks for the TIPI card, and whether it has the plugin (fn_tipi_eof). FN_ERR_NO_DEVICE without one. Call it first. */
FN_ERR network_init(void);

/* Opens "Nx:TCP://host:port/" (host = name or a.b.c.d; names through the Raspberry Pi).
 * Waits until connected or failed; the TI stands still meanwhile (a host that does not answer:
 * about 10 s with the plugin, up to 2 minutes without). */
FN_ERR network_open(const char *devicespec, uint8_t mode, uint8_t trans);

FN_ERR network_close(const char *devicespec);

/* bw = bytes waiting (up to FN_RXBUF), c = connected, err = device error code. Does not wait. */
FN_ERR network_status(const char *devicespec, uint16_t *bw, uint8_t *c, uint8_t *err);

/* Waits for at least one byte, then returns what is there (up to len).
 * 0 at the end of the connection, negative FN_ERR_* if the unit is not open. */
int16_t network_read_nb(const char *devicespec, void *buf, uint16_t len);

/* Waits for len bytes, or fewer at the end of the connection. */
int16_t network_read(const char *devicespec, void *buf, uint16_t len);

FN_ERR network_write(const char *devicespec, const void *buf, uint16_t len);

/* ---- the TIPI ----
 * fn_tipi_eof (set by network_init): 1 = the TIPI has the plugin: the end of a connection is seen, as with a
 * FujiNet (NETWORK_ERROR_END_OF_FILE, connected = 0). 0 = without it a closed connection looks like one on
 * which nothing arrives: connected stays 1 until a write fails (often only the second one). So that
 * network_read and network_read_nb do not wait forever, they then give up after fn_tipi_timeout
 * seconds without a byte: they return what they have (maybe 0) with NETWORK_ERROR_GENERAL_TIMEOUT, and the
 * unit stays open. 0 = no limit. */
extern uint8_t fn_tipi_eof;
extern uint16_t fn_tipi_timeout;        /* 15 */

/* ---- TCP server: not implemented yet ---- (FN_ERR_BAD_CMD, NETWORK_ERROR_NOT_IMPLEMENTED) */
FN_ERR network_accept(const char *devicespec);
FN_ERR network_close_client(const char *devicespec);

/* the unit of a devicespec: "N:" = 1, "N3:" = 3 */
uint8_t network_unit(const char *devicespec);

#endif
