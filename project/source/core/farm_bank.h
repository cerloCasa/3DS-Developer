// farm_bank.h - scambi fra la Pokefattoria e la banca della Pokebanca (banca.pkb).
//
// La fattoria non scrive mai i salvataggi del gioco: parla solo con banca.pkb.
// Ogni scambio tocca due file (fattoria.pkf e banca.pkb) e segue lo schema della
// Pokebanca: prima un journal con tutto cio' che serve, poi i due file in ordine
// fisso, poi si cancella il journal.
//   Arrivo (banca -> fattoria):    journal -> fattoria (con il Pokemon) -> banca (posto vuoto)
//   Spedizione (fattoria -> banca): journal -> banca (con il Pokemon) -> fattoria (senza)
// Se l'app si ferma a meta', fbank_recover guarda il primo file scritto e
// completa l'operazione o la annulla.
//
// I Pokemon interni (Agenzia, uova, fossili, regali) diventano record veri dei box
// di Unbound alla prima spedizione: con l'allenatore del giocatore (letto, solo in
// lettura, da un salvataggio) e nella Ball scelta fra quelle del magazzino.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "bank.h"
#include "farm.h"
#include "farmdata.h"
#include "gamedata.h"
#include "gbarom.h"

#define FBANK_JOURNAL FARM_DIR "/scambio.jrn"
#define FBANK_MET_LOCATION 0xFE // luogo d'incontro dei Pokemon nati o cresciuti in fattoria

typedef enum {
    FBANK_OK = 0,
    FBANK_ERR_ARGS,
    FBANK_ERR_EMPTY,        // nessun Pokemon nel posto della banca
    FBANK_ERR_OCCUPIED,     // posto della banca occupato
    FBANK_ERR_FORMAT,       // Pokemon di un altro gioco o uovo: resta nella banca
    FBANK_ERR_BUSY,         // uovo, in viaggio o in prestito: non si spedisce
    FBANK_ERR_NO_TRAINER,   // interno: serve prima l'allenatore (da un salvataggio)
    FBANK_ERR_NO_BALL,      // Ball scelta finita nel magazzino
    FBANK_ERR_NO_PID,       // cromatico impossibile da ricostruire (non dovrebbe succedere)
    FBANK_ERR_POKEBANCA,    // la Pokebanca ha un'operazione a meta': va aperta prima
    FBANK_ERR_CHANGED,      // banca.pkb cambiata dopo la lettura: va riletta
    FBANK_ERR_CORRUPT,      // banca.pkb danneggiata: non si tocca
    FBANK_ERR_BACKUP,
    FBANK_ERR_WRITE_FARM,
    FBANK_ERR_WRITE_BANK,
    FBANK_ERR_PENDING,      // scrittura a meta': la sistema fbank_recover al prossimo avvio
} fbank_status;

const char *fbank_status_str(fbank_status s);

typedef struct {
    farm *farm;
    const farmdata *fd;
    const gamedata *gd;
    const gbarom *rom;        // facoltativa: mosse imparate con l'EXP della fattoria
    bank bank;                // copia in memoria di banca.pkb
    bool bank_open;
    uint32_t bank_crc;        // CRC del file com'era alla lettura (0 = file assente)
    const char *bank_path;
    const char *farm_path;
    const char *journal_path;
    const char *const *foreign_journals; // journal della Pokebanca, terminati da NULL
    const char *backup_dir;   // NULL = niente backup (test)
    unsigned backup_keep;
    bool bank_backed_up, farm_backed_up; // un backup per file a sessione
} fbank_ctx;

void fbank_init(fbank_ctx *c, farm *f, const farmdata *fd, const gamedata *gd, const gbarom *rom,
                const char *bank_path, const char *farm_path, const char *journal_path, const char *backup_dir);
// Legge banca.pkb (da rifare dopo FBANK_ERR_CHANGED). Una banca assente si crea vuota
// alla prima spedizione.
fbank_status fbank_open(fbank_ctx *c);
void fbank_close(fbank_ctx *c);

// Porta in fattoria il Pokemon del posto (box, slot) della banca. *out_mon = indice.
fbank_status fbank_receive(fbank_ctx *c, unsigned box, unsigned slot, int *out_mon);

// Ball possibili per gli interni: risorse del magazzino con il nome inglese di una Ball.
// Restituisce il numero della Ball (campo ball del record) o -1 se la risorsa non e' una Ball.
int fbank_ball_of(const farmdata *fd, int res);
// Spedisce il Pokemon `mon` nel posto (box, slot) della banca, che deve essere vuoto.
// ball_res: risorsa Ball da consumare per gli interni (-1 = Poke Ball gratuita); ignorata
// per i Pokemon arrivati dalla banca, che tornano nella loro Ball.
fbank_status fbank_send(fbank_ctx *c, unsigned mon, unsigned box, unsigned slot, int ball_res);

// Allenatore del giocatore letto da un salvataggio di Unbound (solo in lettura).
bool fbank_trainer_from_save(farm *f, const char *sav_path);

typedef enum { FBANK_RECOVER_NONE, FBANK_RECOVER_DONE, FBANK_RECOVER_FAILED } fbank_recover_result;
// Da chiamare all'avvio, prima di caricare fattoria e banca.
fbank_recover_result fbank_recover(const char *journal_path, const char *farm_path, const char *bank_path,
                                   const farmdata *fd, char *msg, unsigned msg_size);

// Solo per i test: simula lo spegnimento dopo il primo dei due file (1).
extern int fbank_test_crash;
