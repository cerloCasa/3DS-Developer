# Piano: nuova UI della Pokéfattoria (fase 11)

> Piano del 20/12/2026, dopo la 0.9.1 provata sul 3DS. Obiettivi:
> 1. icone disegnate al posto delle iniziali, con una guida di stile da seguire ovunque;
> 2. luoghi che dicono a colpo d'occhio cosa fanno: tempo al prossimo raccolto, velocità, contenuto, perché sono fermi;
> 3. nuove schermate progettate prima in HTML, con un aspetto più moderno.
>
> Versione di arrivo: **0.10.0**. Il formato di `fattoria.pkf` non cambia: è un lavoro di sola interfaccia, più una funzione di calcolo nel nucleo.

## Stato

- **20/12/2026**: blocchi 1 e 2 in bozza, in attesa del via.
  - [STILE_UI.md](STILE_UI.md) è la guida.
  - [design/schermate.html](design/schermate.html) ha 9 schermate e i componenti. Va aperta da un server locale (`py -3 -m http.server` dalla radice, poi `/design/schermate.html`), perché aperta da disco il browser non carica gli script accanto.
  - Icone provvisorie in [design/icone.js](design/icone.js).
  - Dati da `tools/design_dati.py` su una partita di `farmsim` (nuova opzione `-t ora`).
- **21/12/2026**: blocco 4 fatto, blocco 5 in parte, provato in Citra (`tools/citra.ps1`).
  - `place_info_get` in `core/placeinfo.c` e `sim_place_forecast` in `sim.c`. La previsione usa la stessa resa della simulazione, con l'energia che cala. `test_place_info` in `farmtest` la confronta con la simulazione vera: stessi minuti, al più 2 di scarto su 3 ore.
  - Schermata del luogo nuova:
    - in alto il gettone dello stato e il motivo del fermo, per esempio "mancano Bacche, ce ne sono 221 nel deposito dell'Orto";
    - velocità, prossima unità o partita, deposito pieno, coda;
    - il deposito con il contenuto;
    - i lavoratori con energia e resa;
    - per i servizi cosa fanno e come vanno.
  - Mappa: pallino di stato e tempo su ogni luogo. Il fumetto "!" e il badge contano tutti i luoghi fermi.
  - Bug corretti:
    - il cursore della mappa copriva il luogo;
    - l'etichetta "guardia" era sovrapposta;
    - i posti della Pensione uscivano dallo schermo;
    - c'era la pagina Deposito nei servizi;
    - comparivano tempi come "111 h e 36 min";
    - "1 giorni" e "unita'" nel riepilogo;
    - ₽ veniva mostrato come "?" nei testi.
  - **Comandi aggiunti** per le funzioni che prima esistevano solo nel nucleo (provati in Citra):
    - laboratori: pagina **Coda** (aggiungi con le frecce, tocca per togliere) e pagina **Prova** (fino a 4 ingredienti con quantità, conferma, esito e indizi già trovati);
    - servizi: pagina **Gestione** per Scuola (mestiere di ogni coppia), Bancarella (posti, scorta, togli, scelta della risorsa), Museo (lista con "nuova vetrina", dona 1 o tutto) e Molo (lista, 1-3 giorni con carico e paga);
    - Magazzino: voce **Servizi…** nelle azioni di una risorsa (Bancarella, Museo, Molo).

## Punto di partenza

- **Dove ci sono ancora le iniziali**:
  - [home.c](project/source/home.c): gli 8 pulsanti del menu hanno un tondo colorato con la prima lettera;
  - [draw.c](project/source/draw.c): un Pokémon senza ROM è un disco con le prime due lettere del nome;
  - [ui.c](project/source/ui.c): `ui_res_icon` mostra due lettere se manca la pixel art. Oggi le 87 risorse hanno tutte un disegno, ma una risorsa aggiunta in un TSV ricadrebbe sulle lettere.
- **Pixel art**: tutta in [tools/grafica.py](tools/grafica.py), cioè modelli ASCII, poi PNG in `project/gfx/art/`, atlante `art` e `art_map.h`. Ci sono 87 risorse a 24×24, 34 luoghi a 32×32 e 5 icone meteo a 12×12. Le nuove icone seguono la stessa strada.
- **Schermata del luogo** (`place_top` in [place.c](project/source/place.c)):
  - un campo mostra solo "Produce: X";
  - un laboratorio mostra la ricetta, gli ingredienti e una barra senza tempi;
  - per ogni lavoratore ci sono sprite, nome ed energia.
  - Mancano velocità, tempo al prossimo pezzo, tempo al deposito pieno, motivo del fermo e contenuto del deposito, che sta su un'altra pagina.
