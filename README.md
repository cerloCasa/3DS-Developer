<div align="center">

<img src="project/meta/banner.png" alt="GuessTheWord" width="384">

# GuessTheWord

**Indovina la parola italiana di 5 lettere e guadagna Monete di gioco del 3DS.**

![Nintendo 3DS](https://img.shields.io/badge/Nintendo_3DS-homebrew-E60012?logo=nintendo3ds&logoColor=white)
![Output](https://img.shields.io/badge/output-.3dsx_%7C_.cia-2BA58F)

</div>

---

Hai 6 tentativi per indovinare una parola di 5 lettere. Dopo ogni tentativo le caselle si colorano:

| Colore | Significato |
|---|---|
| 🟩 verde acqua | lettera giusta al posto giusto |
| 🟧 arancio | lettera presente, ma in un altro posto |
| ⬛ grigio | lettera assente |

Ogni giorno c'è una **parola del giorno**, uguale su ogni console. Dopo puoi giocare tutte le **parole extra** che vuoi.

## 🪙 Monete

Le monete sono le Monete di gioco del sistema, le stesse che si spendono nel negozio della Pokébanca.

| Partita | Premio |
|---|---|
| Parola del giorno indovinata | **5 monete** (6 in modalità difficile) |
| Prime 5 parole extra indovinate nel giorno | **1 moneta** ciascuna |
| Parole extra successive | niente |
| Partita persa | niente |

- La parola del giorno si gioca una volta sola: se la perdi, le monete di quel giorno sono perse.
- Le parole extra perse non consumano premi, ma non si rigiocano: ne arriva un'altra.
- Le Monete di gioco arrivano al massimo a **300**. Se il saldo è pieno, le monete in più sono perse e non si recuperano.
- La partita in corso si salva a ogni tentativo: chiudere il gioco non cambia la parola.

**Modalità difficile**: gli indizi trovati vanno usati nei tentativi successivi (lettere verdi al loro posto, lettere arancio presenti). Si sceglie prima del primo tentativo e resta fissa fino alla fine della partita.

## 📦 Installazione

Ti serve un 3DS con **Luma3DS** e **FBI**, oppure l'**Homebrew Launcher**.

| File | Come si usa |
|---|---|
| `guesstheword.cia` | Copialo sulla SD e installalo con FBI: compare nel menu HOME |
| `guesstheword.3dsx` | Copialo in `sdmc:/3ds/` e aprilo dall'Homebrew Launcher |

Salvataggio e statistiche stanno in `sdmc:/3ds/guesstheword/salvataggio.txt`.

## 🎮 Comandi

| Tasto | Cosa fa |
|---|---|
| D-Pad / Circle Pad | sposta il cursore sulla tastiera |
| A / tocco | preme il tasto; a partita finita passa alla parola successiva |
| B | cancella una lettera |
| R / INVIO | invia il tentativo |
| Y | modalità difficile sì/no (solo prima del primo tentativo) |
| X | statistiche: partite, vittorie, serie, distribuzione, monete ricevute |
| START | esce |

## 🛠️ Compilare

```powershell
docker compose run --rm build
```

I file finiscono in `output/`. Il codice è in `project/source/`:

| File | Cosa contiene |
|---|---|
| `main.c` | grafica, tastiera, comandi, salvataggio su SD |
| `playcoins.c` | lettura e scrittura delle Monete di gioco (copia di `libraries/`) |
| `core/game.c` | colori dei tentativi e regole della modalità difficile |
| `core/progress.c` | premi, statistiche e formato del salvataggio |
| `core/words.c` | caricamento e ricerca nelle liste di parole |

La logica in `core/` si prova sul PC:

```powershell
docker compose run --rm shell -c "make -C tests && tests/gametest"
```

## 📖 Parole

Le liste sono in `project/romfs/parole/`:

- `tentativi.txt`: tutte le parole di 5 lettere accettate, dal dizionario italiano Hunspell di LibreOffice (GNU GPL 3).
- `soluzioni.txt`: le parole da indovinare, cioè le voci base del dizionario fra le 50 000 più usate secondo [FrequencyWords](https://github.com/hermitdave/FrequencyWords). Sono escluse le parole con accenti o con J, K, W, X, Y e quelle elencate in `tools/parole_escluse.txt`.

Per rigenerarle, per esempio dopo aver modificato le esclusioni:

```powershell
docker compose run --rm parole
```

Icona e banner si rigenerano con `tools/grafica.py`.
