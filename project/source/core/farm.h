// farm.h - la partita della Pokefattoria (sdmc:/3ds/pokefattoria/fattoria.pkf).
//
// Una sola partita: ₽, luoghi con depositi, magazzino, Pokemon al lavoro e
// mestieri. Luoghi e risorse sono indici delle tabelle di farmdata; nel file
// pero' si scrivono le chiavi testuali, cosi' i TSV possono crescere senza
// rompere i salvataggi.
//
// Formato del file (little-endian):
//   0  "PKFATTOR"        8 byte
//   8  versione          u16 (1)
//  10  riservato         u16
//  12  CRC32 di tutto cio' che segue l'header
//  16  lunghezza dati    u32
//  20  riservato         12 byte
//  32  sezioni: etichetta (4 byte) + lunghezza u32 + dati
//      FARM dati generali, PLAC luoghi, STOR magazzino, MONS Pokemon, JOBS mestieri,
//      PAIR coppie (affiatate e di amici), AGEN offerte del giorno dell'Agenzia,
//      PLAN piani di turno.
//      Ogni record dei Pokemon ha la sua lunghezza: i campi nuovi si aggiungono
//      in coda e quelli assenti in un file vecchio prendono il valore iniziale.
//      Una sezione sconosciuta si salta: le fasi successive ne aggiungono altre.
// Energia e accumulatori sono float scritti bit per bit, cosi' salvare e
// ricaricare a meta' simulazione non cambia il risultato.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "farmdata.h"
#include "gamedata.h"
#include "pk.h"

#define FARM_DIR    "sdmc:/3ds/pokefattoria"
#define FARM_PATH   FARM_DIR "/fattoria.pkf"
#define FARM_BACKUP FARM_DIR "/backup"

#define FARM_VERSION 1
#define FARM_ENERGY_MAX 100.0f
#define FARM_JOB_MAX 10
#define FARM_JOB_POINTS_PER_MIN 10  // punti di mestiere per minuto di lavoro
#define FARM_FRIENDSHIP_MAX 255
#define FARM_VETERAN_MIN (1000u * 60u) // 1.000 ore di lavoro
#define FARM_NICK_MAX 10            // caratteri del soprannome (Gen3)
#define FARM_FRIEND_UNIT 2400u      // un punto di amicizia: 120 minuti x 20 (intero anche con x1,25 e x1,1)

#define FARM_LAB_QUEUE 4        // posti della coda di un laboratorio, oltre alla ricetta in corso
#define FARM_LAB_QUEUE_BASE 3   // quelli usabili senza la miglioria "coda"
#define FARM_GUARD_SLOT 0xFF    // posto di guardia di un campo (dal livello 2): non produce
#define FARM_GUARD_LEVEL 2
#define FARM_BESTIARY_MAX 256   // specie del Bestiario

// Pila del magazzino o di un deposito: una per risorsa e numero di stelle.
typedef struct {
    int16_t res;
    uint8_t stars; // 1..3
    uint32_t qty;
} farm_stack;

typedef struct {
    farm_stack *v;
    unsigned n, cap;
} farm_stock;

typedef enum { MON_INTERNAL = 0, MON_BANK = 1, MON_LOAN = 2 } farm_origin;

typedef struct {
    uint32_t id;            // univoco nella partita
    farm_origin origin;
    uint8_t format;         // pk_format dei byte originali (solo MON_BANK)
    uint8_t raw[PK_RAW_MAX];
    uint16_t bank_box, bank_slot; // posto da cui e' uscito dalla banca
    uint32_t pid, otid;
    uint16_t species;
    uint8_t level;
    uint32_t exp;
    uint8_t ivs[6];
    uint8_t friendship;
    char nickname[PK_NAME_MAX];
    float energy;           // 0..100
    int16_t place;          // -1 = libero, a riposo
    uint8_t slot;
    uint32_t work_min;      // minuti di lavoro in tutto

    // Dalla fase 3.
    uint16_t moves[4];      // mosse (ID di Unbound): contano le mosse da lavoro
    uint8_t flags;          // FARM_MON_*
    int16_t tool;           // strumento della fattoria (risorsa), -1 = nessuno
    uint32_t tool_min;      // minuti di lavoro prima che si consumi
    uint16_t buff_soup;     // minuti rimasti: Zuppa di funghi (+10% Buio, Spettro, Psico)
    uint16_t buff_icecream; // minuti rimasti: Gelato (d'estate niente fatica)
    uint16_t buff_block;    // minuti rimasti: PokeBlocco (+1 livello di mestiere)
    int16_t mood_place;     // luogo in cui lavora di fila, -1 = nessuno
    int64_t mood_since;     // da quando lavora li'
    int16_t mood_other;     // altro luogo in cui sta lavorando
    uint16_t mood_other_min;// minuti di lavoro nell'altro luogo (un turno = 60)
    int64_t cold_until;     // raffreddore fino a questo minuto (0 = sano)
    int64_t last_cold;      // inizio dell'ultimo raffreddore (0 = mai)
    uint16_t exp_min;       // minuti di lavoro verso la prossima ora di EXP
    uint16_t friend_acc;    // verso il prossimo punto di amicizia, in FARM_FRIEND_UNIT
    uint16_t egg_left;      // uova: minuti in un posto di lavoro che mancano alla schiusa
    // Fase 3, blocco 4.
    int8_t trip;            // viaggio in corso (indice in farm.trips), -1 = in fattoria
    int64_t loan_until;     // prestiti: minuto in cui torna dal proprietario
    // Fase 7, blocco 1.
    float month_value;      // ₽ prodotti nel mese (prezzi base), per il Pokemon del mese
} farm_mon;

#define FARM_MON_FAVORITE 0x01
#define FARM_MON_NICKNAMED 0x02 // soprannome scelto in fattoria (solo interni)
#define FARM_MON_SHINY 0x04     // interno cromatico: il PID definitivo si sceglie alla prima spedizione
#define FARM_MON_HIDDEN 0x08    // interno con l'abilita' nascosta
#define FARM_MON_EGG 0x10       // uovo della pensione: occupa un letto e un posto, non lavora

// Mestiere: punti guadagnati da un Pokemon (PID + ID allenatore) in un luogo,
// FARM_JOB_POINTS_PER_MIN per minuto di lavoro (di piu' con lo Studioso).
// Resta anche quando il Pokemon torna nella banca.
typedef struct {
    uint32_t pid, otid;
    int16_t place;
    uint32_t points;
} farm_job;

