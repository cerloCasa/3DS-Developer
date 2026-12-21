# Guida di stile della Pokéfattoria

> Fase 11, blocco 1. Vale per ogni schermata nuova o rifatta. I valori sono gli stessi in tre posti:
> - [design/stile.css](design/stile.css): variabili CSS delle schermate HTML;
> - `project/source/style.h`: `#define` in C, dal blocco 5;
> - [tools/grafica.py](tools/grafica.py): palette della pixel art.
>
> Si cambiano prima nel CSS e poi si copiano.

## 1. Idea

- **Fattoria calda, aspetto pulito.** Legno, carta e verde restano l'identità, ma piatti: niente venature, niente bordi doppi, niente legno a tutto schermo dietro ogni cosa.
- **Sopra si guarda, sotto si tocca.**
  - Lo schermo superiore (400×240) mostra il contesto: mappa, stato del luogo, dettagli.
  - Lo schermo inferiore (320×240) ha le azioni: pulsanti, liste, scelte.
  - La barra di stato (data, ora, meteo, ₽, Monete) passa sopra.
- **Ogni numero ha un'etichetta, ogni barra ha un valore.** Una barra senza "12/40" o "35 min" accanto non basta.
- **Lo stato non è mai solo un colore**: ha sempre un'icona e una parola.
- **Niente iniziali al posto delle immagini.** Se un disegno manca, si usa l'icona della categoria.

## 2. Colori

| Gettone | Valore | Uso |
|---|---|---|
| `SUP_FONDO` | `#F3EAD8` | fondo delle schermate |
| `SUP_SCHEDA` | `#FFFBF2` | schede, righe, finestre |
| `SUP_SCHEDA2` | `#EFE3CC` | parti rientrate: tracce delle barre, linguette spente, righe alterne |
| `SUP_BORDO` | `#DCCBAE` | bordo di 1 px delle schede |
| `SUP_LEGNO` | `#6E4726` | barra di stato e barra dei comandi |
| `SUP_LEGNO2` | `#8A5D36` | pulsanti sul legno |
| `SUP_PRATO` | `#9BCB63` | solo il fondo della mappa |
| `TXT_1` | `#2B2118` | testo principale |
| `TXT_2` | `#6B5A4A` | testo secondario, unità, note |
| `TXT_CHIARO` | `#FFF8EC` | testo sul legno e sui pulsanti pieni |
| `ACC_PRIMARIO` | `#2F8F4E` | pulsante principale, selezione nelle liste |
| `ACC_SELEZIONE` | `#F2B705` | contorno di 2 px dell'elemento scelto con la croce |
| `ACC_ORO` | `#C98A00` | Pokédollari e Monete (solo icone e cifre grandi) |
| `ST_OK` | `#2F9E55` | Produce |
| `ST_AZIONE` | `#D98E04` | Pieno, Manca, Stanchi: serve un intervento |
| `ST_FERMO` | `#8A7F72` | Vuoto, nessuno al lavoro, nessuna scelta |
| `ST_GUASTO` | `#D2453F` | Guasto, errori |
| `ST_INFO` | `#3A7FC4` | Servizio attivo, avvisi neutri |

- **Gettone di stato**: fondo `SUP_SCHEDA`, bordo e icona del colore di stato, testo `TXT_1`. Il testo non prende mai il colore dello stato, così resta leggibile.
- **Categorie delle risorse**: gli 8 colori di `ui_cat_color`, usati solo come striscia di 3 px o fondo dell'icona, mai per il testo.
- **Ombra**: un rettangolo `#00000022` spostato di 0,+2 px sotto schede e pulsanti. Una sola ombra, nessuna sfumatura.

## 3. Misure

- **Griglia di 4 px.** Margine dello schermo 8, spazio fra schede 6 (eccezione voluta: due schede da 4 sono troppo strette, da 8 troppo larghe), spazio interno 6 o 8.
- **Raggi**: 4 per gettoni, barre e campi; 8 per schede e pulsanti; 12 per le finestre.
- **Bordi**: 1 px `SUP_BORDO`; 2 px `ACC_SELEZIONE` per l'elemento scelto.
- **Barra di stato**: 18 px in alto sullo schermo superiore.
- **Barra dei comandi**: 22 px in basso sullo schermo inferiore. Mostra i tasti validi in quella schermata (A, B, X, Y, L/R) con la loro azione.
- **Righe di lista**: 28 px (icona 24) o 36 px (icona 32, per luoghi e Pokémon).
- **Area da toccare**: almeno 24×24 px, anche se l'elemento disegnato è più piccolo.

## 4. Testo

| Nome | px | Uso |
|---|---|---|
| `T_TITOLO` | 16 | titolo della schermata, uno per schermo |
| `T_SCHEDA` | 13 | titolo di scheda, cifre grandi delle schede di stato |
| `T_CORPO` | 11 | testo normale, righe di lista, pulsanti |
| `T_NOTA` | 9 | unità, note, etichette sotto le cifre |

- Nessun testo sotto 9 px.
- Le cifre importanti (tempi, quantità) vanno in `T_SCHEDA` con il "grassetto" del 3DS: lo stesso testo ridisegnato a +0,5 px. Si usa solo per le cifre.
- Numeri: virgola decimale in italiano ("3,5/h"), punto in inglese. Migliaia con il punto in italiano ("19.720 ₽").

## 5. Icone

| Tipo | Modello | Disegno | Dove |
|---|---|---|---|
| risorse, menu | 12×12 | ×2 = 24 px | pulsanti, righe, ricette |
| menu della home | 12×12 | ×3 = 36 px | solo gli 8 pulsanti della home |
| risorse piccole | 12×12 | ×1 = 12 px | dentro il testo e nei gettoni |
| luoghi | 16×16 | ×2 = 32 px | mappa, schede dei luoghi |
| interfaccia, meteo | 12×12 | ×1 = 12 px | stati, tempi, barra di stato |

