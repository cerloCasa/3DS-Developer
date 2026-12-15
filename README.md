<div align="center">

<img src="project/meta/banner.png" alt="FantaVincenzo" width="384">

# FantaVincenzo

**Il client del [FantaVincenzo](https://fantavincenzo.cerlo.it) per Nintendo 3DS.**

![Nintendo 3DS](https://img.shields.io/badge/Nintendo_3DS-homebrew-E60012?logo=nintendo3ds&logoColor=white)
![Output](https://img.shields.io/badge/output-.3dsx_%7C_.cia-F2C14E)

</div>

---

Dalla console, con l'account del sito, puoi:

- seguire il **live** della giornata: classifica, gare, punteggi, voti ed eventi di ogni giocatore;
- schierare la **formazione**: modulo Mantra, titolari, panchina in ordine, capitano e vice;
- fare **mercato**: svincoli, offerte, clausole, difese e rilanci di 1 credito.

L'app parla con le stesse API del sito (`https://fantavincenzo.cerlo.it/api`), quindi le regole sono le sue. I controlli di rosa e crediti li fa il server.

## 📦 Installazione

Ti serve un 3DS con **Luma3DS** e **FBI**, oppure l'**Homebrew Launcher**, collegato al Wi-Fi.

| File | Come si usa |
|---|---|
| `fantavincenzo.cia` | Copialo sulla SD e installalo con FBI: compare nel menu HOME |
| `fantavincenzo.3dsx` | Copialo in `sdmc:/3ds/` e aprilo dall'Homebrew Launcher |

> [!IMPORTANT]
> **Data e ora della console** devono essere giuste e sull'ora italiana. Con la data sbagliata la connessione sicura al sito fallisce e i conti alla rovescia sono sbagliati.

## 🎮 Comandi

Al primo avvio inserisci username e password del sito. Restano sulla SD in `sdmc:/3ds/fantavincenzo/accesso.ini` finché non esci dall'account (SELECT nella home).

**Home**: frecce e A (o tocco) per aprire Live, Formazione o Mercato · Y aggiorna · SELECT esce dall'account · START chiude.

**Live**

| Tasto | Giornata | Gara |
|---|---|---|
| A / tocco | apre la gara | |
| ◀ ▶ | giornata precedente / successiva | squadra di casa / ospite |
| ▲ ▼ | scorre le gare | sceglie il giocatore |
| X | | titolari ↔ panchina |
| Y | aggiorna (in diretta ogni 60 s da solo) | aggiorna |
| B | home | torna alla giornata |

**Formazione**

| Tasto | Cosa fa |
|---|---|
| ▲ ▼ | scorre modulo, slot del campo e panchina |
| L R (o ◀ ▶ sul modulo) | cambia modulo: chi può resta in campo |
| ◀ ▶ sul campo | passa alla linea accanto |
| ◀ ▶ in panchina | sposta il giocatore nell'ordine dei cambi |
| A | sceglie il giocatore per lo slot o la panchina (prima i ruoli naturali, poi gli adattati con −1) |
| X / Y | capitano / vice |
| SELECT | toglie il giocatore |
| START | salva |
| B | esce (chiede conferma se non hai salvato) |

Il bordo colorato dei giocatori viene dalle probabili formazioni di fantacalcio.it: verde titolare, giallo panchina, rosso infortunato o squalificato.

**Mercato**

| Tasto | Cosa fa |
|---|---|
| X | svincola un giocatore della rosa (ricevi la quotazione meno 1) |
| Y | cerca nel listone e offre: almeno la quotazione per uno svincolato, almeno il triplo (clausola) per il giocatore di un altro. I tuoi giocatori sotto clausola compaiono in cima, da difendere |
| A | rilancia di 1 credito sull'offerta in testa di un'altra squadra |
| L R | finestra precedente / successiva |
| SELECT | aggiorna |
| B | home |

In alto vedi la squadra "se la finestra chiudesse adesso": crediti, portieri, giocatori di movimento e Under-21, in rosso se fuori dalle regole.

## 🛠️ Compilare

```powershell
docker compose run --rm build
```

I file finiscono in `output/`. Il codice è in `project/source/`:

| File | Cosa contiene |
|---|---|
| `net.c` | HTTPS con libcurl + mbedtls, accesso HTTP Basic, JSON con jansson |
| `ui.c` | testo, liste, tastiera, dialoghi, date UTC → ora italiana |
| `main.c` | accesso, home e avvio |
| `live.c` · `formazione.c` · `mercato.c` | le tre sezioni |

La connessione sicura usa i certificati radice di Let's Encrypt (ISRG Root X1 e X2) in `project/romfs/cacert.pem`. Il banner si rigenera con `tools/banner.py` dalla foto del sito.