// Mestiere "Esploratore": non e' un luogo, si salva con la chiave "@esploratore".
#define FARM_JOB_EXPLORER (-2)

// Due Pokemon che hanno lavorato insieme (in ordine: il primo ha PID minore).
typedef struct {
    uint32_t pid[2], otid[2];
    uint32_t minutes;       // minuti di lavoro insieme nello stesso luogo
    int64_t last_together;  // ultimo minuto insieme
    uint8_t flags;          // FARM_PAIR_*
} farm_pair;

#define FARM_PAIR_CLOSE 0x01    // coppia affiatata: 48 ore insieme
#define FARM_PAIR_FRIENDS 0x02  // amici: 7 giorni insieme
#define FARM_PAIR_CLOSE_MIN (48u * 60u)
#define FARM_PAIR_FRIENDS_MIN (7u * 24u * 60u)
#define FARM_CLOSE_MAX 3        // compagni affiatati per Pokemon
#define FARM_FRIENDS_MAX 2      // amici per Pokemon

// Tratti individuali: 1 o 2, calcolati dal PID (non si salvano).
enum {
    TRAIT_EARLY = 1 << 0,       // Mattiniero: +20% dalle 6 alle 10
    TRAIT_NIGHT_OWL = 1 << 1,   // Nottambulo: +20% dalle 22 alle 2
    TRAIT_TIRELESS = 1 << 2,    // Instancabile: fatica -25%, si annoia un giorno dopo
    TRAIT_GLUTTON = 1 << 3,     // Goloso: +50% di energia dal cibo, fatica +10%
    TRAIT_FUSSY = 1 << 4,       // Pignolo: stelle +10%, velocita' -10%
    TRAIT_HASTY = 1 << 5,       // Sbrigativo: velocita' +10%, stelle -10%
    TRAIT_SOCIAL = 1 << 6,      // Socievole: bonus di squadra doppio
    TRAIT_LONER = 1 << 7,       // Solitario: +15% se e' l'unico nel luogo
    TRAIT_LUCKY = 1 << 8,       // Fortunato: risorse rare +50%
    TRAIT_STUDIOUS = 1 << 9,    // Studioso: mestiere +30% piu' veloce
    TRAIT_RAIN = 1 << 10,       // Amante della pioggia: +15% con la pioggia, -5% col sole
    TRAIT_BRAVE = 1 << 11,      // Coraggioso: guardia +10 livelli, raffreddore dimezzato
    TRAIT_COUNT = 12
};
uint32_t farm_traits(uint32_t pid);
const char *farm_trait_name(unsigned bit_index); // 0..TRAIT_COUNT-1

typedef struct {
    bool owned;
    uint8_t level;          // 1..5
    int16_t choice;         // campo: risorsa prodotta; laboratorio: ricetta; -1 = nessuna
    float acc;              // campo: frazione dell'unita' in produzione
    float progress;         // laboratorio: ore di lavoro della partita in corso
    bool batch;             // laboratorio: ingredienti gia' presi dal magazzino
    uint8_t batch_stars;    // laboratorio: stelle medie degli ingredienti della partita (0 = 1)
    farm_stock deposit;
    // Fase 6: consumabili usati sul luogo (minuto in cui finisce l'effetto, 0 = nessuno).
    int64_t boost_until;    // Concime (campi all'aperto) o Batteria (laboratori)
    int64_t rare_until;     // Esca (Lago) o Semi rari (Orto, Prato fiorito)
    int64_t repel_until;    // Repellente: niente selvatici
    int64_t kit_until;      // Kit di riparazione: niente guasti
    // Fase 6, blocco 3: coda del laboratorio (ricette, -1 = vuoto), una partita ciascuna.
    int16_t queue[FARM_LAB_QUEUE];
    // Fase 6, blocco 4: laboratorio guasto (fermo finche' non si ripara).
    bool broken;
    // Fase 8, blocco 1: posti chiusi con il lucchetto (bit = posto): l'assegnazione automatica li salta.
    uint8_t locked;
} farm_place;

// Offerta dell'Agenzia, fissata per tutto il giorno alla prima apertura.
#define FARM_OFFERS_MAX 8
typedef struct {
    uint16_t species;
    uint8_t level;
    uint32_t pid;
    uint8_t ivs[6];
    bool shiny;
    bool taken;
    uint32_t price;
} farm_offer;

// Pensione: ogni livello aggiunge una coppia di posti (posti 2k e 2k+1 = coppia k).
#define FARM_DAYCARE_MAX 5
typedef struct {
    bool active;            // la coppia c'era al minuto precedente
    uint32_t mon[2];        // id dei genitori: se cambiano, la catena riparte
    int64_t next_egg;       // minuto del prossimo uovo
    uint16_t chain;         // uova della stessa coppia (catena delle schiuse)
} farm_daycare;

// Viaggi: esplorazioni e missioni di soccorso. I Pokemon partono, non producono e
// perdono energia; tornano da soli alla fine.
#define FARM_TRIPS 4
#define FARM_TRIP_TEAM 3
typedef enum { TRIP_NONE = 0, TRIP_EXPLORE, TRIP_RESCUE } farm_trip_kind;
typedef struct {
    uint8_t kind;           // farm_trip_kind
    int16_t region;         // esplorazione: regione di farmdata
    int64_t start, end;     // minuti
    uint8_t n;
    uint32_t mon[FARM_TRIP_TEAM]; // id dei Pokemon
    // Soccorso: premio e mestiere, fissati dall'offerta.
    uint32_t money;
    int16_t res;
    uint16_t qty;
    uint8_t rep;
    int16_t job_place;      // mestiere che sale durante la missione (-1 = nessuno)
} farm_trip;

// Missione di soccorso del giorno (una per volta, dalla reputazione 2).
typedef enum { RESCUE_TYPE = 0, RESCUE_JOB } farm_rescue_kind;
typedef struct {
    int64_t day;            // giorno dell'offerta (minuti / 1440), -1 = nessuna
    uint8_t kind;           // farm_rescue_kind
    uint8_t type, count;    // RESCUE_TYPE: quanti Pokemon di quel tipo
    int16_t place;          // RESCUE_JOB: mestiere richiesto
    uint8_t job_level;
    uint8_t hours;
    uint32_t money;
    int16_t res;
    uint16_t qty;
    uint8_t rep;
    bool taken;
} farm_rescue;

