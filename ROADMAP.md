# Pokéfattoria — ROADMAP

> Progetto del 18/12/2026, app separata per 3DS e compagna della Pokébanca. **Stato: fasi da 1 a 10 completate, versione 0.10.0 pubblicata (fase 11 in corso: stato dei luoghi e comandi di servizi e laboratori)**. La fase 3 è stata divisa in 4 blocchi: resa e stato dei Pokémon; piani di turno, Agenzia e congedo; pensione, uova, fossili ed evoluzioni; esplorazioni, soccorso, prestiti e aure. I test sono in `project/tests/farmtest.c`.

Pokéfattoria è un gestionale di media profondità. I Pokémon lavorano in **campi** e producono **risorse**. Nei **laboratori** altri Pokémon le trasformano in prodotti migliori. I prodotti si vendono al **mercato**, con prezzi che cambiano ogni giorno, oppure ai **clienti** che lasciano ordini ben pagati. Con il denaro si comprano e si potenziano i luoghi, si assumono Pokémon all'**Agenzia**, e lo **sportello di cambio** converte il denaro in Monete di gioco del 3DS.

La fattoria **non tocca i salvataggi GBA**. Lo scambio di Pokémon passa solo dalla **Pokébanca**: i Pokémon arrivano dalla banca e ci tornano, e anche quelli nati in fattoria si possono spedire lì.

## Scelte fatte

| Tema | Scelta |
|---|---|
| App | **Separata**, nome **Pokéfattoria**, gioco supportato **Unbound 2.1** |
| Collegamento | **Solo con la Pokébanca** (`banca.pkb`). Nessuna scrittura sui `.sav` |
| Pokémon | Dalla **banca**, oppure **interni**: 3 iniziali più quelli dell'Agenzia |
| Interni → banca | Si possono spedire nella banca **gratis**, come veri Pokémon di Unbound con l'**allenatore del giocatore** |
| Agenzia | **Qualsiasi specie**, anche leggendaria, frenata da fasce di reputazione, offerte rare e leggendari solo come ricompense |
| Valuta | **Pokédollari (₽)** interni senza limite, con un **cambio in entrambe le direzioni** con le Monete di gioco |
| Ritmo monete | Una partita avanzata deve poter dare **100 o più Monete di gioco al giorno**. Il negozio della Pokébanca resta com'è |
| Produzione | **Continua**, anche ad app chiusa, finché il deposito non è pieno |
| Profondità | **Media**: catene di 2–3 passaggi e ordini da pianificare |
| Risorse | **Agricole e artigianali**, lavorate dai Pokémon nei **laboratori** |
| Mercato e clienti | **Prezzi giornalieri** e **ordini a scadenza** |
| Luoghi | **13 campi**, **10 laboratori** e **11 luoghi di servizio**. **Si comprano** con i ₽ e si **potenziano**: posti, deposito, velocità, nuove risorse e ricette |
| Oggetti | Cibo, strumenti, consumabili, oggetti per i Pokémon interni (Caramelle Rare, pietre evolutive) e **Ball** che decidono la Ball dei Pokémon spediti nella banca |
| Resa | **Tipo, livello, natura e statistiche, talenti di specie** |
| Esperienza | **EXP vera** nel record del Pokémon più un **livello di mestiere** interno |
| Fatica | **Energia**, che si recupera riposando o con il cibo |
| Eventi | **Stagioni**, **meteo del giorno**, **fiere settimanali** |
| Schermi | **Sopra la mappa** con cursore, oppure un **pannello contestuale**; **sotto un menu a griglia** (touch). Stile **legno e carta**, font di sistema, 3D leggero sulla mappa |
| Borsa del GBA | I prodotti restano in fattoria |
| Iniziali | **Lavoratori fissi**: Bidoof, Roggenrola e Combee |
| Rientro in banca | **Box e posto scelti a mano** a ogni rientro |
| Extra | **Pensione** con uova come in Unbound, **amicizia** che sale, **cromatici** all'Agenzia, **congedo** dei Pokémon interni |
| Obiettivi | **Collezione dei leggendari**, **diario degli obiettivi**, **registro dei mestieri** |
| Notifiche | Notifiche nel menu HOME per **depositi pieni** e **clienti speciali** |
| Audio | **Musica ed effetti originali** in stile chiptune, che si possono spegnere |
| Mosse | Le **mosse da lavoro** danno un bonus, con al massimo 2 mosse che contano |
| Strumenti | **Strumenti della fattoria** dati ai Pokémon al lavoro, che si consumano col tempo. Lo strumento del record non conta |
| Giorno e notte | **Ciclo giorno/notte**: di notte i tipi notturni rendono di più |
| Pokémon interni | Limitati dai posti del **Dormitorio**, che si potenzia |
| Tutorial | **Guida a missioni** del vecchio fattore |
| Partite | **Una sola** fattoria |
| Assenza | Si recuperano al massimo **7 giorni** |
| Altre funzioni | **Qualità** a stelle, **gusti** secondo la natura, **piani di turno**, **esplorazioni**, **albero delle migliorie**, **Rifondazione**, **feste stagionali**, **concorsi**, **incarichi del giorno**, **contratti**, **minigiochi** (accelerometro e pennino), **Pokémon del mese**, **statistiche**, **tratti individuali**, **aure dei leggendari**, **prestiti**, **catena delle schiuse**, **clienti con una storia**, **Gazzetta**, **asta della domenica**, **fattoria didattica**, **ricette segrete**, **Serra**, **Bestiario**, **missioni di soccorso**, **assegnazione automatica**, **modalità vacanza**, **registro degli eventi**, **coda dei laboratori**, **umore e varietà**, **soprannomi**, **eredità del mestiere**, **venditore ambulante**, **baratto**, **cassetta della posta**, **Storia della fattoria**, **sfide della Rifondazione**, **titoli del fattore**, **Almanacco**, **filtri e ricerca**, **preferiti**, **Fine giornata**, **visualizzatore su PC**, **coppie di amici**, **veterani**, **salute**, **paese che cresce**, **opere del paese**, **decorazioni**, **profilo del 3DS** (nome e compleanno), **microfono**, **schede rapide**, **ordinamento del magazzino** |
| Altre app | Nessun collegamento oltre a banca e Monete di gioco |

## Il giro di gioco

1. Al primo avvio la fattoria ti affida 3 lavoratori di livello 5, uguali per tutti:
   - **Bidoof** per Orto e Pascolo;
   - **Roggenrola** per la Miniera;
   - **Combee** per il Bosco e il Miele.

   Il **vecchio fattore** apre la **guida a missioni**: 10 compiti, uno alla volta. Per esempio: assegna Bidoof all'Orto, raccogli le Bacche, vendi al mercato, prepara un Succo, compra il Pascolo, completa un ordine, assumi un Pokémon all'Agenzia, porta un Pokémon dalla banca. Ogni compito sblocca il successivo e dà qualche ₽. Finché la guida non è finita, i clienti chiedono solo ordini facili.
2. Assegni i Pokémon ai posti di lavoro. Quelli presi dalla banca escono dalla banca finché lavorano.
3. Il tempo passa, anche ad app chiusa. Quando torni, **raccogli** dai depositi.
4. Mandi le risorse ai laboratori, vendi al mercato o completi gli ordini dei clienti.
5. Con i ₽ compri luoghi e potenziamenti, assumi all'Agenzia oppure cambi i ₽ in Monete di gioco.
6. Rimandi i Pokémon nella banca con l'EXP guadagnata. Dalla Pokébanca li riporti nel gioco come sempre.

## Collegamento con la Pokébanca

- Pokéfattoria legge e scrive `sdmc:/3ds/pokebanca/banca.pkb`, versione 1, con le stesse regole della Pokébanca: firma, CRC e scrittura atomica. Se la versione è sconosciuta o il file è corrotto, la banca non si tocca e si gioca solo con i Pokémon interni.
- **Dalla banca alla fattoria**: journal, poi fattoria (con il Pokémon), poi banca (posto vuoto), con lo stesso schema di `transfer.c`.
- **Dalla fattoria alla banca**: scegli **a mano box e posto** della banca, dalla scheda Banca, che mostra i box come la Pokébanca. Poi journal, banca (con il Pokémon, EXP e amicizia aggiornate) e infine fattoria (posto vuoto). Se il posto scelto è occupato, non si scrive nulla.
- **Pokémon interni spediti nella banca**: si crea un vero record dei box di Unbound con specie, livello, EXP, natura, IV, mosse del livello, la **Ball scelta** fra quelle prodotte in Officina (Poké Ball se non ne hai) e luogo "Pokéfattoria". È lo stesso motore delle uova della Pokébanca, con un nuovo `pke_create_mon`. Da quel momento il Pokémon è della banca e può tornare in fattoria come tutti gli altri.
- **Allenatore**: alla prima spedizione la fattoria chiede di scegliere un salvataggio di Unbound, **solo in lettura**, e ne legge nome, genere e ID allenatore (`pke_trainer_from_save`). Li ricorda nel file della partita. Nel gioco i Pokémon risultano tuoi e obbediscono.
- **Se la Pokébanca è a metà di un'operazione** (esiste un suo journal), la fattoria non tocca la banca e chiede di aprire prima la Pokébanca. Lo stesso vale per i journal della fattoria, che si recuperano all'avvio.
- Prima della prima modifica di ogni sessione si fa un backup di `banca.pkb`, del file della partita e di `gamecoin.dat` (ultime 10 copie). Se la banca cambia sulla SD mentre la fattoria è aperta, la fattoria si ferma invece di sovrascriverla.

## Luoghi

### Campi (producono risorse grezze)

| Campo | Statistica | Tipi favoriti | Risorse (livello che le sblocca) | Prezzo |
|---|---|---|---|---|
| 🌱 **Orto** | Dif. Sp. | Erba, Coleottero, Terra | Bacche (1) · Erbe medicinali (3) | iniziale |
| 🐄 **Pascolo** | Difesa | Normale, Erba, Lotta | Latte Mumu (1) · Lana (3) | 500 ₽ |
| 🌲 **Bosco** | Attacco | Coleottero, Volante, Erba, Lotta | Legna (1) · Miele (3) | 1.000 ₽ |
| ⛏️ **Miniera** | Attacco | Roccia, Acciaio, Terra, Lotta | Minerale di ferro (1) · Frammenti di pietra (3) | 2.500 ₽ |
| 🎣 **Lago** | Velocità | Acqua, Ghiaccio, Volante | Alghe (1) · Perle (3) | 5.000 ₽ |
| 🌸 **Prato fiorito** | Att. Sp. | Folletto, Erba, Coleottero | Fiori (1) · Nettare (3) | 1.500 ₽ |
| 🍎 **Frutteto** | Velocità | Erba, Volante, Coleottero | Ghicocche (1) · Frutta dolce (3) | 3.500 ₽ |
| 🌋 **Cratere** | Att. Sp. | Fuoco, Roccia, Terra | Carbone (1) · Ossidiana (3) | 8.000 ₽ |
| 🏜️ **Dune** | Difesa | Terra, Roccia, Acciaio | Sabbia (1) · Fossili (3) | 10.000 ₽ |
| 🌙 **Grotta** | Dif. Sp. | Buio, Spettro, Psico, Veleno | Minifunghi (1) · Polvere di stella (3) | 12.000 ₽ |
| 🧊 **Ghiacciaio** | Dif. Sp. | Ghiaccio, Acqua | Ghiaccio puro (1) · Cristalli (3) | 15.000 ₽ |
| ⚡ **Parco eolico** | Velocità | Elettro, Volante, Acciaio | Energia (1) · Calamite (3) | 20.000 ₽ |
| 🌿 **Serra** | quella del campo copiato | quelli del campo copiato | Le risorse di un altro campo già comprato, a metà velocità | 25.000 ₽ |

- La **Grotta** rende ×1,5 di notte e ×0,7 di giorno, oltre al bonus notturno dei tipi. È il campo pensato per Buio, Spettro e Psico.
- Il **Ghiacciaio** rende ×1,25 d'inverno e ×0,8 d'estate.
- **Cratere** e **Parco eolico** sono al chiuso: il meteo non li tocca, tranne il temporale, che dà +30% al Parco eolico.
- La **Serra** copia un campo già comprato (si sceglie, e si può cambiare): produce le stesse risorse a **metà velocità**, ma **senza stagioni né meteo**, quindi anche le Bacche d'inverno o il Ghiaccio puro d'estate. Non dà risorse rare e non ha imprevisti.

### Laboratori (trasformano le risorse)

| Laboratorio | Statistica | Tipi favoriti | Prezzo |
|---|---|---|---|
| 🍳 **Cucina** | Att. Sp. | Fuoco, Normale, Erba | 800 ₽ |
| 🧵 **Telaio** | Velocità | Coleottero, Psico, Folletto | 2.000 ₽ |
| 🔨 **Fucina** | Attacco | Fuoco, Acciaio, Lotta | 3.000 ₽ |
| ⚗️ **Erboristeria** | Att. Sp. | Erba, Veleno, Psico | 4.000 ₽ |
| 🔴 **Officina Ball** | Dif. Sp. | Acciaio, Elettro, Normale | 6.000 ₽ |
| 🧀 **Caseificio** | Difesa | Normale, Ghiaccio | 2.500 ₽ |
| 🎨 **Tintoria** | Velocità | Folletto, Acqua, Psico | 5.000 ₽ |
| 🪟 **Vetreria** | Att. Sp. | Fuoco, Roccia | 7.000 ₽ |
| 🔬 **Laboratorio di ricerca** | Att. Sp. | Psico, Acciaio | 25.000 ₽ |
| 🦴 **Laboratorio fossili** | Att. Sp. | Psico, Elettro, Roccia | 30.000 ₽ |

- Il **Laboratorio fossili** rianima un Pokémon fossile da un Fossile, 5 Energia e 24 ore di lavoro. Il Pokémon diventa **interno** di livello 5 e occupa un letto del Dormitorio. Il Fossile dà una specie fossile a caso tra quelle di Unbound (`fossili.tsv`), e le specie si leggono dalla ROM: senza ROM il laboratorio è chiuso.
- Il **Laboratorio di ricerca** produce gli oggetti per i Pokémon interni: Caramelle Rare e pietre evolutive.

### Altri luoghi (servizi, non producono risorse)

| Luogo | Prezzo | Effetto |
|---|---|---|
| 🛏️ **Dormitorio** | iniziale | Letti per i Pokémon interni (vedi sotto) |
| 🥚 **Pensione** | 8.000 ₽ | Uova (vedi "Pensione") |
| 🏚️ **Silo** | 5.000 ₽ | Capienza dei depositi di tutti i campi +25% per livello, fino a +125% |
| 🛒 **Bancarella** | 4.000 ₽ | Vende da sola una risorsa scelta mentre sei via, a prezzo del giorno ma solo entro la domanda giornaliera. Un posto per livello |
| 🗼 **Torre meteo** | 6.000 ₽ | Mostra il meteo dei prossimi 1–3 giorni, in base al livello: il meteo è calcolato da un seme, quindi si conosce prima |
| ♨️ **Terme** | 9.000 ₽ | Un Pokémon a riposo alle Terme recupera energia 3 volte più in fretta. Ogni giorno consuma 2 Carbone; senza Carbone funziona come un riposo normale |
| 🏛️ **Museo** | 10.000 ₽ | Si donano Fossili, pietre, Ossidiana, Cristalli e risorse rare in cambio di reputazione. Ogni oggetto diverso donato riempie una vetrina, che diventa una nuova collezione del Diario |
| 🏋️ **Palestra della fattoria** | 12.000 ₽ | Il Pokémon non produce ma riceve EXP ×3, consumando 1 cibo ogni 4 ore. Serve anche per allenare i Pokémon della banca |
| 🏫 **Scuola di mestiere** | 15.000 ₽ | Un maestro con mestiere ≥ 6 in un luogo fa salire un allievo nello stesso mestiere 3 volte più in fretta. Nessuno dei due produce |
| 🎟️ **Biglietteria** | 14.000 ₽ | Apre la **fattoria didattica**: i visitatori pagano un biglietto (vedi "Fattoria didattica") |
| 🚢 **Molo delle spedizioni** | 18.000 ₽ | Spedizioni di 1–3 giorni che pagano ×2,5 il prezzo base. Le risorse partono subito e i ₽ arrivano al ritorno. Una spedizione per livello |

Bancarella e Molo vendono **dentro** i limiti del mercato: la Bancarella usa la domanda del giorno, il Molo paga meno di un ordine dei clienti (×2,5 contro ×2–3, ma senza aspettare un cliente).

### Dormitorio

È il posto dove dormono i **Pokémon interni**. Parte con **6 letti** e si potenzia come gli altri luoghi:

| Livello | 1 | 2 | 3 | 4 | 5 |
|---|---|---|---|---|---|
| Letti | 6 | 10 | 15 | 22 | 30 |

- Se i letti sono pieni, l'Agenzia non assume e le uova non si schiudono: il posto di lavoro aspetta finché un letto non si libera.
- Per liberare un letto si spedisce un Pokémon nella banca o lo si congeda.
- I Pokémon della banca al lavoro non occupano letti.

### Ricette

| Prodotto | Ingredienti | Dove | Livello |
|---|---|---|---|
| Succo di bacche | 3 Bacche | Cucina | 1 |
| Frullato Mumu | 2 Latte Mumu + 2 Bacche | Cucina | 1 |
| PokéBlocco | 2 Miele + 3 Bacche | Cucina | 2 |
| Torta di miele | 1 Frullato Mumu + 2 Miele | Cucina | 3 |
| Stoffa | 3 Lana | Telaio | 1 |
| Sciarpa | 2 Stoffa + 2 Bacche (tinta) | Telaio | 2 |
| Filo Rosso | 3 Stoffa + 1 Perla | Telaio | 3 |
| Lingotto | 3 Minerale + 1 Legna | Fucina | 1 |
| Attrezzi | 2 Lingotti + 2 Legna | Fucina | 2 |
| Pietrastante | 3 Frammenti + 2 Lingotti | Fucina | 3 |
| Cesoie | 1 Lingotto + 1 Legna | Fucina | 1 |
| Campanaccio | 1 Lingotto + 1 Lana | Fucina | 2 |
| Kit di riparazione | 2 Attrezzi + 1 Fiala | Fucina | 3 |
| Canna da pesca | 2 Legna + 1 Stoffa | Telaio | 2 |
| Pozione | 2 Erbe + 1 Succo | Erboristeria | 1 |
| Superpozione | 2 Pozioni + 1 Miele | Erboristeria | 2 |
| Concime | 2 Alghe + 1 Erbe | Erboristeria | 1 |
| Esca | 2 Bacche + 1 Minifungo | Erboristeria | 2 |
| Repellente | 1 Fiala + 2 Erbe | Erboristeria | 3 |
| Zuppa di funghi | 3 Minifunghi + 1 Erbe | Cucina | 2 |
| Lavottino | 2 Frutta dolce + 1 Carbone | Cucina | 3 |
| Formaggio | 3 Latte Mumu | Caseificio | 1 |
| Gelato | 2 Latte Mumu + 1 Ghiaccio puro | Caseificio | 2 |
| Tintura | 3 Fiori | Tintoria | 1 |
| Sciarpa colorata | 1 Sciarpa + 1 Tintura | Tintoria | 2 |
| Vetro | 2 Sabbia + 1 Carbone | Vetreria | 1 |
| Fiala | 1 Vetro | Vetreria | 1 |
| Lanterna | 1 Vetro + 1 Carbone | Vetreria | 2 |
| Batteria | 3 Energia + 1 Calamita | Vetreria | 3 |
| Caramella Rara | 3 Polvere di stella + 1 Cristallo | Ricerca | 1 |
| Pietrafocaia | 4 Frammenti + 3 Carbone | Ricerca | 2 |
| Pietraidrica | 4 Frammenti + 2 Perle | Ricerca | 2 |
| Pietrafolgore | 4 Frammenti + 4 Energia | Ricerca | 2 |
| Pietrafoglia | 4 Frammenti + 3 Fiori | Ricerca | 2 |
| Pietralunare | 4 Frammenti + 3 Polvere di stella | Ricerca | 3 |
| Poké Ball | 1 Lingotto + 1 Legna | Officina | 1 |
| Mega Ball | 1 Poké Ball + 2 Ghicocche | Officina | 2 |
| Ultra Ball | 1 Mega Ball + 2 Ghicocche + 1 Lingotto | Officina | 3 |
| Chic Ball | 2 Poké Ball + 1 Perla + 1 Stoffa | Officina | 3 |
| Ball speciali (Rete, Sub, Minor, Bis, Timer…) | 1 Poké Ball + 3 Ghicocche + 1 risorsa del tema (es. Alghe per la Sub Ball) | Officina | 4 |

Le risorse servono anche dentro il gioco:
- **cibo** (Succo, Frullato, PokéBlocco, Torta, Formaggio, Gelato, Zuppa di funghi, Lavottino) per ridare energia;
- **Attrezzi, Lingotti, Stoffa, Vetro e Ossidiana** come materiali per i potenziamenti dei livelli alti;
- **strumenti** da dare ai Pokémon e **consumabili** da usare sui luoghi;
- **oggetti per i Pokémon interni**: Caramelle Rare e pietre evolutive;
- **Ball**, che decidono in quale Ball arriva un Pokémon interno spedito nella banca;
- **Carbone** per le Terme, **Fossili** per il Laboratorio fossili, **Energia** per Batterie e fossili.

### Cibo

| Cibo | Energia | Altro |
|---|---|---|
| Succo di bacche | +20 | |
| Frullato Mumu | +40 | |
| Formaggio | +30 | |
| Zuppa di funghi | +40 | Buio, Spettro e Psico +10% per 12 h |
| Gelato | +40 | D'estate l'energia non cala per 6 h |
| PokéBlocco | +50 | Bonus mestiere per un'ora |
| Lavottino | +60 | |
| Torta di miele | +100 | |

### Consumabili sui luoghi

| Oggetto | Effetto |
|---|---|
| Concime | Un campo all'aperto ×1,5 per 24 h |
| Esca | Lago: risorse rare ×3 per 12 h |
| Repellente | Nessun selvatico in un luogo per 48 h |
| Kit di riparazione | Ripara un guasto e lo impedisce per 72 h |
| Batteria | Un laboratorio ×2 per 6 h |

### Oggetti per i Pokémon interni

Funzionano solo sui Pokémon interni. Quelli della banca crescono con l'EXP e si fanno evolvere nel gioco.

- **Caramella Rara**: +1 livello, con le mosse nuove imparate come in `pke_level_up`.
- **Pietrafocaia, Pietraidrica, Pietrafolgore, Pietrafoglia, Pietralunare**: fanno **evolvere** in fattoria un Pokémon interno che evolve con quella pietra. Le regole di evoluzione si leggono dalla ROM; il mestiere resta, perché il Pokémon è lo stesso (stesso PID).
- Prima di fissare l'elenco va controllato quali pietre e Ball esistono in Unbound 2.1. Nei dati del gioco i nomi sono in inglese; quelli italiani qui sono i nomi ufficiali.

