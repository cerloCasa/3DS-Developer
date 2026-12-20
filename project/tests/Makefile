# Build per PC del nucleo della Pokebanca (gcc dell'immagine Docker).
#
#   make -C tests            compila pkdump, romdump, libtest, banktest, edittest, farmtest
#   farmtest                 nucleo della Pokefattoria (dati, partita, simulazione)
#   banktest <file.sav> <cartella>   prova banca e scritture su copie del salvataggio
#   make -C tests balance    guardia del bilanciamento: 9 partite di farmsim (con FARMTEST_ROM),
#                            mediane controllate con farmguard.ini (qualche minuto)
#   make -C tests clean

CC      ?= gcc
CFLAGS  := -std=c11 -Wall -Wextra -O2 -g -I../source/core
CORE    := $(wildcard ../source/core/*.c)
DEPS    := $(CORE) $(wildcard ../source/core/*.h)

all: pkdump romdump libtest banktest edittest eggdump shoptest searchtest farmtest farmsim

pkdump: pkdump.c $(DEPS)
	$(CC) $(CFLAGS) -o $@ pkdump.c $(CORE)

romdump: romdump.c $(DEPS)
	$(CC) $(CFLAGS) -o $@ romdump.c $(CORE)

libtest: libtest.c ../source/library.c ../source/library.h $(DEPS)
	$(CC) $(CFLAGS) -I../source -o $@ libtest.c ../source/library.c $(CORE)

banktest: banktest.c $(DEPS)
	$(CC) $(CFLAGS) -o $@ banktest.c $(CORE)

edittest: edittest.c ../source/library.c ../source/library.h $(DEPS)
	$(CC) $(CFLAGS) -I../source -o $@ edittest.c ../source/library.c $(CORE)

eggdump: eggdump.c ../source/library.c ../source/library.h $(DEPS)
	$(CC) $(CFLAGS) -I../source -o $@ eggdump.c ../source/library.c $(CORE)

clean:
	rm -f pkdump romdump libtest banktest edittest eggdump shoptest searchtest farmtest farmsim farmsim_*.csv

balance: farmsim
	sh farmsim_serie.sh ./farmsim 365 sim
	python3 farmsim_riepilogo.py sim --guardia farmguard.ini

.PHONY: all clean balance

shoptest: shoptest.c $(DEPS)
	$(CC) $(CFLAGS) -o $@ shoptest.c $(CORE)

searchtest: searchtest.c ../source/library.c ../source/library.h $(DEPS)
	$(CC) $(CFLAGS) -I../source -o $@ searchtest.c ../source/library.c $(CORE)

farmtest: farmtest.c $(DEPS)
	$(CC) $(CFLAGS) -o $@ farmtest.c $(CORE) -lm

farmsim: farmsim.c $(DEPS)
	$(CC) $(CFLAGS) -o $@ farmsim.c $(CORE) -lm