// Prestito offerto oggi da un NPC.
typedef struct {
    int64_t day;            // -1 = nessuna offerta
    uint16_t species;
    uint8_t level;
    uint32_t pid;
    uint8_t ivs[6];
    int16_t place;          // mestiere del prestito
    uint8_t job_level;
    uint8_t hours;          // 24, 48 o 72
    uint32_t money;         // prezzo in ₽ (0 se si paga in prodotti)
    int16_t res;            // oppure in prodotti
    uint16_t qty;
    bool taken;
    int8_t client;          // cliente che lo propone (-1 = nessuno): dal secondo cuore -10%
} farm_loan;
#define FARM_LOANS_MAX 2

// Uova e selvatici trovati in viaggio: aspettano 24 ore che il fattore li accolga.
#define FARM_GIFTS 4
typedef enum { GIFT_NONE = 0, GIFT_EGG, GIFT_WILD } farm_gift_kind;
typedef struct {
    uint8_t kind;           // farm_gift_kind
    uint16_t species;
    uint8_t level;
    uint32_t pid;
    uint8_t ivs[6];
    int64_t expires;
} farm_gift;

// --- Fase 5, blocco 2: ordini, clienti, contratti e posta ------------------------------

#define FARM_ORDER_ITEMS 3
typedef enum { ORDER_NONE = 0, ORDER_NORMAL, ORDER_FAIR, ORDER_HEART, ORDER_LEGEND } farm_order_kind;
typedef struct {
    uint8_t kind;           // farm_order_kind
    int8_t client;          // indice di farmdata, -1 = cliente della fiera
    uint8_t n;              // prodotti chiesti
    int16_t res[FARM_ORDER_ITEMS];
    uint16_t qty[FARM_ORDER_ITEMS];
    uint8_t stars[FARM_ORDER_ITEMS]; // stelle minime (1 = qualsiasi)
    uint32_t money;
    uint8_t rep;            // punti reputazione
    uint16_t species;       // ORDER_LEGEND: leggendario in premio
    int64_t posted, expires;
} farm_order;
#define FARM_ORDERS 4       // posti degli ordini normali
#define FARM_ORDERS_BASE 3  // aperti insieme senza la miglioria "ordine"
enum { FARM_SLOT_FAIR = FARM_ORDERS, FARM_SLOT_HEART, FARM_SLOT_LEGEND, FARM_ORDER_SLOTS };

#define FARM_HEARTS 5
typedef struct {
    uint16_t points;        // affinita': i cuori arrivano a 3, 8, 15, 25 e 40 punti
    uint8_t reached;        // bit k = cuore k+1 raggiunto almeno una volta (sblocchi dati una volta sola)
} farm_client;

#define FARM_CONTRACT_WEEKS 4
typedef struct {
    int32_t week;           // settimana della proposta o dell'inizio (lunedi'), 0 = nessuna
    bool active;            // accettato
    int8_t client;
    int16_t res;
    uint16_t qty;           // unita' a settimana
    uint8_t stars;          // stelle minime
    uint32_t pay;           // ₽ a consegna
    uint32_t prize;         // premio finale (per posta)
    uint8_t rep;            // punti reputazione alla fine
    uint8_t delivered;      // settimane consegnate
} farm_contract;

#define FARM_MAIL_MAX 50
typedef enum {
    MAIL_NOTE = 0,          // lettera senza premio
    MAIL_HEART,             // cuore guadagnato (param = cuore 1..5)
    MAIL_PRIZE,             // premio unico del quarto cuore
    MAIL_RESCUE,            // ricompensa del soccorso
    MAIL_LEGEND,            // leggendario del cliente speciale
    MAIL_CONTRACT_DONE,
    MAIL_CONTRACT_BROKEN,
    MAIL_AUCTION_WON,       // lotto vinto (param = lotto)
    MAIL_AUCTION_LOST,      // offerta restituita (param = lotto)
    MAIL_VENDOR_EGG,        // uovo comprato dal venditore ambulante
    MAIL_CONTEST,           // risultato del concorso (param = posto 1..4)
    MAIL_TOWN_LEVEL,        // il paese e' cresciuto (param = livello 2..5)
    MAIL_WORK_DONE,         // opera del paese finita (param = indice in farmdata)
    MAIL_SECRET,            // ricetta segreta scoperta (param = ricetta segreta, stars = come: lab_secret_source)
    MAIL_MYSTERY_EGG,       // sorpresa: uovo misterioso (species, pid, stars con MAIL_FLAG_EGG)
    MAIL_BESTIARY,          // traguardo del Bestiario (param = specie: 10, 25, 50) con un premio
    MAIL_GOAL,              // obiettivo del Diario completato (param = obiettivo) con il premio
    MAIL_MONTH_MON,         // Pokemon del mese (species, pid; param = mese 1..12)
    MAIL_STORY,             // capitolo della Storia della fattoria (param = capitolo) con il premio
    MAIL_BIRTHDAY,          // regalo di compleanno (uovo o risorsa rara)
    MAIL_KIND_COUNT
} farm_mail_kind;
#define MAIL_FLAG_EGG 0x40   // in `stars` delle lettere con una specie: e' un uovo
#define MAIL_FLAG_SHINY 0x80
typedef struct {
    uint8_t kind;           // farm_mail_kind
    int8_t client;          // -1 = nessuno
    uint8_t param;
    bool read, claimed;
    int64_t time;
    uint32_t money;
    int16_t res;
    uint8_t stars;
    uint16_t qty;
    uint16_t species;       // MAIL_LEGEND
    uint32_t pid;
} farm_mail;

#define FARM_LEGENDS_GOT 64

// --- Fase 5, blocco 3: asta, venditore ambulante, baratto, concorsi --------------------

#define FARM_LOTS 3
typedef enum { LOT_NONE = 0, LOT_RES, LOT_EGG } farm_lot_kind;
typedef struct {
    uint8_t kind;           // farm_lot_kind
    int16_t res;
    uint8_t stars;
    uint16_t qty;
    uint16_t species;       // LOT_EGG: uovo cromatico garantito
    uint32_t value;         // valore del lotto (prezzi base)
    uint32_t rival;         // offerta piu' alta degli NPC, mai mostrata prima della fine
    uint32_t bid;           // offerta del fattore (i ₽ sono gia' tolti)
} farm_lot;
typedef struct {
    int32_t week;           // settimana dei lotti (0 = nessuna)
    bool resolved;
    farm_lot lots[FARM_LOTS];
} farm_auction;

