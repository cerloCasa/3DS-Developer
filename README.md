<div align="center">

<img src="project/meta/banner.png" alt="Pokéfattoria" width="384">

# Pokéfattoria

**Una fattoria gestionale dove i tuoi Pokémon lavorano, compagna della Pokébanca sul Nintendo 3DS.**

![Nintendo 3DS](https://img.shields.io/badge/Nintendo_3DS-homebrew-E60012?logo=nintendo3ds&logoColor=white)
![Gioco](https://img.shields.io/badge/gioco-Pok%C3%A9mon_Unbound_2.1-4CC36A)
![Output](https://img.shields.io/badge/output-.3dsx_%7C_.cia-4CC36A)

</div>

---

Pokéfattoria è un gestionale che va avanti anche ad app chiusa. Tu:

- metti i Pokémon al lavoro in **34 luoghi**: campi, laboratori e servizi;
- raccogli, trasformi e **vendi** le risorse, consegni gli **ordini** dei clienti e fai crescere il paese;
- curi i Pokémon: **energia**, cibo preferito, mestieri, amicizia, uova e coppie di amici;
- porti i Pokémon dalla **Pokébanca** e li rimandi indietro con l'esperienza guadagnata;
- cambi i Pokédollari della fattoria in **Monete di gioco** del 3DS, da spendere nel negozio della Pokébanca.

Ci sono anche diario, collezioni, feste stagionali, minigiochi con accelerometro e microfono, 3D sulla mappa, musica chiptune e notifiche nel menu HOME. Oggi supporta **Pokémon Unbound 2.1**.

## 📦 Installazione

Ti serve un 3DS con **Luma3DS** e **FBI**, oppure l'**Homebrew Launcher**.

**Con FBI, senza cavi:** apri FBI → *Remote Install* → *Scan QR Code* e inquadra il codice. FBI scarica e installa il `.cia`.

<div align="center">

<img src="project/meta/qr-pokefattoria.png" alt="QR per installare Pokéfattoria 0.10.0 con FBI" width="200">

</div>

**A mano:** scarica i file dalla [release 0.10.0](https://github.com/cerloCasa/3DS-Developer/releases/tag/pokefattoria-v0.10.0).

| File | Come si usa |
|---|---|
| `pokefattoria.cia` | Copialo sulla SD e installalo con FBI: compare nel menu HOME |
| `pokefattoria.3dsx` | Copialo in `sdmc:/3ds/` e aprilo dall'Homebrew Launcher |

Per le Monete di gioco e le notifiche nel menu HOME installa il `.cia`.

> [!TIP]
> Per musica e suoni serve `sdmc:/3ds/dspfirm.cdc`: se non ce l'hai, crealo una volta con **DSP1**. Senza, la fattoria funziona lo stesso, in silenzio.

## 🎮 Prima di iniziare

- **Da sola** la fattoria funziona: parti con 3 Pokémon e il vecchio fattore ti guida passo passo.
- **Con la Pokébanca** puoi portare i tuoi Pokémon a lavorare. La banca è `sdmc:/3ds/pokebanca/banca.pkb`; se la Pokébanca ha un'operazione a metà, aprila prima lei.
- **Con la ROM di Unbound** (`.gba`, nelle stesse cartelle della Pokébanca: `sdmc:/pokedaisy/roms`, `sdmc:/roms/gba` o `sdmc:/gba`) vedi gli sprite dei Pokémon e l'Agenzia offre tutte le specie. La ROM si legge e basta: non si copia da nessuna parte.
- Per spedire in banca i Pokémon nati in fattoria, la prima volta scegli un salvataggio di Unbound: la fattoria ne legge **solo** nome e ID dell'allenatore. I salvataggi `.sav` non vengono mai scritti.

## 🕹️ Comandi

| Tasto | Cosa fa |
|---|---|
| Croce | Cursore sulla mappa o nelle liste |
| **A** | Apri, scegli, prendi o posa un Pokémon |
| **B** | Indietro, fino alla home |
| **X** | Raccogli tutti i depositi |
| **Y** | Scheda del Pokémon o della risorsa; nel luogo, il minigioco |
| **L / R** | Pagina precedente o successiva |
| **L + R** (tenuti) | Schede rapide: Gazzetta, Fine giornata, Raccogli, Opzioni |
| **START** | Opzioni (lingua, notifiche, musica, suoni, vacanza) ed esci |

Il pennino fa tutto quello che fanno i tasti.

## 🌾 Come si gioca

1. **Assegna** i Pokémon ai posti di lavoro, a mano o con l'**assegnazione automatica**, che pensa anche ai materiali dei potenziamenti.
2. Il tempo passa anche ad app chiusa (fino a 7 giorni recuperati). Quando torni **raccogli** dai depositi.
3. Vendi al **mercato** (ogni risorsa ha una domanda al giorno), consegna gli **ordini** e usa i laboratori per i prodotti che valgono di più.
4. Con i ₽ compra **luoghi** e **potenziamenti** (dal livello 3 servono anche materiali: Legna, Lingotti, Stoffa, Vetro, Attrezzi).
5. Tieni d'occhio l'**energia**: chi lavora sempre si stanca in un giorno e rende un quarto. Il cibo rimedia: nel Magazzino c'è **Dai a tutti gli stanchi**, e la **Fine giornata** fa raccolta, vendita delle eccedenze, code dei laboratori e pasti in un tocco.
6. Allo **sportello di cambio** (scheda Banca) 100 ₽ diventano 1 Moneta di gioco; una Moneta torna a valere 50 ₽.

Giocando tre volte al giorno si arriva a circa **100 Monete al giorno in 3 mesi**, con una visita la sera in 5–6 mesi.

## 💾 File sulla SD

| File | Contenuto |
|---|---|
| `sdmc:/3ds/pokefattoria/fattoria.pkf` | La partita, con firma e CRC |
| `sdmc:/3ds/pokefattoria/opzioni.ini` | Lingua, notifiche, musica e suoni |
| `sdmc:/3ds/pokefattoria/fattoria.ini` | Facoltativo: valori dell'economia (cambio, imprevisti) |
| `sdmc:/3ds/pokefattoria/backup/` | Ultime copie di partita, banca e Monete di gioco |
| `sdmc:/3ds/pokebanca/banca.pkb` | La banca, condivisa con la Pokébanca |

## 🛠️ Per chi sviluppa

| Comando | Cosa fa |
|---|---|
| `docker compose run --rm build` | Compila `.3dsx` e `.cia` in `output/` |
| `make -C tests farmtest && ./farmtest` | Test del nucleo su PC (con `FARMTEST_ROM` anche quelli con la ROM) |
| `make -C tests balance` | Guardia del bilanciamento: 9 partite simulate di un anno |
| `python tools/fattoria_viewer.py fattoria.pkf` | Pagina HTML con statistiche e collezioni da una copia della partita |
| `py -3 tools/grafica.py`, `meta_grafica.py`, `audio.py` | Rigenerano pixel art, icona e banner, musica e suoni |

Il progetto completo, con tutte le regole del gioco, è in [ROADMAP.md](ROADMAP.md). Grafica, musica e suoni sono originali, fatti dagli script in `tools/`.

> [!NOTE]
> Progetto amatoriale, non affiliato a Nintendo, Game Freak o The Pokémon Company. Pokémon è un marchio dei rispettivi proprietari.