- **Mappa** (`map_draw` in [home.c](project/source/home.c)): mostra il disegno del luogo, il riempimento con le file di piante e il fumetto "!". Non ci sono tempi né stato.
- **Dati che servono già nel nucleo**:
  - `sim_mon_rate`: resa all'ora di un Pokémon in un dato minuto;
  - `farm_capacity`;
  - `fp->acc`: frazione dell'unità in corso;
  - `fp->progress` e `recipe->hours`;
  - `fp->queue`, `fp->broken`, `fp->boost_until`;
  - `place_needs_attention` in [game.c](project/source/game.c).
- **Due stili convivono**: legno e carta (`COL_WOOD`, `COL_PAPER` in `ui.h`) e il blu notte della Pokébanca (`COL_NAVY`, `COL_PANEL` in `draw.h`). Raggi, margini e dimensioni del testo sono scelti schermata per schermata.

## Blocco 1: guida di stile (`STILE_UI.md`)

Un documento corto e vincolante. Ogni schermata nuova o rifatta lo segue, e il controllo finale di ogni blocco lo usa come lista.

- **Identità**: resta la fattoria calda (legno, carta, verde foglia), ma più piatta e pulita. Basta legno a tutto schermo dietro ogni cosa: fondo unico chiaro, schede di carta con ombra morbida, legno solo per barra in alto e barra dei pulsanti.
- **Gettoni di colore**, con nomi e ruoli, da tenere identici nell'HTML (variabili CSS) e in C (`#define` in un nuovo `style.h`):
  - superfici: `SUP_FONDO`, `SUP_SCHEDA`, `SUP_SCHEDA2`, `SUP_LEGNO`;
  - testo: `TXT_1`, `TXT_2`, `TXT_SU_SCURO` (il testo non prende mai il colore della categoria);
  - accenti: `ACC_PRIMARIO` (verde), `ACC_ORO` (₽ e Monete);
  - stati, sempre con icona e parola, mai solo colore: `ST_OK` "Produce", `ST_ATTESA` "Pieno" o "In coda", `ST_FERMO` "Fermo", `ST_GUASTO` "Guasto";
  - categorie delle risorse: gli 8 colori di `ui_cat_color`, rivisti perché si distinguano anche fra loro.
- **Misure**:
  - griglia di 4 px;
  - raggi 4 (gettoni e barre), 8 (schede), 12 (finestre);
  - margine dello schermo 8 px, spazio fra schede 6 px.
- **Testo**, quattro dimensioni sole:
  - 9 (note);
  - 11 (corpo);
  - 13 (titoli di scheda);
  - 16 (titolo della schermata).
  - Nessun testo sotto 9 px.
  - Numeri importanti (tempo, quantità) in grassetto simulato (doppio disegno a +0,5 px) solo nelle schede dei luoghi.
- **Icone**:
  - tre dimensioni intere, perché la pixel art non va mai scalata a fattori non interi: 12 (dentro il testo e nei gettoni), 16 (righe di lista), 24 (pulsanti e titoli);
  - i luoghi restano a 32, e vanno disegnati 1:1 o ×2;
  - stesso contorno scuro `k` e stessa luce in alto a sinistra di `grafica.py`.