#define FARM_VENDOR_ITEMS 6
typedef struct {
    int64_t visit;          // minuto d'inizio della visita a cui si riferisce `bought`
    uint8_t bought[FARM_VENDOR_ITEMS];
} farm_vendor;

#define FARM_BARTERS 3
typedef struct {
    int16_t give, get;      // risorse
    uint16_t give_qty, get_qty;
    bool taken;
} farm_barter;
typedef struct {
    int32_t day;            // giorno delle offerte (0 = nessuno)
    uint8_t n;
    farm_barter offers[FARM_BARTERS];
} farm_barters;

typedef struct {
    int32_t week;           // settimana del concorso (0 = nessuno)
    int16_t res;            // prodotto della settimana
    bool delivered, resolved;
    uint16_t score;
    uint16_t rivals[3];
} farm_contest;

// --- Fase 5, blocco 4: paese, opere e fattoria didattica ---------------------------------

#define FARM_WORK_NEEDS 3
typedef struct {
    uint8_t level;          // livello del paese gia' annunciato per posta (1..5)
    int8_t work;            // opera in corso (indice in farmdata), -1 = la prima non finita
    uint16_t given[FARM_WORK_NEEDS]; // unita' donate per ogni richiesta dell'opera in corso
    uint32_t done;          // bit = opera finita (indice in farmdata)
    uint32_t rep_value;     // valore donato (prezzi base) non ancora diventato reputazione
    int32_t visit_day;      // giorno (minuti / 1440) dei punti in visit_points, 0 = nessuno
    uint32_t visit_points;  // attrattiva sommata nelle ore di apertura di oggi
    int32_t ticket_day;     // giorno dell'ultimo incasso della Biglietteria
    uint32_t ticket_last;   // ₽ dell'ultimo incasso
    uint64_t ticket_total;  // ₽ incassati in tutto
    int32_t legend2_month;  // anno * 12 + mese della seconda visita del cliente speciale (livello 5)
} farm_town;

// --- Fase 6, blocco 2: servizi ----------------------------------------------------------

#define FARM_STALLS 6           // posti della Bancarella (uno per livello, +1 con la miglioria)
#define FARM_SHIPS 8            // spedizioni del Molo in viaggio insieme
#define FARM_MUSEUM_MAX 64      // vetrine del Museo
typedef struct {
    int16_t res;            // risorsa in vendita, -1 = posto vuoto
    uint32_t keep;          // unita' da non vendere (scorta)
} farm_stall;
typedef struct {
    int16_t res;            // -1 = nessuna spedizione
    uint8_t stars;
    uint16_t qty;
    uint32_t money;         // ₽ al ritorno
    int64_t start, end;
} farm_ship;
typedef struct {
    int32_t spa_day;        // giorno (minuti / 1440) gia' pagato alle Terme
    int64_t gym_fed[FD_MAX_LEVEL]; // Palestra: per posto, fino a quando il cibo dato basta
    int16_t school_place[FD_MAX_LEVEL]; // Scuola: mestiere insegnato da ogni coppia (-1 = nessuno)
    farm_stall stalls[FARM_STALLS];
    int16_t museum[FARM_MUSEUM_MAX]; // risorse esposte, in ordine di dono
    unsigned museum_n;
    uint32_t museum_value;  // valore donato non ancora diventato reputazione
    farm_ship ships[FARM_SHIPS];
    int32_t ship_week;      // settimana delle spedizioni contate in ships_week_n
    uint8_t ships_week_n;
} farm_services;

// --- Fase 6, blocco 3: decorazioni -------------------------------------------------------

#define FARM_DECOR_MAX 64
typedef struct {
    int16_t res;            // decorazione (risorsa)
    int16_t place;          // luogo accanto a cui sta
    uint8_t slot;           // posto accanto al luogo (0..livello-1)
} farm_decor;

// --- Fase 6, blocco 4: Bestiario dei selvatici ------------------------------------------

typedef struct {
    uint16_t species;
    uint16_t seen;          // volte incontrato (imprevisti ed esplorazioni)
    uint16_t chased;        // cacciato da una guardia
    uint16_t kept;          // tenuto in fattoria
} farm_beast;

// --- Fase 7, blocco 1: statistiche, registro dei mestieri, Pokemon del mese, Diario -----

#define FARM_STATS_DAYS 30      // giorni nell'anello delle statistiche
#define FARM_STATS_RES 160      // risorse contate (indice di farmdata)
typedef enum {
    INCOME_MARKET = 0,      // vendite al mercato
    INCOME_ORDERS,          // ordini, contratti e premi dei clienti
    INCOME_SHIPS,           // spedizioni del Molo
    INCOME_STALL,           // Bancarella
    INCOME_CONTESTS,        // premi dei concorsi
    INCOME_TICKETS,         // Biglietteria
    INCOME_OTHER,           // visitatori, Bestiario, soccorsi, congedi...
    INCOME_COUNT
} farm_income;
typedef struct {
    int32_t day;            // minuti / 1440 (0 = vuoto)
    uint32_t income[INCOME_COUNT];
    uint16_t coins_bought, coins_sold; // Monete di gioco cambiate
    uint32_t produced[FARM_STATS_RES];
    uint32_t work_min[FD_MAX_PLACES];  // minuti di lavoro per luogo
} farm_day;
typedef struct {
    farm_day days[FARM_STATS_DAYS];
    unsigned head;          // days[head] = ultimo giorno con dati
    // Totali di sempre (restano anche dopo la Rifondazione).
    uint64_t produced[FARM_STATS_RES];
    uint64_t income[INCOME_COUNT];
    uint32_t coins_bought, coins_sold;
    uint64_t work_min;
    uint32_t stars3;        // unita' prodotte a 3 stelle
    uint32_t batches, hatched, fossils, trips, rescues, chased, levelups;
    bool shiny;             // ha avuto almeno un cromatico
    uint32_t festival[4];   // prodotti della festa fatti durante la festa (fest_kind)
} farm_stats;

