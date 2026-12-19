// farmdata.h - tabelle della Pokefattoria (romfs:/data/fattoria/*.tsv).
//
// Luoghi, risorse, ricette, talenti di specie ed effetti delle stagioni stanno
// in file TSV: una risorsa o una ricetta nuova e' una riga in piu', non codice.
// Ogni voce ha una chiave testuale breve (es. "bacche", "orto") che e' anche
// quella scritta nel file della partita, cosi' l'ordine delle righe non conta.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "gamedata.h"

#define FD_KEY 16      // chiave, terminatore compreso
#define FD_NAME 40     // nome visibile in UTF-8
#define FD_RECIPE_IN 4 // ingredienti massimi per ricetta
#define FD_RARE_MAX 4  // risorse rare per campo
#define FD_MAX_LEVEL 5 // livello massimo dei luoghi

typedef enum { LANG_IT = 0, LANG_EN = 1, LANG_COUNT } fd_lang;

typedef enum { PLACE_FIELD, PLACE_LAB, PLACE_SERVICE } fd_place_kind;

typedef enum {
    RES_RAW,        // grezza, prodotta nei campi
    RES_PRODUCT,    // prodotto intermedio o materiale
    RES_FOOD,       // cibo: ridà energia
    RES_TOOL,       // strumento della fattoria, si dà a un Pokemon al lavoro
    RES_CONSUMABLE, // consumabile da usare su un luogo
    RES_ITEM,       // oggetto per i Pokemon interni
    RES_BALL,
    RES_POKEMON,    // non va in magazzino: il laboratorio da' un Pokemon (fossile rianimato)
    RES_DECOR,      // decorazione: non si vende, si mette accanto ai luoghi
} fd_res_cat;

typedef enum { FLAVOR_NONE, FLAVOR_SPICY, FLAVOR_SOUR, FLAVOR_SWEET, FLAVOR_DRY, FLAVOR_BITTER, FLAVOR_NEUTRAL, FLAVOR_CHOSEN } fd_flavor;

typedef enum { SEASON_SPRING, SEASON_SUMMER, SEASON_AUTUMN, SEASON_WINTER, SEASON_COUNT } fd_season;

typedef struct {
    char key[FD_KEY];
    fd_place_kind kind;
    int8_t stat;        // PK_ATK..PK_SPD, -1 se nessuna
    uint32_t types;     // maschera dei tipi favoriti (bit = tipo CFRU)
    uint32_t price;     // 0 = luogo iniziale
    bool outdoor;       // sente il meteo
    float day_mult, night_mult;
    char name[LANG_COUNT][FD_NAME];
    bool greenhouse;    // la Serra: copia una risorsa di un altro campo
    uint8_t rare_n;     // risorse rare del campo (rare.tsv), dal livello 4
    int16_t rare[FD_RARE_MAX];
    uint8_t rare_w[FD_RARE_MAX];
} fd_place;

typedef struct {
    char key[FD_KEY];
    fd_res_cat cat;
    uint32_t price;     // prezzo base in ₽
    uint16_t demand;    // domanda giornaliera del mercato
    int16_t place;      // campo che la produce, -1 per i prodotti
    uint8_t level;      // livello del campo che la sblocca
    float rate;         // unita'/ora di base nel campo
    fd_flavor flavor;
    uint8_t energy;     // energia data dal cibo
    char name[LANG_COUNT][FD_NAME];
} fd_res;

typedef struct {
    int16_t res;
    uint8_t qty;
} fd_amount;

typedef struct {
    int16_t product;
    uint8_t qty;
    int16_t place;      // laboratorio
    uint8_t level;
    float hours;        // ore di lavoro a resa x1 per una partita
    uint8_t n_in;
    fd_amount in[FD_RECIPE_IN];
    int8_t secret;      // indice fra le ricette segrete (ricette_segrete.tsv), -1 = ricetta normale
} fd_recipe;

typedef struct {
    uint16_t species;   // ID interno di Unbound (una riga per forma)
    int16_t place;
    int16_t res;        // risorsa o prodotto, -1 = tutto il luogo
    float mult;
} fd_talent;

typedef struct {
    int16_t res;        // -1 se l'effetto vale per un luogo
    int16_t place;      // -1 se l'effetto vale per una risorsa
    fd_season season;
    float mult;
} fd_season_fx;

typedef enum { TOOL_FX_NONE, TOOL_FX_LANTERN, TOOL_FX_WINTER } fd_tool_fx;

