# Breachfall

Sparatutto tattico in prima persona, 5 contro 5: round di attacco e difesa, ambienti che si rompono, droni, telecamere e rinforzi.
Fatto con **Unreal Engine 5.7** in C++. Nomi, mappe, operatori, armi e interfaccia sono originali.

*Tactical first-person shooter, 5v5, with destructible environments, made with Unreal Engine 5.7 and C++.
This repository holds the source code only: no models, sounds or maps. Code comments are in English.*

![Il Rifugio Cervo Bianco da fuori](docs/immagini/esterno.jpg)

| | |
|---|---|
| ![Il salone](docs/immagini/salone.jpg) | ![Il corridoio](docs/immagini/corridoio.jpg) |

## Che cosa c'è qui

- **Il codice del gioco** (circa 43.000 righe di C++ con 97 prove automatiche), in [game/Breachfall/Source](game/Breachfall/Source).
- **Le impostazioni** del progetto, i valori delle armi e le frasi, in `game/Breachfall`.
- **I simboli** dell'interfaccia, disegnati per il gioco, in [game/Breachfall/Content/UI/Svg](game/Breachfall/Content/UI/Svg).
- **La pianta della mappa** e gli script che la costruiscono, in [tools/rifugio](tools/rifugio) e [tools/unreal](tools/unreal).
  Il disegno è in [docs/rifugio_pianta.svg](docs/rifugio_pianta.svg).

## Che cosa non c'è, e perché

Modelli, texture, animazioni, suoni, personaggi e mappe pronte **non sono qui**: una parte viene da altri autori, che ne permettono
l'uso nel gioco ma non la pubblicazione dei file. Quindi il codice si legge e si compila, ma **da solo non dà un gioco giocabile**.
Per lo stesso motivo qualche script nomina file o cartelle che qui mancano.

## Come funziona il codice

| Cartella | Contenuto |
|---|---|
| `Player`, `Input` | movimento, sporgersi, scavalcare, corda, comandi |
| `Weapons` | armi, rinculo, colpi che attraversano i materiali |
| `World` | muri, botole, finestre, barricate e rinforzi che si rompono pezzo per pezzo |
| `Gadgets` | droni, telecamere, ordigno e disinnescatore |
| `AI` | bot: strade su più piani, angoli da tenere, difficoltà |
| `Game` | round, modalità, classificata, scelta e ban |
| `UI` | menu e interfaccia, scritti in Slate |
| `Characters`, `Audio`, `Comms` | corpi e animazioni, suoni, segnali alla squadra |
| `Testing` | prove automatiche e cinepresa per i filmati |

## Compilare

Servono Windows, Unreal Engine 5.7 e Visual Studio 2022 con "Sviluppo di giochi con C++":

```powershell
.\tools\build.ps1
```

## Licenza

**Tutti i diritti riservati**: il codice si può leggere, ma non riusare senza permesso. Vedi [LICENSE.md](LICENSE.md) e
[CREDITI.md](CREDITI.md).