// Registro dei mestieri: una voce per specie che ha lavorato in fattoria.
#define FARM_REGISTRY_MAX 512
typedef struct {
    uint16_t species;
    uint32_t minutes;       // minuti di lavoro in tutto
    uint8_t best_level;     // miglior livello di mestiere raggiunto
    int16_t best_place;     // luogo di quel mestiere
    uint16_t plaques;       // targhe del Pokemon del mese
} farm_registry;

// Targa del Pokemon del mese.
#define FARM_PLAQUES 120
typedef struct {
    uint32_t pid, otid;
    uint16_t species;
    int32_t month;          // anno * 12 + mese - 1 del mese premiato
    int16_t place;          // luogo principale (mestiere +1)
    uint32_t value;         // ₽ prodotti nel mese (prezzi base)
} farm_plaque;

#define FARM_GOALS_MAX 64       // obiettivi del Diario (obiettivi.tsv)

// --- Fase 7, blocco 2: guida, incarichi del giorno, feste --------------------------------

// Eventi della guida a missioni: azioni che non lasciano traccia nello stato.
enum {
    GUIDE_EV_COLLECT = 1 << 0,  // raccolto da un deposito
    GUIDE_EV_FEED = 1 << 1,     // dato un cibo
    GUIDE_EV_HIRE = 1 << 2,     // assunto all'Agenzia
    GUIDE_EV_BANK = 1 << 3,     // arrivato un Pokemon dalla banca
};
typedef struct {
    uint8_t step;           // compito in corso (indice di farmdata.guide); = numero di compiti: finita
    bool skipped;           // saltata dal fattore
    uint32_t events;        // GUIDE_EV_*
} farm_guide;

#define FARM_TASKS 3
typedef enum { TASK_PRODUCE = 0, TASK_SELL, TASK_COLLECT, TASK_FEED, TASK_ORDER, TASK_KIND_COUNT } farm_task_kind;
typedef struct {
    uint8_t kind;           // farm_task_kind
    int16_t param;          // TASK_PRODUCE: risorsa; TASK_COLLECT: luogo; -1 = nessuno
    uint16_t target, progress;
    bool done;
    uint32_t money;         // premio
} farm_task;
typedef struct {
    int32_t day;            // giorno degli incarichi (minuti / 1440), 0 = nessuno
    farm_task t[FARM_TASKS];
    bool bonus;             // premio dei 3 incarichi gia' dato
    uint32_t bonus_money;
    int16_t bonus_res;      // risorsa del premio dei 3 incarichi, -1 = nessuna
    uint32_t done_total;    // incarichi completati in tutto
} farm_tasks;

// --- Fase 7, blocco 3: migliorie, Rifondazione, Semi d'oro, sfide ------------------------

enum {
    CHAL_NO_AGENCY = 1 << 0,    // Senza Agenzia: chiusa per tutta la partita
    CHAL_BANK_ONLY = 1 << 1,    // Solo banca: niente Pokemon interni nuovi
    CHAL_HALF_MARKET = 1 << 2,  // Mercato a meta': vendite al 50%
    CHAL_HARD_YEAR = 1 << 3,    // Anno difficile: imprevisti x2, niente Torre meteo
    CHAL_NO_RECOVERY = 1 << 4,  // Senza recupero: il tempo offline conta al massimo 1 giorno
    CHAL_ALL = 0x1F
};
#define FARM_CHALLENGES 5
#define FARM_KEEP_MAX 6         // Pokemon interni che restano dopo la Rifondazione
#define FARM_SEEDS_BASE 5       // Semi d'oro dalle rifondazioni
#define FARM_SEEDS_MAX 10       // con quelli delle sfide
typedef struct {
    uint16_t perks;         // bit = miglioria comprata (fd_perk_fx)
    uint16_t refounds;      // rifondazioni fatte
    uint8_t seeds_bonus;    // Semi d'oro guadagnati con le sfide
    uint8_t challenges;     // sfide della partita in corso (CHAL_*)
    uint8_t quit;           // sfide abbandonate in questa partita: niente premio
    bool charm;             // Amuleto cromatico
    int64_t founded;        // minuto dell'ultima rifondazione (0 = mai)
} farm_legacy;

// --- Fase 7, blocco 4: Storia, profilo del 3DS, titoli, Almanacco -----------------------

#define FARM_NAME_MAX 32        // nome del fattore in UTF-8 (10 caratteri del profilo del 3DS)
typedef struct {
    uint8_t chapters;       // capitoli sbloccati, in ordine (0..fd->chapter_count)
    int16_t discount;       // luogo scontato del 50% alla prima compera (premio di un capitolo), -1 = nessuno
    char name[FARM_NAME_MAX]; // nome del fattore (dal profilo del 3DS, si puo' cambiare)
    uint8_t bday_month, bday_day; // compleanno; 0 = non impostato: vale il giorno della fondazione
    int16_t bday_year;      // ultimo anno festeggiato (0 = mai)
    uint32_t titles;        // bit = titolo sbloccato (indice di fd->titles)
    int8_t title;           // titolo mostrato, -1 = nessuno
} farm_story;

// Almanacco: voci scoperte (indici di farmdata, nel file per chiave).
#define FARM_ALMANAC_RECIPES 256
typedef struct {
    uint8_t res[FARM_STATS_RES / 8];         // risorse
    uint8_t recipes[FARM_ALMANAC_RECIPES / 8]; // ricette usate
    uint64_t places;        // luoghi posseduti almeno una volta
    uint16_t traits;        // tratti visti (TRAIT_*)
    uint32_t auras;         // aure viste attive (bit = fd_aura_kind)
    uint16_t clients;       // clienti conosciuti
} farm_almanac;

// --- Fase 8, blocco 1: comodita' -------------------------------------------------------

// Fine giornata: passi e soglie delle eccedenze.
enum {
    EOD_COLLECT = 1 << 0,   // raccoglie tutti i depositi
    EOD_SELL = 1 << 1,      // vende le eccedenze sopra la soglia
    EOD_QUEUE = 1 << 2,     // riempie le code dei laboratori
    EOD_FEED = 1 << 3,      // da' il cibo preferito a chi e' sotto il 30%
    EOD_ALL = 0x0F
};
#define FARM_SURPLUS_MAX 64
typedef struct {
    int16_t res;
    uint32_t keep;          // unita' da tenere: il resto si vende
} farm_surplus;
typedef struct {
    uint8_t steps;          // EOD_*
    uint8_t surplus_n;
    farm_surplus surplus[FARM_SURPLUS_MAX];
} farm_eod;

