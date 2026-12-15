// Monete Gioco del 3DS.
//
// Legge e modifica il saldo di sistema delle Monete Gioco, salvato in
// /gamecoin.dat nei dati extra condivisi 0xF000000B (memoria NAND).
// Il sistema ne permette al massimo PLAYCOINS_MAX.
//
// Richiede che il servizio fs sia inizializzato (libctru lo fa da sola
// all'avvio dell'app) e l'accesso ai dati extra condivisi, che le app
// homebrew hanno con Luma3DS.

#ifndef PLAYCOINS_H
#define PLAYCOINS_H

#include <stdbool.h>

#define PLAYCOINS_MAX 300

// Saldo attuale (0..PLAYCOINS_MAX), oppure -1 se il file non si legge.
int PLAYCOINS_read(void);

// Imposta il saldo. Fallisce se value è fuori da 0..PLAYCOINS_MAX.
bool PLAYCOINS_set(int value);

// Aggiunge value al saldo (negativo per spendere). Fallisce se le monete
// non bastano; oltre PLAYCOINS_MAX il saldo si ferma al massimo.
bool PLAYCOINS_add(int value);

#endif