// Strumento della fattoria (strumenti.tsv).
typedef struct {
    int16_t res;
    uint16_t hours;     // ore di lavoro prima di consumarsi
    uint64_t places;    // bit = luogo in cui vale la produzione (tutti 1 = ovunque)
    float prod;         // moltiplicatore della produzione nei luoghi indicati
    float drain;        // moltiplicatore della fatica
    float friend;       // moltiplicatore dell'amicizia guadagnata
    float rare;         // moltiplicatore delle risorse rare (fase 6)
    fd_tool_fx fx;
} fd_tool;

// Mossa da lavoro (mosse_lavoro.tsv): luoghi in cui da' +20%.
typedef struct {
    uint16_t move;      // ID della mossa in Unbound
    uint64_t places;
} fd_work_move;

#define FD_MAX_PLACES 64
#define FD_WORK_MOVE_BONUS 0.20f
#define FD_WORK_MOVE_MAX 2

// Aura di un leggendario al lavoro (leggendari.tsv). Al massimo 3 attive.
typedef enum {
    AURA_NONE = 0,
    AURA_SUN,       // campi all'aperto sempre con il sole
    AURA_RAIN,      // campi all'aperto sempre con la pioggia
    AURA_CALM,      // niente temporali ne' effetti negativi del meteo
    AURA_SEASON,    // Orto, Frutteto e Prato fiorito ignorano la stagione
    AURA_SURPRISE,  // una sorpresa positiva al giorno (sorprese: fase 6)
    AURA_PLACE,     // un luogo x mult
    AURA_SPA,       // le Terme non consumano Carbone (Terme: fase 6)
    AURA_STAMINA,   // fatica -30% per tutti
    AURA_NIGHT,     // un luogo sempre "di notte"
    AURA_FRIENDS,   // amicizia x2 per tutti
    AURA_RARE,      // un luogo: risorse rare x2 (risorse rare: fase 6)
    AURA_AGENCY,    // Agenzia: un'offerta in piu' al giorno
    AURA_COUNT
} fd_aura_kind;

typedef struct {
    fd_aura_kind kind;
    int16_t place;      // AURA_PLACE, AURA_NIGHT, AURA_RARE
    float mult;         // AURA_PLACE
} fd_aura;

// Regione delle esplorazioni (regioni.tsv).
#define FD_LOOT_MAX 8
typedef struct {
    char key[FD_KEY];
    uint8_t reputation; // reputazione che la sblocca
    uint32_t types;     // serve almeno un Pokemon di uno di questi tipi
    uint32_t egg_types; // tipi delle uova e dei selvatici che si trovano
    int16_t loot[FD_LOOT_MAX];
    uint8_t weight[FD_LOOT_MAX];
    uint8_t loot_count;
    char name[LANG_COUNT][FD_NAME];
} fd_region;

// Cliente (clienti.tsv): ordini dai suoi prodotti preferiti, affinita' da 0 a 5 cuori.
#define FD_CLIENT_PREFS 10
#define FD_CLIENTS_MAX 16
typedef struct {
    char key[FD_KEY];
    bool special;       // porta gli ordini dei leggendari
    uint8_t reputation; // reputazione da cui arriva
    int16_t prefs[FD_CLIENT_PREFS];
    uint8_t pref_count;
    char name[LANG_COUNT][FD_NAME];
} fd_client;

// Testi della Gazzetta (gazzetta.tsv): consigli del vecchio fattore e notizie buffe.
#define FD_TEXT 200
typedef struct {
    char text[LANG_COUNT][FD_TEXT];
} fd_text;

// Opera del paese (opere.tsv): si dona a rate, poi da' un bonus per sempre.
#define FD_WORK_NEEDS 3
#define FD_WORKS_MAX 32
typedef enum {
    WORK_FX_EXPLORE = 0,    // durata delle esplorazioni x value
    WORK_FX_DOCK,           // spedizioni in piu' a settimana al Molo (Molo: fase 6)
    WORK_FX_PROD,           // resa dei luoghi `places` x value
    WORK_FX_SUN,            // resa dei luoghi `places` x value col sole
    WORK_FX_ATTRACT,        // attrattiva della fattoria didattica + value
    WORK_FX_HEALTH,         // probabilita' di raffreddore x value
    WORK_FX_COUNT
} fd_work_fx;
typedef struct {
    char key[FD_KEY];
    fd_work_fx fx;
    float value;
    uint64_t places;
    uint8_t n;
    int16_t res[FD_WORK_NEEDS];
    uint16_t qty[FD_WORK_NEEDS];
    char name[LANG_COUNT][FD_NAME];
} fd_work;