// Modalita' vacanza: il tempo si ferma dall'inizio alla fine (al massimo 30 giorni).
#define FARM_VACATION_DAYS 30
typedef struct {
    int64_t start;          // minuto d'inizio (0 = nessuna vacanza in corso)
    int64_t until;          // fine prevista
    int64_t last;           // inizio dell'ultima vacanza (una ogni 30 giorni)
} farm_vacation;

// Registro degli eventi: anello degli ultimi FARM_EVENTS.
#define FARM_EVENTS 300
typedef enum {
    EV_NONE = 0,
    EV_COLLECT,     // raccolta: place, qty
    EV_SELL,        // vendita al mercato: res, qty, money
    EV_ORDER,       // ordine consegnato: param = tipo d'ordine, money
    EV_INCIDENT,    // imprevisto: param = sim_incident_kind, place, res, qty, money, species
    EV_HATCH,       // uovo schiuso: species
    EV_AUCTION,     // lotto vinto all'asta: res o species, money
    EV_GAZETTE,     // e' uscita la Gazzetta
    EV_BANK_IN,     // Pokemon arrivato dalla banca: species
    EV_BANK_OUT,    // Pokemon spedito nella banca: species
    EV_MINIGAME,    // minigioco: param = minigioco, res, qty
    EV_KIND_COUNT
} farm_event_kind;
typedef struct {
    int64_t t;
    uint8_t kind;           // farm_event_kind
    uint8_t param;
    int16_t place, res;
    uint16_t qty, species;
    uint32_t money;
} farm_event;
typedef struct {
    farm_event v[FARM_EVENTS];
    unsigned head, n;       // v[head] = il piu' recente
} farm_events;

// Minigiochi: giorno (minuti / 1440) dell'ultima partita, uno per minigioco.
#define FARM_MINIGAMES 6

// Allenatore del giocatore, letto da un salvataggio di Unbound alla prima spedizione:
// i Pokemon interni spediti nella banca risultano suoi e nel gioco obbediscono.
typedef struct {
    bool known;
    uint32_t otid;
    uint8_t ot_name[7];     // testo Gen3 gia' codificato
    uint8_t gender;         // 0 maschio, 1 femmina
    uint8_t language;
    uint8_t game;
} farm_trainer;

// Piano di turno: le assegnazioni di tutta la fattoria, con un orario facoltativo.
#define FARM_PLANS 4
#define FARM_PLAN_NAME 16
#define FARM_PLAN_SLOTS 128
typedef struct {
    uint32_t mon;           // id del Pokemon
    int16_t place;
    uint8_t slot;
} farm_plan_entry;

typedef struct {
    bool used;
    char name[FARM_PLAN_NAME];
    int8_t hour;            // 0..23: si applica da solo a quell'ora; -1 = solo a mano
    unsigned count;
    farm_plan_entry e[FARM_PLAN_SLOTS];
} farm_plan;

typedef struct {
    int64_t money;          // ₽, senza limite
    uint8_t reputation;     // 0..10
    int64_t created;        // minuti dal 1/1/1970, ora locale del 3DS
    int64_t last_seen;      // ultimo minuto simulato
    uint32_t next_mon_id;
    farm_place *places;     // uno per luogo di farmdata, stesso indice
    unsigned place_count;
    farm_stock stock;       // magazzino
    farm_mon *mons;
    unsigned mon_count;
    farm_job *jobs;
    unsigned job_count;
    farm_pair *pairs;
    unsigned pair_count;
    int64_t agency_day;     // giorno delle offerte (minuti / 1440), -1 = mai aperta
    unsigned offer_count;
    farm_offer offers[FARM_OFFERS_MAX];
    farm_plan plans[FARM_PLANS];
    farm_daycare daycare[FARM_DAYCARE_MAX];
    farm_trip trips[FARM_TRIPS];
    farm_rescue rescue;
    farm_loan loan;
    farm_gift gifts[FARM_GIFTS];
    uint32_t rep_points;    // punti reputazione in tutto (vedi farm_rep_add)
    farm_trainer trainer;
    // Fase 5, blocco 1.
    int32_t market_day;     // giorno (minuti / 1440) delle vendite contate in sold
    uint16_t *sold;         // unita' vendute oggi per risorsa (indice di farmdata), NULL = nessuna
    unsigned sold_n;
    uint32_t exchange_seq;  // ultimo cambio con le Monete scritto nella partita
    // Fase 5, blocco 2.
    farm_order orders[FARM_ORDER_SLOTS];
    int64_t next_order;     // minuto del prossimo ordine normale (0 = da fissare)
    int32_t legend_month;   // anno * 12 + mese dell'ultimo cliente speciale
    farm_client clients[FD_CLIENTS_MAX]; // stesso indice di farmdata
    farm_contract contract;
    farm_mail mail[FARM_MAIL_MAX];
    unsigned mail_count;    // in ordine di arrivo
    uint16_t legends_got[FARM_LEGENDS_GOT]; // collezione dei leggendari (specie)
    unsigned legends_got_n;
    uint32_t orders_done;
    // Fase 5, blocco 3.
    farm_auction auction;
    farm_vendor vendor;
    farm_barters barter;
    farm_contest contest;
    uint16_t medals[3];     // ori, argenti e bronzi dei concorsi
    // Fase 5, blocco 4.
    farm_town town;
    // Fase 6, blocco 2.
    farm_services sv;
    // Fase 6, blocco 3.
    uint16_t secrets_known; // bit = ricetta segreta scoperta (indice in farmdata.secrets); resta per sempre
    uint8_t secret_hints[FD_SECRETS_MAX]; // bit = ingrediente gia' svelato da un indizio
    farm_decor decor[FARM_DECOR_MAX];
    unsigned decor_count;
    // Fase 6, blocco 4.
    farm_beast beasts[FARM_BESTIARY_MAX]; // in ordine di primo incontro
    unsigned beast_count;
    // Fase 7, blocco 1.
    farm_stats stats;
    farm_registry registry[FARM_REGISTRY_MAX];
    unsigned registry_count;
    farm_plaque plaques[FARM_PLAQUES];
    unsigned plaque_count;
    uint64_t goals_done;    // bit = obiettivo completato (indice di farmdata.goals)
    // Fase 7, blocco 2.
    farm_guide guide;
    farm_tasks tasks;
    // Fase 7, blocco 3.
    farm_legacy legacy;
    // Fase 7, blocco 4.
    farm_story story;
    farm_almanac almanac;
    // Fase 8, blocco 1.
    farm_eod eod;
    farm_vacation vacation;
    farm_events events;
    int32_t minigame_day[FARM_MINIGAMES];
} farm;

