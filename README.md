<div align="center">

<img src="project/meta/banner.png" alt="Pokébanca" width="384">

# Pokébanca

**Una banca per i Pokémon dei giochi GBA, direttamente sul Nintendo 3DS.**

![Nintendo 3DS](https://img.shields.io/badge/Nintendo_3DS-homebrew-E60012?logo=nintendo3ds&logoColor=white)
![Gioco](https://img.shields.io/badge/gioco-Pok%C3%A9mon_Unbound_2.1-4CC36A)
![Output](https://img.shields.io/badge/output-.3dsx_%7C_.cia-4CC36A)

</div>

---

Pokébanca legge i salvataggi dei giochi GBA che usi con un emulatore sul 3DS. Ti permette di:

- vedere squadra e box del PC, con statistiche, mosse ed evoluzioni;
- depositare i Pokémon in una **banca** sulla SD senza limite di box, e riprenderli;
- **cercare** fra PC e banca per nome, specie, cromatici e IV perfetti;
- spendere le **Monete di gioco** del 3DS in un negozio: uova, IV, EV, caramelle, mosse, natura, cromatico.

Oggi supporta **Pokémon Unbound 2.1**.

## 📦 Installazione

Ti serve un 3DS con **Luma3DS** e **FBI**, oppure l'**Homebrew Launcher**.

**Con FBI, senza cavi:** apri FBI → *Remote Install* → *Scan QR Code* e inquadra il codice. FBI scarica e installa il `.cia`.

<div align="center">

<img src="project/meta/qr-pokebanca.png" alt="QR per installare Pokébanca 0.8.0 con FBI" width="200">

</div>

**A mano:** scarica i file dalla [release 0.8.0](https://github.com/cerloCasa/3DS-Developer/releases/tag/pokebanca-v0.8.0).

| File | Come si usa |
|---|---|
| `pokebanca.cia` | Copialo sulla SD e installalo con FBI: compare nel menu HOME |
| `pokebanca.3dsx` | Copialo in `sdmc:/3ds/` e aprilo dall'Homebrew Launcher |

Per usare il negozio installa il `.cia`: dall'Homebrew Launcher le Monete di gioco potrebbero non essere accessibili.

## 🎮 Prima di iniziare

1. Metti il salvataggio (`.sav`) e la ROM (`.gba`) **con lo stesso nome** in una di queste cartelle:
   - `sdmc:/pokedaisy/roms`
   - `sdmc:/roms/gba`
   - `sdmc:/gba`
2. **Salva nel gioco** e chiudi l'emulatore.
3. Apri Pokébanca e scegli il salvataggio.

La ROM serve per sprite, evoluzioni e mosse: Pokébanca li legge da lì e non li copia da nessuna parte. Senza ROM l'app funziona lo stesso, ma mostra solo testo.

> [!WARNING]
> Dopo aver usato Pokébanca **non caricare uno stato salvato dell'emulatore** creato prima: riporterebbe il gioco a com'era e annullerebbe gli spostamenti. Riapri il gioco dal salvataggio normale.

## 🕹️ Comandi

| Tasto | Cosa fa |
|---|---|
| Croce | Sposta la selezione |
| **A** | Prendi o posa un Pokémon, scegli |
| **B** | Annulla, torna indietro |
| **X** | Cambia vista: Squadra → Box PC → Banca → Negozio |
| **Y** | Scheda del Pokémon ↔ evoluzioni e prossime mosse |
| **L / R** | Box precedente o successivo |
| **SELECT** | Cerca fra PC e banca |
| **START** | Esci |

Col pennino puoi trascinare un Pokémon, toccare le schede in basso e **toccare il nome di un box della banca per rinominarlo**.

## 🏦 La banca

Per depositare prendi un Pokémon nel **Box PC** con A, passa alla **Banca** con X e posalo in un posto vuoto. Per riprenderlo fai il contrario.

- La banca è un file unico, `sdmc:/3ds/pokebanca/banca.pkb`, condiviso fra tutti i salvataggi.
- Ha sempre un box vuoto in fondo: i box non finiscono mai.
- La squadra si gestisce nel gioco: Pokébanca lavora solo sui box.
- Il box **Preset** di Unbound è in sola lettura.

## 🔎 Ricerca

Premi **SELECT** e scegli i filtri:

- **Nome o specie**: basta una parte del nome, maiuscole e accenti non contano.
- **Cromatici**: tutti oppure solo i cromatici.
- **IV perfetti**: quanti IV a 31 deve avere almeno.
- **Dove**: PC e banca, solo banca o solo PC.

Fra i risultati, **A** porta al box del Pokémon con il cursore sopra, pronto da prendere. L e R cambiano pagina. I Pokémon della banca hanno un punto dorato.

## 🪙 Negozio

Le Monete di gioco sono quelle che il 3DS ti dà camminando, fino a 10 al giorno e al massimo 300. Nel negozio le spendi così:

| Articolo | Prezzo predefinito |
|---|---|
| **Vendi** un Pokémon del PC o della banca | ricevi da 1 a 20 monete |
| **Uovo** di una specie la cui famiglia hai catturato | da 6 a 40 |
| **IV +1 / IV −1** | 1 |
| **EV +10 / EV −10** | 1 |
| **Caramella rara** · **5 Caramelle** | 2 · 8 |
| **Mossa** fra quelle che la specie impara salendo di livello | 4 |
| **Natura** | 10 |
| **Cromatico** | 60 |

- Ogni acquisto mostra un'anteprima e chiede conferma.
- Le uova vanno nel primo posto libero del PC. Scegli specie, genere e natura; IV casuali, EV a zero, mai cromatiche.
- Una specie si sblocca quando un Pokémon della sua famiglia risulta catturato nel Pokédex.

Per cambiare i prezzi copia [`negozio.ini`](project/romfs/config/negozio.ini) in `sdmc:/3ds/pokebanca/negozio.ini` e modificalo. Se una combinazione di prezzi permette di guadagnare monete comprando e rivendendo, all'avvio compare un avviso.

## 🛟 Sicurezza

- Prima della prima modifica di ogni sessione Pokébanca copia salvataggio, banca e Monete di gioco in `sdmc:/3ds/pokebanca/backup` (tiene gli ultimi 10 di ciascuno).
- Ogni scrittura è verificata rileggendo il file.
- Se il 3DS si spegne a metà di uno spostamento o di un acquisto, al riavvio Pokébanca lo completa o lo annulla. Non si perdono né Pokémon né monete.
- Se il salvataggio cambia mentre l'app è aperta, per esempio perché hai giocato nel frattempo, Pokébanca si ferma invece di sovrascriverlo.

Per ripristinare un backup copialo al posto del file originale, togliendo la data dal nome.

---

## 🛠️ Per sviluppatori

L'app nasce dal template [3DS-Developer](https://github.com/cerloCasa/3DS-Developer) (branch `main`): ambiente Docker con devkitARM, citro2d e makerom.

| Comando | Cosa fa |
|---|---|
| `docker compose run --rm build` | 🔨 Compila e mette `.3dsx` e `.cia` in `output/` |
| `docker compose run --rm clean` | 🧹 Cancella i file generati |
| `docker compose run --rm shell` | 💻 Apre un terminale nell'ambiente di sviluppo |

<details>
<summary><b>Test su PC</b></summary>

<br>

Il nucleo (`project/source/core`) si compila anche per PC, e i test lavorano su copie dei salvataggi in `testdata/`. Quella cartella non va su git, perché contiene salvataggi personali.

```powershell
docker compose run --rm --entrypoint sh pkdump -c "make -C project/tests"
```

| Test | Cosa prova |
|---|---|
| `banktest` | Scrittura del salvataggio, banca, spostamenti e recupero dopo un'interruzione |
| `edittest` | Modifiche del negozio (IV, EV, livelli, mosse, natura, cromatico) e uova |
| `shoptest` | Prezzi, `negozio.ini`, Monete di gioco, acquisti e recupero |
| `searchtest` | Ricerca fra PC e banca |
| `pkdump` · `romdump` · `eggdump` | Stampano salvataggio, dati della ROM ed elenco delle uova |

</details>

<details>
<summary><b>Da dove vengono i dati</b></summary>

<br>

- Nomi di specie, mosse, strumenti e abilità: tabelle in `project/romfs/data/unbound`, importate da [PUSE](https://github.com/Zannael/PUSE) (licenza MIT) con `project/scripts/import_puse_data.py`.
- Sprite, tipi, statistiche, evoluzioni e mosse per livello: letti dalla ROM a runtime. Nessuna grafica dei giochi è inclusa nell'app.
- Icone del negozio: disegni originali fatti con le primitive di citro2d.

</details>
