# Build per PC del nucleo della Pokebanca (gcc dell'immagine Docker).
#
#   make -C tests            compila tests/pkdump
#   make -C tests clean

CC      ?= gcc
CFLAGS  := -std=c11 -Wall -Wextra -O2 -g -I../source/core
CORE    := $(wildcard ../source/core/*.c)

pkdump: pkdump.c $(CORE) $(wildcard ../source/core/*.h)
	$(CC) $(CFLAGS) -o $@ pkdump.c $(CORE)

clean:
	rm -f pkdump

.PHONY: clean