typedef enum {
    FARM_OK = 0,
    FARM_NEW,           // file assente
    FARM_ERR_IO,
    FARM_ERR_CORRUPT,   // firma, CRC o sezioni non valide: il file non va sovrascritto
    FARM_ERR_VERSION,   // versione piu' nuova di quella dell'app
} farm_status;

const char *farm_status_str(farm_status s);

// Migliorie e sfide della partita (legacy.h per comprarle e scegliere).
static inline bool farm_perk(const farm *f, unsigned fx) { return (f->legacy.perks >> fx & 1) != 0; }
static inline bool farm_challenge(const farm *f, unsigned bit) { return (f->legacy.challenges & bit) != 0; }

// Partita nuova: Orto e Dormitorio, 3 lavoratori iniziali di livello 5.
// `gd` serve per trovare le specie e la loro EXP (NULL = specie per ID fisso).
bool farm_new(farm *f, const farmdata *fd, const gamedata *gd, int64_t now);
void farm_services_reset(farm_services *sv); // servizi vuoti (Bancarella, Molo, Scuola...)
void farm_free(farm *f);

// Serializzazione completa (header compreso). *out va liberato con free.
bool farm_serialize(const farm *f, const farmdata *fd, uint8_t **out, size_t *size);
farm_status farm_deserialize(farm *f, const farmdata *fd, const uint8_t *data, size_t size);
// Copia completa (passa dal salvataggio): da liberare con farm_free + free. NULL se non riesce.
farm *farm_clone(const farm *f, const farmdata *fd);
// Scrittura atomica e lettura con recupero di un .tmp rimasto a meta'.
bool farm_save(const farm *f, const farmdata *fd, const char *path);
farm_status farm_load(farm *f, const farmdata *fd, const char *path);

// --- Magazzino e depositi ------------------------------------------------------------

bool farm_stock_add(farm_stock *s, int res, unsigned stars, uint32_t qty);
uint32_t farm_stock_count(const farm_stock *s, int res); // tutte le stelle
// Toglie `qty` unita' partendo dalle stelle piu' basse. false (e nulla tolto) se non bastano.
bool farm_stock_take(farm_stock *s, int res, uint32_t qty);
// Come farm_stock_take, e somma in *star_sum le stelle delle unita' prese (NULL = non serve).
bool farm_stock_take_ex(farm_stock *s, int res, uint32_t qty, uint32_t *star_sum);
// Unita' di una risorsa con esattamente quelle stelle.
uint32_t farm_stock_count_stars(const farm_stock *s, int res, unsigned stars);
bool farm_stock_take_stars(farm_stock *s, int res, unsigned stars, uint32_t qty);
uint32_t farm_stock_total(const farm_stock *s);
void farm_stock_free(farm_stock *s);

// Capienza del deposito (nei campi +25% per livello del Silo).
unsigned farm_capacity(const farm *f, const farmdata *fd, int place);
// Sposta tutto il deposito nel magazzino. Restituisce le unita' spostate.
uint32_t farm_collect(farm *f, int place);
uint32_t farm_collect_all(farm *f);

// --- Pokemon e posti ------------------------------------------------------------------

static inline uint8_t farm_mon_nature(const farm_mon *m) { return (uint8_t)(m->pid % 25); }

// Aggiunge un Pokemon interno. Restituisce l'indice o -1.
int farm_add_internal(farm *f, const gamedata *gd, uint16_t species, uint8_t level, uint32_t pid,
                      const uint8_t ivs[6]);
int farm_mon_find(const farm *f, uint32_t id);
// Aggiunge un Pokemon arrivato dalla banca (record dei box di Unbound, non un uovo).
// Restituisce l'indice o -1 (formato non gestito, uovo, specie sconosciuta).
int farm_add_bank(farm *f, const gamedata *gd, uint8_t format, const uint8_t raw[PK_RAW_MAX], uint16_t box,
                  uint16_t slot);
// Il Pokemon (PID, ID allenatore) cambia identita' (PID definitivo alla spedizione):
// mestieri e coppie passano a quella nuova.
void farm_rekey(farm *f, uint32_t old_pid, uint32_t old_otid, uint32_t new_pid, uint32_t new_otid);

// --- Reputazione ------------------------------------------------------------------------
// La reputazione (0..FARM_REP_MAX) sale con i punti accumulati (ordini, soccorso,
// potenziamenti) e non scende mai.
#define FARM_REP_MAX 10
uint32_t farm_rep_threshold(unsigned level); // punti in tutto per arrivare al livello
// Aggiunge punti; restituisce quanti livelli si sono guadagnati.
unsigned farm_rep_add(farm *f, uint32_t points);
// Toglie il Pokemon dalla partita (congedo, rientro in banca). Gli indici successivi
// scalano di uno; mestieri e coppie restano, legati a PID e ID allenatore.
void farm_remove_mon(farm *f, unsigned mon);

typedef enum {
    ASSIGN_OK = 0,
    ASSIGN_NOT_OWNED,   // luogo non comprato
    ASSIGN_NO_SLOT,     // posto oltre quelli del livello
    ASSIGN_TAKEN,       // posto occupato
    ASSIGN_NOT_WORK,    // luogo di servizio
    ASSIGN_NO_ROM,      // la pensione serve i dati della ROM
    ASSIGN_NOT_HERE,    // uova e prestiti non vanno in pensione
    ASSIGN_AWAY,        // in viaggio
    ASSIGN_NO_GUARD,    // guardie solo nei campi dal livello 2 (non nella Serra), e niente uova
} farm_assign_result;

// Servizi con dei posti: Pensione e Scuola (una coppia per livello), Terme e Palestra
// (posti come i luoghi di lavoro).
typedef enum { SERVICE_NONE = 0, SERVICE_DAYCARE, SERVICE_SPA, SERVICE_GYM, SERVICE_SCHOOL } farm_service_kind;
farm_service_kind farm_service_of(const farmdata *fd, int place);
bool farm_is_daycare(const farmdata *fd, int place);
unsigned farm_place_slots(const farm *f, const farmdata *fd, int place);