### Ball

- Ogni Ball prodotta in Officina si può usare come strumento (+10% di risorse rare) **oppure** tenere da parte.
- Quando un Pokémon interno viene **spedito nella banca**, scegli la Ball in cui arriva tra quelle in magazzino, e la Ball si consuma. È un campo vero del record di Unbound, quindi nel gioco il Pokémon appare in quella Ball. Senza Ball in magazzino arriva in una Poké Ball, gratis.
- Le Ball disponibili sono quelle del campo "ball" di Unbound (`pk_ball_name` della Pokébanca).

Risorse, ricette, prezzi base e talenti stanno in file TSV (`romfs:/data/fattoria/`). Una ricetta nuova è una riga in più, non codice nuovo.

### Potenziamenti

Ogni luogo arriva al livello 5. Si pagano in ₽, e dal livello 3 servono anche materiali.

| Livello | Posti | Deposito | Velocità | Novità |
|---|---|---|---|---|
| 1 | 2 | 24 | ×1 | Risorse e ricette di livello 1 |
| 2 | 3 | 48 | ×1,15 | Ricette di livello 2 |
| 3 | 3 | 96 | ×1,3 | Seconda risorsa del campo, ricette di livello 3 |
| 4 | 4 | 144 | ×1,45 | Risorse rare |
| 5 | 5 | 240 | ×1,6 | Risorse rare più frequenti |

## Produzione

Ogni posto produce a ritmo continuo:

```
unità/ora = base_risorsa × velocità_luogo × tipo × livello × natura_stat × talento × mosse × strumento × mestiere × energia × evento × ora
```

| Fattore | Valori predefiniti |
|---|---|
| `base_risorsa` | Dal TSV, per es. Bacche 2/h e Perle 0,2/h |
| `velocità_luogo` | Dalla tabella dei potenziamenti |
| `tipo` | ×1,5 se un tipo è favorito, ×1 altrimenti. Nessun malus |
| `livello` | 0,5 + livello/100 |
| `natura_stat` | ×1,1 o ×0,9 se la natura alza o abbassa la statistica del luogo, poi × (1 + IV/310) |
| `talento` | Specie speciali da `talenti.tsv`, per es. Miltank ×2 al Pascolo, Combee e Vespiquen ×2 sul Miele, Machamp ×1,8 in Miniera, Chansey ×1,5 in Erboristeria |
| `mosse` | +20% per ogni mossa da lavoro adatta al luogo, al massimo 2 (vedi sotto) |
| `strumento` | Bonus dello strumento della fattoria dato al Pokémon (vedi sotto) |
| `mestiere` | +5% per livello di mestiere (1–10) |
| `energia` | ×1 sopra il 50%, poi cala fino a ×0,25 a energia 0 |
| `evento` | Stagione, meteo e fiera (vedi sotto) |
| `ora` | Di **notte** (20–6) Buio, Spettro e Psico ×1,25, gli altri ×0,9. La Grotta in più rende ×1,5 di notte e ×0,7 di giorno |

### Mosse da lavoro

Sono elencate in `mosse_lavoro.tsv`, che dice per ogni mossa in quali luoghi conta. Alcuni esempi:

| Luogo | Mosse |
|---|---|
| Orto | Foglielama, Fossa, Sintesi, Semitraglia |
| Pascolo | Latte Mumu, Riposo, Pestone |
| Bosco | Taglio, Foglielama, Forza, Raffica |
| Miniera | Spaccaroccia, Fossa, Forza, Frana |
| Lago | Surf, Sub, Cascata, Mulinello |
| Cucina e Fucina | Lanciafiamme, Braciere, Fuocobomba |
| Telaio | Millebave, Ragnatela |
| Erboristeria | Aromaterapia, Sintesi, Velenpolvere |
| Officina Ball | Tuonoshock, Ferroscudo, Gyrosfera |
| Prato fiorito | Petalodanza, Aromaterapia, Magibrillio |
| Frutteto | Foglielama, Raffica, Semitraglia |
| Cratere | Lanciafiamme, Fossa, Frana |
| Dune | Fossa, Terremoto, Sabbiotomba |
| Grotta | Neropulsar, Palla Ombra, Psichico |
| Ghiacciaio | Geloraggio, Bora, Spaccaroccia |
| Parco eolico | Tuonoshock, Tornado, Raffica |
| Caseificio | Latte Mumu, Pestone |
| Tintoria | Petalodanza, Pistolacqua |
| Vetreria | Lanciafiamme, Braciere |
| Ricerca e Fossili | Psichico, Tuonoshock, Calmamente |

I nomi definitivi si prendono dalla tabella delle mosse di Unbound.

### Strumenti della fattoria

Un prodotto della fattoria si può **dare** a un Pokémon al lavoro: il bonus dura un certo numero di ore, poi lo strumento si consuma. Lo strumento che il Pokémon tiene nel record del gioco non cambia e non conta.

| Strumento | Effetto | Durata |
|---|---|---|
| Attrezzi | +25% in Miniera e Bosco | 48 h |
| Cesoie | +25% in Orto, Frutteto e Prato fiorito | 48 h |
| Campanaccio | +25% al Pascolo | 72 h |
| Canna da pesca | +25% al Lago, risorse rare ×2 | 48 h |
| Lanterna | Annulla il ×0,9 notturno; in Grotta annulla anche il ×0,7 di giorno | 48 h |
| Sciarpa | +25% nei luoghi all'aperto d'inverno, +10% altrove | 72 h |
| Sciarpa colorata | +25% di amicizia guadagnata | 72 h |
| Poké Ball (e le altre Ball) | +10% di probabilità di risorse rare | 24 h |
| Chic Ball | +10% di amicizia guadagnata e +5% di produzione | 72 h |
| Pozione / Superpozione | L'energia cala della metà | 12 h / 24 h |

- In un campo si sceglie quale risorsa produrre. In un laboratorio si sceglie la ricetta, e il lavoro va avanti finché ci sono ingredienti nel magazzino.
- Quando il deposito è pieno, la produzione si ferma.
- Dal livello 4 un campo ha una piccola probabilità di dare un'unità di una risorsa di livello superiore.

### Lavoro di squadra

I bonus di squadra si sommano fra loro, con un massimo di +30% per Pokémon.

- **Squadra di tipi**: se in un luogo lavorano almeno 3 Pokémon e ognuno ha un tipo favorito diverso, tutti hanno +10%.
- **Coppie affiatate**: due Pokémon che lavorano insieme nello stesso luogo per 48 ore in tutto diventano affiatati, e da allora hanno +10% quando sono di nuovo insieme. Ogni Pokémon ha al massimo 3 compagni affiatati, che si vedono nella sua scheda.
- **Capo squadra**: il Pokémon con il mestiere più alto nel luogo dà agli altri +2% per ogni suo livello di mestiere, quindi fino a +20%. Il capo non riceve il proprio bonus.

## Pokémon

### Energia

- Va da 0 a 100. Lavorando scende di 4 punti all'ora, a riposo in fattoria risale di 10 punti all'ora.
- I Pokémon della banca arrivano sempre con l'energia piena.
- Il cibo ridà subito energia (vedi la tabella "Cibo"). Alle **Terme** il riposo è 3 volte più veloce.
- Un Pokémon che lavora sempre consuma circa 96 punti al giorno: senza cibo scende a 0 in un giorno e da lì produce al 25%. La **Fine giornata** e il comando **Dai a tutti gli stanchi** del Magazzino rifocillano chi è sotto il 50% fino all'80% (fase 9, blocco 3).

### Esperienza

- **EXP vera**: ogni ora di lavoro dà EXP in base al livello del luogo. I Pokémon della banca la ricevono nel record quando tornano nella banca, con `pke_level_up`: imparano le mosse nuove e quelle in eccesso vengono saltate. L'evoluzione la fa poi il gioco. Anche i Pokémon interni salgono di livello.
- **Mestiere**: un livello da 1 a 10 per ogni coppia Pokémon/luogo, che sale con le ore lavorate lì. Si ricorda per PID + ID allenatore, quindi resta anche se il Pokémon torna nella banca e poi viene rimandato a lavorare.

### Amicizia

- Lavorare dà +1 di amicizia ogni 2 ore, il cibo +2 e il PokéBlocco +5, fino a 255. Il valore si scrive nel record quando il Pokémon torna in banca, quindi serve anche per le evoluzioni che dipendono dall'amicizia.

### Pensione

- È un luogo da comprare (8.000 ₽), che sale di livello come gli altri. Ogni livello aggiunge una coppia di posti.
- Due Pokémon **compatibili** (stesso gruppo uova e sesso opposto, oppure Ditto) producono un uovo ogni 12–24 ore. Ogni uovo consuma cibo: 2 Frullati o 1 Torta.
- L'uovo è della **forma base**, con le regole di specie delle uova della Pokébanca. Eredita:
  - la natura, se un genitore tiene una **Pietrastante** prodotta nella Fucina;
  - 3 IV dai genitori, 5 con un **Filo Rosso** prodotto nel Telaio;
  - l'abilità nascosta con il 60% di probabilità, se la madre (o il genitore non Ditto) ce l'ha.
- L'uovo si schiude **in fattoria**: va messo in un posto di lavoro, dove non produce ma conta le ore. Quando si schiude diventa un **Pokémon interno** di livello 1.
- Possono stare in pensione anche i Pokémon della banca. Le uova non entrano mai direttamente nella banca: prima si schiudono.
- I gruppi uova e i cicli di schiusa si leggono dalla ROM. Senza ROM la pensione è chiusa.
- I leggendari non si allevano, come nel gioco.

### Agenzia

Ogni giorno propone **4 Pokémon** da assumere, di livello da 5 a 30. Possono uscire tutte le specie, ma i rari sono difficili da ottenere:

| Fascia (BST, come le uova della Pokébanca) | Reputazione per sbloccarla | Probabilità per offerta | Prezzo indicativo |
|---|---|---|---|
| Comuni (< 400) | 0 | 70% | 300–1.500 ₽ |
| Non comuni (400–499) | 1 | 22% | 2.000–8.000 ₽ |
| Rari (500–579) | 3 | 7% | 15.000–40.000 ₽ |
| Rarissimi (≥ 580, non leggendari) | 5 | 1% | 80.000–150.000 ₽ |
| **Leggendari e misteriosi** | — | mai in vendita | solo come ricompensa |

- La **reputazione** va da 0 a 10. Sale completando ordini (più punti per quelli difficili) e potenziando i luoghi. Una fascia non ancora sbloccata non esce mai.
- I **leggendari** arrivano solo dai **clienti speciali**: ordini rari, al massimo uno al mese, dalla reputazione 7. Chiedono prodotti avanzati in grandi quantità, durano diversi giorni e hanno come ricompensa un leggendario preciso, mostrato nell'ordine.
- Le specie leggendarie e misteriose sono elencate in `leggendari.tsv`.
- **Cromatici**: ogni offerta ha l'1% di probabilità di essere cromatica, e il prezzo è ×5. I leggendari dei clienti speciali non sono mai cromatici.
- **Congedo**: un Pokémon interno che non serve si può congedare. Rende il 20% del prezzo di fascia, più una risorsa a caso del luogo dove ha lavorato di più. Il congedo chiede conferma ed è definitivo. Per i Pokémon della banca il congedo non esiste: si rimandano in banca.

### Obiettivi

- **Collezione dei leggendari**: una pagina con le sagome di tutti i leggendari di Unbound, che si riempie man mano che arrivano dai clienti speciali.
- **Diario degli obiettivi**: traguardi con ricompense in ₽, reputazione o risorse rare. Per esempio: produci 1.000 Bacche, porta un luogo al livello 5, completa 50 ordini, fai schiudere 10 uova, ottieni un cromatico. Stanno in `obiettivi.tsv`.
- **Vetrine del Museo**: ogni oggetto diverso donato al Museo riempie una vetrina (fossili, pietre, Ossidiana, Cristalli, risorse rare).
- **Registro dei mestieri**: un "Pokédex della fattoria" con le specie che hanno lavorato, il loro mestiere migliore e le ore totali. Si completa facendo lavorare specie diverse.
- Senza ROM la fattoria funziona lo stesso, ma senza sprite.

## Denaro

- **Mercato, vendite**: ogni risorsa ha un prezzo base. Ogni giorno il prezzo cambia fra ×0,7 e ×1,4, con un seme calcolato dalla data, e una risorsa è in offerta a ×1,6.
  - **Domanda giornaliera**: per ogni risorsa il mercato compra al prezzo pieno solo fino a una quantità al giorno, scritta nel TSV (per es. 60 Bacche, 5 Perle). Oltre quella quantità, ogni unità vale il 2% in meno, fino a un minimo del 30% del prezzo del giorno. La domanda si rinnova a mezzanotte.
  - Così conviene vendere tante risorse diverse e lavorare per gli ordini, invece di produrre una cosa sola.
- **Mercato, acquisti**: si possono comprare risorse a **×3,5 il prezzo base**, con un prezzo fisso che non segue l'andamento del giorno. Serve a completare un ordine a cui manca poco. Dato che un ordine paga al massimo ×3, comprare per rivendere non conviene mai.
- **Clienti**: fino a 3 ordini aperti. Ne arriva uno nuovo ogni 4–8 ore. Ogni ordine chiede 1–3 prodotti, paga da ×2 a ×3 il prezzo base, dà reputazione e scade dopo 24–72 ore.
- **Sportello di cambio** (valori in `fattoria.ini`):
  - 100 ₽ → 1 Moneta di gioco, fino al tetto di 300 del 3DS;
  - 1 Moneta di gioco → 50 ₽.

  Comprare e rivendere costa sempre più di quanto rende, quindi le monete non si possono moltiplicare. Se `fattoria.ini` permette di guadagnare con un giro di cambio, all'avvio compare un avviso.
- **Obiettivo di bilanciamento**: a partita avanzata, con tutti i luoghi al livello 4–5 e circa 20 Pokémon al lavoro, la fattoria deve rendere almeno 10.000 ₽ al giorno in vendite, cioè 100 o più Monete di gioco.

## Eventi

- **Stagioni**, dal calendario del 3DS (emisfero nord):
  - primavera: Erbe e Miele ×1,25;
  - estate: Bacche e Alghe ×1,25;
  - autunno: Legna e Frammenti ×1,25;
  - inverno: Lana e Latte ×1,25, Bacche ×0,8;
  - il Ghiacciaio rende ×1,25 d'inverno e ×0,8 d'estate, il Prato fiorito ×1,25 in primavera, il Frutteto ×1,25 in autunno.
- **Meteo del giorno**, con un seme calcolato dalla data e probabilità che dipendono dalla stagione:
  - sole: Fuoco ed Erba ×1,2;
  - pioggia: Acqua ×1,3, Fuoco ×0,8;
  - neve: Ghiaccio ×1,3;
  - temporale: Elettro ×1,3, campi all'aperto ×0,9;
  - nuvoloso: nessun effetto.
- **Fiera della domenica**: tutti i prezzi del mercato ×1,2 e un cliente della fiera con un ordine grande e una buona reputazione in palio.

### Imprevisti

Sono calcolati dal seme del giorno, durante la simulazione, al massimo uno ogni 12 ore. I numeri stanno in `fattoria.ini`.

- **Pokémon selvatici**: un selvatico del luogo, per es. Rattata nell'Orto, Zubat in Miniera o Magikarp al Lago, mangia il 10–25% di un deposito. Lo evita un Pokémon messo **di guardia**, in un posto apposito del luogo dal livello 2: un Pokémon di guardia non produce, ma è favorito se è di livello più alto del selvatico. Se la guardia vince, il selvatico si può **tenere** come Pokémon interno, se c'è un letto libero nel Dormitorio. La specie dei selvatici dipende dal luogo (`selvatici.tsv`).
- **Guasti**: un laboratorio si guasta e si ferma, con una probabilità che cala con il livello e diventa 0 al livello 5. Si ripara con 1–2 **Attrezzi**. Gli Attrezzi diventano così una risorsa da tenere sempre in magazzino.
- **Sorprese positive**: una risorsa rara trovata in un deposito, un visitatore che lascia 200–2.000 ₽, oppure, raramente, un **uovo misterioso** di una specie a caso della fascia sbloccata, che si schiude in fattoria come quelli della pensione.

Gli imprevisti accaduti mentre l'app era chiusa compaiono in un **riepilogo all'apertura**: "Mentre eri via…".

## Altre funzioni

### Qualità dei prodotti

- Ogni unità prodotta ha **1, 2 o 3 stelle**. Le stelle alzano il prezzo: ×1, ×1,25, ×1,6.
- **Nei campi** la probabilità dipende dal mestiere: 2★ con il 6% per livello di mestiere; 3★ con il 4% per ogni livello sopra il 5. La natura che alza la statistica del luogo aggiunge +5% a entrambe.
- **Nei laboratori** il prodotto parte dalla media delle stelle degli ingredienti (arrotondata per difetto) e può salire di una stella con le stesse probabilità del mestiere.
- Nel magazzino le stelle sono pile separate. Alcuni ordini, i concorsi e i contratti chiedono una qualità minima.

### Gusti dei Pokémon

- Come in Gen3, la natura decide un **sapore preferito** (quello della statistica che alza) e uno **sgradito** (quello della statistica che abbassa). Le nature neutre non hanno preferenze.

  | Statistica | Attacco | Difesa | Velocità | Att. Sp. | Dif. Sp. |
  |---|---|---|---|---|---|
  | Sapore | Piccante | Aspro | Dolce | Secco | Amaro |

- Ogni cibo ha un sapore:

  | Cibo | Sapore |
  |---|---|
  | Lavottino | piccante |
  | Succo di bacche | aspro |
  | Frullato Mumu, Gelato | dolce |
  | Formaggio | secco |
  | Zuppa di funghi | amaro |
  | PokéBlocco | quello delle bacche usate, scelto nella ricetta |
  | Torta di miele | neutro |

- Il cibo preferito dà **+50% di energia** e +3 di amicizia; quello sgradito dà metà energia e nessuna amicizia. La scheda del Pokémon mostra i suoi gusti.

### Piani di turno

- Le assegnazioni di tutta la fattoria si salvano come **piani**, fino a 4: per esempio "Giorno", "Notte", "Pensione piena".
- Ogni piano può avere un **orario**: la simulazione lo applica da sola, anche ad app chiusa. Per esempio alle 20 i Pokémon notturni passano in Grotta, alle 6 tornano ai loro campi.
- Un piano si applica solo con i Pokémon presenti in fattoria; un posto il cui Pokémon manca (rientrato in banca, in esplorazione) resta vuoto, e il riepilogo "Mentre eri via…" lo segnala.

### Esplorazioni

- Dalla **Bacheca delle esplorazioni** (nella Casa) si manda una squadra di 1–3 Pokémon in una regione lontana per 4, 8 o 24 ore. I Pokémon in esplorazione non producono e perdono energia.
- Ogni regione richiede almeno un Pokémon di certi tipi:

  | Regione | Tipi richiesti | Cosa si trova |
  |---|---|---|
  | Foresta antica | Erba, Coleottero | Erbe rare, Ghicocche, uova di tipo Erba e Coleottero |
  | Vette innevate | Ghiaccio, Roccia, Volante | Cristalli, Ghiaccio puro, uova di tipo Ghiaccio |
  | Isole lontane | Acqua, Volante | Perle, Alghe rare, Grandi Perle da vendere |
  | Rovine | Psico, Spettro, Buio | Polvere di stella, Fossili, pietre evolutive |
  | Vulcano | Fuoco, Terra | Ossidiana, Carbone, Frammenti |

- Al ritorno la squadra porta risorse in base a durata, livelli e mestiere "Esploratore" (un mestiere in più). Con una piccola probabilità porta un **uovo** o un **selvatico** che chiede di unirsi alla fattoria, se c'è un letto libero.
- Le regioni si sbloccano con la reputazione (1, 3, 5, 6, 8).

### Albero delle migliorie

Tre rami con 5 migliorie ciascuno, comprate con ₽ e prodotti. Sono permanenti e restano anche dopo la Rifondazione.

