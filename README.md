<div align="center">

<img src="project/meta/banner.png" alt="3DS-Developer" width="384">

# 3DS-Developer

**Crea app per il Nintendo 3DS con un solo comando.**

![Docker](https://img.shields.io/badge/Docker-ready-2496ED?logo=docker&logoColor=white)
![Nintendo 3DS](https://img.shields.io/badge/Nintendo_3DS-homebrew-E60012?logo=nintendo3ds&logoColor=white)
![Output](https://img.shields.io/badge/output-.3dsx_%7C_.cia-4CC36A)

</div>

---

## 🚀 Genera il software

**1. Compila**

```powershell
docker compose run --rm build
```

**2. Prendi i file** dalla cartella `output/`

| File | Come si usa |
|---|---|
| `hello3ds.3dsx` | Aprilo dall'Homebrew Launcher |
| `hello3ds.cia` | Installalo con FBI, comparirà nel menu HOME |

**3. Gioca** 🎮 Muovi il quadrato con il Circle Pad, **A** cambia colore, **START** esce.

> [!TIP]
> Il primo avvio richiede qualche minuto per preparare l'ambiente. Dopo è questione di secondi.

---

## 🧰 Comandi

| Comando | Cosa fa |
|---|---|
| `docker compose run --rm build` | 🔨 Compila e mette i file in `output/` |
| `docker compose run --rm clean` | 🧹 Cancella i file generati |
| `docker compose run --rm shell` | 💻 Apre un terminale nell'ambiente di sviluppo |
| `docker compose run --rm uniqueid` | 🎲 Genera un `UNIQUE_ID` non ancora usato da altre app |

---

## ✏️ Crea la tua app

Tutto quello che serve è in `project/`:

```
project/
├── source/main.c          🧠  il codice
├── Makefile               ⚙️  regole di compilazione (di solito non serve toccarlo)
└── meta/
    ├── Software-Manifest  📝  nome, autore e ID dell'app
    ├── icon.png           🖼️  icona 48×48
    ├── banner.png         🏞️  banner del menu HOME 256×128
    ├── banner.wav         🔊  suono del banner (max 3 secondi)
    └── app.rsf            🔐  permessi del .cia (di solito non serve toccarlo)
```

Apri `meta/Software-Manifest` e cambia i valori:

```ini
NAME = hello3ds              # nome dei file generati, senza spazi
TITLE = Hello 3DS            # nome nel menu HOME
DESCRIPTION = Esempio citro2d
AUTHOR = 3DS-Developer
PRODUCT_CODE = CTR-H-HELO    # CTR-H- + 4 lettere o cifre
UNIQUE_ID = 0xB3D5A          # ID dell'app
```

Alla compilazione successiva icona, banner e `.cia` usano i nuovi valori. Se un valore non è valido, la build si ferma e ti dice quale correggere.

> [!IMPORTANT]
> Ogni app deve avere un **`UNIQUE_ID` diverso**, altrimenti installandola sovrascrivi un'altra app.
> Per generarne uno libero e scriverlo direttamente nel `Software-Manifest`:
>
> ```powershell
> docker compose run --rm uniqueid --apply
> ```
>
> Senza `--apply` lo stampa e basta. Il tool genera ID casuali fra `0x00300` e `0xF7FFF` finché non ne trova uno che non compare in [Universal-Updater DB](https://db.universal-team.net/3ds/), nella [tabella di Hacks Guide Wiki](https://wiki.hacks.guide/wiki/User:ItsCrocoSwine/3DS_homebrew_title_information), fra i giochi retail di [3dsdb.com](http://3dsdb.com/) e negli altri branch di questa repo.

---

<details>
<summary><b>📚 Partire da un esempio ufficiale</b></summary>

<br>

L'ambiente contiene decine di esempi di devkitPro (grafica, audio, fotocamera, rete…).

Per vederli:

```powershell
docker compose run --rm shell -c "ls /opt/devkitpro/examples/3ds"
```

Per copiarne uno in `project/`:

```powershell
docker compose run --rm shell -c "cp -r /opt/devkitpro/examples/3ds/graphics/printing/hello-world/. /project/"
```

Gli esempi ufficiali producono solo il `.3dsx`. Per avere anche il `.cia`, tieni il `Makefile` e la cartella `meta/` di questo progetto.

</details>

<details>
<summary><b>🔧 Cosa c'è dentro</b></summary>

<br>

| Strumento | A cosa serve | Versione |
|---|---|---|
| devkitARM | Compilatore C/C++ per il 3DS | `20260610` |
| libctru | Accesso all'hardware del 3DS | inclusa |
| citro2d / citro3d | Grafica 2D e 3D | incluse |
| makerom | Creazione del `.cia` | `0.19.0` |
| bannertool | Icona e banner del menu HOME | `1.2.3` |

Comandi del `Makefile`: `make` (tutto), `make 3dsx`, `make cia`, `make clean`.

</details>

<details>
<summary><b>✅ Requisiti</b></summary>

<br>

- 🐳 [Docker Desktop](https://www.docker.com/products/docker-desktop/)
- 🎮 Per provare sulla console: un 3DS con **Luma3DS**, **Homebrew Launcher** e **FBI**

</details>

---

<div align="center">

**🔗 Link utili**

[devkitPro](https://devkitpro.org/wiki/Getting_Started) · [Documentazione libctru](https://libctru.devkitpro.org/) · [Esempi 3DS](https://github.com/devkitPro/3ds-examples)

</div>