// slot = FARM_GUARD_SLOT mette il Pokemon di guardia al campo.
farm_assign_result farm_assign(farm *f, const farmdata *fd, unsigned mon, int place, unsigned slot);
bool farm_guard_ok(const farm *f, const farmdata *fd, int place); // il campo ha il posto di guardia
int farm_guard_of(const farm *f, int place);                       // indice della guardia o -1
void farm_unassign(farm *f, unsigned mon);
int farm_slot_mon(const farm *f, int place, unsigned slot); // indice o -1
unsigned farm_place_workers(const farm *f, int place);

// Sceglie la risorsa di un campo o la ricetta di un laboratorio, se il
// livello del luogo la sblocca. Un laboratorio a meta' partita la finisce
// con la ricetta vecchia solo se non cambia: cambiando, la partita riparte
// da zero e gli ingredienti presi tornano in magazzino.
bool farm_set_choice(farm *f, const farmdata *fd, int place, int choice);
// La scelta si puo' fare adesso? (non cambia la partita: serve all'interfaccia per le liste)
bool farm_choice_ok(const farm *f, const farmdata *fd, int place, int choice);

// Mestiere: punti in un luogo e livello corrispondente (1..10).
uint32_t farm_job_points(const farm *f, uint32_t pid, uint32_t otid, int place);
unsigned farm_job_level(uint32_t points);
uint32_t farm_job_points_for(unsigned level); // punti minimi del livello
// Indice della voce di mestiere (la crea se manca e create e' vero), -1 se assente.
int farm_job_index(farm *f, uint32_t pid, uint32_t otid, int place, bool create);
// Punti aggiunti al mestiere (crea la voce se manca).
void farm_job_add(farm *f, uint32_t pid, uint32_t otid, int place, uint32_t points);

// --- Coppie ---------------------------------------------------------------------------

// Indice della coppia (in qualsiasi ordine), creata se manca e create e' vero.
int farm_pair_index(farm *f, const farm_mon *a, const farm_mon *b, bool create);
// Compagni con il flag indicato (FARM_PAIR_CLOSE o FARM_PAIR_FRIENDS).
unsigned farm_pair_count(const farm *f, const farm_mon *m, uint8_t flag);
bool farm_pair_has(const farm_pair *p, const farm_mon *m);

// --- Stato e azioni dei Pokemon -------------------------------------------------------

// Letti del Dormitorio per i Pokemon interni (dipendono dal suo livello).
unsigned farm_beds(const farm *f, const farmdata *fd);
unsigned farm_beds_used(const farm *f);

// Sapori: quello preferito e quello sgradito secondo la natura (FLAVOR_NONE se neutra).
fd_flavor farm_liked_flavor(const farm_mon *m);
fd_flavor farm_disliked_flavor(const farm_mon *m);

static inline bool farm_mon_is_egg(const farm_mon *m) { return (m->flags & FARM_MON_EGG) != 0; }
static inline bool farm_mon_is_away(const farm_mon *m) { return m->trip >= 0; }
// Di guardia in un campo: non lavora, riposa e affronta i selvatici.
static inline bool farm_mon_is_guard(const farm_mon *m) { return m->place >= 0 && m->slot == FARM_GUARD_SLOT; }
bool farm_mon_has_hidden(const farm_mon *m); // abilita' nascosta (interni: flag; banca: record)
char farm_mon_gender(const farm_mon *m, const gamedata *gd); // 'M', 'F', 'N'
bool farm_mon_is_cold(const farm_mon *m, int64_t now);
bool farm_mon_is_veteran(const farm_mon *m);
// Malus dell'umore in percentuale (0, 5, 10, 15) per chi lavora nel suo luogo da troppi giorni.
unsigned farm_mon_boredom(const farm_mon *m, int64_t now);
// Come farm_mon_boredom, con `late_days` giorni in piu' prima di annoiarsi (decorazioni).
unsigned farm_mon_boredom_ex(const farm_mon *m, int64_t now, unsigned late_days);

typedef enum {
    ACT_OK = 0,
    ACT_NO_STOCK,       // nessuna unita' in magazzino
    ACT_WRONG_ITEM,     // non e' un cibo / uno strumento
    ACT_NOT_WORKING,    // gli strumenti si danno solo ai Pokemon al lavoro
    ACT_NOT_INTERNAL,   // i Pokemon della banca non si rinominano
    ACT_BAD_NAME,       // caratteri fuori dal set Gen3 o piu' di 10
    ACT_EGG,            // un uovo non mangia, non tiene strumenti e non si rinomina
    ACT_NO_ROM,         // servono i dati della ROM
    ACT_MAX_LEVEL,      // gia' al livello 100
    ACT_NO_EFFECT,      // la pietra non fa evolvere questo Pokemon
    ACT_AWAY,           // in viaggio
    ACT_NO_BED,         // Dormitorio pieno
} farm_action;

// Dà un cibo dal magazzino (energia, amicizia, effetti e gusti), all'ora f->last_seen.
farm_action farm_feed(farm *f, const farmdata *fd, unsigned mon, int res);
// Dà uno strumento della fattoria dal magazzino; sostituisce quello di prima.
// Pozione e Superpozione curano anche il raffreddore.
farm_action farm_give_tool(farm *f, const farmdata *fd, unsigned mon, int res);
// Soprannome in UTF-8 (vuoto = nome della specie). Solo Pokemon interni.
farm_action farm_rename(farm *f, const gamedata *gd, unsigned mon, const char *name);
void farm_set_favorite(farm *f, unsigned mon, bool on);

// --- Piani di turno -------------------------------------------------------------------

// Salva le assegnazioni attuali nel piano k (0..FARM_PLANS-1), con nome e orario.
bool farm_plan_store(farm *f, unsigned k, const char *name, int hour);
void farm_plan_delete(farm *f, unsigned k);
// Applica il piano: libera tutti, poi rimette ogni Pokemon presente nel suo posto.
// Restituisce i posti rimasti vuoti (Pokemon assente o posto non piu' valido).
unsigned farm_plan_apply(farm *f, const farmdata *fd, unsigned k);