// Costo di un potenziamento (potenziamenti.tsv), per livello e tipo di luogo.
#define FD_UPGRADE_NEEDS 4
#define FD_UPGRADE_MIN_PRICE 400   // prezzo di riferimento dei luoghi iniziali
typedef struct {
    float mult;             // ₽ = prezzo del luogo (almeno FD_UPGRADE_MIN_PRICE) x mult
    uint8_t n;
    int16_t res[FD_UPGRADE_NEEDS];
    uint16_t qty[FD_UPGRADE_NEEDS];
} fd_upgrade;

// Decorazione (decorazioni.tsv).
typedef enum { DECOR_FX_NONE = 0, DECOR_FX_LAMP, DECOR_FX_SCARECROW } fd_decor_fx;
typedef struct {
    int16_t res;
    uint8_t attract;    // punti di attrattiva per la fattoria didattica
    uint8_t fx;         // fd_decor_fx
    uint32_t price;     // prezzo al Falegname, 0 = si costruisce soltanto
} fd_decor;
#define FD_SECRETS_MAX 16

// Obiettivo del Diario (obiettivi.tsv).
typedef enum {
    GOAL_PRODUCE = 0,   // produci N unita' della risorsa (param)
    GOAL_STARS3,        // N unita' a 3 stelle
    GOAL_BATCHES,       // N partite nei laboratori
    GOAL_ORDERS,        // N ordini completati
    GOAL_HATCHED,       // N uova schiuse
    GOAL_LEVEL,         // un luogo (param, -1 = qualsiasi) al livello N
    GOAL_PLACES,        // N luoghi comprati
    GOAL_REPUTATION,    // reputazione N
    GOAL_INCOME,        // N ₽ guadagnati in tutto
    GOAL_LEGENDS,       // N leggendari nella collezione
    GOAL_SHINY,         // un cromatico in fattoria
    GOAL_BESTIARY,      // N specie nel Bestiario
    GOAL_MUSEUM,        // N vetrine del Museo
    GOAL_REGISTRY,      // N specie nel registro dei mestieri
    GOAL_TRIPS,         // N viaggi finiti
    GOAL_SECRETS,       // N ricette segrete scoperte
    GOAL_GOLDS,         // N ori ai concorsi
    GOAL_MONTHS,        // N targhe del Pokemon del mese
    GOAL_FESTIVAL,      // N prodotti della festa (param: festa) fatti durante la festa
    GOAL_REFOUNDS,      // N rifondazioni
    GOAL_SPECIAL,       // il cliente speciale e' passato almeno una volta (N = 1)
    GOAL_TYPE_COUNT
} fd_goal_type;
typedef struct {
    char key[FD_KEY];
    uint8_t type;       // fd_goal_type
    int16_t param;      // risorsa o luogo, -1 = nessuno
    uint32_t target;
    uint32_t money;     // premio
    uint8_t rep;        // punti reputazione
    int16_t res;        // risorsa in premio, -1 = nessuna
    uint16_t qty;
    char name[LANG_COUNT][FD_NAME];
} fd_goal;
#define FD_GOALS_MAX 64

// Condizione di un capitolo della storia (stessi tipi degli obiettivi).
typedef struct {
    uint8_t type;       // fd_goal_type
    int16_t param;
    uint32_t target;
} fd_cond;

// Capitolo della Storia della fattoria (storia.tsv, testi in storia_it.txt e storia_en.txt).
#define FD_CHAPTERS_MAX 12
#define FD_CHAPTER_CONDS 2
typedef struct {
    char key[FD_KEY];
    uint8_t n_cond;
    fd_cond cond[FD_CHAPTER_CONDS];
    uint32_t money;
    int16_t res;        // risorsa in premio, -1 = nessuna
    uint16_t qty;
    bool secret;        // svela una ricetta segreta
    int16_t discount;   // luogo scontato del 50% alla prima compera, -1 = nessuno
    bool legend;        // un leggendario garantito
    char name[LANG_COUNT][FD_NAME];
    char *text[LANG_COUNT]; // testo del capitolo (NULL = assente)
} fd_chapter;

