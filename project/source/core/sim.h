// sim.h - simulazione del tempo della Pokefattoria.
//
// Tutto si calcola dal tempo passato fra l'ultimo minuto simulato
// (farm.last_seen) e l'ora attuale, a passi di un minuto, anche per il tempo
// ad app chiusa. Il tempo si misura in minuti dal 1/1/1970 nell'ora locale
// del 3DS, senza fusi orari: l'orologio della console e' gia' locale.
//
// La simulazione e' deterministica: avanzare di 3 giorni in una volta o in
// mille passi piccoli (con salvataggi in mezzo) da' esattamente lo stesso stato.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "farm.h"
#include "farmdata.h"
#include "gamedata.h"

#define SIM_MINUTES_PER_DAY 1440
#define SIM_MAX_OFFLINE_DAYS 7

// --- Calendario ------------------------------------------------------------------------

typedef struct {
    int year, month, day;   // month 1..12
    int hour, minute;
    int wday;               // 0 = domenica
} sim_date;

void sim_date_from_minutes(int64_t minutes, sim_date *d);
int64_t sim_minutes_from_date(int year, int month, int day, int hour, int minute);
// Orologio del 3DS (osGetTime: millisecondi dal 1/1/1900) in minuti dal 1970.
int64_t sim_minutes_from_3ds_ms(uint64_t ms);

fd_season sim_season(const sim_date *d); // emisfero nord, per mesi
bool sim_is_night(int hour);             // dalle 20 alle 6
bool sim_is_fair_day(const sim_date *d); // fiera della domenica

// --- Meteo -----------------------------------------------------------------------------
// Calcolato da un seme della data: si conosce in anticipo (Torre meteo, Gazzetta).

typedef enum { WEATHER_SUN, WEATHER_RAIN, WEATHER_SNOW, WEATHER_STORM, WEATHER_CLOUDY, WEATHER_COUNT } sim_weather;

sim_weather sim_weather_for(int year, int month, int day);
const char *sim_weather_name(sim_weather w);

// Seme di un giorno, per meteo, mercato e imprevisti (salt diverso per ognuno).
uint32_t sim_day_seed(int year, int month, int day, uint32_t salt);

// --- Produzione ------------------------------------------------------------------------

// Fattore di energia: x1 sopra il 50%, poi cala fino a x0,25 a energia 0.
float sim_energy_factor(float energy);

// Parte fissa della resa di un Pokemon nel suo posto: tipo, natura e IV della
// statistica del luogo, talento di specie, mosse da lavoro, Pignolo e Sbrigativo.
// Non cambia durante la simulazione.
float sim_mon_static(const farm *f, const farmdata *fd, const gamedata *gd, unsigned mon);

// Resa completa all'ora di un Pokemon al lavoro nel minuto `minute`:
// campi in unita'/ora, laboratori in ore di lavoro all'ora.
float sim_mon_rate(const farm *f, const farmdata *fd, const gamedata *gd, unsigned mon, int64_t minute);

typedef struct {
    int64_t simulated;          // minuti simulati
    int64_t lost;               // minuti oltre i 7 giorni, persi senza penalita'
    bool clock_back;            // orologio indietro: nulla e' cambiato
    uint32_t produced[128];     // unita' prodotte per risorsa (indice di farmdata)
    uint64_t full_places;       // bit = deposito diventato pieno
    uint32_t batches;           // partite finite nei laboratori
    uint16_t levelups;          // livelli guadagnati
    uint16_t colds;             // raffreddori presi
    uint16_t plans_applied;     // piani di turno scattati all'ora
    uint16_t plan_missing;      // posti dei piani rimasti vuoti (Pokemon assente o posto non valido)
    uint16_t eggs;              // uova deposte in pensione
    uint16_t hatched;           // uova schiuse
    uint16_t fossils;           // fossili rianimati
    uint16_t moves_learned;     // mosse imparate salendo di livello (Pokemon interni)
    uint16_t trips;             // viaggi finiti (esplorazioni e soccorsi)
    uint16_t rescues;           // missioni di soccorso finite
    uint32_t loot;              // unita' portate dalle esplorazioni (gia' in magazzino)
    uint16_t gifts;             // uova e selvatici trovati in viaggio
    uint16_t gifts_lost;        // regali senza posto o scaduti
    uint16_t loans_ended;       // prestiti tornati dal proprietario
    uint32_t stars[2];          // unita' prodotte a 2 e a 3 stelle
    uint16_t orders_new;        // ordini arrivati (normali, fiera, cliente speciale)
    uint16_t orders_expired;
    uint16_t contracts_broken;
    uint8_t auctions_won;       // lotti vinti all'asta della domenica
    uint8_t contest_rank;       // posto al concorso chiuso (1..4, 0 = nessuno)
    uint32_t tickets;           // ₽ incassati dalla Biglietteria
    uint32_t rares;             // risorse rare trovate nei campi
    uint32_t stall_money;       // ₽ della Bancarella
    uint32_t ship_money;        // ₽ delle spedizioni tornate dal Molo
    uint16_t ships;             // spedizioni tornate
    uint8_t secrets;            // ricette segrete scoperte con gli appunti delle esplorazioni
} sim_report;

// Simula fino al minuto `now`. `report` puo' essere NULL.
void sim_advance(farm *f, const farmdata *fd, const gamedata *gd, int64_t now, sim_report *report);
