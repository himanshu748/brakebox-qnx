# BrakeBox QNX OS 8.0 & Host C11 Makefile
HOST_CC ?= gcc
HOST_CFLAGS = -std=c11 -Wall -Wextra -Werror -O2

QNX_ARCH ?= gcc_ntox86_64
QCC ?= qcc
QNX_CFLAGS = -V$(QNX_ARCH) -std=gnu11 -Wall -Wextra -Werror -O2

BINS = edrd adas_sim ivi_hog cockpit_gw

.PHONY: all qnx test clean

all: test

qnx: $(BINS)

edrd: edrd.c edr_core.c edr_core.h edr_abi.h
	$(QCC) $(QNX_CFLAGS) -o $@ edrd.c edr_core.c -lm

adas_sim: adas_sim.c edr_abi.h
	$(QCC) $(QNX_CFLAGS) -o $@ adas_sim.c -lm

ivi_hog: ivi_hog.c edr_abi.h
	$(QCC) $(QNX_CFLAGS) -o $@ ivi_hog.c

cockpit_gw: cockpit_gw.c edr_abi.h
	$(QCC) $(QNX_CFLAGS) -o $@ cockpit_gw.c -lsocket

test: test/test_edr.c edr_core.c edr_core.h edr_abi.h
	$(HOST_CC) $(HOST_CFLAGS) -o test/test_edr test/test_edr.c edr_core.c
	./test/test_edr

clean:
	rm -f $(BINS) test/test_edr
