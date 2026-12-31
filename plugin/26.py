# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 joergr72idb - see LICENSE
"""TIPI plugin of fujinet-network-ti99-4a: tells the TI when the other side has closed a TCP connection.

Copy this file as 26.py into the folder PLUGINS of the TIPI's disk (/home/tipi/tipi_disk/PLUGINS) and start
the TIPI again. It adds the command 8 to TIPI's TCP message >22 (services/TiSocket.py):

    >22, handle, 8   ->  'S', 1 = connected / 0 = closed or not open, bytes waiting (two bytes, high first)

and "open" answers 2, not 0, when the host name is not known, and gives up after 10 seconds. Everything else stays as
it is. A TIPI without this file answers the command 8 with one byte 0: a TI program can ask safely.
(The name 26 is the message type a plugin file has to have; >26 itself only answers with 'S'.)
"""
import array
import fcntl
import logging
import socket
import termios

import TiSocket as tcp

STATUS, OPEN = 8, 1
logger = logging.getLogger("fujinet-network")


def status(sock):
    if sock is None:
        return bytearray(b"S\0\0\0")
    waiting = array.array("i", [0])
    try:
        fcntl.ioctl(sock, termios.FIONREAD, waiting)
        if waiting[0]:
            return bytearray(b"S\1") + min(waiting[0], 65535).to_bytes(2, "big")
        end = sock.recv(1, socket.MSG_PEEK | socket.MSG_DONTWAIT) == b""
        # not the end: a byte has come in between, the next question finds it
        return bytearray(b"S\0\0\0") if end else bytearray(b"S\1\0\0")
    except BlockingIOError:
        return bytearray(b"S\1\0\0")
    except OSError:                             # the connection was reset
        return bytearray(b"S\0\0\0")


def open_socket(self, msg):
    handle, sock = msg[1], None
    old = self.handles.pop(handle, None)
    if old is not None:
        self.safeClose(old)
    try:
        host, port = str(bytes(msg[3:]), "ascii").rsplit(":", 1)
        logger.info("open socket(%d) %s:%s", handle, host, port)
        sock = socket.create_connection((host, int(port)), timeout=10)
        sock.setblocking(False)
        self.handles[handle] = sock
        return tcp.GOOD
    except (socket.gaierror, UnicodeError):
        return bytearray([2])
    except (OSError, ValueError):
        return tcp.BAD


original = getattr(tcp.TiSocket, "fn_original", tcp.TiSocket.processRequest)


def process(self, msg):
    if len(msg) >= 3:
        if msg[2] == STATUS:
            return status(self.handles.get(msg[1]))
        if msg[2] == OPEN:
            return open_socket(self, msg)
    return original(self, msg)


tcp.TiSocket.fn_original = original
tcp.TiSocket.processRequest = process


class FujiNetNetwork(object):
    def handle(self, msg):
        return bytearray(b"S")
