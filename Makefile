# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 joergr72idb - see LICENSE
# fujinet-network for the TI-99/4A + TIPI: the network part of FujiNet's fujinet-lib on a TIPI.
# Uses the TI kit (../development-kit-ti99-4a-and-tipi, with its tools/setup-tipi.sh);
# `make DEV=/path/to/kit` for another place.
#
#   make             build/FNTEST1 (EA5 program, the test: SERVER=, PORT=, PLUGIN=0 or 1 for a real TI)
#   make test        runs it in the kit's MAME against test/testserver.py, twice: a TIPI without and with
#                    plugin/26.py. PASS or FAIL
#
# Your program: ../development-kit-ti99-4a-and-tipi/tools/ticc.sh GAME1 "MY GAME" main.c \
#               src/fujinet-network.c -Iinclude

DEV     ?= $(abspath ../development-kit-ti99-4a-and-tipi)
SERVER  ?= 127.0.0.1
PORT    ?= 6510
NAME    ?= localhost
PLUGIN  ?= 1

.PHONY: all test clean
all:
	@mkdir -p build
	$(DEV)/tools/ticc.sh build/FNTEST1 FNTEST test/fntest.c src/fujinet-network.c -Iinclude \
	    '-DSERVER_HOST="$(SERVER)"' -DSERVER_PORT=$(PORT) '-DTEST_NAME="$(NAME)"' -DPLUGIN=$(PLUGIN)

test:
	@DEV=$(DEV) PORT=$(PORT) test/run.sh

clean:
	rm -rf build
