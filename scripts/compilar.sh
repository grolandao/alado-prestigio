#!/usr/bin/env bash
# compilar.sh: compila o módulo em saida/AladoPrestigio/, pronto para copiar para Mods/. Precisa de Docker e dos repositórios
# alado-core e alado-ue4ss clonados ao lado deste (ou ALADO_CORE=/caminho e ALADO_UE4SS=/caminho).
set -euo pipefail
RAIZ="$(cd "$(dirname "$0")/.." && pwd)"
CORE="${ALADO_CORE:-$RAIZ/../alado-core}"
[[ -x "$CORE/scripts/compilar-modulo.sh" ]] || { echo "ERRO: não achei o alado-core em $CORE. Clone ao lado deste ou use ALADO_CORE="; exit 1; }
"$CORE/scripts/compilar-modulo.sh" "$RAIZ/AladoPrestigio"
rm -rf "$RAIZ/saida/AladoPrestigio/bonus"
cp -r "$RAIZ"/AladoPrestigio/{bonus,LEIA.txt} "$RAIZ"/LICENSE "$RAIZ"/CREDITOS.md "$RAIZ/saida/AladoPrestigio/"