// Titolo del fattore (titoli.tsv): una condizione come quella degli obiettivi, senza premio.
#define FD_TITLES_MAX 32

// Compito della guida a missioni del vecchio fattore (guida.tsv).
typedef enum {
    GUIDE_ASSIGN = 0,   // un Pokemon al lavoro nel luogo (param)
    GUIDE_COLLECT,      // raccogli da un deposito
    GUIDE_SELL,         // vendi al mercato
    GUIDE_FEED,         // dai un cibo
    GUIDE_BUY,          // compra il luogo (param)
    GUIDE_PRODUCE,      // produci la risorsa (param)
    GUIDE_ORDER,        // completa un ordine
    GUIDE_HIRE,         // assumi all'Agenzia
    GUIDE_BANK,         // porta un Pokemon dalla banca
    GUIDE_LEVEL,        // porta il luogo (param) al livello qty
    GUIDE_COND_COUNT
} fd_guide_cond;
#define FD_GUIDE_MAX 16
typedef struct {
    char key[FD_KEY];
    uint8_t cond;       // fd_guide_cond
    int16_t param;      // luogo o risorsa, -1 = nessuno
    uint16_t qty;
    uint32_t money;
    char text[LANG_COUNT][FD_TEXT];
} fd_guide_step;

// Miglioria permanente (migliorie.tsv): l'effetto e' legato alla chiave.
typedef enum {
    PERK_DEPOSIT = 0,   // depositi dei campi +10%
    PERK_RARE,          // risorse rare +25%
    PERK_ENERGY,        // fatica -10%
    PERK_WILD,          // selvatici -20%
    PERK_FIELD_SLOT,    // un posto in piu' in ogni campo
    PERK_INGREDIENTS,   // ogni unita' di ingrediente ha il 10% di essere risparmiata
    PERK_BREAKDOWN,     // guasti -30%
    PERK_STARS,         // +5 punti di probabilita' delle 2 stelle
    PERK_LAB_SPEED,     // laboratori +10%
    PERK_QUEUE,         // una ricetta in coda in piu'
    PERK_ORDER,         // un ordine normale aperto in piu'
    PERK_DEMAND,        // domanda del mercato +20%
    PERK_SHIP,          // una spedizione del Molo in piu' a settimana
    PERK_AGENCY,        // un'offerta dell'Agenzia in piu' al giorno
    PERK_STALL,         // un posto della Bancarella in piu'
    PERK_COUNT
} fd_perk_fx;
typedef enum { BRANCH_FIELDS = 0, BRANCH_LABS, BRANCH_TRADE, BRANCH_COUNT } fd_branch;
#define FD_PERK_NEEDS 3
typedef struct {
    char key[FD_KEY];
    uint8_t fx;         // fd_perk_fx
    uint8_t branch;     // fd_branch
    uint8_t tier;       // posizione nel ramo (0 = la prima)
    uint32_t money;
    uint8_t n;
    int16_t res[FD_PERK_NEEDS];
    uint16_t qty[FD_PERK_NEEDS];
    char name[LANG_COUNT][FD_NAME];
} fd_perk;

// Selvatico di un campo (selvatici.tsv), per gli imprevisti.
typedef struct {
    int16_t place;
    uint16_t species;   // prima forma con quel nome
    uint8_t weight;
    uint8_t level_min, level_max;
} fd_wild;

// Valori di fattoria.ini (facoltativo): chiavi mancanti o non valide -> predefinite.
typedef struct {
    uint32_t coin_price;    // [cambio] prezzo_moneta: ₽ per comprare una Moneta di gioco (100)
    uint32_t coin_value;    // [cambio] valore_moneta: ₽ ricevuti per una Moneta (50)
    uint16_t coin_max;      // [cambio] monete_max: tetto delle Monete di gioco (300)
    bool coin_loop;         // valori che fanno guadagnare con un giro di cambio: avviso all'avvio
    uint8_t inc_chance;     // [imprevisti] probabilita: % di un imprevisto ogni 12 ore (40)
    uint8_t inc_weight[3];  // [imprevisti] peso_selvatici, peso_guasti, peso_sorprese (50, 25, 25)
    unsigned bad_keys;      // valori scartati
} fd_cfg;

void fd_cfg_default(fd_cfg *c);
void fd_cfg_parse(fd_cfg *c, const char *text);

