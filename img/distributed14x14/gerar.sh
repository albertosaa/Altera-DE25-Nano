#!/bin/sh
# Regenera as figuras vetoriais e PNG usando Graphviz (dot).
set -eu
cd "$(dirname "$0")"
for nome in rede multiplicador_duplo celula_mac; do
    dot -Tsvg "$nome.dot" -o "$nome.svg"
    dot -Tpng -Gdpi=180 "$nome.dot" -o "$nome.png"
done
