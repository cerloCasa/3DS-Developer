#!/bin/sh
# Serie di partite per il bilanciamento (fase 9, blocco 3): tre profili x tre date d'inizio,
# in parallelo. Da tests/, dentro l'immagine Docker; poi sul PC:
#   python3 farmsim_riepilogo.py sim   (o make balance, con la guardia)
# Uso: sh farmsim_serie.sh [binario] [giorni] [cartella]
# Le variabili d'ambiente passano a farmsim (es. FARMSIM_NOFOOD=1).
BIN=${1:-./farmsim}
DAYS=${2:-365}
DIR=${3:-sim}
mkdir -p "$DIR"
rm -f "$DIR"/*-*.csv "$DIR"/*-*.txt
for p in calmo normale assiduo; do
    for s in 2027-03-01 2027-06-01 2027-09-01; do
        "$BIN" -p $p -d "$DAYS" -s $s -q -o "$DIR/$p-$s.csv" > "$DIR/$p-$s.txt" 2>&1 &
    done
done
wait
