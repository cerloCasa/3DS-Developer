# Build per PC del nucleo della Pokebanca (gcc dell'immagine Docker).
#
#   make -C tests            compila pkdump, romdump, libtest e banktest
#   banktest <file.sav> <cartella>   prova banca e scritture su copie del salvataggio
#   make -C tests clean

CC      ?= gcc
CFLAGS  := -std=c11 -Wall -Wextra -O2 -g -I../source/core
CORE    := $(wildcard ../source/core/*.c)
DEPS    := $(CORE) $(wildcard ../source/core/*.h)

all: pkdump romdump libtest banktest

pkdump: pkdump.c $(DEPS)
	$(CC) $(CFLAGS) -o $@ pkdump.c $(CORE)

romdump: romdump.c $(DEPS)
	$(CC) $(CFLAGS) -o $@ romdump.c $(CORE)

libtest: libtest.c ../source/library.c ../source/library.h $(DEPS)
	$(CC) $(CFLAGS) -I../source -o $@ libtest.c ../source/library.c $(CORE)

banktest: banktest.c $(DEPS)
	$(CC) $(CFLAGS) -o $@ banktest.c $(CORE)

clean:
	rm -f pkdump romdump libtest banktest

.PHONY: all clean
