# alado-prestigio

**Chegou ao último nível? Volte ao 1 e fique mais forte.** O jogador troca os níveis por bônus que ficam para sempre, quantas vezes você deixar, no servidor
dedicado de Palworld no **Linux**. Você escolhe o preço, os bônus e o que volta. Instalado, ele não muda nada até você ligar.

> **English:** Prestige (rebirth) for the **Palworld dedicated server (Linux)**, a module for [alado-core](https://github.com/grolandao/alado-core). Players who
> reach the required level go back to level 1 in exchange for permanent bonuses: extra attribute points, damage, damage reduction, items, kits and titles, plus an XP
> rate per prestige. Every part is off by default and configurable in JSON. Each step is written to disk before it happens, so a crash never costs a player their
> levels and never grants a prestige twice. The last prestige can be undone with the levels back. Coding agents can start at [`AGENTS.md`](AGENTS.md).

**Conteúdo:** [O que ele faz](#o-que-ele-faz) · [Comandos](#comandos) · [Instalar](#instalar) · [Configurar](#configurar) ·
[Com os outros módulos](#com-os-outros-módulos) · [Discord, loja e site](#discord-loja-e-site) · [Como funciona](#como-funciona) · [Compilar](#compilar) ·
[O que foi testado](#o-que-foi-testado) · [Licença](#licença)

## O que ele faz

- **Prestígio:** a partir do nível que você escolher, com custo em itens, espera entre um e outro, limite de quantos e lugares onde pode ou não pode. O comando
  mostra o que vai acontecer e pede um código.
- **Bônus:** pontos de atributo além dos do nível, mais dano, menos dano recebido, itens, kits e títulos. Cada um é um arquivo, com o valor de cada prestígio e até
  onde vai.
- **XP por prestígio:** cada volta pode ser mais lenta, ou mais rápida.
- **Ranking e avisos:** quem tem mais, e um anúncio no jogo ou no Discord quando alguém faz.
- **Para o admin e a loja:** dar, tirar, corrigir e desfazer o último, com os níveis de volta.

Itens, Pals, tecnologias liberadas e capturas **ficam** com o jogador. O que volta são os níveis e, se você quiser, os pontos de atributo e de tecnologia que eles deram.

## Comandos

| Comando | Quem | O que faz |
|---|---|---|
| `!prestigio` | todos | o seu prestígio, os seus bônus e o que o próximo pede |
| `!prestigio subir` | todos | faz o próximo, com um código para confirmar |
| `!prestigio vida 5` | todos | põe 5 pontos de prestígio em vida |
| `!meuspontos vida 5` | todos | põe pontos **normais** onde a tela do jogo não deixa mais |
| `!prestigioranking` | todos | quem tem mais |
| `!prestigioadmin ver <jogador>` | admin | o mesmo painel, de qualquer um |
| `!prestigioadmin dar`, `tirar` ou `definir <jogador> <n>` | admin | muda o prestígio sem mexer no nível; vale para quem está fora |
| `!prestigioadmin desfazer <jogador>` | admin | desfaz o último, com os níveis de volta |
| `!prestigioadmin refazer <jogador>` | admin | devolve os pontos de prestígio para distribuir de novo |
| `!prestigiorecarregar` | admin | lê os arquivos de novo, sem reiniciar |

Os nomes são configuráveis. Só existem os comandos das partes ligadas.

## Instalar

Precisa do **Palworld 1.1.1** com [alado-ue4ss](https://github.com/grolandao/alado-ue4ss) e [alado-core](https://github.com/grolandao/alado-core) 1.0.0. O
[alado-comandos](https://github.com/grolandao/alado-comandos) é opcional: sem ele, não há comandos no chat, e o resto funciona pela API.

1. Baixe o `AladoPrestigio-1.0.0.zip` da [página de Releases](https://github.com/grolandao/alado-prestigio/releases) e extraia.
2. Com o servidor **parado**, copie a pasta `AladoPrestigio` para `Pal/Binaries/Linux/ue4ss/Mods/`, ao lado da `AladoCore`.
3. Ponha o nome na lista do `AladoCore/modulos.json`, junto dos que você já tem: `"modulos": ["AladoComandos", "AladoPrestigio"]`.
4. Ligue o servidor. O `UE4SS.log` mostra `[alado] prestigio: nenhuma parte ligada`.
5. Ligue o que você quer no `config.json` e em `bonus/`, e digite `!prestigiorecarregar`.

Para atualizar, copie só o `modulo.so`. **Inclua a pasta `AladoPrestigio/dados` no backup do servidor**, junto com o mundo.

## Configurar

Por exemplo, prestígio no nível 80, até 10 vezes, pagando item, e cada volta com menos XP:

```json
{
  "fazer": { "ativo": true, "nivel": 80, "maximo": 10, "custo": [{ "item": "AncientParts2", "quantidade": 10 }] },
  "pontos": { "ativo": true },
  "xp": { "ativo": true, "porcento": [100, 80, 60] }
}
```

E um bônus, em `bonus/pontos.json`: 2 pontos para distribuir no primeiro prestígio, 2 no segundo e 3 em cada um depois.

```json
{ "ativo": true, "tipo": "pontos_de_atributo", "por_prestigio": [2, 2, 3], "atributo": "livre" }
```

| Parte | Chaves principais | De fábrica |
|---|---|---|
| `fazer` | `nivel`, `volta_ao_nivel`, `maximo`, `espera`, `custo`, `confirmar`, `nao_pode`, `so_nas_zonas`, `ao_fazer` | desligada; último nível, volta ao 1, 10 vezes |
| `pontos` | `atributos`, `limite_do_jogo`, `jogador_pode_refazer`, `completar_normais` | desligada |
| `limites` | `mais_dano`, `menos_dano_recebido` | até 100% a mais e 50% a menos |
| `xp` | `porcento` | desligada |
| `ranking`, `avisos` | `quantos`; `ao_entrar`, `para_todos` | ranking desligado |
| `bonus/*.json` | `tipo`, `por_prestigio`, `do_prestigio`, `maximo` | quatro exemplos, desligados |

Todas as chaves, os tipos de bônus e os textos estão em **[docs/configuracao.md](docs/configuracao.md)**. Em [`exemplos/`](exemplos/) há outros bônus e os valores do
servidor Domínio Alado.

## Com os outros módulos

Todos são opcionais. O que precisa de um que falta fica de fora, e o log avisa.

- **[alado-progresso](https://github.com/grolandao/alado-progresso):** é por ele que a parte `xp` funciona. Punições e boosts entram na mesma conta.
- **[alado-pvp](https://github.com/grolandao/alado-pvp):** diz quem está em combate e não pode fazer prestígio.
- **[alado-zonas](https://github.com/grolandao/alado-zonas):** onde pode e onde não pode.
- **[alado-kits](https://github.com/grolandao/alado-kits)** e **[alado-identidade](https://github.com/grolandao/alado-identidade)**: os bônus de kit e de título.
- **[alado-ajustes](https://github.com/grolandao/alado-ajustes):** o teto por golpe dele vale por cima dos bônus de dano daqui.

## Discord, loja e site

Com o [alado-avisos](https://github.com/grolandao/alado-avisos), copie um arquivo de [`exemplos/avisos`](exemplos/avisos) e cole a url do seu webhook. Os eventos, as
ações para a API e o serviço para outros módulos estão em **[docs/eventos-e-api.md](docs/eventos-e-api.md)**.

## Como funciona

- **Uma queda não tira níveis nem dá em dobro.** O módulo anota o que vai fazer, faz e anota que fez. Se o servidor cair no meio, quando o jogador entra ele confere o
  nível e o XP que o mundo guardou e termina, ou desiste e devolve o custo.
- **O mundo voltou alguns minutos?** O prestígio acompanha: se o personagem é o de antes, ele pode fazer de novo.
- **Os pontos extras** vão num lugar próprio do jogo, o mesmo dos elixires, somados aos que o jogador já tem. Perder o prestígio tira só os deste módulo.
- **O dano** é mudado no servidor, no golpe que ele recebe, depois dos ajustes e antes de o jogo tirar a vida.
- Se uma atualização do Palworld mudar algo, o log diz o que faltou, e a parte fica desligada em vez de arriscar.

**Limites:**
- A tela de atributos do jogo para em 50 e conta os pontos extras junto: veja [pontos de atributo](docs/configuracao.md#pontos-de-atributo).
- Queda, fogo e veneno não têm atacante e não mudam. Pals que lutam soltos contra Pals selvagens também não.
- Itens e kits já entregues ficam com o jogador quando um prestígio é desfeito.

## Compilar

Precisa de Docker e dos quatro repositórios lado a lado:

```bash
git clone https://github.com/grolandao/alado-ue4ss
git clone https://github.com/grolandao/alado-core
git clone https://github.com/grolandao/alado-comandos
git clone https://github.com/grolandao/alado-prestigio
cd alado-prestigio
scripts/compilar.sh                                              # saida/AladoPrestigio/
scripts/testar.sh                                                # os testes que não precisam do jogo
scripts/instalar.sh /caminho/do/PalServer saida/AladoPrestigio   # com o servidor parado
```

## O que foi testado

| | |
|---|---|
| As regras: soma e teto dos bônus, pontos, limites, dano por lado, XP, o que fica e o que volta; a leitura do `config.json`, dos bônus e dos exemplos | testes automáticos (`scripts/testar.sh`), sem o jogo |
| Uma queda em **cada** passo de fazer e de desfazer, mundo que voltou no tempo, arquivo estragado ou sem permissão, 30 prestígios seguidos, módulos vizinhos que faltam, jogo mudado, comandos e ações | testes automáticos, com um jogo simulado e o alado-comandos de verdade |
| Ligar e achar no jogo todas as funções e campos, com tudo desligado e com tudo ligado, sozinho e junto dos outros módulos `alado-*` publicados | num servidor Palworld 1.1.1 real, sem jogador |
| Um prestígio completo num personagem salvo de nível 80: níveis, atributos, tecnologia, pontos de elixir mantidos, pontos extras mudando a vida e o ataque, recarregar, distribuir de novo, desfazer e fazer outra vez | no mesmo servidor, com um corpo montado para o teste, sem jogador. Ao desfazer, o jogo não dá XP a um corpo assim: o teste escreveu o XP, e o resto é o módulo |
| Os bônus de dano, medidos na vida de um Pal do jogo | no mesmo servidor, com um atacante do jogo marcado como Pal do jogador |
| Com **jogadores** de verdade: a tela de atributos, os avisos, a tela de nível depois de voltar, arma e montaria, o XP de volta ao desfazer, a queda do servidor real no meio | **ainda não testado** |

## Licença

[MIT](LICENSE). Bibliotecas de terceiros em [CREDITOS.md](CREDITOS.md).

Projeto independente, sem relação com a Pocketpair, a Epic Games ou a Valve. Palworld é marca da Pocketpair, Inc.