- **Componenti** (ognuno diventa una funzione `ui_*`, e nell'HTML una classe):

  | Componente | Uso |
  |---|---|
  | barra in alto | data, meteo, ₽, Monete |
  | barra dei pulsanti | icona 24 + etichetta, al posto della griglia con le iniziali |
  | scheda luogo | icona 32, nome, gettone di stato, tempo, velocità, barra del deposito |
  | gettone di stato | icona 12 + parola, colore di stato |
  | barra con etichetta | riempimento + "12/40" o "35 min" a destra, mai una barra muta |
  | riga di lista | icona 16, testo, valore a destra allineato |
  | linguette, finestre, avvisi | stessi raggi e colori |
- **Tempi** (una sola funzione `ui_fmt_eta`):
  - "ora";
  - "4 min";
  - "1 h 05";
  - "3 h";
  - "> 1 g";
  - "—" se fermo.
  - I tempi stimati, che cambiano con meteo e orario, hanno il prefisso "~".
- **Velocità**: campi "3,2/h"; laboratori "1 partita ogni 2 h 10". Stessa virgola decimale in italiano, punto in inglese.

## Blocco 2: schermate in HTML

Cartella `design/`, aperta nel browser senza server. Serve a decidere l'aspetto prima di scrivere C.

- `design/schermate.html`: un'unica pagina con tutte le schermate, a misura vera del 3DS.
  - Lo schermo sopra è 400×240, quello sotto 320×240, uno sopra l'altro come sulla console.
  - Si possono ingrandire ×2 o ×3 senza sfocare (`image-rendering: pixelated`).
- `design/stile.css`: i gettoni del blocco 1 come variabili CSS. Un solo posto da cambiare; i valori vengono poi copiati in `style.h`.
- Le icone sono i PNG veri di `project/gfx/art/`, più quelle nuove del blocco 3, così l'HTML mostra esattamente la pixel art del gioco.
- I dati delle schermate vengono da un JSON di esempio, `design/esempio.json`. Lo scrive `tools/fattoria_viewer.py` da un `.pkf` vero, così luoghi, tempi e numeri sono realistici e non inventati.
- Schermate da preparare, in quest'ordine:
  1. **Home**: mappa sopra, con gli stati sui luoghi; sotto, la barra dei pulsanti con le icone.
  2. **Fattoria**: elenco di tutti i luoghi come schede (icona, stato, tempo, deposito) e scelta fra elenco e mappa.
  3. **Campo**: velocità totale, prossimo pezzo, deposito pieno fra…, lavoratori con resa singola ed energia.
  4. **Laboratorio**: ricetta, ingredienti presenti o mancanti, partita in corso con tempo, coda con tempi, guasto.
  5. **Servizio** (Dormitorio, Pensione…): cosa fa adesso e chi c'è.
  6. **Deposito, Magazzino, Ordini, Posta, Agenzia, Scelta del Pokémon**: restyle con le stesse schede e righe.
  7. **Finestre e avvisi**: conferma, menu, avviso in basso.
- **Controllo prima di passare al C**: ti mando le schermate e le scegli o le correggi. Le leggibilità si controllano anche a ×1, cioè come sul 3DS. È il punto in cui cambiare idea costa poco.

## Blocco 3: icone disegnate

Tutte in [tools/grafica.py](tools/grafica.py), stesso stile e stessa palette, aggiunte all'atlante `art`.

- **Menu della home** (24×24 e 16×16):
  - Fattoria: fienile;
  - Magazzino: cassa;
  - Mercato: bancarella con tenda;
  - Ordini: lista con spunta;
  - Agenzia: cartellino;
  - Banca: Poké Ball in cassaforte;
  - Diario: libro;
  - Posta: busta.
- **Icone di interfaccia** (12×12):
  - orologio (tempo);
  - freccia veloce (velocità);
  - cesta (deposito);
  - fulmine (energia);
  - faccina (umore);
  - lucchetto;
  - scudo (guardia);
  - "!" (attenzione);
  - chiave inglese (guasto);
  - coda;
  - ₽ e Moneta;
  - stella;
  - concime, batteria, esca, repellente (effetti attivi sul luogo).
- **Pokémon senza ROM**: al posto delle iniziali, la silhouette di una Poké Ball sul disco del colore del tipo (uovo per le uova). Il nome resta scritto sotto, dove c'è già.
- **Risorse**: se una risorsa non ha disegno, si usa l'icona della sua categoria (8 icone: grezza, prodotto, cibo, strumento…), mai le lettere.
- **Regola di controllo**: alla fine del blocco, nessuna funzione disegna più lettere al posto di un'immagine. `grep` di "Prime due", "iniziale" e `initial` in `project/source` deve restare vuoto, e `grafica.py` avvisa se una chiave dei TSV non ha disegno.
- Ogni icona nuova entra anche nell'HTML del blocco 2, per controllarla accanto alle altre.

## Blocco 4: stato dei luoghi nel nucleo (calcolo provato su PC)

Una funzione sola, nel nucleo e senza grafica, così si prova in `farmtest` e la usano mappa, scheda e schermata del luogo:

```c
typedef enum {
    PST_EMPTY,        // nessuna scelta o nessun lavoratore
    PST_WORKING,      // produce
    PST_FULL,         // deposito pieno: si ferma
    PST_NO_INPUT,     // laboratorio senza ingredienti (res_missing)
    PST_BROKEN,       // laboratorio guasto
    PST_TIRED,        // lavoratori senza energia
    PST_SERVICE,      // servizio: nessun raccolto
} place_state;

typedef struct {
    place_state state;
    float rate;            // campi: unità/ora; laboratori: ore di lavoro all'ora
    int32_t next_min;      // minuti al prossimo pezzo o alla fine della partita (-1 = mai)
    int32_t full_min;      // campi: minuti al deposito pieno (-1 = mai)
    int32_t queue_min;     // laboratori: minuti alla fine della coda (-1 = mai)
    uint16_t stored, cap;  // deposito
    int16_t res_missing;   // primo ingrediente mancante
    bool estimated;        // il tempo dipende da meteo o orario: si mostra "~"
} place_info;

void place_info_get(const farm *f, const farmdata *fd, const gamedata *gd, int place, int64_t minute, place_info *out);
```

- **Calcolo**:
  - velocità = somma di `sim_mon_rate` dei lavoratori nel minuto attuale, più potenziamenti attivi;
  - prossimo pezzo = `(1 - acc) / rate`;
  - deposito pieno = `(cap - stored - acc) / rate`;
  - laboratorio = `(hours - progress) / rate`, più le partite in coda;
  - l'energia che cala è considerata: se un lavoratore si ferma prima, il tempo lo tiene in conto.
- **Prove in `farmtest`**, con e senza ROM:
  - per molti luoghi e partite di esempio, il tempo previsto si confronta con la simulazione vera, facendo avanzare una copia della `farm` minuto per minuto fino all'evento;
  - tolleranza: 10% o 5 minuti; più larga quando `estimated` è vero;
  - stati: ogni caso dell'enum ha almeno una prova.
- **Costo**: si calcola una volta al minuto di gioco per tutti i luoghi, e non a ogni fotogramma, così la mappa resta a 60 fps.
- Il simulatore `farmsim` e il visualizzatore HTML possono usare la stessa funzione per scrivere i tempi nel CSV. È facoltativo, ma utile per vedere se i tempi tornano.

## Blocco 5: nuove schermate in C

Seguendo l'HTML approvato e la guida di stile:

1. `style.h` con i gettoni, nuove funzioni `ui_*` (scheda luogo, gettone di stato, barra con etichetta, riga di lista, `ui_fmt_eta`). Le vecchie `ui_paper` e `ui_tag` restano finché ci sono schermate da rifare, poi si tolgono.
2. **Home**: barra dei pulsanti con icone. Sulla mappa, accanto a ogni luogo posseduto: gettone di stato piccolo, tempo al prossimo evento e anello o barra del deposito al posto delle sole file di piante.
3. **Fattoria**: elenco a schede di tutti i luoghi, ordinabile per "prima a riempirsi" o per stato (i fermi in cima). Il tasto per passare da elenco a mappa si ricorda nelle opzioni.
4. **Luogo**: le tre pagine diventano una schermata sopra con tutto lo stato (blocco 4) e una sotto con le azioni. Il deposito si vede già nello schermo sopra, con le icone e le quantità.
5. **Restyle** di Magazzino, Mercato, Ordini, Posta, Agenzia, Banca, Diario, Scelta del Pokémon e finestre.
6. **Testi**: chiavi nuove in `it.txt` e `en.txt`, con stessa lunghezza controllata sulle schede più strette.

## Blocco 6: controllo e uscita

- `farmtest` con e senza ROM, `make -s all`, build 3DS.
- Controllo dello stack come dopo la 0.9.1: `objdump` dell'`.elf`, nessun frame sopra pochi KB.
- Buffer dei testi: le schede mostrano molti numeri, quindi `C2D_TextBuf` va misurato sulla Fattoria con tutti i luoghi posseduti (una partita avanzata di `farmsim`).
- **Da provare sul 3DS**:
  - leggibilità dei testi da 9 px;
  - icone a 12 px;
  - fluidità della mappa con gli stati;
  - tempi che scendono in modo credibile;
  - nessuna schermata con le vecchie iniziali.
- ROADMAP aggiornata con le scelte della fase 11, README con le nuove schermate (immagini prese dall'HTML), versione **0.10.0** e release dopo il tuo via.

## Ordine e punti di decisione

| Passo | Cosa | Serve il tuo via? |
|---|---|---|
| 1 | Guida di stile | no, entra nell'HTML |
| 2 | HTML delle schermate, con icone provvisorie dove mancano | **sì**: scegli o correggi l'aspetto |
| 3 | Icone disegnate (aggiornano anche l'HTML) | **sì**: un'occhiata alla tavola delle icone |
| 4 | `place_info` nel nucleo con test | no |
| 5 | Schermate in C | no, seguono l'HTML approvato |
| 6 | Controllo, versione 0.10.0, release | **sì**, per pubblicare |

I passi 3 e 4 non dipendono l'uno dall'altro e possono procedere insieme dopo il passo 2.