- **Mai scalare a fattori non interi**: un'icona da 24 non va mai a 16 px. L'unica riduzione ammessa è da 24 a 12, cioè lo stesso modello a ×1.
- Stile di `grafica.py`: contorno `k` (colore principale molto scuro), ombra `b`, luce `c` in alto a sinistra, stessi colori fissi (`w`, `y`, `g`…).
- **Pokémon senza ROM**: disco del colore del tipo con la silhouette di una Poké Ball (uovo per le uova). Il nome resta sotto.
- **Icone di interfaccia**:

  | Icona | Significato |
  |---|---|
  | orologio | tempo |
  | freccia doppia | velocità |
  | cesta | deposito |
  | fulmine | energia |
  | luna | stanchi |
  | spunta | produce |
  | pausa | fermo |
  | chiave inglese | guasto |
  | triangolo "!" | manca qualcosa |
  | lucchetto | posto chiuso |
  | scudo | guardia |
  | righe | coda |
  | moneta | Monete |
  | stella | qualità |

## 6. Componenti

| Componente | Forma | Contenuto |
|---|---|---|
| **barra di stato** | legno, 18 px | data, ora, icona meteo · a destra ₽ e Monete con icona |
| **barra dei comandi** | legno, 22 px | gettoni "Ⓐ Apri", "Ⓧ Raccogli"…; a destra la pagina (1/3) |
| **scheda luogo** | scheda 8, riga da 36 | icona 32 · nome (`T_CORPO` grassetto) e livello (`T_NOTA`) · gettone di stato · tempo · barra del deposito con "41/480" |
| **scheda di stato** | scheda 8, 3 affiancate | icona 12 + etichetta `T_NOTA` sopra, cifra `T_SCHEDA` sotto |
| **gettone di stato** | raggio 4, alto 14 | icona 12 + parola `T_NOTA` |
| **barra con valore** | traccia `SUP_SCHEDA2`, raggio 4, alta 6 | riempimento del colore del significato (verde produzione, oro deposito, energia verde → `ST_AZIONE` sotto 30) e valore a destra |
| **pulsante** | raggio 8, alto 24 | pieno `ACC_PRIMARIO` con testo chiaro (azione principale, uno per schermata); chiaro `SUP_SCHEDA` con bordo (le altre); spento `SUP_SCHEDA2` e testo `TXT_2` |
| **linguette** | alte 20, raggio 8 in alto | attiva `SUP_SCHEDA`, spente `SUP_SCHEDA2` |
| **riga di lista** | 28 o 36 px | icona · testo · valore allineato a destra; riga scelta con fondo verde chiaro e barra di 3 px `ACC_PRIMARIO` a sinistra |
| **finestra** | raggio 12, ombra | velo `#00000066` sotto; titolo `T_SCHEDA`, testo, pulsanti in basso (principale a destra) |
| **avviso** | in basso sullo schermo superiore | scheda scura `SUP_LEGNO` con testo chiaro e icona; sparisce da solo |

## 7. Tempi e velocità

- Una sola funzione, `ui_fmt_eta(minuti)`:

  | Minuti | Testo |
  |---|---|
  | 0 | "ora" |
  | 1–59 | "N min" |
  | ore esatte | "N h" |
  | altro sotto il giorno | "1 h 05" |
  | da 1 a 7 giorni | "1 g 14 h" |
  | oltre | "> 7 g" |
  | mai, fermo | "—" |

- **Stime**: se il tempo dipende da meteo, orario o energia che cala, si scrive "~" davanti ("~1 g 14 h"). Il prossimo pezzo, di solito vicino, è senza "~".
- **Velocità**:
  - campi in unità all'ora: "11,5/h";
  - laboratori come ritmo: "1 ogni 16 min";
  - un singolo Pokémon: "+3,8/h".
- **Ordine delle cifre nelle schede di un campo**: prossimo pezzo, velocità, deposito pieno fra.
- **Ordine nelle schede di un laboratorio**: fine partita, ritmo, fine della coda.

## 8. Stati dei luoghi

| Stato | Colore | Icona | Parola | Tempo mostrato |
|---|---|---|---|---|
| produce | `ST_OK` | spunta | Produce | prossimo pezzo |
| pieno | `ST_AZIONE` | cesta | Pieno | "—", e invito a raccogliere |
| manca | `ST_AZIONE` | "!" | Manca *risorsa* | "—" |
| stanchi | `ST_AZIONE` | luna | Stanchi | "—" |
| guasto | `ST_GUASTO` | chiave | Guasto | "—" |
| vuoto | `ST_FERMO` | pausa | Fermo | "—" |
| servizio | `ST_INFO` | stella | Attivo | effetto del servizio |

Sulla mappa ogni luogo posseduto mostra:
- il gettone ridotto alla sola icona, con il bordo del colore di stato;
- il tempo in `T_NOTA`;
- una barra del deposito di 3 px sotto il disegno.

## 9. Controllo per ogni schermata

- [ ] Solo i colori della tabella, testo solo in `TXT_*`.
- [ ] Solo le quattro dimensioni di testo, nessuna sotto 9 px.
- [ ] Icone a 12, 24 o 32, mai scalate a fattori non interi.
- [ ] Margini e spazi su 4 px.
- [ ] Ogni barra ha il suo valore scritto, ogni stato ha icona e parola.
- [ ] Barra dei comandi con i tasti validi.
- [ ] Nessuna iniziale al posto di un'immagine.
- [ ] Le stringhe inglesi entrano nella stessa larghezza di quelle italiane.
