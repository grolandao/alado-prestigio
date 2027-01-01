# Changelog

Formato do [Keep a Changelog](https://keepachangelog.com/pt-BR/1.1.0/); versões no estilo
[SemVer](https://semver.org/lang/pt-BR/).

## [1.0.0] - 2027-01-01

Primeira versão, para o **Palworld 1.1.1** com o `alado-ue4ss` e o `alado-core` 1.0.0. Todos os outros módulos são opcionais. De fábrica, nada muda no jogo.

- Prestígio: nível exigido, nível para onde volta, máximo, espera, custo em itens, código de confirmação, e onde e quando não pode. O que volta e o que fica com o
  personagem é escolhido por chave.
- Seis tipos de bônus, um arquivo cada: pontos de atributo, mais dano, menos dano recebido, item, kit e título.
- Pontos de atributo além dos do nível, com limite por atributo, `defesa`, e o limite de 50 do jogo ajustável.
- XP por prestígio, pelo serviço do `alado-progresso`.
- Cada passo é gravado antes de ser feito: uma queda no meio termina ou desiste quando o jogador volta, e um mundo que voltou no tempo leva o prestígio junto.
- Desfazer o último prestígio, com nível, XP, pontos e custo de volta.
- `!prestigio`, `!meuspontos`, `!prestigioranking`, `!prestigioadmin` e `!prestigiorecarregar`, com nomes e textos configuráveis.
- Serviço `prestigio` versão 1, eventos `prestigio.*` e ações para a API.