typedef struct {
    fd_place *places;
    unsigned place_count;
    fd_res *res;
    unsigned res_count;
    fd_recipe *recipes;
    unsigned recipe_count;
    fd_talent *talents;
    unsigned talent_count;
    fd_season_fx *seasons;
    unsigned season_count;
    fd_tool *tools;
    unsigned tool_count;
    fd_work_move *work_moves;
    unsigned work_move_count;
    uint16_t *legends;      // specie leggendarie (tutte le forme), da leggendari.tsv
    fd_aura *legend_auras;  // stesso indice di legends
    unsigned legend_count;
    unsigned legend_unknown;// nomi di leggendari.tsv che Unbound non ha (ignorati)
    uint16_t *fossils;      // specie che escono da un Fossile, da fossili.tsv
    unsigned fossil_count;
    unsigned fossil_unknown;
    fd_region *regions;
    unsigned region_count;
    fd_client *clients;
    unsigned client_count;
    fd_text *tips, *news;
    unsigned tip_count, news_count;
    fd_work *works;
    unsigned work_count;
    fd_upgrade upgrades[3][FD_MAX_LEVEL + 1]; // [fd_place_kind][livello 2..5]
    int16_t secrets[FD_SECRETS_MAX]; // ricette segrete (indici in recipes)
    unsigned secret_count;
    fd_decor *decors;
    unsigned decor_count;
    fd_wild *wilds;
    unsigned wild_count;
    fd_goal *goals;
    unsigned goal_count;
    fd_guide_step guide[FD_GUIDE_MAX];
    unsigned guide_count;
    fd_perk perks[PERK_COUNT];  // in ordine di file
    unsigned perk_count;
    fd_chapter chapters[FD_CHAPTERS_MAX];
    unsigned chapter_count;
    fd_goal titles[FD_TITLES_MAX]; // solo tipo, parametro, quantita' e nome
    unsigned title_count;
    // Dati della ROM (farmrom.h), messi dall'app dopo il caricamento. NULL = niente ROM:
    // pensione e Laboratorio fossili chiusi, nessuna mossa nuova.
    const struct farmrom_s *rom;
    fd_cfg cfg;
    char error[160];    // primo errore trovato nei TSV (file:riga)
} farmdata;

// Carica i TSV da `dir`. `gd` serve per risolvere i nomi di specie (talenti) e
// mosse (mosse da lavoro): senza, quelle tabelle restano vuote. false = file mancanti o righe non
// valide (dettagli in fd->error).
bool farmdata_load(farmdata *fd, const char *dir, const gamedata *gd);
void farmdata_free(farmdata *fd);

int fd_place_find(const farmdata *fd, const char *key);  // -1 se assente
int fd_res_find(const farmdata *fd, const char *key);
int fd_client_find(const farmdata *fd, const char *key);
int fd_work_find(const farmdata *fd, const char *key);
const fd_decor *fd_decor_of(const farmdata *fd, int res); // NULL se non e' una decorazione
int fd_goal_find(const farmdata *fd, const char *key);
int fd_title_find(const farmdata *fd, const char *key);
int fd_chapter_find(const farmdata *fd, const char *key);
int fd_perk_of(const farmdata *fd, unsigned fx); // indice della miglioria con quell'effetto, -1 = assente
// Prima ricetta che produce `res` nel laboratorio `place` (-1 se nessuna).
int fd_recipe_find(const farmdata *fd, int place, int res);

// Moltiplicatore del talento di `species` per `res` in `place` (1 se nessuno).
float fd_talent_mult(const farmdata *fd, unsigned species, int place, int res);
// Prodotto degli effetti della stagione per la risorsa e il luogo.
float fd_season_mult(const farmdata *fd, fd_season s, int place, int res);

bool fd_is_legend(const farmdata *fd, unsigned species);
const fd_aura *fd_legend_aura(const farmdata *fd, unsigned species); // NULL se non e' leggendario
const fd_tool *fd_tool_for(const farmdata *fd, int res); // NULL se non e' uno strumento
// Mosse adatte al luogo fra le 4 indicate (non limitate a FD_WORK_MOVE_MAX).
unsigned fd_work_moves_at(const farmdata *fd, const uint16_t moves[4], int place);

// Valori dei potenziamenti per livello (1..5).
unsigned fd_level_slots(unsigned level);
unsigned fd_level_capacity(unsigned level);
float fd_level_speed(unsigned level);

const char *fd_season_name(fd_season s);