| Ramo | Esempi |
|---|---|
| 🌾 **Campi** | Depositi +10% · Risorse rare +5% · Energia −10% di fatica · Selvatici −20% · Un posto in più in ogni campo |
| 🔨 **Laboratori** | Ingredienti −10% (a caso un'unità risparmiata) · Guasti −30% · Stelle +5% · Lavorazioni +10% · Una ricetta in coda in più |
| 💰 **Commercio** | Un ordine aperto in più · Domanda del mercato +20% · Spedizioni del Molo +1 · Agenzia: un'offerta in più al giorno · Bancarella: un posto in più |

I valori finali si fissano nel bilanciamento. Nessuna miglioria può rendere conveniente un giro di cambio ₽ ↔ Monete.

### Rifondazione

- Quando la fattoria ha reputazione 10 e tutti i campi al livello 5 si può **rifondare**: si ricomincia con l'Orto e 3 lavoratori.
- Si **tengono**: migliorie, collezioni (leggendari, Museo, registro dei mestieri, obiettivi), statistiche, fino a 6 Pokémon interni a scelta e, ovviamente, i Pokémon della banca, che non sono mai toccati.
- Si **perdono**: ₽, magazzino, luoghi e livelli, gli altri Pokémon interni, la reputazione. I Pokémon della banca al lavoro tornano prima in banca, nei posti scelti.
- Ogni rifondazione dà un **Seme d'oro**: +10% di produzione permanente, fino a 5.
- **Sfide facoltative**: al momento di rifondare si possono scegliere una o più regole difficili, valide per tutta la nuova partita. Ogni sfida completata (cioè arrivando alla rifondazione successiva rispettandola) dà **Semi d'oro in più**, che superano il limite di 5 fino a un massimo di 10:

  | Sfida | Regola | Semi in più |
  |---|---|---|
  | 🚫 Senza Agenzia | L'Agenzia resta chiusa: solo iniziali, uova e Pokémon della banca | +1 |
  | 🏦 Solo banca | Niente Pokémon interni oltre ai 3 iniziali: lavorano solo quelli della banca | +2 |
  | 📉 Mercato a metà | Tutti i prezzi di vendita al 50%; ordini e contratti restano normali | +1 |
  | 🌧️ Anno difficile | Imprevisti ×2 e niente Torre meteo | +1 |
  | ⏳ Senza recupero | Il tempo offline conta al massimo 1 giorno invece di 7 | +1 |

  Le sfide si vedono nella barra in alto con un'icona e non si possono togliere a metà; se si rinuncia, la partita continua senza premio.

### Feste stagionali

Quattro eventi alle stesse date ogni anno, dal calendario del 3DS:

| Festa | Date | Cosa porta |
|---|---|---|
| 🌸 Festa dei fiori | 20 marzo – 3 aprile | Fiori e Nettare ×1,5, ordini di Tinture e Sciarpe colorate |
| 🍎 Sagra del raccolto | 22 settembre – 6 ottobre | Frutteto e Orto ×1,5, prezzi del cibo ×1,3 |
| 🏮 Notte delle lanterne | 24 – 31 ottobre | Grotta sempre "di notte", Lanterne molto richieste, un cliente speciale in più |
| ❄️ Mercatino della neve | 10 – 26 dicembre | Gelato e Sciarpe ×1,5 di prezzo, ordini regalo che danno reputazione doppia |

Ogni festa ha un obiettivo nel Diario e una decorazione ricordo sulla mappa, che resta.

### Concorsi settimanali

- Ogni lunedì si annuncia il prodotto della settimana, per esempio "il miglior Formaggio". Entro domenica si consegna una partita di 5 unità.
- Il punteggio dipende dalle stelle e dal livello del laboratorio. Lo si confronta con quelli di tre rivali immaginari, calcolati dal seme della settimana.
- Premi: oro, argento, bronzo, con ₽, reputazione e una medaglia nel Diario.

### Incarichi del giorno

- Ogni giorno 3 incarichi piccoli, calcolati dal seme della data. Per esempio "prepara 5 Succhi", "raccogli dal Lago", "vendi 20 Bacche".
- Premi modesti in ₽ e risorse, più un bonus se si completano tutti e 3.
- **I giorni persi non si recuperano**, come in GuessTheWord. Contano solo le azioni fatte quel giorno, non quelle simulate per giorni precedenti.

### Contratti

- Un cliente fisso propone un contratto di **4 settimane**: ogni settimana una consegna uguale, per esempio "20 Lingotti di almeno 2★".
- Ogni consegna paga ×1,5 il prezzo base; a contratto completato arriva un premio grande e molta reputazione.
- Saltare una settimana rompe il contratto: il premio finale si perde, le consegne fatte restano pagate.
- Un solo contratto attivo per volta, dalla reputazione 4.

### Minigiochi del 3DS

Sempre **facoltativi**: chi non li fa non perde nulla, chi li fa ottiene un piccolo bonus. Ognuno si può fare una volta al giorno per luogo.

| Minigioco | Luogo | Come si gioca | Premio |
|---|---|---|---|
| 🍎 **Scuoti l'albero** | Frutteto | Si inclina e si scuote il 3DS (accelerometro, `hidAccelRead`): più l'albero oscilla, più frutti cadono | Ghicocche e Frutta dolce pari al 20% della produzione del giorno |
| 🥛 **Mungitura** | Pascolo | Col pennino si trascina a ritmo, senza andare troppo veloci | Latte Mumu +10 unità e amicizia +2 al Pokémon del Pascolo |
| ✂️ **Tosatura** | Pascolo (dal livello 3) | Col pennino si passa sulla lana seguendo il contorno | Lana +8 unità |
| 🎣 **Pesca** | Lago | Si lancia con il pennino e si tira al momento giusto | Una risorsa rara del Lago con buona probabilità |
| 🌬️ **Soffia sul mulino** | Parco eolico | Si soffia nel microfono: più il soffio è lungo e regolare, più le pale girano | Energia +15% della produzione del giorno |
| 🔥 **Spegni l'incendio** | Qualsiasi (imprevisto) | Quando un guasto è un piccolo incendio, si soffia nel microfono per spegnerlo prima che finisca il tempo | Il guasto si ripara subito, senza materiali |

L'accelerometro va attivato con `HIDUSER_EnableAccelerometer`. Il microfono si legge con il servizio `mic` di libctru (`micInit` con un buffer condiviso, campioni a 8 bit): basta il volume medio, nessuna registrazione viene salvata. Entrambi sono da provare nel prototipo della fase 1, insieme alle notifiche. Chi non può soffiare può tenere premuto **A**, con lo stesso premio.

### Pokémon del mese

- Il primo giorno del mese la fattoria premia il Pokémon che ha prodotto di più (in valore di mercato) nel mese passato.
- Riceve una **targa** nel Registro dei mestieri e +1 livello di mestiere nel suo luogo principale. Se è un Pokémon della banca, la targa resta anche dopo il rientro.

### Statistiche

- Una pagina del Diario con i grafici degli ultimi **30 giorni**: produzione per risorsa, ₽ guadagnati per fonte (mercato, ordini, Molo, Bancarella, concorsi), Monete cambiate, ore di lavoro per luogo.
- Si salvano solo i totali del giorno, in un anello di 30 voci nel file della partita.

### Tratti individuali

- Ogni Pokémon ha **1 o 2 tratti**, calcolati dal PID con una funzione di hash: sono fissi per sempre, uguali ogni volta che il Pokémon torna in fattoria, e non occupano spazio nel salvataggio.
- I tratti si vedono nella scheda del Pokémon e nel Registro dei mestieri.

| Tratto | Effetto |
|---|---|
| ☀️ Mattiniero | +20% dalle 6 alle 10 |
| 🌙 Nottambulo | +20% dalle 22 alle 2 |
| 💪 Instancabile | Fatica −25% |
| 🍰 Goloso | +50% di energia dal cibo, ma la fatica è +10% |
| 🔍 Pignolo | Stelle +10%, velocità −10% |
| ⚡ Sbrigativo | Velocità +10%, stelle −10% |
| 🤝 Socievole | Il bonus di squadra vale il doppio per lui |
| 🐺 Solitario | +15% se è l'unico Pokémon nel luogo |
| 🍀 Fortunato | Risorse rare +50% |
| 📚 Studioso | Il mestiere sale il 30% più in fretta |
| 🌧️ Amante della pioggia | +15% quando piove, −5% col sole |
| 🛡️ Coraggioso | Come guardia vale 10 livelli in più contro i selvatici |

### Aure dei leggendari

- Un leggendario **assegnato a un posto di lavoro** produce come gli altri e in più dà un'**aura** a tutta la fattoria. Sono attive al massimo **3 aure** alla volta.
- Le aure stanno in `leggendari.tsv`, una riga per leggendario di Unbound. Alcuni esempi:

| Leggendario | Aura |
|---|---|
| Groudon | Tutti i campi all'aperto hanno sempre "sole" |
| Kyogre | Tutti i campi all'aperto hanno sempre "pioggia" |
| Rayquaza | Niente temporali né effetti negativi del meteo |
| Celebi | Orto, Frutteto e Prato fiorito ignorano la stagione |
| Jirachi | Una sorpresa positiva garantita al giorno |
| Regirock / Regice / Registeel | Miniera / Ghiacciaio / Fucina ×1,5 |
| Moltres / Articuno / Zapdos | Cratere / Ghiacciaio / Parco eolico ×1,5 |
| Heatran | Le Terme non consumano Carbone |
| Cresselia | Fatica −30% per tutti |
| Darkrai | La Grotta è sempre "di notte" |
| Ho-Oh | Amicizia ×2 per tutti |
| Lugia | Lago: risorse rare ×2 |
| Mew | Agenzia: un'offerta in più al giorno |

- Senza un'aura propria, un leggendario dà comunque +10% a tutti i Pokémon del suo luogo.

### Pokémon in prestito

- Ogni tanto un NPC offre in **prestito** un lavoratore forte, per 24, 48 o 72 ore, in cambio di ₽ o prodotti. Per esempio "Machamp livello 60, mestiere Miniera 8, per 48 ore: 15 Lingotti".
- Il Pokémon in prestito lavora come un interno ma **non occupa un letto**, non si può spedire in banca né congedare, e non guadagna EXP. Allo scadere torna dal proprietario da solo.
- Al massimo 2 prestiti attivi. Con l'affinità alta di un cliente (vedi sotto), i suoi prestiti costano meno.

### Catena delle schiuse

- La probabilità di cromatico di un uovo della pensione parte da quella del gioco (1 su 4096 con la soglia di Unbound).
- Ogni uovo schiuso dalla **stessa coppia**, senza cambiarla, aumenta la probabilità del successivo: ×2 dopo 5 uova, ×4 dopo 15, ×6 dopo 30 (il massimo). Cambiare un genitore azzera la catena.
- Dopo la prima **Rifondazione** si può creare l'**Amuleto cromatico** nel Laboratorio di ricerca: ×3 su tutte le uova e sulle offerte dell'Agenzia.
- Un Pokémon interno cromatico deve restare cromatico anche nella banca. Il cromatico dipende dall'ID allenatore, quindi il PID definitivo si sceglie con `pke_find_pid` quando l'allenatore è noto (alla prima spedizione, se non lo era prima).

### Clienti con una storia

- 8 clienti fissi, ognuno con un carattere e i suoi prodotti preferiti:

  | Cliente | Chiede soprattutto |
  |---|---|
  | 👒 Signora Rosa, cuoca | Cibo e dolci |
  | 🧔 Fabbro Gino | Lingotti e Attrezzi |
  | 🎣 Pescatore Nino | Esche e risorse del Lago |
  | 🧵 Sarta Lia | Stoffa, Sciarpe e Tinture |
  | 🌿 Dottoressa Salvia | Pozioni ed Erbe |
  | 🦴 Professor Ammonite | Fossili, Sabbia e Vetro |
  | 🍬 Mia, la bambina golosa | PokéBlocchi, Gelati e Torte |
  | 🔮 La Viaggiatrice misteriosa | Gli ordini speciali dei leggendari |

- Servendo un cliente sale la sua **affinità**, da 0 a 5 cuori. A ogni cuore si sblocca qualcosa: un dialogo, uno sconto sui suoi prestiti, una **ricetta segreta**, un premio unico, e al quinto cuore un ordine speciale che vale molto.
- Un ordine lasciato scadere fa perdere un po' di affinità.

### Gazzetta della fattoria

- Ogni mattina alle 6 esce un numero nuovo, sullo schermo superiore quando apri l'app. Contiene:
  - la **tendenza dei prezzi di domani** per 2–3 risorse ("Le Perle saliranno"), calcolata dallo stesso seme del mercato;
  - il meteo del giorno e, con la Torre meteo, dei giorni successivi;
  - **voci** sui clienti speciali e sulle aste in arrivo;
  - un consiglio del vecchio fattore e una notizia buffa sui Pokémon della fattoria.
- I numeri vecchi restano nel Registro degli eventi.

### Asta della domenica

- Ogni domenica 3 lotti rari, per esempio un Fossile raro, un uovo con cromatico garantito, una pietra evolutiva, 50 Perle 3★.
- Si fa un'**offerta segreta** in ₽ fino alle 20. Gli NPC fanno le loro offerte, calcolate dal seme della settimana e mai mostrate prima: vince l'offerta più alta, e si paga solo se si vince.
- Il valore dei lotti è sempre superiore a quello che si potrebbe ricavare rivendendoli, ma non abbastanza da creare un guadagno sicuro.

### Fattoria didattica

- Con la **Biglietteria** arrivano visitatori che pagano un biglietto. Ogni giorno la fattoria incassa ₽ in base all'**attrattiva**:

  | Pokémon al lavoro | Punti |
  |---|---|
  | Comune | 1 |
  | Non comune | 2 |
  | Raro | 4 |
  | Rarissimo | 8 |
  | Cromatico | ×3 |
  | Leggendario | 15 |

  In più conta +2 per ogni festa in corso.
- Il livello della Biglietteria limita i punti che contano (da 30 a 150) e i ₽ per punto. Così collezionare rari, cromatici e leggendari diventa anche una rendita.

### Ricette segrete

- 10 ricette nascoste, in `ricette_segrete.tsv`. Per esempio: Torta arcobaleno, Elisir del fattore, Ball antica (una Ball che esiste in Unbound).
- Si scoprono in tre modi:
  - **sperimentando** in un laboratorio con la modalità "Prova", che consuma gli ingredienti; se la combinazione è sbagliata non dà niente, ma a volte dà un indizio;
  - trovando **appunti** durante le esplorazioni;
  - come premio dei **cuori** dei clienti.
- Una ricetta scoperta resta per sempre, anche dopo la Rifondazione.

### Bestiario dei selvatici

- Ogni specie selvatica incontrata (negli imprevisti o nelle esplorazioni) entra nel **Bestiario**, con quante volte è stata vista, cacciata o tenuta.
- Ogni specie nuova dà un piccolo premio, e i traguardi del Bestiario (10, 25, 50 specie) danno risorse rare. È una pagina del Diario.

### Missioni di soccorso

- Una fattoria vicina chiede aiuto: "ci servono 2 Pokémon di tipo Acqua per 12 ore" oppure "un Pokémon con mestiere Fucina ≥ 5 per 24 ore".
- I Pokémon partono come in un'esplorazione: non producono e perdono energia, ma guadagnano EXP e mestiere.
- Premi: reputazione, prodotti e, raramente, un uovo di una specie della regione. Una missione per volta, dalla reputazione 2.

### Assegnazione automatica

- Un pulsante nella sezione Fattoria assegna ogni Pokémon libero al posto dove dà più ₽ all'ora, calcolati con la formula della produzione e i prezzi base.
- Un materiale che manca ai prossimi potenziamenti dei luoghi posseduti, o un suo ingrediente (il Minerale per i Lingotti, la Lana per la Stoffa), vale **×3**; nei laboratori conta il valore pieno del prodotto. Un laboratorio senza gli ingredienti per una partita vale 0. Così Fucina, Telaio e Vetreria non restano vuoti (fase 9, blocco 3).
- Un posto si può **bloccare** con il lucchetto per escluderlo. Prima di applicare, un'anteprima mostra i cambiamenti e il guadagno previsto.
- Rispetta i piani di turno: si può usare per riempire un piano.

### Modalità vacanza

- Dalle opzioni si mette la fattoria **in pausa** fino a 30 giorni: niente produzione e niente fatica, ma neanche ordini scaduti, contratti rotti, incarichi persi o imprevisti.
- Al ritorno tutto riprende da dove si era fermato, e tutti i Pokémon hanno l'energia piena.
- Una vacanza ogni 30 giorni. Il tempo in vacanza non conta per il limite dei 7 giorni recuperabili.

### Registro degli eventi

- Lo storico degli ultimi 7 giorni: raccolte, vendite, ordini, imprevisti, schiuse, aste, Gazzette, rientri in banca. Si salvano fino a 300 eventi in un anello nel file della partita.
- Il riepilogo "Mentre eri via…" è la prima pagina del registro.

### Coda dei laboratori

- Ogni laboratorio accetta fino a **3 ricette in coda**, oltre a quella in corso: finita una, parte la successiva se ci sono gli ingredienti.
- Così una catena intera procede da sola, per esempio Minerale → Lingotto → Attrezzi in Fucina.
- La miglioria "Una ricetta in coda in più" porta la coda a 4.

### Umore e varietà

- Ogni Pokémon ha un **umore** (😄 🙂 😐 😒) che dipende da quanto varia il suo lavoro.
- Lo stesso luogo per più di **3 giorni** di fila fa calare l'umore: −5% di resa al quarto giorno, fino a **−15%** dal sesto in poi.
- L'umore torna pieno **cambiando luogo** per almeno un turno, mangiando il **cibo preferito** (vedi "Gusti dei Pokémon") o riposando alle **Terme**.
- I piani di turno che alternano due luoghi evitano il calo. I Pokémon con il tratto **Instancabile** si annoiano un giorno più tardi; i mestieri non perdono livelli.
- L'umore si vede sulla scheda e, come icona piccola, nei posti del luogo.

### Soprannomi

- I Pokémon interni si possono **rinominare** dalla scheda, con la tastiera di sistema del 3DS (`swkbd`), fino a 10 caratteri.
- Il soprannome deve stare nel set di caratteri della Gen3: i caratteri non ammessi vengono rifiutati subito, prima della conferma.
- Quando il Pokémon va nella banca, il soprannome finisce nel record con la codifica di `gen3text`, come quelli presi in gioco.
- I Pokémon della banca al lavoro mostrano il loro soprannome ma **non si possono rinominare**: i loro byte non si toccano.

### Eredità del mestiere

- Un uovo della pensione eredita parte del **mestiere** dei genitori: nel luogo in cui il genitore migliore ha il mestiere più alto, il piccolo parte da livello **1, 2 o 3** (un terzo del livello del genitore, arrotondato per difetto, massimo 3).
- Se entrambi i genitori sono esperti nello stesso luogo, il piccolo prende +1 (sempre massimo 3).
- Così la pensione diventa anche un modo per crescere lavoratori specializzati.

### Venditore ambulante

- Passa **1 o 2 volte a settimana**, in giorni scelti dal seme della settimana, e resta **4 ore**. La Gazzetta annuncia il suo arrivo il giorno prima.
- Vende cose che **non si producono**: semi rari per l'Orto e il Prato fiorito (risorse rare ×2 per un giorno), **appunti** di ricette segrete, **Cristalli**, strumenti della fattoria rari, a volte un uovo di una specie lontana.
- Ha 4–6 oggetti per visita, ognuno in quantità limitata. I prezzi sono alti e non si possono rivendere con profitto.

### Baratto

- Ogni giorno 2–3 NPC propongono uno **scambio di risorse**, per esempio "10 Lana per 3 Perle" o "5 Lingotti per 1 Fossile".
- Il valore che si riceve è sempre **un po' inferiore** (circa il 90%) a quello che si dà, calcolato con i prezzi base: serve per avere subito una risorsa che manca senza passare dal mercato, non per guadagnare.
- Gli scambi scadono a mezzanotte e non si ripetono nello stesso giorno.

### Cassetta della posta

- Un'unica casella per tutto quello che arriva per posta: **lettere** dei clienti (anche quelle sbloccate dai cuori), **regali**, risultati di **concorsi** e **aste**, ricompense delle **missioni di soccorso**, capitoli della **Storia della fattoria**.
- I premi non arrivano direttamente in magazzino: si **ritirano** dalla lettera, così niente va perso se il magazzino è pieno.
- La cassetta sta sulla mappa vicino alla casa; nella barra in alto un'icona ✉️ con un numero segnala le lettere non lette. Tiene fino a 50 lettere; le più vecchie già ritirate si cancellano da sole.

### Storia della fattoria

- Una trama a **capitoli** che si sbloccano con i traguardi del gioco, raccontata con lettere, dialoghi e pagine del diario del vecchio fattore:

  | Capitolo | Si sblocca con | Cosa succede |
  |---|---|---|
  | 1. La fattoria abbandonata | Inizio | Si scopre la lettera del vecchio fattore |
  | 2. I primi raccolti | Primi 3 luoghi | Il paese ricomincia a comprare |
  | 3. Il diario ritrovato | Reputazione 3 | Le pagine del diario indicano luoghi dimenticati |
  | 4. La Viaggiatrice | Primo cliente speciale | Arriva la Viaggiatrice misteriosa |
  | 5. Il segreto del vecchio fattore | Reputazione 6 e 3 leggendari | Si scopre chi era davvero |
  | 6. La promessa | Reputazione 10 | Il finale, con un leggendario che arriva in fattoria |

- Ogni capitolo dà un premio (₽, una ricetta segreta, un luogo scontato) e il finale dà un leggendario **garantito**, l'unico che non arriva da un cliente speciale. I testi stanno in `romfs:/data/fattoria/storia_*.txt`.
- Dopo la Rifondazione la storia non ricomincia; si può rileggere dal Diario.

### Titoli del fattore

- Traguardi speciali sbloccano **titoli**: per esempio "Re del formaggio" (1.000 Formaggi), "Amico dei leggendari" (5 leggendari), "Mano d'oro" (100 prodotti a 3★), "Pescatore paziente" (record di pesca), "Rifondatore" (prima Rifondazione).
- Si sceglie un titolo da mostrare: compare nella **Gazzetta**, nelle **lettere** dei clienti ("Caro Re del formaggio…") e nella scheda della fattoria.
- I titoli stanno in `titoli.tsv` e restano dopo la Rifondazione. Non danno bonus: sono solo per vanto.

### Almanacco

- Un'**enciclopedia** dentro il gioco, una pagina del Diario, con risorse, ricette, luoghi, tratti, aure, selvatici e clienti.
- Ogni voce parte **nascosta** e si riempie quando la si scopre: una risorsa al primo raccolto, una ricetta al primo uso, un tratto quando un Pokémon lo mostra.
- Ogni voce dice a cosa serve, da dove viene, dove si usa e il prezzo base. Dalle voci si salta alle pagine collegate (dalla risorsa alla ricetta, dalla ricetta al laboratorio).

### Filtri e ricerca

- In tutte le liste di Pokémon (fattoria, Dormitorio, scelta per un posto, banca) ci sono **filtri** per tipo, tratto, mestiere, energia, umore e "solo liberi", e **ordinamenti** per resa nel posto, livello, mestiere, energia e umore.
- I filtri si combinano e restano ricordati per ogni lista fino alla chiusura dell'app.

### Preferiti e protezione

- Un Pokémon si segna come **preferito** ⭐ dalla scheda.
- I preferiti **non si possono congedare** (bisogna prima togliere la stella), l'**assegnazione automatica** non li sposta e la **Rifondazione** li propone per primi fra i 6 da tenere.
- Nelle liste i preferiti stanno in cima, se si sceglie quell'ordinamento.

### Fine giornata

- Un pulsante nella sezione Fattoria fa la routine di ogni giorno **in un colpo**:
  1. raccoglie tutti i depositi;
  2. vende le **eccedenze** sopra una soglia scelta per ogni risorsa (per esempio "tieni 50 Bacche"), senza mai toccare quello che serve per ordini e contratti in corso;
  3. riempie le **code dei laboratori** con le ultime ricette usate, se ci sono gli ingredienti;
  4. rifocilla i Pokémon sotto il **50%** di energia fino all'**80%**, con al massimo 4 cibi a testa: prima il cibo preferito, poi uno neutro, poi uno qualsiasi che non sia sgradito. Lo stesso passo è nel Magazzino come **Dai a tutti gli stanchi**.
- Prima di applicare mostra un **riepilogo** con quanto si vende, i ₽ che si incassano e il cibo usato; ogni passo si può spegnere.

### Visualizzatore su PC

- Uno strumento in `tools/fattoria_viewer.py` legge `fattoria.pkf` (copiato dalla SD) e genera una **pagina HTML** con statistiche, magazzino, Pokémon, collezioni, registro degli eventi e storico di ₽ e Monete.
- Usa lo stesso codice di lettura del nucleo compilato su PC, solo in lettura: non modifica mai la partita.
- Serve soprattutto per il **bilanciamento** e il debug: confrontare partite simulate e partite vere, vedere dove si guadagna troppo o troppo poco.

### Coppie di amici

- Due Pokémon che lavorano **nello stesso luogo** per 7 giorni (anche non di fila) diventano **amici** 💞. Ogni Pokémon può avere al massimo 2 amici.
- Quando sono nello stesso luogo, entrambi hanno **+10%** di resa. Se restano separati per più di 3 giorni sono un po' giù: −5% finché non tornano insieme o non passano altri 3 giorni.
- L'amicizia non finisce mai; si vede nella scheda e nell'assegnazione (un cuore sul posto accanto all'amico). È diversa dal **lavoro di squadra**, che dipende da tipi e specie e non dalla storia dei Pokémon.
- I Pokémon della banca possono fare amicizia: l'amicizia resta salvata nella fattoria con il loro PID, anche quando tornano in banca.

### Veterani

- Dopo **1.000 ore di lavoro** in totale un Pokémon diventa **veterano** 🎖️: ha una medaglia sulla scheda e nel Registro dei mestieri.
- I veterani:
  - fanno da **maestri alla Scuola** senza smettere di produrre (gli altri maestri non producono);
  - hanno **+5%** fisso di resa ovunque;
  - danno metà del loro bonus di mestiere a un Pokémon non veterano che lavora con loro nello stesso luogo, per esempio un veterano Miniera 8 dà +20% al compagno.
- Altre medaglie a 3.000 e 10.000 ore, solo per vanto e per l'Album di foto. Sono traguardi lenti: con 8 ore al giorno servono circa 4 mesi per la prima.

### Salute

- Ogni giorno c'è una piccola probabilità (1–2%, di più sotto la pioggia, la neve o in Ghiacciaio) che un Pokémon prenda il **raffreddore** 🤧.
- Un Pokémon raffreddato produce **a metà** e non guadagna mestiere. Guarisce da solo in 3 giorni, oppure subito:
  - con una **Pozione** (1 giorno) o una **Superpozione** (subito);
  - riposando alle **Terme** per un turno;
  - lasciandolo un turno in **Erboristeria** come "paziente", senza produrre.
- Non è contagioso e non è mai grave: un Pokémon non può stare male più di una volta a settimana. I tratti **Instancabile** e **Coraggioso** dimezzano la probabilità.
- Così le Pozioni servono anche dentro la fattoria, non solo da vendere.

### Paese che cresce

- Il paese vicino ha 5 **livelli**, che salgono con la reputazione della fattoria e con le **Opere del paese** finite:

  | Livello | Si sblocca con | Cosa apre |
  |---|---|---|
  | 1. Borgo | Inizio | Emporio (sementi e cibo base) |
  | 2. Villaggio | Reputazione 2 | Falegname (decorazioni), 2 clienti fissi in più |
  | 3. Paese | Reputazione 4 e 1 opera | Mercato coperto: la domanda giornaliera di 3 risorse sale del 20% |
  | 4. Cittadina | Reputazione 7 e 3 opere | Stazione: arrivano più visitatori alla fattoria didattica e il Venditore ambulante passa una volta in più |
  | 5. Città | Reputazione 10 e 5 opere | Grande fiera ogni mese, clienti speciali più frequenti |

- Sullo schermo superiore, dalla home, si vede il paese in lontananza che si ingrandisce. Un paese più grande compra di più, ma non cambia mai il cambio in Monete.

### Opere del paese

- Grandi progetti comuni che il sindaco annuncia uno alla volta. Si **donano risorse** a rate, anche per settimane, finché la barra non è piena:

  | Opera | Serve | Bonus permanente |
  |---|---|---|
  | 🌉 Ponte sul fiume | 300 Legna, 80 Lingotti | Le esplorazioni durano il 20% in meno |
  | 🗼 Faro | 120 Vetro, 60 Lanterne, 200 Frammenti di pietra | Il Molo fa una spedizione in più a settimana |
  | 🌾 Mulino comune | 400 Legna, 50 Attrezzi | Cucina e Caseificio +15% |
  | 💧 Acquedotto | 500 Frammenti di pietra, 100 Lingotti | Orto, Frutteto e Prato fiorito +10% col sole |
  | ⛲ Piazza | 150 Vetro, 200 Frammenti di pietra, 50 Tinture | Attrattiva della fattoria didattica +20 |
  | 🏥 Ambulatorio | 100 Pozioni, 30 Superpozioni | Raffreddore −50% per tutti |

- Ogni dono dà un po' di **reputazione** (sempre meno di quella che darebbe un ordine con le stesse risorse) e la Gazzetta racconta i lavori. Le opere restano dopo la Rifondazione.

### Decorazioni

- Il **Falegname** del paese (dal livello 2) vende decorazioni, e alcune si costruiscono in Fucina e Vetreria: staccionate, aiuole, lampioni, panchine, statue di Pokémon, fontane.
- Si piazzano sulla mappa su caselle libere attorno ai luoghi, con il cursore come in un editor semplice. Si possono spostare gratis.
- Effetti:
  - ogni decorazione dà **attrattiva** alla fattoria didattica (da 1 a 10 punti);
  - quelle vicino a un luogo danno **umore** ai Pokémon che ci lavorano: si annoiano un giorno più tardi;
  - alcune hanno un effetto proprio: i **lampioni** tolgono il −10% notturno ai tipi non notturni del luogo accanto, gli **spaventapasseri** dimezzano i selvatici nel campo accanto.
- Il numero di caselle per decorazioni cresce con il livello dei luoghi. Non si vendono: si possono solo mettere in un deposito.

### Profilo del 3DS

- Alla prima apertura l'app legge il **nome** e il **compleanno** dal profilo del 3DS (`CFGU_GetConfigInfoBlk2`, blocchi del nome utente e della data di nascita). Il nome è proposto come nome del fattore e si può cambiare.
- Il giorno del **compleanno**:
  - festa sulla mappa con palloncini e musica;
  - un **regalo** nella Cassetta della posta (un uovo con mosse speciali o una risorsa rara);
  - un **cliente speciale garantito** quel giorno;
  - una pagina speciale della Gazzetta.
- Se il 3DS non ha un compleanno impostato, la festa si fa nel giorno in cui è stata fondata la fattoria.

### Schede rapide

- Tenendo premuti **L + R** si apre un menu a ventaglio con **4 azioni preferite**, scelte dalle opzioni. Per esempio: Raccogli tutto, Fine giornata, Mercato, Cassetta della posta, Assegnazione automatica, Gazzetta.
- Funziona da qualsiasi schermata; con il pennino si tocca l'azione, con la croce si sceglie e si rilascia L + R.

### Ordina magazzino

- Il Magazzino si può **ordinare** per valore totale, quantità, nome, prezzo di oggi rispetto al base, oppure "a cosa serve".
- Le risorse **ferme** (che non servono a nessuna ricetta attiva, ordine, contratto o opera) hanno un'etichetta grigia "ferma", con un tasto per venderle subito al prezzo di oggi o metterle fra le eccedenze di Fine giornata.
- Le risorse che servono a un ordine o a un'opera in corso hanno un'etichetta che dice per cosa e quante ne mancano.

## Schermi e comandi

### Struttura

- **Home**: in alto c'è la **mappa della fattoria**, in basso un **menu a griglia** con 7 pulsanti grandi: Fattoria, Magazzino, Mercato, Ordini, Agenzia, Banca, Diario. Ogni sezione si apre a schermo intero sullo schermo inferiore, e **B** torna alla home.
- **Barra in alto nello schermo inferiore**, sempre visibile: ₽, stagione, meteo e ora.
- **Mappa interattiva**: dalla home la croce muove un **cursore** fra i luoghi, e **A** apre il dettaglio del luogo. Toccando la sezione Fattoria si apre anche una miniatura toccabile della mappa. Se la mappa non entra tutta nello schermo, scorre seguendo il cursore.
- **Schermo superiore contestuale**: nella home mostra la mappa viva. Quando è aperta una sezione, mostra un **pannello legato a quella sezione**:

  | Sezione aperta | Schermo superiore |
  |---|---|
  | Dettaglio di un luogo | Il luogo ingrandito sulla mappa, con i Pokémon al lavoro |
  | Magazzino | Scheda della risorsa selezionata: a cosa serve, ricette, prezzo |
  | Mercato | Grafico del prezzo degli ultimi 7 giorni e domanda rimasta |
  | Ordini | Il cliente con il suo ordine, la ricompensa e la scadenza |
  | Agenzia, Banca, lista di Pokémon | Scheda del Pokémon selezionato: sprite, tipi, natura, mestieri, energia, mosse da lavoro, resa prevista |
  | Diario | Dettaglio dell'obiettivo o del leggendario selezionato |

### Schermate principali

- **Dettaglio di un luogo, a pagine**: L e R, oppure le linguette in alto, passano da una pagina all'altra.
  1. **Posti**: caselle con icona, barra dell'energia e resa all'ora; il posto di guardia, se c'è; la risorsa o la ricetta scelta.
  2. **Deposito**: contenuto, capienza, tempo che manca a riempirlo, pulsante **Raccogli**.
  3. **Potenziamento**: livello attuale, costo del prossimo e cosa sblocca.
- **Assegnare un Pokémon**, in due modi:
  - **trascinandolo** col pennino o con A da una lista sotto i posti, come nella Pokébanca; durante il trascinamento ogni posto mostra la resa prevista;
  - **toccando un posto vuoto**: si apre una lista di Pokémon ordinata per **resa in quel posto**, con il migliore in cima.
- **Magazzino**: **griglia di icone 24×24** con la quantità e filtri Grezze · Prodotti · Cibo · Strumenti · Decorazioni, e ordinamenti (vedi "Ordina magazzino"). Toccando un'icona si sceglie: vendi, usa (cibo: al più stanco o **a tutti gli stanchi**), dai a un Pokémon (strumenti).
- **Mercato**: lista delle risorse con il prezzo di oggi, una freccia rispetto al prezzo base e la domanda rimasta. Il grafico dei 7 giorni è sullo schermo superiore. I prezzi passati non si salvano: si ricalcolano dal seme della data.

### Stile

- **Legno e carta**: pannelli di legno, cartellini e fogli di carta, etichette dall'aspetto scritto a mano, tutto in pixel art disegnata da noi.
- **Font di sistema del 3DS** (quello di citro2d, come la Pokébanca), leggibile e con tutti gli accenti.
- **3D stereoscopico leggero sulla mappa**: edifici, alberi e Pokémon un po' sollevati rispetto al terreno. È spento quando il cursore del 3D è a zero, e i menu restano piatti.

### Avvisi e conferme

- **Stato**: un **fumetto "!"** sopra il luogo sulla mappa (deposito pieno, guasto, selvatico, uovo schiuso) e un **badge con un numero** sui pulsanti del menu, per es. Ordini ②.
- **Eventi importanti**: un **messaggio a comparsa** per qualche secondo in basso sullo schermo superiore. Per esempio: nuovo cliente speciale, obiettivo completato, leggendario ottenuto, cromatico all'Agenzia.
- **Conferme solo per le azioni costose o definitive**: acquisto di luoghi e potenziamenti, assunzioni all'Agenzia, congedo, sportello di cambio, spostamenti da e verso la banca. Vendita, raccolta e uso del cibo sono immediati.

### Comandi

| Tasto | Cosa fa |
|---|---|
| Croce | Cursore sulla mappa o nelle liste |
| **A** | Apri, scegli, prendi o posa un Pokémon |
| **B** | Indietro, fino alla home |
| **X** | Raccogli tutti i depositi |
| **Y** | Scheda del Pokémon o della risorsa selezionata |
| **L / R** | Pagina precedente o successiva |
| **START** | Opzioni ed esci |
| **L + R** (tenuti) | Schede rapide con 4 azioni preferite |

Il pennino può fare tutto quello che fanno i tasti. I comandi sono coerenti con la Pokébanca dove possibile.

### Lingue e grafica

- **Lingue: italiano e inglese**. Tutti i testi stanno in file di lingua (`romfs:/lang/it.txt`, `en.txt`), e la lingua si sceglie in automatico da quella del 3DS: italiano se il 3DS è in italiano, inglese in tutti gli altri casi. Si può cambiare dalle opzioni. I nomi di specie e mosse arrivano dai TSV di Unbound, che sono in inglese, quindi anche in italiano restano i nomi del gioco.
- La grafica di fattoria, risorse, icone di tipo e meteo è **disegnata da noi** in pixel art (`tools/grafica.py`). Gli sprite dei Pokémon si leggono dalla ROM, se c'è, come nella Pokébanca, e non si copiano nell'app.

## Notifiche e audio

- **Notifiche nel menu HOME**: l'app le scrive con il servizio `news` di libctru. Il 3DS non permette di programmare notifiche future, quindi la fattoria le prepara **alla chiusura**, calcolando in anticipo cosa succederà:
  - "I depositi di Orto e Miniera saranno pieni alle 18:30";
  - "Giovedì arriva un cliente speciale". Gli arrivi si calcolano da un seme, quindi si conoscono prima.

  Da verificare nella fase 1: che `news` funzioni da `.cia` con Luma3DS.
- **Audio**: musica chiptune e suoni composti apposta, per raccolta, vendita, ordine completato, uovo schiuso e leggendario. Il formato è WAV in `romfs:/audio`, riprodotto con `ndsp`. Musica e suoni si spengono separatamente dalle opzioni. Serve `sdmc:/3ds/dspfirm.cdc` (DSP1): senza, l'app resta muta.

## Tempo e orologio

- Tutto si calcola dal tempo passato fra l'**ultima ora vista** e l'ora attuale: produzione, ingredienti, energia, ordini, mercato, meteo. La simulazione procede a passi di un minuto all'apertura dell'app, con un massimo di **7 giorni** recuperabili. Dopo un'assenza più lunga, il tempo oltre i 7 giorni va perso senza penalità: gli ordini scaduti spariscono e i depositi sono pieni.
- La partita è **una sola**: c'è un solo file `fattoria.pkf`.
- La vista della fattoria segue l'ora: alba, giorno, tramonto e notte.
- Se l'orologio torna indietro non succede nulla finché non supera di nuovo l'ultima ora vista.

## File

| File | Contenuto |
|---|---|
| `sdmc:/3ds/pokefattoria/fattoria.pkf` | Partita: ₽, reputazione, magazzino, luoghi, posti, Pokémon interni, Pokémon della banca al lavoro (byte originali + posto in banca), mestieri, energia, ordini, allenatore, ultima ora vista. Con firma, versione e CRC32 |
| `sdmc:/3ds/pokefattoria/fattoria.ini` | Facoltativo: cambio e moltiplicatori dell'economia |
| `sdmc:/3ds/pokefattoria/opzioni.ini` | Lingua, notifiche (con l'impronta dell'ultima), musica e suoni |
| `sdmc:/3ds/pokefattoria/backup/` | Backup di partita, banca e Monete di gioco |
| `tools/fattoria_viewer.py` | Sul PC: legge una copia di `fattoria.pkf` e genera una pagina HTML con statistiche e collezioni |
| `sdmc:/3ds/pokebanca/banca.pkb` | La banca, condivisa con la Pokébanca |

## Codice

| Dalla Pokébanca (copiato) | Nuovo |
|---|---|
| `bank`, `savefile`, `pk.h`, schema dei journal di `transfer` | `farm.c/.h`: partita, luoghi, posti, magazzino |
| `gamedata`, `gbarom` (sprite, mosse, BST) | `sim.c`: simulazione del tempo, produzione, energia, eventi |
| `pkedit` (`pke_level_up`, motore delle uova) | `pke_create_mon`, `pke_add_exp`, `pke_evolve` |
| `gen3save` + `unbound`, solo in lettura per l'allenatore | `economy.c`: mercato, ordini, reputazione, cambio, `fattoria.ini` |
| wallet di `shop` e `playcoins` | `roster.c`: iniziali, Agenzia, fasce, mestieri |
| `draw`, ricerca di ROM e salvataggi di `library` | `farm_bank.c`: scambi con la banca con journal |
| `gen3text` (soprannomi) | `story.c`: capitoli, titoli, Almanacco, cassetta della posta |
| | UI: vista della fattoria, schede del touch, filtri delle liste |

Il nucleo (`farm`, `sim`, `economy`, `roster`) si compila anche su PC, con test come nella Pokébanca: simulazione di settimane intere, orologio all'indietro, interruzioni a metà scrittura, coerenza con la Pokébanca su una copia di `banca.pkb`, e controllo che il cambio non crei monete.

## Scelte della fase 2

Il documento lasciava aperti alcuni dettagli. Il nucleo li fissa così, e il bilanciamento della fase 9 li può cambiare:

- **Dati**: `romfs:/data/fattoria/` contiene `luoghi.tsv`, `risorse.tsv`, `ricette.tsv`, `talenti.tsv` e `stagioni.tsv`. Prezzi, domande, rese e ore delle ricette sono **provvisori**.
- **Chiavi**: ogni luogo e risorsa ha una chiave breve (`orto`, `bacche`). La partita salva le chiavi, non le posizioni, quindi le righe nuove nei TSV non rompono i salvataggi.
- **Ricette**: ogni ricetta ha le **ore di lavoro** per un Pokémon con resa ×1. Più Pokémon e più resa finiscono prima. Gli ingredienti si prendono dal magazzino all'inizio di ogni partita. Se si cambia ricetta a metà, gli ingredienti tornano indietro.
- **Pokémon fermo** (deposito pieno o ingredienti finiti): **riposa** e recupera energia.
- **Meteo**: tocca solo i luoghi all'aperto. I laboratori e i luoghi al chiuso lo ignorano, tranne il temporale sul Parco eolico.
- **Stagioni** per mesi interi: primavera marzo–maggio, estate giugno–agosto, autunno settembre–novembre, inverno dicembre–febbraio.
- **Mestiere**: +5% per livello, quindi +5% al livello 1 e +50% al 10, come nell'esempio dei veterani (Miniera 8 = +40%, metà = +20%). Le ore per salire sono 10, 25, 50, 90, 140, 200, 280, 380 e 500. Si contano in **punti**, 10 per minuto di lavoro e 13 per lo Studioso.
- **Iniziali**: Bidoof Prudente, Roggenrola Decisa e Combee Schiva, con IV 15. Il PID è provvisorio e si fissa alla prima spedizione nella banca.
- **Formato di `fattoria.pkf`**: intestazione con firma, versione e CRC32, poi sezioni etichettate (`FARM`, `PLAC`, `STOR`, `MONS`, `JOBS`). Una sezione sconosciuta si salta, così le fasi successive aggiungono dati senza cambiare versione. Energia e accumulatori si salvano bit per bit: salvare a metà simulazione non cambia il risultato.
- **Determinismo**: avanzare in un colpo solo o a passi piccoli, anche con salvataggi in mezzo, dà lo stesso identico stato. I test lo controllano.
- **Nota per il bilanciamento**: al livello 1 un deposito da 24 unità si riempie in poche ore. Nelle simulazioni con una raccolta al giorno è il deposito, non la resa, a limitare la produzione.

## Scelte della fase 3

La fase 3 è divisa in 4 blocchi:
1. Resa completa e stato dei Pokémon — **fatto**.
2. Piani di turno, Agenzia con fasce e cromatici, congedo — **fatto**.
3. Pensione e uova, catena delle schiuse, eredità del mestiere, fossili, Caramelle Rare e pietre (`pke_create_mon`, `pke_add_exp`, `pke_evolve`, servono la ROM) — **fatto**.
4. Esplorazioni, missioni di soccorso, prestiti, aure dei leggendari — **fatto**.

Scelte del blocco 1:

- **Nuovi TSV**: `mosse_lavoro.tsv` e `strumenti.tsv`. Nei dati di Unbound PoisonPowder e ThunderShock si scrivono attaccati. Magibrillio (Dazzling Gleam) non esiste e il Prato fiorito usa Profumino (Sweet Scent).
- **Strumenti**: si consumano con le **ore di lavoro**, non con il tempo vero. Uno solo per Pokémon: darne un altro sostituisce il primo. La Pozione accorcia il raffreddore a un giorno, la Superpozione lo cura subito.
- **Cibo**: il preferito dà +50% di energia e +3 di amicizia, lo sgradito metà energia e nessuna amicizia. Gli altri danno +2, il PokéBlocco +5. Il Goloso prende +50% di energia da tutto. Gli effetti di Zuppa, Gelato e PokéBlocco durano **ore vere**. Il PokéBlocco dà +1 livello di mestiere per un'ora. Il sapore "scelto" del PokéBlocco arriva con le stelle, nella fase 5.
- **Lavoro di squadra**: squadra di tipi +10%, ogni compagno affiatato presente +10%, capo squadra +2% per livello agli altri. Il tetto è +30%. Per il Socievole il bonus e il tetto raddoppiano.
- **Amici**: +10% insieme, −5% dopo 3 giorni separati, per i 3 giorni successivi. Non rientrano nel tetto della squadra. Coppie affiatate e amici nascono **al minuto esatto** della soglia (48 ore, 7 giorni), solo se entrambi hanno ancora posto (3 compagni affiatati, 2 amici).
- **Veterani**: +5% a loro. Chi lavora con un veterano riceve metà del bonus di mestiere del veterano nel luogo (il migliore, se sono più d'uno).
- **Umore**: conta i giorni di calendario dall'inizio del lavoro nel luogo. Cambiare luogo vale dopo un turno di 60 minuti di lavoro altrove. Il cibo preferito fa ripartire il conto. Riposare non lo azzera.
- **Salute**: il tiro si fa a mezzanotte. La base è 1,5%, +1% con pioggia o neve, +1% in Ghiacciaio. Instancabile e Coraggioso dimezzano la probabilità. Al massimo un raffreddore a settimana, che dura 3 giorni.
- **EXP e amicizia**: 8 EXP per ogni ora di lavoro, per livello del luogo (da 8 a 40). I Pokémon interni salgono di livello subito. Le mosse nuove si imparano fuori dalla simulazione, quando c'è la ROM (blocco 3). L'amicizia sale di +1 ogni 2 ore, con un contatore intero. I prestiti non prendono EXP.
- **Tratti**: 1 o 2, dal PID con una funzione di hash. Circa metà dei Pokémon ne ha due.
- **Soprannomi**: massimo 10 caratteri del set Gen3, controllati con la nuova `gen3_text_encode`.

Scelte del blocco 2:

- **BST dalla ROM**: le fasce dell'Agenzia usano il BST, che sta solo nella ROM. Il nucleo (`roster.c`) riceve una tabella `bst[specie]` preparata dall'app, come fa la Pokébanca con le uova. I test la leggono dalla ROM se `FARMTEST_ROM` indica il file, altrimenti usano una tabella sintetica.
- **Specie in vendita**: per ogni numero del Pokédex nazionale conta solo la forma con l'ID più basso, quindi niente Mega, forme regionali o costumi. Restano fuori le specie senza numero (quelle della Gen 8 in Unbound), quelle con BST 0, quelle di `egg_exclude.tsv` e i leggendari. Con la ROM di Unbound sono 319 comuni, 270 non comuni, 130 rari e 9 rarissimi.
- **`leggendari.tsv`**: 92 specie, un nome per riga come nella ROM (che scrive "Blacphalon"). Il nome vale per tutte le forme. I nomi sconosciuti si contano e si saltano.
- **Offerte**: 4 al giorno, generate dalla data (stesso seme per tutti i giorni uguali) e dalla reputazione del momento. Si fissano nella partita alla prima apertura del giorno, insieme a quelle già assunte. Le fasce bloccate escono dal sorteggio e le altre mantengono le proporzioni.
- **Prezzo**: dentro la fascia sale con il BST (70%) e con il livello (30%), arrotondato alle centinaia. Il cromatico costa ×5. Un Pokémon interno cromatico ha il flag `FARM_MON_SHINY`; il PID definitivo si sceglie alla spedizione in banca (fase 4).
- **Congedo**: solo per Pokémon interni non preferiti. Dà il 20% del prezzo di fascia (×5 se cromatico) e 3 unità di una risorsa a caso del luogo con più punti di mestiere: nei campi tra le risorse sbloccate al livello attuale, nei laboratori tra i prodotti delle ricette sbloccate. Chi non ha mai lavorato dà solo denaro.
- **Piani di turno**: 4 piani con nome e orario facoltativo. A ogni ora piena la simulazione applica, in ordine, i piani di quell'ora, prima di calcolare il minuto, e ricostruisce lo stato. Il risultato non cambia se l'avanzamento si ferma proprio su un'ora piena. Il riepilogo conta i piani applicati e i posti rimasti vuoti.

Scelte del blocco 3:

- **Dati della ROM in memoria** (`farmrom.c`): BST, gruppi uova, cicli di schiusa, evoluzioni e mosse per livello di tutte le specie si leggono una volta all'avvio. L'app li collega a `farmdata.rom`; la simulazione non legge mai il file della ROM. Senza ROM la pensione e il Laboratorio fossili restano chiusi e le mosse non si imparano. Il tempo di lettura sul 3DS va misurato.
- **Pensione**: è l'unico luogo di servizio con dei posti, 2 per livello (i posti 2k e 2k+1 sono la coppia k). Uova e prestiti non ci vanno. Chi è in pensione riposa e non prende EXP.
- **Compatibilità**: niente uova, leggendari, gruppo Sconosciuto (anche i baby) o due Ditto. Con un Ditto va bene qualsiasi altro Pokémon, anche senza sesso; altrimenti servono sesso opposto e un gruppo in comune.
- **Specie dell'uovo**: la forma base della madre, o del genitore che non è Ditto, risalendo l'evoluzione fino in fondo (Pikachu dà Pichu). Gli incensi non esistono in fattoria.
- **Uova**: ogni coppia ne fa una ogni 12–24 ore (tempo dal seme). Un uovo pronto aspetta se mancano il cibo (2 Frullati o 1 Torta) o un letto libero. L'uovo è un Pokémon interno con il flag `FARM_MON_EGG`: occupa un letto, si mette in un posto di lavoro dove non lavora, e si schiude dopo **un'ora per ciclo** di schiusa della specie (Magikarp 5 ore, Dratini 40). Appena nato ha livello 1, le mosse iniziali e amicizia 120.
- **Eredità**: la Pietrastante e il Filo Rosso sono strumenti della fattoria (`strumenti.tsv`) che in pensione non si consumano. Natura dalla Pietrastante (a caso se la tengono tutti e due), 3 IV dai genitori (5 con il Filo Rosso) su statistiche diverse, abilità nascosta al 60% dalla madre o dal genitore non Ditto.
- **Catena delle schiuse**: conta le uova **deposte** dalla stessa coppia (non quelle schiuse). Si azzera se cambia un genitore, ma non se la coppia esce e poi torna in pensione.
- **Eredità del mestiere**: livello del genitore migliore diviso 3 (massimo 3), +1 se entrambi hanno mestiere 6 o più in quel luogo. Il livello 1 non dà nulla, perché è quello di partenza. Il mestiere si lega al PID dell'uovo: quando un interno cromatico riceve il PID definitivo, nella fase 4, i suoi mestieri vanno spostati sul PID nuovo.
- **Fossili**: la ricetta del Laboratorio fossili ha come prodotto la risorsa `rianimato` (categoria `pokemon`), che non va in magazzino: a fine partita nasce un Pokémon interno di livello 5, preso a caso da `fossili.tsv` (15 specie, compresi i fossili della Gen 8). Senza un letto libero la partita finita aspetta.
- **Mosse**: i Pokémon interni che salgono di livello lavorando imparano subito le mosse negli slot liberi; le altre si saltano. Quelli della banca le imparano al rientro con `pke_add_exp`.
- **Caramella Rara**: +1 livello con le mosse nuove. **Pietre**: si cerca un'evoluzione con lo strumento del gioco che ha lo stesso nome inglese della risorsa (metodo CFRU 7; "solo femmine" controllato, altre condizioni no). Restano PID, mestiere, amicizia, livello e soprannome; il nome cambia solo se era quello della specie.
- **Record**: `pke_create_mon` crea un record completo da un interno, cercando un PID cromatico vicino se serve. `pke_add_exp` aggiunge EXP con le mosse; `pke_evolve` fa evolvere un record. Serviranno nella fase 4 per le spedizioni e i rientri.
- **Test**: le parti del blocco 3 si provano con la ROM vera (`FARMTEST_ROM`); senza ROM si saltano.

Scelte del blocco 4:

- **Viaggi**: esplorazioni e missioni di soccorso sono "viaggi" (`farm.trips`, 4 posti). Al massimo 3 esplorazioni e una missione insieme. Chi parte lascia il suo posto e torna a riposo alla fine. Uova e prestiti non partono. In viaggio la fatica è quella del lavoro, con tratti, strumenti e aure. Non si può assegnare, nutrire o congedare chi è in viaggio. Tutto si risolve nella simulazione, al minuto del ritorno, anche ad app chiusa.
- **Regioni** (`regioni.tsv`): tipi richiesti, reputazione (1, 3, 5, 6, 8) e bottino pesato con risorse che esistono già. Le Grandi Perle non ci sono, perché non sono una risorsa.
- **Bottino**: ore × somma di (0,5 + livello/100) × (1 + 5% per livello da Esploratore) × 0,5 unità, almeno 1, va direttamente in magazzino. È un valore di partenza per il bilanciamento (fase 9).
- **Mestiere "Esploratore"**: è un mestiere come gli altri (10 punti al minuto in viaggio), salvato con la chiave `@esploratore`.
- **Uova e selvatici trovati**: probabilità 2% + 1% ogni 4 ore (3%, 4%, 8%) per ciascuno. Specie a caso tra le forme base allevabili con un tipo della regione. Il selvatico ha il livello medio della squadra − 5. Restano in `farm.gifts` (4 posti) per 24 ore: il fattore li accoglie se ha un letto, altrimenti scadono. Servono i dati della ROM.
- **Soccorso**: una missione al giorno, dalla reputazione 2. Due tipi: "N Pokémon di tipo T" (1–2) oppure "un Pokémon con mestiere ≥ 3–6 in un luogo posseduto". Durata 12 o 24 ore. Premio: ₽, un prodotto o un cibo e punti reputazione (+1 per il tipo, +2 per il mestiere, +1 se dura 24 ore), più il 5% di un uovo. In missione si prende EXP come in un luogo di livello 3 e sale il mestiere richiesto.
- **Punti reputazione**: `farm.rep_points` li accumula; le soglie per salire di reputazione si decidono nella fase 5 con gli ordini.
- **Prestiti**: un'offerta nel 40% dei giorni, specie non comune o rara, livello 40–70, mestiere 5–9 in un luogo posseduto, 24/48/72 ore. Il prezzo è livello × 30 ₽ al giorno, oppure, metà delle volte, prodotti per un valore simile. Il prestito ha un suo ID allenatore (`0x4C4F414E` combinato con il PID), così il suo mestiere non si mescola. Lo sconto per l'affinità dei clienti arriva nella fase 5.
- **Aure**: colonna in `leggendari.tsv`. Contano i leggendari in un posto di lavoro, nell'ordine in cui sono arrivati in fattoria, fino a 3. Gli altri, e quelli senza aura, danno +10% al proprio luogo. L'aura di luogo vale ovunque lavori il leggendario. Se Groudon e Kyogre sono attivi insieme, vince il primo. Rayquaza trasforma il temporale in nuvoloso e toglie i malus (Fuoco sotto la pioggia, Amante della pioggia col sole). Le aure di Jirachi (sorprese), Heatran (Terme) e Lugia (risorse rare) sono già lette e attivabili, ma avranno effetto quando arrivano quelle funzioni (fase 6).
- **Agenzia**: `roster_refresh` ora riceve anche `farmdata`, per l'offerta in più di Mew.

Scelte della fase 4 (`core/farm_bank.c`):

- **Due file, un journal**: ogni scambio tocca `fattoria.pkf` e `banca.pkb` e segue lo schema della Pokébanca, con un journal suo (`scambio.jrn`, firma `FKJRNL1`). Per l'arrivo l'ordine è journal → fattoria (con il Pokémon) → banca (posto vuoto). Per la spedizione è journal → banca (con il Pokémon) → fattoria (senza). All'avvio `fbank_recover` guarda il primo file: se è stato scritto completa l'operazione, altrimenti la annulla. Un journal scritto a metà vuol dire che nessun file è stato toccato.
- **Se il secondo file non si scrive**: in memoria lo scambio risulta già fatto e il journal resta. Fino al riavvio non si fanno altri scambi, poi il recupero completa sul disco. Il recupero non fa danni se ripetuto: tocca la banca solo se il posto contiene ancora gli stessi byte, e la fattoria solo se il Pokémon c'è ancora.
- **Controlli prima di scrivere**:
  - nessun journal della Pokébanca, altrimenti «aprila prima»;
  - `banca.pkb` uguale a com'era alla lettura (stesso CRC, o ancora assente), altrimenti va riletta;
  - backup di banca e fattoria una volta per sessione (10 copie);
  - una banca danneggiata non si tocca;
  - si sceglie un posto della banca, che deve essere vuoto: nessuno scambio sovrascrive.
- **Arrivi**: dalla banca entrano solo i record dei box di Unbound, uova escluse. Restano i byte originali, il posto d'origine, le mosse e l'abilità nascosta, e l'energia è piena. Il mestiere ritorna perché è legato a PID e ID allenatore.
- **Rientri dei Pokémon della banca**: tornano nei loro byte originali con l'EXP guadagnata in fattoria (`pke_add_exp`, con le mosse dei livelli raggiunti se c'è la ROM) e l'amicizia nuova, nella loro Ball.
- **Spedizione degli interni**:
  - prima serve l'allenatore del giocatore (sezione `TRNR` della partita), letto da un salvataggio di Unbound solo in lettura (`fbank_trainer_from_save`);
  - il record si crea con `pke_create_mon`: specie, livello ed EXP, IV, natura, genere, abilità (anche nascosta), mosse, amicizia, soprannome (se scelto in fattoria), livello d'incontro uguale al livello e luogo d'incontro `0xFE`;
  - il cromatico si rispetta nei due sensi: se il PID non dà il risultato giusto con l'ID dell'allenatore, se ne cerca uno vicino con la stessa natura, lo stesso genere e la stessa abilità. Così un interno normale non diventa cromatico per caso;
  - i mestieri e le coppie passano al PID e all'ID definitivi (`farm_rekey`). I tratti, che dipendono dal PID, possono cambiare per un cromatico;
  - la Ball si sceglie fra quelle del magazzino (Poké Ball, Mega Ball, Ultra Ball, Chic Ball, abbinate per nome inglese) e se ne consuma una. Senza scelta, una Poké Ball gratuita.
- **Non partono**: uova, prestiti e Pokémon in viaggio.
- **Interfaccia**: dopo uno scambio la cache della simulazione va ricostruita (`dirty`), come dopo ogni cambio dei Pokémon. I percorsi sulla SD sono `FARM_DIR/scambio.jrn` e i journal della Pokébanca passati in `foreign_journals`.

## Scelte della fase 5

La fase 5 è divisa in 4 blocchi:
1. qualità a stelle, mercato, sportello di cambio e soglie della reputazione;
2. clienti con affinità e ordini, cassetta della posta, contratti, clienti speciali;
3. Gazzetta, asta della domenica, venditore ambulante, baratto, concorsi;
4. paese che cresce, opere del paese, fattoria didattica.

Scelte del blocco 1:

- **Stelle nei campi**: ogni lavoratore ha le sue probabilità, come da "Qualità dei prodotti". Il luogo usa la loro media pesata sulla resa. Ogni unità si tira con un numero calcolato dal minuto, dal luogo e dall'indice dell'unità, così il risultato non dipende da come si divide il tempo.
- **Stelle nei laboratori**: all'avvio della partita si prendono gli ingredienti dalle stelle più basse, e la media (per difetto) resta nel luogo (sezione `QUAL`). Alla fine il prodotto sale di una stella con la probabilità del 2 stelle dei lavoratori. Se la ricetta cambia a metà, gli ingredienti tornano con le stelle della partita.
- **Mercato** (`core/market.c`):
  - l'andamento del giorno dipende dalla data e dalla chiave della risorsa, non dalla sua riga nel TSV;
  - l'offerta è una al giorno fra le risorse vendibili; la domenica c'è la fiera (×1,2);
  - le vendite del giorno restano nella partita (sezione `MARK`). Vendere a rate rende quanto vendere tutto insieme;
  - il mercato compra tutto tranne i Pokémon del Laboratorio fossili. Vende tutto tranne gli oggetti per i Pokémon (Caramelle Rare, pietre), sempre a 1 stella e a ×3,5 arrotondato per eccesso. Il prezzo più alto possibile di un'unità a 1 stella (1,4 × 1,6 × 1,2 ≈ 2,7) resta sotto quello d'acquisto.
- **Sportello di cambio** (`core/exchange.c`):
  - i valori stanno in `fattoria.ini`, nella sezione `[cambio]`: `prezzo_moneta`, `valore_moneta`, `monete_max`. Se `valore_moneta` è almeno `prezzo_moneta`, `cfg.coin_loop` chiede l'avviso all'avvio;
  - ogni cambio ha un journal (`cambio.jrn`) e un numero progressivo salvato nella partita. L'ordine è journal → Monete di gioco → partita;
  - al riavvio il recupero completa se le Monete sono cambiate e la partita non ha ancora quel numero, e annulla se le Monete sono quelle di prima. Non paga mai due volte;
  - backup di `gamecoin.dat` e della partita al primo cambio della sessione.
- **Reputazione**: punti in tutto per livello: 10, 30, 60, 100, 160, 240, 340, 470, 630, 830 (livelli 1–10). `farm_rep_add` la fa salire e non scende mai. Per ora i punti arrivano dal soccorso; ordini e potenziamenti li daranno nei prossimi blocchi e nella fase 6.

Scelte del blocco 2:

- **Clienti** (`clienti.tsv`): 7 clienti normali e la Viaggiatrice misteriosa (speciale). Ammonite e Mia arrivano dalla reputazione 2, al posto del livello 2 del paese, che arriva nel blocco 4. Rosa chiede anche le Bacche, così i primi ordini arrivano con il solo Orto.
- **Ordini normali** (`core/orders.c`):
  - il primo arriva dopo un'ora, poi uno ogni 4–8 ore se c'è un posto libero (3 in tutto). Lo manda un cliente sbloccato che abbia almeno un prodotto preferito che la fattoria sa fare, meglio se non ha già un ordine aperto;
  - valore: 120 ₽ × (1 + reputazione) × 0,7–1,3, diviso fra 1–3 prodotti;
  - stelle minime: un prodotto chiede 2 stelle con il 20% + 5% per livello di reputazione (massimo 50%); dalla reputazione 5 il primo prodotto chiede 3 stelle nel 10% dei casi;
  - paga da ×2 a ×3 il valore (stelle comprese), più il 4% per cuore del cliente: sempre sotto il prezzo d'acquisto (×3,5);
  - punti reputazione: uno per prodotto, +1 se chiede stelle;
  - si consegna dal magazzino, prendendo prima le unità con meno stelle fra quelle ammesse.
- **Affinità**: +1 punto per ordine, cuori a 3, 8, 15, 25 e 40 punti. Un ordine scaduto toglie 2 punti, e un cuore perso si può riprendere. Gli sblocchi si danno una volta sola:
  - 1 cuore: lettera;
  - 2 cuori: il 10% di sconto sui prestiti proposti da quel cliente (il prestito ora ha un cliente);
  - 3 cuori: ricetta segreta, segnata in `reached` per la fase 6;
  - 4 cuori: premio per posta, 1.500 ₽ e circa 1.000 ₽ del suo prodotto più prezioso a 3 stelle;
  - 5 cuori: un ordine speciale (×6 il valore, paga ×3,2, 6 punti, 72 ore).
- **Fiera**: ogni domenica alle 8 un ordine di 3 prodotti, ×4 il valore normale, che paga ×2,5, dà 5 punti e scade a mezzanotte.
- **Cliente speciale**:
  - dalla reputazione 7, al massimo uno al mese, a partire da un giorno del mese scelto dal seme, alle 9;
  - chiede 3 prodotti avanzati, per circa 15.000 ₽ più 1.500 ₽ per livello sopra il 7, con almeno 5 unità per prodotto;
  - ha 7 giorni di tempo e dà 10 punti;
  - il leggendario è una specie per nome, meglio se manca alla collezione (`legends_got`). Arriva per posta: livello 50, mai cromatico, 3 IV perfetti, e se il Dormitorio è pieno aspetta nella lettera.
- **Contratti**:
  - dalla reputazione 4, una proposta a settimana (da lunedì) da un cliente sbloccato, su uno dei suoi prodotti che la fattoria sa fare;
  - quantità: 400 ₽ × (1 + reputazione/2) di merce, almeno 5 unità; 2 stelle nella metà dei casi dalla reputazione 6;
  - ogni consegna paga ×1,5. Alla quarta arrivano per posta un premio di 3 consegne, 8 punti reputazione e 3 punti di affinità;
  - una settimana saltata rompe il contratto: arriva una lettera e le consegne fatte restano pagate.
- **Posta** (`core/mail.c`): fino a 50 lettere. Quando è piena se ne va la più vecchia letta e senza premi, poi la più vecchia letta, poi la più vecchia. I premi (₽, risorse con stelle, leggendari) si ritirano dalla lettera. Anche le ricompense del soccorso ora arrivano per posta; i punti reputazione arrivano subito.
- **File**: nuove sezioni `ORDR`, `CLNT`, `CTRT`, `MAIL` e `LEGC`. Il prestito ha in coda la chiave del suo cliente. Un ordine il cui cliente o prodotto non esiste più nei TSV si scarta.

Scelte del blocco 3:

- **Gazzetta** (`core/gazette.c`, testi in `gazzetta.tsv`):
  - non si salva: ogni numero è calcolato dai semi della data e dallo stato della partita. Esce alle 6, e prima vale quello del giorno prima;
  - tendenze: le 3 risorse che la fattoria sa fare con il cambio più forte fra il prezzo di oggi e quello di domani;
  - meteo di oggi, più 3 giorni con la Torre meteo posseduta;
  - voci su fiera, venditore ambulante (il giorno prima e il giorno stesso), asta (sabato e domenica, con l'anteprima dei lotti senza le offerte degli NPC) e cliente speciale (se arriva entro 3 giorni);
  - il prodotto del concorso, annunciato il lunedì;
  - un consiglio e una notizia buffa con il nome di un Pokémon della fattoria al posto di `{nome}`. I numeri vecchi sono nel Registro degli eventi (fase 8, blocco 1).
- **Asta** (`core/trade.c`):
  - 3 lotti diversi dal seme della settimana, fra Fossili, Perle, Cristalli e Polvere di stella a 3 stelle, una pietra, 2 Caramelle Rare e un uovo cromatico garantito (con la ROM, valore 6.000 ₽);
  - si offre la domenica fino alle 20 e si può solo rilanciare. I ₽ si tolgono subito;
  - il miglior NPC offre da 0,9 a 1,49 volte il valore e vince a parità;
  - alle 20 arrivano per posta il lotto vinto, oppure l'offerta restituita. Se un lotto sparisce dai TSV l'offerta torna indietro.
- **Venditore ambulante**:
  - 1 o 2 visite a settimana in giorni diversi, dalle 9 alle 16, per 4 ore;
  - vende 4–6 cose fra Cristalli, strumenti, consumabili e oggetti (pietre, Caramelle Rare, Filo Rosso…), con un limite di 1–5 (1–2 per gli oggetti), a ×3,6–×4,5 il prezzo base: sempre sopra il prezzo d'acquisto del mercato;
  - nel 25% delle visite c'è anche un uovo di una forma base qualsiasi (3.000–8.000 ₽), che arriva per posta;
  - le sementi rare e gli appunti delle ricette segrete arrivano con la fase 6.
- **Baratto**: 2–3 scambi al giorno, fissati alla prima occhiata del giorno. Si dà una risorsa che la fattoria sa fare e se ne riceve un'altra a 1 stella, per un valore fra il 75% e il 90% (prezzi base). Ogni scambio si fa una volta.
- **Concorsi**:
  - il lunedì esce un prodotto dei laboratori (cibo o materiale) e 3 rivali da 140 a 259 punti;
  - entro domenica alle 21 si consegnano le 5 unità migliori del magazzino. Punteggio: stelle × 20 + livello del luogo che lo produce × 10;
  - oro, argento o bronzo valgono 2.000, 1.000 o 500 ₽ × (1 + reputazione/5), 5, 3 o 2 punti reputazione e una medaglia. Il quarto posto riceve solo la lettera.
- **Posta**: nuove lettere per asta vinta, offerta restituita, uovo del venditore e concorso. Le uova si accolgono dalla lettera, se c'è un letto (cromatico per l'asta).
- **File**: nuove sezioni `AUCT`, `VEND`, `BART` e `CONT` (con le medaglie).

Scelte del blocco 4:

- **Paese che cresce** (`core/town.c`):
  - il livello non si salva: si calcola dalla reputazione e dalle opere finite, quindi non scende mai. Si salva solo l'ultimo livello annunciato, e per ogni livello nuovo arriva una lettera;
  - livello 2: coincide con la reputazione 2, la stessa che sblocca Ammonite e Mia. Falegname ed Emporio arrivano con le decorazioni (fase 6);
  - livello 3: ogni giorno 3 risorse vendibili, scelte dal seme della data, hanno la domanda +20% (arrotondata). La Gazzetta le annuncia;
  - livello 4: incasso della Biglietteria ×1,25 e una visita in più del venditore ambulante, in un giorno libero della settimana; le altre visite non cambiano;
  - livello 5: la prima domenica del mese la fiera è la grande fiera (valore ×8 invece di ×4, 10 punti reputazione). Il cliente speciale passa una seconda volta, 14 giorni prima o dopo la prima visita.
- **Opere del paese** (`opere.tsv`):
  - il sindaco le propone nell'ordine delle righe; ogni opera ha un effetto con il suo valore nel TSV (esplorazioni, molo, produzione, sole, attrattiva, salute) e i luoghi a cui si applica;
  - si dona dal magazzino a rate, partendo dalle unità con meno stelle, e solo quello che manca. Un punto reputazione ogni 2.000 ₽ di valore donato (prezzi base), con il resto conservato: un ordine dà sempre di più (almeno un punto ogni 1.716 ₽);
  - a opera finita arrivano la lettera del sindaco e il bonus. Il Ponte accorcia la durata delle esplorazioni ma non il bottino: le ore scelte restano nel viaggio. Il bonus del Faro si applica quando arriva il Molo (fase 6);
  - nel file le opere e le donazioni si salvano per chiave: le donazioni a un'opera o a una richiesta sparita dai TSV tornano in magazzino a 1 stella.
- **Fattoria didattica**:
  - con la Biglietteria, a ogni ora piena dalle 10 alle 19 si somma l'attrattiva dei Pokémon al lavoro nei campi e nei laboratori, fino al tetto del livello (da 30 a 150). Alle 20 si incassano i punti × ₽ per punto (da 8 a 16) / 10;
  - punti per fascia dell'Agenzia (BST della ROM; senza ROM tutti comuni): 1, 2, 4, 8; leggendario 15; cromatico ×3; +20 con la Piazza;
  - i +2 per festa arrivano con le feste stagionali e i punti delle decorazioni con la fase 6.
- **Gazzetta**: livello del paese, grande fiera, risorse del mercato coperto, opera in corso con la percentuale, ultimo incasso della Biglietteria e voce sulla seconda visita del cliente speciale.
- **File**: nuova sezione `TOWN`; nuove lettere per il livello del paese e le opere finite.

La fase 6 è divisa in 4 blocchi:
1. acquisto dei luoghi, potenziamenti con i materiali, risorse rare, consumabili, Serra;
2. servizi: Silo, Bancarella, Torre meteo, Terme, Museo, Palestra, Scuola, Molo (con il bonus del Faro);
3. ricette segrete (prova, appunti, cuori, venditore), coda dei laboratori, Falegname e decorazioni;
4. imprevisti: selvatici e guardie, Bestiario, guasti, sorprese, riepilogo "Mentre eri via".

Scelte del blocco 1:

- **Acquisti** (`core/build.c`): un luogo costa il prezzo di `luoghi.tsv` (nessun limite di reputazione) e dà 1 punto reputazione.
- **Potenziamenti**:
  - costano ×0,6, ×1,2, ×2,5 e ×5 il prezzo del luogo per i livelli 2–5. Per Orto e Dormitorio, che sono gratis, il prezzo di riferimento è 400 ₽;
  - dal livello 3 servono anche materiali (`potenziamenti.tsv`, per campi, laboratori e servizi): Legna, Lingotti, Stoffa, Vetro, Attrezzi e Ossidiana, presi dal magazzino partendo dalle stelle più basse;
  - ogni livello dà (livello − 1) punti reputazione: un luogo portato al 5 ne dà 11 con l'acquisto.
- **Risorse rare** (`rare.tsv`):
  - nei campi di livello 4 ogni unità prodotta ha il 2% di probabilità di portarsi dietro un'unità rara, il 4% al livello 5. La rara ha le stelle di quell'unità;
  - le rare sono risorse e oggetti già esistenti, con un peso: per esempio Perle e Pietraidrica al Lago, Ossidiana e Pietrafocaia al Cratere, Cristalli e Caramelle Rare al Ghiacciaio;
  - moltiplicatori: Fortunato ×1,5 e strumenti (Canna ×2 al Lago, Ball ×1,1), con la media dei lavoratori pesata sulla resa come per le stelle; Esca ×3, Semi rari ×2, aura di Lugia ×2;
  - il tiro è deterministico, dal minuto, dal luogo e dall'indice dell'unità.
- **Consumabili**:
  - si usano su un luogo comprato e l'effetto si allunga se si usano di nuovo: Concime (campi all'aperto ×1,5, 24 ore), Batteria (laboratori ×2, 6 ore), Esca (Lago, rare ×3, 12 ore), Semi rari (Orto e Prato fiorito, rare ×2, 24 ore);
  - Repellente (48 ore, solo nei campi dal blocco 4) e Kit di riparazione (72 ore): i loro effetti sono arrivati con gli imprevisti del blocco 4;
  - i Semi rari sono una risorsa nuova, senza ricetta: li vende il venditore ambulante (e il mercato a ×3,5).
- **Serra**:
  - si sceglie una risorsa grezza di un campo comprato, sbloccata dal livello di quel campo, e la si può cambiare;
  - rende a metà velocità, senza stagioni né meteo e senza risorse rare;
  - per statistica, tipi favoriti, talenti, mosse e strumenti conta il campo copiato.
- **File**: nuova sezione `PLFX` con i tempi dei consumabili per luogo, salvati per chiave.

Scelte del blocco 2:

- **Silo**: +25% di capienza per livello solo ai depositi dei campi (al livello 5 +125%). I laboratori non cambiano.
- **Torre meteo**: le previsioni nella Gazzetta coprono 1, 2 o 3 giorni ai livelli 1, 2 e 3–5.
- **Terme, Palestra e Scuola** (`core/services.c`) sono servizi con dei posti, come la Pensione:
  - le uova non ci vanno, e i prestiti vanno solo alle Terme;
  - Terme: posti come un luogo di lavoro; chi ci riposa recupera energia ×3. Il primo che ci riposa in un giorno paga 2 Carbone dal magazzino (gratis con l'aura di Heatran); senza Carbone riposa normalmente e il pagamento si riprova al minuto dopo;
  - Palestra: posti come un luogo di lavoro. Si guadagna EXP come lavorando in un luogo di livello pari a 3 × il livello della Palestra, senza fatica né riposo. Ogni posto mangia 1 cibo ogni 4 ore (il più economico in magazzino); senza cibo non ci si allena. Valgono anche i Pokémon della banca;
  - Scuola: una coppia di posti per livello, maestro e allievo, e per ogni coppia si sceglie il mestiere da insegnare. Con il maestro almeno al livello 6 in quel mestiere, l'allievo prende i punti ×3, fino ai punti del maestro. Nessuno dei due produce, e il maestro non perde né guadagna punti.
- **Bancarella**: un posto per livello, con una risorsa e una scorta da non vendere. A ogni ora piena dalle 8 alle 19 vende la domanda rimasta divisa per le ore che mancano (prima le unità con meno stelle), al prezzo del giorno: non supera mai la domanda.
- **Museo**: accetta gli oggetti e le risorse grezze con prezzo base ≥ 40 (Perle, Ossidiana, Fossili, Polvere di stella, Cristalli, Calamite). La prima unità di una risorsa riempie una vetrina e dà 2 + prezzo/100 punti; il resto dà un punto ogni 2.000 ₽ di valore, con il resto conservato. Le vetrine diventano collezioni del Diario nella fase 7.
- **Molo**:
  - spedizioni di 1, 2 o 3 giorni con fino a 40, 100 o 200 unità di una risorsa con certe stelle. Partono subito e al ritorno pagano ×2,5 il prezzo base per le stelle, fuori dalla domanda del mercato;
  - a settimana se ne fanno tante quanti i livelli del Molo, più una con il Faro, fino a 8 in viaggio insieme.
- **File**: nuova sezione `SERV` (Terme, Palestra, Scuola, Bancarella, vetrine, navi). `farm_capacity` ora chiede anche `farmdata`, per il Silo.

Scelte del blocco 3:

- **Ricette segrete** (`ricette_segrete.tsv`, `core/lab.c`):
  - 10 ricette con lo stesso formato di `ricette.tsv`, per 10 prodotti nuovi: Torta arcobaleno, Elisir del fattore, Gelato reale, Formaggio stagionato, Profumo di fiori, Arazzo, Vetrata colorata, Campana d'oro, e due Ball vere di Unbound (Peso Ball e Amico Ball, che si possono usare per spedire nella banca);
  - finché non è scoperta, una ricetta segreta non si sceglie, non va in coda e non conta per ordini, fiera e baratto;
  - **Prova**: si mettono in un laboratorio comprato fino a 4 ingredienti diversi, che si consumano sempre. Se sono gli ingredienti di una ricetta segreta di quel laboratorio, almeno nelle quantità giuste, la ricetta è scoperta. Altrimenti, se almeno uno è giusto, un indizio svela un ingrediente della ricetta che ne ha di più in comune (uno nuovo a ogni prova);
  - **appunti**: in esplorazione con probabilità di 0,5% per ora (2% in 4 ore, 12% in 24 ore); dal venditore ambulante nel 30% delle visite (2.500–4.000 ₽, uno per visita); con il terzo cuore di un cliente. Gli appunti scoprono una ricetta a caso fra quelle mancanti;
  - ogni scoperta arriva con una lettera, senza premi. Le ricette scoperte restano per sempre.
- **Coda dei laboratori**:
  - fino a 3 ricette dopo quella in corso. Finita una partita, la prima della coda diventa la ricetta del laboratorio e parte quando ci sono gli ingredienti; a coda vuota l'ultima si ripete come prima;
  - le ricette non più valide (livello, ricetta sparita) si saltano. La miglioria "una ricetta in coda in più" porta la coda a 4 (fase 7).
- **Falegname e decorazioni** (`decorazioni.tsv`, `core/decor.c`):
  - le decorazioni sono una categoria nuova di risorse, che il mercato non compra;
  - il Falegname apre con il Villaggio (paese di livello 2) e vende Staccionata, Aiuola, Panchina, Spaventapasseri e Statua di Pokémon; il Lampione si costruisce in Fucina, la Fontana in Vetreria;
  - una decorazione si mette accanto a un luogo comprato, in uno dei suoi posti (uno per livello del luogo), e si sposta o si toglie gratis: tolta, torna in magazzino. La mappa con il cursore arriva con l'interfaccia;
  - effetti: attrattiva da 1 a 10 punti per la fattoria didattica; chi lavora in un luogo con una decorazione si annoia un giorno più tardi; il Lampione toglie il −10% notturno ai tipi non notturni del luogo; lo Spaventapasseri dimezza i selvatici (blocco 4).
- **File**: nuove sezioni `SECR` (ricette scoperte e indizi), `LABQ` (code) e `DECO` (decorazioni messe; quelle senza luogo valido tornano in magazzino).

Scelte del blocco 4:

- **Quando** (`core/incident.c`): ogni mezza giornata (0–12 e 12–24) il seme del giorno decide se c'è un imprevisto, a che minuto e di che tipo. In `fattoria.ini`, sezione `[imprevisti]`: probabilità 40% (circa 0,8 imprevisti al giorno) e pesi 50 selvatici, 25 guasti, 25 sorprese. Si risolve al suo minuto con lo stato di quel momento; se non c'è un bersaglio adatto (nessun deposito con qualcosa, nessun laboratorio che può guastarsi) non succede niente.
- **Selvatici** (`selvatici.tsv`, 3 specie per campo, 36 in tutto, con peso e livelli):
  - entrano in un campo comprato con il deposito non vuoto; mai nella Serra, mai con il Repellente, che ora si usa solo nei campi;
  - lo Spaventapasseri accanto al campo li mette in fuga nel 50% dei casi;
  - la **guardia** sta in un posto apposito dei campi dal livello 2 (`FARM_GUARD_SLOT`), uno per campo, anche nei piani di turno. Non produce, non conta per aure e fattoria didattica e riposa come un Pokémon libero. Vince con il 50% + 5% per livello di differenza, fra il 10% e il 95%; il Coraggioso vale 10 livelli in più;
  - se la guardia vince, il selvatico aspetta 24 ore fra i regali, come quelli delle esplorazioni, e si tiene se c'è un letto. Ora i regali si accolgono anche senza ROM: dalla ROM vengono solo le mosse;
  - altrimenti mangia dal 10 al 25% del deposito (almeno un'unità), partendo dalle stelle più basse.
- **Guasti**: colpiscono un laboratorio comprato con una ricetta, con probabilità (5 − livello) / 4: certo al livello 1, mai al 5, mai con il Kit attivo. Il laboratorio guasto si ferma, ma la partita in corso resta. Si ripara con 1 Attrezzi (livelli 1–2) o 2 (livelli 3–4), oppure con un Kit di riparazione, che ripara subito e protegge per 72 ore.
- **Sorprese**:
  - una risorsa rara (pesi di `rare.tsv`) nel deposito di un campo che ne ha (45%);
  - un visitatore che lascia 200–2.000 ₽ (45%);
  - un uovo misterioso per posta (10%), di una forma base fino alla fascia dell'Agenzia sbloccata dalla reputazione. Serve la ROM: senza, o se la rara non è possibile, arriva il visitatore;
  - l'aura di Jirachi aggiunge una sorpresa garantita al giorno, fra le 8 e le 20, fuori dal limite delle 12 ore.
- **Bestiario**: ogni specie incontrata (imprevisti ed esplorazioni) con le volte vista, cacciata e tenuta. Una specie nuova dà 100 ₽ subito; a 10, 25 e 50 specie arriva una lettera con 2, 5 e 10 Caramelle Rare. La pagina del Diario arriva con la fase 7.
- **Riepilogo "Mentre eri via…"** (`core/summary.c`): righe pronte dal `sim_report` con il tempo passato, la produzione (le 3 risorse principali), i laboratori, i Pokémon, i viaggi, l'economia e un registro dei primi 24 imprevisti. Si mostra dopo almeno 30 minuti di assenza, o se c'è stato un imprevisto. Lo disegna l'interfaccia della fase 8.
- **Rimandati**: "Guasti −30%" e "Selvatici −20%" con le migliorie, "Anno difficile" con la Rifondazione (fatti nella fase 7, blocco 3); Spegni l'incendio con i minigiochi (fase 8).
- **File**: nuova sezione `INCD`, con i laboratori guasti (per chiave) e il Bestiario.

## Scelte della fase 7

La fase 7 è divisa in 4 blocchi:
1. Diario e statistiche: statistiche dei 30 giorni e totali di sempre, diario degli obiettivi, registro dei mestieri, Pokémon del mese, collezioni (leggendari, vetrine del Museo, Bestiario);
2. guida a missioni del vecchio fattore, incarichi del giorno, feste stagionali;
3. albero delle migliorie, Rifondazione con sfide e Semi d'oro;
4. Storia della fattoria a capitoli, compleanno dal profilo del 3DS, titoli del fattore, Almanacco.

Scelte del blocco 1:

- **Statistiche** (`core/stats.c`):
  - un anello di 30 giorni con la produzione per risorsa, i ₽ per fonte (mercato, ordini e premi dei clienti, Molo, Bancarella, concorsi, Biglietteria, altro), le Monete comprate e vendute e i minuti di lavoro per luogo. Un giorno senza niente da contare non ha una voce e vale zero;
  - i totali di sempre: produzione, ₽ per fonte, Monete, minuti di lavoro, unità a 3 stelle, partite, schiuse, fossili, viaggi, soccorsi, selvatici cacciati, livelli. Restano anche dopo la Rifondazione;
  - il giorno è quello del minuto simulato, o di `last_seen` per le azioni del fattore. Le vendite della Bancarella passano dal mercato e poi si spostano alla loro fonte.
- **Registro dei mestieri**: una voce per specie che ha lavorato (fino a 512), con i minuti di lavoro, il miglior livello di mestiere raggiunto e il suo luogo, e le targhe del Pokémon del mese.
- **Pokémon del mese**:
  - ogni Pokémon al lavoro accumula il valore, ai prezzi base, della sua parte della produzione: nei campi la sua resa per il prezzo della risorsa, nei laboratori le sue ore di lavoro per il valore di un'ora della ricetta;
  - il primo del mese a mezzanotte vince il valore più alto. Riceve una targa (PID e ID allenatore, quindi resta anche se il Pokémon torna in banca) e +1 livello di mestiere nel luogo dove ha più punti, e arriva una lettera senza premio. Poi tutti ripartono da zero.
- **Diario degli obiettivi** (`obiettivi.tsv`, `core/diary.c`):
  - 36 obiettivi di 18 tipi: produzione di una risorsa, unità a 3 stelle, partite, ordini, schiuse, livello di un luogo (o di uno qualsiasi), luoghi comprati, reputazione, ₽ guadagnati, leggendari, un cromatico, Bestiario, vetrine, registro, viaggi, ricette segrete, ori ai concorsi e targhe;
  - si controllano a ogni ora piena della simulazione; l'interfaccia chiama `diary_check` anche dopo le azioni del fattore. La reputazione arriva subito, ₽ e risorse con una lettera. Un obiettivo completato resta tale per sempre.
- **Collezioni**: conteggi pronti per le pagine del Diario. Leggendari: una voce per nome, sul totale di `leggendari.tsv`. Vetrine del Museo: sul totale delle risorse accettate. Poi Bestiario, registro, targhe e obiettivi.
- **Nei test** imprevisti e obiettivi sono spenti, tranne che nei loro test, perché cambiano ₽ e reputazione.
- **Memoria**: la struttura della partita ora pesa circa 50 KB. Con l'interfaccia (fase 8) va tenuta in memoria statica o nell'heap, non sullo stack del 3DS.
- **File**: nuove sezioni `STAT` (anello e totali, per chiave) e `REGI` (registro, targhe e obiettivi completati, per chiave); il valore del mese si aggiunge in coda al record dei Pokémon.

Scelte del blocco 2:

- **Guida a missioni** (`guida.tsv`, `core/guide.c`):
  - 10 compiti in ordine, uno alla volta: metti un Pokémon nell'Orto, raccogli, vendi, nutri, compra il Pascolo, compra la Cucina e prepara un Succo, completa un ordine, assumi all'Agenzia, porta un Pokémon dalla banca, porta l'Orto al livello 2. Danno da 100 a 1.000 ₽;
  - si controlla lo stato della partita (luoghi, livelli, ordini, produzione, ₽ del mercato) oppure un evento segnato dall'azione: raccolta, cibo, assunzione, arrivo dalla banca. Un'azione fatta prima vale quando si arriva al suo compito;
  - si controlla a ogni ora piena della simulazione; l'interfaccia chiama `guide_check` dopo le azioni. Si può saltare;
  - finché non è finita o saltata, gli ordini normali sono facili: un prodotto, metà valore, senza stelle.
- **Incarichi del giorno**:
  - 3 incarichi di tipo diverso fra cinque: produci una risorsa che la fattoria sa fare (20–40 grezze o 2–5 prodotti), vendi 10–30 unità, raccogli da un campo comprato, dai 1–3 cibi, completa un ordine;
  - `tasks_refresh` li prepara all'apertura dell'app, mai la simulazione: un giorno senza apertura non ha incarichi e non si recupera. Contano le azioni e la produzione simulata del giorno degli incarichi, compresa la Bancarella;
  - ogni incarico paga subito 150–250 ₽ + 50 per livello di reputazione; tutti e 3 danno 500 ₽ + 100 per livello e un consumabile (Concime, Batteria, Esca, Semi rari, Repellente o Kit).
- **Feste stagionali** (`core/festival.c`), alle date della tabella:
  - Festa dei fiori: Fiori e Nettare ×1,5; metà degli ordini chiede Tinture e Sciarpe colorate, se si sanno fare;
  - Sagra del raccolto: tutti i lavoratori di Orto e Frutteto ×1,5; cibo ×1,3 al mercato;
  - Notte delle lanterne: Grotta sempre "di notte"; Lanterne con domanda ×3 e prezzo ×1,3; il 24 ottobre alle 9 arriva la Viaggiatrice, oltre a quella del mese, se lo spazio del leggendario è libero;
  - Mercatino della neve: Gelato e Sciarpe ×1,5 al mercato; gli ordini normali che arrivano danno reputazione doppia;
  - durante ogni festa la fattoria didattica conta +2 punti per Pokémon al lavoro, prima del tetto.
- **Obiettivi e ricordi**: un obiettivo per festa (`festa` in `obiettivi.tsv`). Contano i prodotti della festa fatti durante la festa: 200 Fiori o Nettare, 300 grezze di Orto e Frutteto, 5 Lanterne, 10 fra Gelati e Sciarpe. Il premio è 3.000 ₽ e una decorazione ricordo (`ric_fiori`, `ric_raccolto`, `ric_lanterne`, `ric_neve`, 4 punti di attrattiva) che non si compra.
- **Nei test** anche la guida è spenta, tranne che nel suo test, perché rende facili gli ordini.
- **File**: nuova sezione `GUID` (guida e incarichi, per chiave); in `STAT` i contatori delle feste.

Scelte del blocco 3:

- **Albero delle migliorie** (`migliorie.tsv`, `core/legacy.c`):
  - 15 migliorie, 5 per ramo, da comprare in ordine nel ramo. Costano 5.000, 12.000, 25.000, 50.000 e 100.000 ₽, più 2 materiali del ramo;
  - l'effetto è legato alla chiave, mentre prezzi e materiali stanno nel TSV. Nel file si salvano come bit dell'effetto, fissati nel codice;
  - valori scelti:

    | Ramo | Effetti |
    |---|---|
    | Campi | depositi dei campi +10% · risorse rare ×1,25 · fatica −10% · un selvatico su 5 non arriva · un posto in più in ogni campo, Serra compresa |
    | Laboratori | ogni unità di ingrediente ha il 10% di essere risparmiata (almeno una resta) · un guasto su 3 evitato · +5 punti di probabilità delle 2 stelle · lavorazioni +10% · una ricetta in coda in più (4) |
    | Commercio | un ordine normale aperto in più (4) · domanda del mercato +20% (anche per la Bancarella) · una spedizione del Molo in più a settimana · un'offerta dell'Agenzia in più · un posto della Bancarella in più |

  - i posti degli ordini normali sono diventati 4: un file vecchio con 3 posti si legge spostando fiera, cuore e leggendario in coda.
- **Rifondazione**:
  - condizioni: reputazione 10 e tutti i 13 campi, Serra compresa, al livello 5;
  - i Pokémon della banca vanno rimandati prima, uno per uno con lo scambio normale: con uno di loro in fattoria non si parte. I prestiti tornano dal proprietario;
  - si tengono fino a 6 Pokémon interni, anche uova, ma non quelli in viaggio. Arrivano a riposo e con l'energia piena;
  - si ricomincia con 3 lavoratori iniziali nuovi: stessa natura, PID e id diversi da quelli delle partite prima, così mestieri e coppie non si confondono;
  - restano anche clienti e cuori, posta, opere del paese, ricette segrete, Museo (le vetrine; il luogo va ricomprato), Bestiario, targhe, medaglie, mestieri e coppie, guida e incarichi, il registro dei cambi con le Monete;
  - si perdono anche decorazioni, ordini, contratti, asta, viaggi, pensione, piani di turno, Bancarella e spedizioni in corso.
- **Semi d'oro**:
  - uno per rifondazione, fino a 5, più quelli delle sfide, fino a 10 in tutto;
  - ogni Seme dà +10% alla resa di ogni lavoratore, sia nei campi sia nei laboratori.
- **Sfide**, scelte alla rifondazione:
  - Senza Agenzia: niente offerte e niente assunzioni;
  - Solo banca: niente Pokémon interni nuovi (Agenzia, uova, fossili, regali, prestiti, leggendari della posta). Si tengono al massimo 3 Pokémon, che prendono il posto dei lavoratori iniziali;
  - Mercato a metà: mercato, Bancarella e Molo al 50%;
  - Anno difficile: la probabilità di imprevisto raddoppia (al massimo 100%) e la Torre meteo non dà previsioni;
  - Senza recupero: il tempo offline conta al massimo 1 giorno;
  - una sfida abbandonata smette di valere e non dà Semi. Le sfide ancora attive alla rifondazione successiva danno i loro Semi.
- **Amuleto cromatico**:
  - si prepara nel Laboratorio di ricerca al livello 5, in 48 ore, con 30 Cristalli, 20 Perle e 30 Polvere;
  - si può preparare solo dopo la prima Rifondazione e una volta sola. Non va in deposito: diventa un oggetto permanente;
  - triplica la probabilità di cromatico delle uova della pensione e delle offerte dell'Agenzia.
- **File**: nuova sezione `LGCY` (migliorie, rifondazioni, Semi, sfide, Amuleto).

Scelte del blocco 4:

- **Storia della fattoria** (`storia.tsv`, `core/story.c`):
  - i testi stanno in `romfs:/data/fattoria/storia_it.txt` e `storia_en.txt`, una sezione `[chiave]` per capitolo, accanto agli altri dati, non in `romfs:/lang`;
  - le condizioni sono quelle degli obiettivi, al massimo 2 per capitolo. Ci sono 2 tipi nuovi: `rifondazioni` e `speciale` (il cliente speciale è passato almeno una volta);
  - i capitoli si controllano a ogni ora piena, in ordine, e arrivano per posta con il premio;
  - le condizioni scelte:

    | Capitolo | Si sblocca con |
    |---|---|
    | 1 | subito |
    | 2 | 5 luoghi, cioè i 2 iniziali più 3 comprati |
    | 3 | reputazione 3 |
    | 4 | il primo passaggio del cliente speciale |
    | 5 | reputazione 6 e 3 leggendari |
    | 6 | reputazione 10 |

  - i premi:

    | Capitolo | Premio |
    |---|---|
    | 1 | 500 ₽ |
    | 2 | 2.000 ₽ e 5 Concime |
    | 3 | 3.000 ₽, una ricetta segreta e il Frutteto a metà prezzo alla prima compera |
    | 4 | 5.000 ₽ e 3 Caramelle Rare |
    | 5 | 10.000 ₽ e una ricetta segreta |
    | 6 | 30.000 ₽ e un leggendario garantito |

  - il leggendario del finale si sceglie come quelli del cliente speciale, preferendo uno che manca. Entra subito nella collezione e si ritira dalla lettera;
  - la storia, lo sconto non ancora usato, i titoli e l'Almanacco restano dopo la Rifondazione.
- **Profilo del 3DS e compleanno**:
  - l'interfaccia legge nome e compleanno con CFGU e li passa a `story_set_profile`, che accetta anche "nessun compleanno";
  - il nome si taglia a 31 byte senza spezzare i caratteri;
  - chi è nato il 29 febbraio festeggia il 28 negli anni non bisestili;
  - a mezzanotte del compleanno arriva un regalo per posta, una volta l'anno: 1.000 ₽ più un uovo della fascia dell'Agenzia sbloccata. Senza la ROM, al posto dell'uovo arrivano 10 Perle;
  - le mosse speciali dell'uovo restano per dopo;
  - alle 9 arriva il cliente speciale garantito, anche senza la reputazione richiesta, se il suo posto è libero. Non conta come visita del mese;
  - la Gazzetta di quel giorno ha `birthday`, che segnala la pagina speciale.
- **Titoli del fattore** (`titoli.tsv`):
  - 15 titoli con le condizioni degli obiettivi, controllati a ogni ora piena;
  - se ne mostra uno solo, fra quelli sbloccati. La Gazzetta lo riporta in `title`;
  - "Pescatore paziente" arriva con i minigiochi della fase 8.
- **Almanacco**:
  - le voci sono risorse (senza i Pokémon dei fossili), ricette, luoghi, tratti, aure, selvatici e clienti;
  - una risorsa si scopre quando viene prodotta o compare in magazzino o in un deposito. Una ricetta quando un laboratorio comincia una partita;
  - un luogo quando lo si possiede, un tratto quando lo mostra un Pokémon della fattoria, un'aura quando è attiva;
  - un selvatico quando è nel Bestiario, un cliente quando ha lasciato un ordine o ha dei punti di affinità;
  - `almanac_made_by` e `almanac_used_by` danno i collegamenti fra risorse e ricette.
- **File**: nuove sezioni `STRY` (capitoli, sconto, nome, compleanno, titoli) e `ALMA` (voci scoperte, per chiave). Ci sono anche le lettere `MAIL_STORY` e `MAIL_BIRTHDAY`.

## Scelte della fase 8

La fase 8 è divisa in cinque blocchi:

1. **Comodità nel nucleo** (su PC, con i test): assegnazione automatica con lucchetti e anteprima, Fine giornata, filtri e ordinamenti dei Pokémon, magazzino ordinato con le risorse ferme, modalità vacanza, registro degli eventi, premi dei minigiochi, notifiche precalcolate.
2. **Base dell'app sul 3DS**: caricamento, ciclo della simulazione e salvataggi, file di lingua it/en, stile legno e carta, mappa con cursore, menu a griglia, barra in alto, fumetti, badge e messaggi.
3. **Sezioni**: Fattoria con le pagine dei luoghi e l'assegnazione col pennino, Magazzino, Mercato, Ordini, Posta.
4. **Agenzia, Banca, Diario** (obiettivi, collezioni, Storia, Almanacco, statistiche), Gazzetta, opzioni, schede rapide, "Mentre eri via…".
5. **Minigiochi sulla console** (accelerometro, microfono, pennino), grafica in pixel art (`tools/grafica.py`), 3D leggero, notifiche `news`.

### Blocco 1: comodità nel nucleo

- **Registro degli eventi** (`core/events.c`):
  - un anello degli ultimi 300 eventi: raccolte, vendite, ordini consegnati, imprevisti, schiuse, lotti vinti all'asta, Gazzetta (alle 6), arrivi e partenze con la banca, minigiochi;
  - `events_recent` conta quelli degli ultimi 7 giorni;
  - resta dopo la Rifondazione.
- **Modalità vacanza** (`core/vacation.c`):
  - da 1 a 30 giorni, al massimo una ogni 30 giorni; comincia dall'ultimo minuto simulato;
  - durante la vacanza la simulazione non avanza;
  - al ritorno (alla data scelta, o prima con `vacation_end`) tutte le scadenze si spostano avanti della durata della vacanza: raffreddori, umore, prestiti, potenziamenti, consumabili, coppie, pensione, viaggi, regali, ordini, Palestra, Molo e settimana del contratto. Niente scade e niente si produce;
  - al ritorno tutti i Pokémon hanno l'energia piena.
- **Assegnazione automatica** (`core/autoassign.c`):
  - il valore di un campo è il prezzo della risorsa scelta; quello di un laboratorio è il guadagno della ricetta (prodotto meno ingredienti) all'ora;
  - per ogni Pokémon libero si calcola la resa in ogni posto con la simulazione vera, poi si sceglie in modo goloso la coppia Pokémon-posto che vale di più;
  - restano fuori uova, Pokémon in viaggio, preferiti e posti chiusi col **lucchetto**;
  - `autoassign_plan` dà l'anteprima (spostamenti e ₽ all'ora in più) senza cambiare la partita, `autoassign_apply` la applica.
- **Filtri e ordinamenti** (`core/lists.c`):
  - filtri per tipo, tratti, mestiere in un luogo, energia, noia, solo liberi, senza uova;
  - ordinamenti per resa prevista in un luogo, livello, mestiere, energia e umore, con i preferiti in cima se richiesto.
- **Magazzino ordinato**:
  - per valore di oggi, quantità, nome, andamento del prezzo e uso;
  - ogni risorsa dice quante unità servono a ordini aperti, contratto della settimana e opera del paese, e quante ne mancano;
  - una risorsa è **ferma** se nessun laboratorio la usa e nessuno la chiede.
- **Fine giornata** (`core/endday.c`):
  - i passi sono raccolta, code dei laboratori, eccedenze e cibo. Le code vengono prima delle vendite, così non si vendono gli ingredienti già promessi;
  - le code si riempiono con la ricetta scelta in ogni laboratorio, finché bastano gli ingredienti, contando anche gli altri laboratori;
  - si vende solo ciò che supera la soglia scelta, più quello che serve a ordini, contratto, opera e laboratori; prima le unità con meno stelle;
  - il cibo è quello del sapore preferito più economico; se manca, un cibo neutro;
  - l'anteprima fa tutto su una copia (`farm_clone`) e dà lo stesso riepilogo del giorno vero;
  - passi accesi e soglie restano dopo la Rifondazione.
- **Minigiochi** (`core/minigame.c`): qui c'è solo la regola del premio, con un punteggio da 0 a 1. Ognuno si gioca una volta al giorno:
  - Scuoti l'albero (Frutteto): il 20% delle Ghicocche prodotte ieri, e della Frutta dal livello 3;
  - Mungitura (Pascolo): 10 Latte e +2 amicizia ai Pokémon del Pascolo;
  - Tosatura (Pascolo dal livello 3): 8 Lana;
  - Pesca (Lago): 10 Alghe, più una Perla con almeno 0,8;
  - Soffia sul mulino (Eolico): il 15% dell'Energia prodotta ieri;
  - Spegni l'incendio: con almeno 0,5 ripara gratis un laboratorio guasto.
- **Notifiche precalcolate** (`core/notify.c`):
  - per ogni campo con lavoratori, l'ora in cui il deposito si riempie nelle prossime 24 ore, simulando una copia della partita ora per ora;
  - il giorno del mese (alle 9) in cui può arrivare il cliente speciale, o quello del mese dopo se è già passato;
  - l'interfaccia del blocco 5 le programma con `news`.
- **File**: nuove sezioni `CMFT` (lucchetti per chiave del luogo, passi e soglie di Fine giornata per chiave della risorsa), `VACA`, `EVLG` (eventi con luoghi e risorse per chiave) e `MINI` (giorno dell'ultima partita di ogni minigioco).

### Blocchi 2 e 3: base dell'app e sezioni

Il prototipo della fase 1 lascia il posto all'app vera. `probe.c` resta per il profilo del 3DS e tornerà con accelerometro, microfono e notifiche nel blocco 5.

- **Avvio** (`main.c`):
  - si leggono i dati dalla romfs e, se c'è, la ROM di Unbound accanto a un salvataggio (sprite e pensione);
  - poi la partita da `fattoria.pkf`, oppure se ne crea una nuova con nome e compleanno del profilo del 3DS;
  - un file danneggiato o di una versione più nuova mostra l'errore e non viene mai scritto.
- **Ciclo**:
  - a ogni fotogramma la simulazione arriva all'ora del 3DS;
  - dopo un'assenza di più di 30 minuti compare "Calcolo il raccolto…" e poi un messaggio con il tempo passato. Il riepilogo completo "Mentre eri via…" è arrivato nel blocco 4;
  - i messaggi a comparsa annunciano ordini nuovi, schiuse, imprevisti, livelli e depositi pieni.
- **Salvataggi**: 1,5 secondi dopo ogni azione, subito dopo acquisti, consegne e premi, ogni minuto mentre la fattoria lavora, all'uscita (START) e quando l'app viene sospesa o il 3DS va in standby.
- **Lingue** (`lang.c`):
  - i testi stanno in `romfs:/lang/it.txt` e `en.txt`, nel formato `chiave = testo`;
  - la lingua è l'italiano se il 3DS è in italiano, altrimenti l'inglese;
  - una chiave che manca si cerca in italiano e poi si mostra così com'è;
  - anche i nomi dei tratti sono tradotti.
- **Stile** (`ui.c`): legno e carta con la palette della pagina di presentazione. Il simbolo dei Pokédollari è disegnato a mano, perché non è nel font di sistema. Le icone delle risorse erano tasselli del colore della categoria con due lettere; dal blocco 5 sono in pixel art (il tassello resta per le risorse senza immagine).
- **Controlli comuni**: barra in alto con ₽, stagione, meteo e ora; linguette; liste con croce e pennino; badge; fumetti "!"; messaggi in coda sullo schermo superiore; finestre di conferma, dove "No" è la scelta predefinita, e menu di scelta.
- **Home** (`home.c`):
  - la mappa è fissa: campi, laboratori e servizi su una griglia di 5 colonne, in tre gruppi. Scorre seguendo il cursore e cambia luce fra alba, giorno, tramonto e notte;
  - ogni luogo mostra i lavoratori, il livello e il fumetto "!" (deposito pieno o laboratorio guasto). I terreni in vendita hanno un cartello;
  - in basso c'è un menu a griglia di 8 pulsanti (le 7 sezioni più la Posta), con i badge di Fattoria, Ordini e Posta;
  - Agenzia, Banca e Diario sono arrivati nel blocco 4.
- **Fattoria** (`place.c`):
  - c'è una miniatura toccabile della mappa con i pulsanti Fine giornata (con anteprima e conferma), passi della Fine giornata, Raccogli tutto e Assegna da solo (con la stima dei ₽ all'ora in più);
  - il dettaglio di un luogo ha tre pagine, che si cambiano con L/R o con le linguette:
    - **Posti**: la risorsa o la ricetta si cambia con la croce o con le frecce. Le caselle mostrano energia e resa all'ora; il posto di guardia è a parte;
    - **Deposito**: contenuto, capienza, tempo che manca a riempirlo e Raccogli;
    - **Potenzia**: costo, materiali posseduti e richiesti;
  - per un terreno non ancora tuo c'è la pagina d'acquisto, con lo sconto della Storia se c'è;
  - toccando un posto libero si apre la lista dei Pokémon. È ordinata per resa in quel posto, con i preferiti in cima, e con Y si cambia ordine (livello, mestiere, energia, umore). Sullo schermo superiore c'è la scheda del Pokémon;
  - un posto occupato apre il menu Cambia, Togli e Lucchetto. Il trascinamento col pennino resta per dopo.
- **Magazzino** (`scr_store.c`):
  - griglia di icone da 24 px con la quantità e i filtri Tutto, Grezze, Prodotti, Cibo, Strumenti e Altro;
  - 5 ordinamenti; un pallino rosso segna le risorse che mancano agli ordini, uno grigio quelle ferme;
  - A apre le azioni: vendi 1, 10 o tutto (con il ricavo di oggi), dai il cibo al Pokémon più stanco, usa un consumabile su un luogo;
  - la scheda in alto mostra quantità per stelle, prezzo di oggi e base, valore, a cosa serve, dove si fa e per quali ricette.
- **Mercato** (`scr_market.c`):
  - linguette Vendi e Compra. Nella vendita compaiono prima le risorse che possiedi, con il prezzo di oggi, la freccia rispetto al prezzo base, la domanda rimasta e l'offerta del giorno;
  - in alto c'è il grafico dei 7 giorni, ricalcolato dal seme della data.
- **Ordini** (`scr_orders.c`):
  - ordini aperti e contratto, con le quantità possedute e richieste, le stelle, la ricompensa e la scadenza; il bordo verde segna quelli pronti;
  - A consegna subito. Il contratto si accetta con una conferma che spiega cosa succede se si salta una settimana;
  - in alto ci sono il cliente con i suoi cuori, i prodotti, la ricompensa e l'eventuale leggendario in premio.
- **Posta** (`scr_mail.c`):
  - lettere dalla più recente; A le legge e ritira il premio, X le butta con una conferma, solo se non hanno premi;
  - i capitoli della Storia mostrano il loro testo, le altre lettere una frase per tipo.
- **Nucleo**:
  - `farm_choice_ok` controlla una scelta senza cambiare la partita, e `farm_set_choice` la usa;
  - `monlist_rate_in` dà la resa prevista di un Pokémon in un luogo, la stessa usata per ordinare le liste.
- **Da verificare sulla console**: il tempo di recupero di 7 giorni di assenza, la velocità delle liste con molti Pokémon e la leggibilità dei testi più piccoli.

### Blocco 4: Agenzia, Banca, Diario, Gazzetta e opzioni

- **Agenzia** (`scr_agency.c`), tre linguette:
  - **Offerte**: le offerte del giorno con fascia, BST, prezzo e cromatico; A assume con una conferma. Senza la ROM le offerte sono spente, perché i BST si leggono dalla ROM all'avvio (somma delle statistiche base di ogni specie) e servono per le fasce;
  - **Squadra**: tutti i Pokémon con luogo e provenienza; A apre il menu Preferito, A riposo e Congeda (con conferma), Y cambia il preferito al volo. In alto ci sono la scheda del Pokémon e i letti occupati;
  - **Prestito**: l'offerta di oggi con mestiere, durata e costo, da accettare con una conferma.
- **Banca** (`scr_bank.c`):
  - all'ingresso la partita si salva e `banca.pkb` si legge in memoria; uscendo dalla schermata la banca si chiude. I journal della Pokébanca bloccano gli scambi finché non si apre la Pokébanca;
  - **Dalla banca**: griglia 6×5 del box (L/R o le frecce cambiano box), scheda del Pokémon in alto, A lo porta in fattoria con una conferma. Le uova e i Pokémon di altri giochi restano nella banca;
  - **Verso la banca**: la lista dei Pokémon spedibili (niente uova, viaggi e prestiti). Quelli arrivati dalla banca tornano nella loro Ball; per quelli nati in fattoria si sceglie la Ball fra la Poké Ball gratuita e quelle del magazzino. Il posto è il primo libero a partire dal box aperto;
  - **Monete**: le Monete di gioco del 3DS, i due prezzi di `fattoria.ini` e un menu per comprarne o venderne 1 o 10, con le voci spente quando mancano ₽ o Monete o si supererebbe il massimo;
  - dopo `FBANK_ERR_CHANGED` la banca si rilegge da sola.
- **Avvio** (`main.c`):
  - prima di caricare la partita si completano gli scambi e i cambi rimasti a metà (`fbank_recover`, e `fx_recover` solo se c'è il suo journal);
  - un `fattoria.ini` in `sdmc:/3ds/pokefattoria/` sostituisce quello della romfs, con un avviso se ha valori scartati;
  - se l'allenatore non è ancora noto si legge dal primo salvataggio di Unbound trovato (solo in lettura).
- **Diario** (`scr_diary.c`), cinque linguette:
  - **Obiettivi**: avanzamento con barra, premio (₽, risorsa, reputazione) nella scheda in alto;
  - **Raccolte**: leggendari, vetrine del Museo, Bestiario, registro dei mestieri, targhe e obiettivi;
  - **Storia**: i capitoli sbloccati, con il testo in alto, e poi i titoli; A su un titolo sbloccato lo mostra accanto al nome (o lo toglie);
  - **Almanacco**: voci scoperte su quelle totali per ognuno dei 7 tipi;
  - **Numeri**: incassi di sempre per fonte, unità prodotte, ore di lavoro, lotti, schiuse, viaggi, livelli e Monete cambiate.
- **Gazzetta** (`extra.c`): il numero del giorno con meteo e previsioni, tendenze dei prezzi, fiera, venditore, asta con i lotti, voci sul cliente speciale, mercato coperto, lavori in paese, Biglietteria e concorso; sotto, la notizia e il consiglio del vecchio fattore.
- **Opzioni** (START, al posto dell'uscita diretta): lingua (come il 3DS, italiano o inglese, salvata in `opzioni.ini`), vacanza da 1 a 30 giorni con conferma (o il ritorno anticipato), passi della Fine giornata, Gazzetta, "Salva ed esci".
- **Schede rapide**: tenendo L+R compaiono quattro schede (Gazzetta, Fine giornata, Raccogli tutto, Opzioni), da toccare o con Y, A, X e SELECT. Nella home premere prima L o R da solo sposta anche la scelta del menu.
- **Mentre eri via**: all'avvio, o dopo più di 30 minuti di standby, se `summary_worth` lo ritiene utile si apre il riepilogo scorrevole al posto dei messaggi a comparsa; A o B tornano alla schermata di prima.
- **Da verificare sulla console**: accesso alle Monete di gioco (archivio dei dati extra condivisi), scambi veri con una `banca.pkb` della Pokébanca, lunghezza dei testi della Storia sullo schermo superiore.

### Blocco 5: minigiochi, pixel art, 3D leggero e notifiche

- **Pixel art** (`tools/grafica.py`, serve solo Pillow):
  - tutto è disegnato nello script come modelli ASCII con lettere al posto dei colori; ogni modello si colora con una palette (principale, ombra, luce, contorno e due accenti), così lo stesso disegno serve a più risorse;
  - 91 icone delle risorse (modelli da 12×12 ingranditi a 24×24), 35 luoghi della mappa (16×16 → 32×32) e 5 icone del meteo (12×12);
  - lo script scrive `gfx/art/*.png`, l'atlante `gfx/art.t3s` e `source/art_map.h`, che lega le chiavi di `risorse.tsv` e `luoghi.tsv` alle immagini. Una risorsa nuova senza disegno prende quello della sua categoria, con un avviso;
  - `pixart.c` carica l'atlante con il filtro "nearest", per pixel netti anche ingranditi. `ui_res_icon` usa l'icona (il tassello con due lettere resta come riserva), la barra in alto mostra l'icona del meteo e la mappa i luoghi, con una barretta del deposito e il fumo sugli edifici guasti;
  - l'atlante dell'interfaccia è diventato `gfx/uisheet.t3s`: il vecchio `ui.t3s` generava un `ui.h` con lo stesso nome di `source/ui.h`.
- **3D leggero**: solo sulla mappa (home e Fattoria) e con il cursore del 3D alzato. Lo schermo superiore si disegna due volte e luoghi, lavoratori, livelli e fumetti si spostano in senso opposto per i due occhi (fino a 3 px, i fumetti di più). Terreno, nomi, intestazione e menu restano piatti; con una finestra aperta il 3D si spegne.
- **Minigiochi** (`scr_minigame.c`): si aprono con Y nel dettaglio del luogo o con il pulsante accanto a Raccogli (il Pascolo ha un menu con Mungitura e Tosatura; un laboratorio guasto offre Spegni l'incendio). Prima del gioco si vede il premio col punteggio pieno; B durante il gioco esce senza premio e senza consumare la partita del giorno.
  - **Scuoti l'albero** (8 s): accelerometro; senza, tocchi sull'albero. Le Ghicocche cadono man mano;
  - **Mungitura** (12 s): tirate verso il basso col pennino (o A); quelle a meno di 0,45 s dalla precedente tolgono mezzo punto; 10 buone = punteggio pieno;
  - **Tosatura** (12 s): 24 ciuffi su un'ellisse da toccare col pennino;
  - **Pesca**: tre lanci; dopo il lancio il pesce abbocca fra 1,5 e 4 s e c'è 0,8 s per tirare. Tirare troppo presto vale zero;
  - **Soffia sul mulino** (10 s): microfono (o A tenuto); 6 s di soffio = punteggio pieno, le pale girano più veloci mentre si soffia;
  - **Spegni l'incendio** (8 s): soffiando la fiamma cala, se no ricresce piano. Con almeno 0,5 il laboratorio si ripara.
  - Microfono e accelerometro si accendono solo durante il gioco e si spengono uscendo dalla schermata o dall'app; del microfono si legge solo il volume.
- **Notifiche**: alla chiusura l'app scrive una sola notifica del menu HOME con i depositi che si riempiranno nelle prossime 24 ore (al massimo 5) e il prossimo giorno possibile del cliente speciale, da `notify_plan`. Se è uguale all'ultima inviata non si ripete (l'impronta sta in `opzioni.ini`). Si spengono dalle opzioni.
- **Da verificare sulla console**: taratura di accelerometro e microfono (soglie e punteggi), comfort del 3D, leggibilità delle icone a 16 px, notifica da `.3dsx` e da `.cia`.

## Scelte della fase 9

La fase 9 è divisa in quattro blocchi:

1. **Simulatore con un giocatore automatico** (`tests/farmsim.c`): partite intere con il nucleo vero, tre profili di giocatore, una riga per giorno e un riepilogo alle tappe.
2. **Visualizzatore** (`tools/fattoria_viewer.py`): pagina HTML da una copia di `fattoria.pkf` o dalle righe del simulatore, con statistiche, magazzino, Pokémon, collezioni, registro degli eventi e storico di ₽ e Monete.
3. **Ritocchi dei valori** (TSV, `fattoria.ini`, costanti del nucleo) guidati dal simulatore, con le tabelle prima e dopo.
4. **Guardie del bilanciamento**: un test che fa girare il simulatore e controlla che le curve restino negli intervalli scelti, più il resoconto finale.

### Blocco 1: simulatore con un giocatore automatico

- **Uso**: da `project/tests/`, `make farmsim && ./farmsim -p normale -d 365`. Opzioni: `-p calmo|normale|assiduo` (1, 3 o 6 visite al giorno), `-d` giorni, `-s` primo giorno, `-o` file CSV, `-f` partita finale da salvare, `-q` solo il riepilogo. Con `FARMTEST_ROM` i BST dell'Agenzia vengono dalla ROM; `FARMSIM_DEBUG=1` stampa ogni Fine giornata.
- **Cosa fa il giocatore a ogni visita**:
  - ritira i premi della posta e ripara i guasti (compra gli Attrezzi che mancano);
  - raccoglie, consegna gli ordini possibili, accetta e consegna il contratto;
  - compra le migliorie, poi il luogo o il potenziamento più economico, tenendo sempre 300 ₽ da parte;
  - assume all'Agenzia se ha letti, posti liberi e almeno il doppio del prezzo;
  - sceglie risorse e ricette: prima i materiali che mancano ai prossimi potenziamenti (e i loro ingredienti), poi il guadagno migliore;
  - usa l'assegnazione automatica, poi manda un lavoratore nei luoghi che producono un materiale mancante e sono vuoti;
  - all'ultima visita imposta le soglie della Fine giornata (tiene i materiali dei potenziamenti e 15 unità degli ingredienti, vende il resto) e la fa.
- **Cosa non fa**: minigiochi, banca, donazioni alle opere, decorazioni, aste, baratto e Rifondazione. Il simulatore misura quindi una partita un po' sotto quella di chi gioca con attenzione.
- **Uscita**: una riga CSV per giorno (₽, incassi di ieri per fonte, Monete equivalenti, luoghi, somma dei livelli, Pokémon, lavoratori, reputazione, livello del paese, migliorie) e un riepilogo con le azioni fatte, il giorno in cui la media di 7 giorni arriva a 100 Monete e i materiali che bloccano i potenziamenti.
- **Lezioni dal giocatore automatico** (utili anche per la guida del gioco):
  - la Fine giornata vende solo le risorse con una soglia: senza soglie non si vende niente;
  - i materiali dei potenziamenti vanno tenuti, altrimenti la Fine giornata li vende;
  - con pochi letti l'assegnazione automatica riempie i campi e lascia vuoti Telaio e Fucina: senza stoffa e lingotti il Dormitorio non sale e i letti restano 10.
- **Prima misura** (365 giorni dal 1/3/2027, BST dalla ROM, incasso = media di 7 giorni):

  | Profilo | Giorno 30 | Giorno 90 | Giorno 180 | Giorno 365 | 100 Monete al giorno | Livello medio a 365 |
  |---|---|---|---|---|---|---|
  | calmo (1 visita) | 903 ₽ | 3.229 ₽ | 5.902 ₽ | 9.443 ₽ | giorno 233 | 4,2 |
  | normale (3 visite) | 1.917 ₽ | 2.739 ₽ | 8.341 ₽ | 10.880 ₽ | giorno 196 | 4,9 |
  | assiduo (6 visite) | 2.089 ₽ | 3.781 ₽ | 6.731 ₽ | 9.603 ₽ | giorno 245 | 4,4 |

- **Cose da guardare nel blocco 3**:
  - l'obiettivo di 10.000 ₽ al giorno si raggiunge, ma tardi (6–8 mesi) e restando appena sopra la soglia;
  - le visite contano poco: il profilo calmo guadagna quanto quello assiduo;
  - i primi 30 giorni sono lenti (meno di 2.000 ₽ al giorno) e ci sono giorni con incasso quasi zero;
  - i letti (al massimo 30) limitano tutto: a fine anno restano più di 100 posti di lavoro liberi;
  - gli Attrezzi mancano sempre (servono a riparazioni e potenziamenti);
  - a livelli massimi i ₽ si accumulano (oltre 500.000) senza nulla da comprare, a parte lo sportello di cambio;
  - gli incassi "altro" danno picchi isolati molto alti.

### Blocco 2: visualizzatore

- **Uso**: `python tools/fattoria_viewer.py fattoria.pkf [-c farmsim.csv] [-o pagina.html]`, oppure solo con il CSV del simulatore. Legge una **copia** del salvataggio (controlla firma, lunghezza e CRC, non scrive mai) e i nomi dai TSV di `project/romfs/data`.
- **Sezioni lette**: FARM, PLAC, STOR, MONS (solo i campi in testa al record, il resto si salta con la lunghezza), STAT, REGI, STRY, LGCY, TOWN, EVLG, TRNR. Le altre si saltano con la lunghezza della sezione: il visualizzatore regge le versioni future del formato.
- **Pagina** (un solo file HTML, senza rete, tema chiaro e scuro): riepilogo; incassi degli ultimi 30 giorni per fonte (barre impilate con il dettaglio al passaggio e la tabella dei giorni); statistiche di sempre; luoghi; magazzino per stelle; Pokémon con energia, lavoro e strumento; Diario, titoli, registro dei mestieri e Pokémon del mese; registro degli eventi. Con il CSV: mediana di 28 giorni in Monete con la soglia di 100, incassi per fonte e ₽ in cassa giorno per giorno, tabella delle tappe.
- Il visualizzatore ha mostrato subito il problema principale: a mezzanotte tutti i lavoratori avevano energia 0.

### Blocco 3: ritocchi guidati dal simulatore

- **Come si misura adesso**: `tests/farmsim_serie.sh` gioca **9 partite** (tre profili × tre date d'inizio: 1/3, 1/6 e 1/9/2027) di 365 giorni; `python3 farmsim_riepilogo.py sim` (da `project/tests/`) stampa le mediane. L'obiettivo si misura sulla **mediana di 28 giorni** dell'incasso, non più sulla media di 7: i premi una tantum degli obiettivi (526.300 ₽ in tutto, fino a 100.000 per "tutti i 34 luoghi") e i colpi di fortuna non la spostano. Una sola partita è troppo rumorosa: la stessa regola cambia il giorno delle 100 Monete anche di 100 giorni con un'altra data d'inizio.
- **Cosa ha trovato il simulatore** (con il visualizzatore):
  - **l'energia decide tutto**: un lavoratore consuma 96 punti al giorno e la Fine giornata dava un solo cibo a chi era sotto il 30%, quindi tutti lavoravano al 25%. Senza fatica le 100 Monete arrivano al giorno 36 invece che al 196 e l'incasso dell'anno raddoppia;
  - **l'assegnazione automatica bloccava la crescita**: guardava solo i ₽ all'ora, e Fucina e Telaio rendono poco. Chi usa solo l'assegnazione automatica restava per sempre a livello 2 con 10 letti (Stoffa e Lingotti non arrivavano mai);
  - il giocatore automatico teneva tutti i materiali di tutti i potenziamenti futuri, anche senza i ₽ per farli, e non vendeva niente (giorni a incasso zero all'inizio). Non è un difetto del gioco: ora tiene solo i materiali dei 3 potenziamenti più economici, come farebbe una persona;
  - la Fucina sceglieva sempre i Lingotti (la mancanza più grande) e non faceva mai gli Attrezzi: ora il giocatore automatico preferisce una ricetta che può partire subito.
- **Ritocchi del nucleo**:
  - **Fine giornata**: rifocilla sotto il 50% fino all'80% con al massimo 4 cibi (prima: un cibo sotto il 30%); se manca il cibo preferito e quello neutro va bene qualsiasi cibo non sgradito (`EOD_FEED_BELOW`, `EOD_FEED_UPTO`, `EOD_FEED_MAX` in `endday.h`);
  - **Magazzino**: nuovo comando **Dai a tutti gli stanchi** (`eod_feed`), per chi passa più volte al giorno;
  - **assegnazione automatica**: materiali mancanti e loro ingredienti ×3, laboratori senza ingredienti a 0 (`AUTOASSIGN_NEED_MULT` in `autoassign.c`).
- **Valori provati e lasciati com'erano**:
  - fatica a 2 o 3 punti all'ora: con 2 le 100 Monete arrivano già al giorno 30–45, con i luoghi a livello 1–2 (troppo presto per "partita avanzata"); 3 non cambia nulla rispetto al rumore. Resta **4 all'ora**: il cibo diventa un vero costo di gestione (circa 2 cibi al giorno per Pokémon);
  - premi della guida iniziale ×3: il primo mese non cambia in modo misurabile. Restano com'erano;
  - letti (30 al massimo) e posti liberi: con 28 lavoratori l'obiettivo si supera, i posti in più servono a scegliere dove lavorare. Restano com'erano;
  - ₽ che si accumulano a fine anno: sono la riserva per lo sportello di cambio (100 ₽ per Moneta), non un difetto.
- **Il giocatore automatico** ora: dà da mangiare a ogni visita, fa produrre alla Cucina il cibo più economico (scorta di 3 a lavoratore), tiene i materiali dei 3 potenziamenti più economici, manda fino a 3 lavoratori nei laboratori dei materiali che mancano molto e una volta alla settimana rivede tutte le assegnazioni. Per i confronti: `FARMSIM_NOFOOD=1`, `FARMSIM_NOSTAFF=1`, `FARMSIM_NORESHUFFLE=1`.
- **Misura dopo i ritocchi** (mediana di 9 partite, Monete al giorno come mediana di 28 giorni; fra parentesi il giorno più presto e più tardi fra le tre date):

  | Profilo | Giorno 30 | Giorno 90 | Giorno 180 | Giorno 365 | 100 Monete al giorno | Livello medio a 365 | Lavoratori | Energia media |
  |---|---|---|---|---|---|---|---|---|
  | calmo (1 visita) | 7 | 41 | 100 | 163 | giorno 167 (156–186) | 5,0 | 28 | 56 |
  | normale (3 visite) | 13 | 118 | 250 | 282 | giorno 83 (82–90) | 4,3 | 28 | 72 |
  | assiduo (6 visite) | 13 | 117 | 213 | 302 | giorno 87 (71–100) | 4,2 | 28 | 70 |

  Prima (blocco 1, media di 7 giorni, una sola partita): 100 Monete al giorno dal giorno 196–245 e 94–109 Monete a fine anno.
- **Controprove** (stesse 9 partite, profilo normale):

  | Variante | Giorno 90 | Giorno 365 | 100 Monete al giorno | Livello medio |
  |---|---|---|---|---|
  | tutto attivo | 118 | 282 | giorno 83 | 4,3 |
  | senza cibo | 30 | 116 | giorno 252 | 4,2 |
  | solo assegnazione automatica (nessuno spostamento a mano) | 32 | 128 | giorno 219 | 4,9 |
  | solo assegnazione automatica, versione prima del blocco 3 | 21 | 31 | mai | 2,0 |

- **Lettura**: chi gioca tre volte al giorno arriva a 100 Monete in circa 3 mesi, chi passa una volta la sera in 5–6 mesi; a un anno si sta fra 160 e 300 Monete al giorno, oltre il tetto di 300 Monete del 3DS solo per chi gioca molto. Il primo mese resta lento (5–15 Monete al giorno): è la fase in cui si comprano i primi luoghi. Le visite contano di più di prima (calmo 163, normale 282).
- **Cose da controllare sul 3DS**: il comando "Dai a tutti gli stanchi" e il riepilogo della Fine giornata con più cibi a testa.

### Blocco 4: guardie del bilanciamento

- **Uso**: da `project/tests/`, con `FARMTEST_ROM`, `make balance`. Gioca le 9 partite di `farmsim_serie.sh` (in parallelo, circa 25 secondi) e controlla le mediane con `farmsim_riepilogo.py --guardia farmguard.ini`; esce con errore se un valore è fuori.
- **Intervalli** (`tests/farmguard.ini`, si cambiano senza toccare il codice), per ogni profilo: giorno delle 100 Monete, Monete ai giorni 30, 90 e 365, livello medio, lavoratori ed energia media a un anno. Per esempio il profilo normale deve arrivare alle 100 Monete fra il giorno 60 e il 130 e stare fra 180 e 400 Monete a un anno. In più chi passa più spesso non deve arrivare alle 100 Monete più di 15 giorni dopo chi passa meno.
- **Prova che scatta**: senza cibo 11 valori fuori; con la fatica a 2 punti all'ora il profilo calmo arriva alle 100 Monete al giorno 96, sotto il minimo di 120.
- La guardia non è dentro `make all` né in `farmtest`, perché vuole la ROM: va lanciata dopo ogni ritocco di TSV, `fattoria.ini` o costanti dell'economia.

### Resoconto della fase 9

- **Strumenti**: simulatore con un giocatore automatico (`tests/farmsim.c`), serie di 9 partite (`tests/farmsim_serie.sh`), riepilogo e guardia (`tests/farmsim_riepilogo.py`, `tests/farmguard.ini`, `make balance`), visualizzatore su PC (`tools/fattoria_viewer.py`).
- **Ritocchi**: Fine giornata che rifocilla davvero (sotto il 50% fino all'80%), "Dai a tutti gli stanchi" nel Magazzino, assegnazione automatica che pensa ai materiali dei potenziamenti. Nessun prezzo dei TSV è cambiato: i problemi erano nelle regole, non nei numeri.
- **Obiettivo**: 100 Monete al giorno a partita avanzata, raggiunto in circa 3 mesi giocando tre volte al giorno e in 5–6 mesi con una visita la sera; a un anno fra 160 e 300 Monete al giorno. Lo sportello di cambio resta senza guadagno in andata e ritorno (100 ₽ per Moneta, 50 ₽ per rivenderla).
- **Limiti della misura**: il giocatore automatico non usa banca, minigiochi, opere, aste e Rifondazione, quindi una persona attenta va un po' più veloce. La calibrazione dei minigiochi, il 3D e i comandi nuovi vanno provati sul 3DS.

## Scelte della fase 10

- **Icona e banner** (`tools/meta_grafica.py`): pixel art fatta riusando i modelli dei luoghi di `tools/grafica.py`. Icona 48×48 con il fienile sotto il sole; banner 256×128 con mulino, fienile, silo, orto, frutteto e campo arato, e il titolo "Pokéfattoria" in un carattere 5×9 disegnato apposta, bianco con il contorno scuro.
- **Musica e suoni** (`tools/audio.py`, solo libreria standard): sintesi in stile chip da console portatile, con onde quadre per melodia e arpeggi, triangolo per il basso e rumore a registro per i piatti. Tutto in WAV PCM 16 bit mono a 22.050 Hz.
  - **Tema della fattoria**: 16 battute a 112 BPM in Do maggiore (Do, La minore, Fa, Sol e una seconda parte da Fa), 34 secondi in loop, circa 1,5 MB nella romfs.
  - **Suoni**: raccolta (arpeggio in su), vendita (moneta), ordine o contratto (fanfara), schiusa (scoppio e trillo), leggendario (salita e accordo con vibrato).
  - **Sigla del banner**: l'inizio del tema più veloce, chiuso sull'accordo di Do (2,3 secondi).
- **Riproduzione** (`source/audio.c`): `ndsp` con la musica sul canale 0 in loop e i suoni a turno sui canali 1–3, ognuno con il suo buffer. I WAV si leggono dalla romfs in memoria lineare all'avvio. Se `ndspInit` fallisce, cioè manca `dspfirm.cdc`, l'app resta muta e le opzioni lo dicono ("manca dspfirm.cdc").
- **Dove suonano**:
  - raccolta: X, il pulsante Raccogli, il deposito del luogo;
  - vendita: Magazzino e Fine giornata con vendite;
  - ordine: consegna di ordini e contratti, premi della posta;
  - schiusa: uova schiuse durante la simulazione;
  - leggendario: leggendario ritirato dalla posta.
- **Opzioni**: due voci nuove, Musica e Suoni, salvate in `opzioni.ini` (`musica=`, `suoni=`). Il menu delle opzioni arriva a 8 voci, il massimo di `ui_menu`.
- **README** del ramo: presentazione, installazione con il QR per FBI (`project/meta/qr-pokefattoria.png`, punta al `.cia` dell'ultima release, ora `pokefattoria-v0.10.0`), primi passi, comandi, come si gioca, file sulla SD, comandi per chi sviluppa.
- **Versione 0.9.0**: è la prima uscita pubblica. Come la Pokébanca (0.8.0), resta sotto la 1.0 finché le parti nuove delle fasi 8–10 non sono provate sul 3DS: minigiochi, 3D, notifiche, audio e "Dai a tutti gli stanchi".
- **Release**: tag `pokefattoria-v0.9.0` con `pokefattoria.cia` e `pokefattoria.3dsx`, pubblicata da `gh release create` dopo il via dell'autore.
- **Versione 0.9.1** (correzione): la 0.9.0 si chiudeva all'avvio con *data abort, translation fault* subito dopo il caricamento. La causa è lo stack: `fbank_recover` e `fx_recover` tenevano una `farm` (~58 KB) come variabile locale, mentre il thread principale di libctru ha 32 KB di stack. Lo spazio si riserva all'ingresso della funzione, quindi il crash avveniva a ogni avvio anche senza nulla da recuperare (sul PC lo stack è di 8 MB e i test non se ne accorgono). Ora la `farm` sta sull'heap e `main.c` porta lo stack a 256 KB (`__stacksize__`). Controllo da ripetere prima di ogni release: `arm-none-eabi-objdump -d` dell'`.elf`, cercando le `sub sp, sp, #N` con N grande; oggi il frame più grande è `load_cfg` con 4,3 KB.
- **Versione 0.10.0** (fase 11, blocchi 1-5): stato e tempi di ogni luogo (`placeinfo`, previsione con `sim_place_forecast`), schermo superiore dei luoghi rifatto, pillole di stato sulla mappa, pagine Coda e Prova dei laboratori, pagina Gestione per Scuola, Bancarella, Museo e Molo, voce Servizi… nel Magazzino. Controllo dello stack ripetuto: il frame più grande resta `load_cfg` con 4,3 KB.
- **Da provare sul 3DS**: volume e loop della musica, che i suoni non si taglino a vicenda, la sigla del banner nel menu HOME, la leggibilità dell'icona.

## Fasi

1. **Ramo e base**: `app/pokefattoria` da `main`, copia del nucleo della Pokébanca, nuovo ID con `tools/uniqueid.py`, questo documento come `ROADMAP`. Prototipo dei rischi: notifiche `news`, accelerometro, microfono e lettura del profilo (`CFGU`) da `.cia` con Luma3DS.
2. **Nucleo su PC**: formato della partita, TSV di risorse, ricette e talenti, simulazione del tempo ed eventi, test.
3. **Pokémon**: iniziali, tratti, gusti, umore, coppie di amici, veterani, salute, soprannomi, eredità del mestiere, preferiti, piani di turno, esplorazioni, missioni di soccorso, prestiti, aure dei leggendari, catena delle schiuse, energia, amicizia, mestieri, mosse da lavoro, strumenti, Dormitorio, lavoro di squadra, Agenzia con fasce e cromatici, congedo, pensione e uova, fossili, Caramelle Rare ed evoluzioni con le pietre; `pke_create_mon`, `pke_add_exp` e `pke_evolve`.
4. **Banca**: scambi con journal e recupero, spedizione dei Pokémon interni nella Ball scelta, lettura dell'allenatore.
5. **Economia**: mercato con domanda giornaliera e acquisti, qualità a stelle, ordini, clienti con affinità, Gazzetta, asta della domenica, venditore ambulante, baratto, cassetta della posta, paese che cresce, opere del paese, fattoria didattica, contratti, reputazione, clienti speciali, fiera, concorsi, sportello di cambio.
6. **Luoghi, potenziamenti e imprevisti**: acquisto dei 34 luoghi, livelli, materiali, risorse rare; servizi (Silo, Bancarella, Torre meteo, Terme, Museo, Palestra, Scuola, Biglietteria, Molo); consumabili; Serra; ricette segrete e coda dei laboratori; selvatici e guardie, Bestiario, guasti, sorprese, riepilogo "Mentre eri via".
7. **Obiettivi e progressione**: diario, collezione dei leggendari, vetrine del Museo, registro dei mestieri, guida a missioni del vecchio fattore, incarichi del giorno, feste stagionali, Pokémon del mese, statistiche, albero delle migliorie, Rifondazione con sfide, Storia della fattoria a capitoli, compleanno dal profilo del 3DS, titoli del fattore, Almanacco.
8. **UI, comodità e minigiochi**: mappa fissa in stile GBA con cursore, menu a griglia, pannelli contestuali, stile legno e carta, 3D leggero, fumetti, badge e messaggi; assegnazione automatica, Fine giornata, filtri e ricerca, schede rapide, ordinamento del magazzino, decorazioni sulla mappa, modalità vacanza, registro degli eventi; minigiochi (Scuoti l'albero, Mungitura, Tosatura, Pesca, Soffia sul mulino, Spegni l'incendio); testi in italiano e inglese; notifiche.
9. **Bilanciamento** con la simulazione su PC e il visualizzatore `tools/fattoria_viewer.py`, verso l'obiettivo di 100 o più Monete al giorno a partita avanzata.
10. **Rifinitura**: grafica, musica e suoni, banner, README, release `.cia`.
