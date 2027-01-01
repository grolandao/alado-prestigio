#!/usr/bin/env bash
# =====================================================================================================
# instalar.sh: põe o módulo compilado na pasta dele, em Mods/<nome>/. É o instalar-modulo.sh do alado-core,
# mais o cuidado com os arquivos de bonus/ e os prestígios guardados em dados.
#
# Uso:  scripts/instalar.sh /caminho/do/PalServer saida/AladoPrestigio
#
# Rode com o servidor PARADO. Numa atualização, os arquivos de bonus/, o config.json e a pasta dados do servidor ficam como
# estão; só entram os arquivos de bonus/ que ainda não existem.
# =====================================================================================================
set -euo pipefail
SERVIDOR="$(cd "${1:?Uso: scripts/instalar.sh /caminho/do/PalServer <pasta do módulo compilado>}" && pwd)"
ORIGEM="$(cd "${2:?Falta a pasta do módulo compilado}" && pwd)"
NOME="$(basename "$ORIGEM")"
MODS="$SERVIDOR/Pal/Binaries/Linux/ue4ss/Mods"
JOGO="$SERVIDOR/Pal/Binaries/Linux/PalServer-Linux-Shipping"
LISTA="$MODS/AladoCore/modulos.json"
[[ -f "$ORIGEM/modulo.so" ]] || { echo "ERRO: $ORIGEM não tem modulo.so (compile antes)"; exit 1; }
[[ -f "$LISTA" ]] || { echo "ERRO: instale antes o alado-core neste servidor"; exit 1; }
for exe in /proc/[0-9]*/exe; do
  if [[ "$(readlink "$exe" 2>/dev/null || true)" == "$JOGO" ]]; then echo "ERRO: o servidor está rodando. Pare antes de instalar."; exit 1; fi
done

mkdir -p "$MODS/$NOME"
for f in "$ORIGEM"/*; do
  n="$(basename "$f")"
  if [[ "$n" == config.json && -e "$MODS/$NOME/$n" ]]; then echo "  mantido  $NOME/config.json"; continue; fi
  if [[ "$n" == bonus && -d "$MODS/$NOME/bonus" ]]; then
    for r in "$f"/*.json; do
      if [[ -e "$MODS/$NOME/bonus/$(basename "$r")" ]]; then echo "  mantido  $NOME/bonus/$(basename "$r")"; else cp "$r" "$MODS/$NOME/bonus/"; fi
    done
    continue
  fi
  cp -r "$f" "$MODS/$NOME/"
done
chmod 755 "$MODS/$NOME/modulo.so"
echo "Instalado em $MODS/$NOME"
grep -vE '^\s*//' "$LISTA" | grep -q "[\"/]$NOME\"" || echo "FALTA LIGAR: ponha \"$NOME\" na lista \"modulos\" de $LISTA"
