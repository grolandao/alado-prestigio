# Eventos, Discord, API e o serviço para outros módulos

## Os eventos

| Evento | Quando | Campos só dele |
|---|---|---|
| `prestigio.feito` | alguém fez prestígio | `prestigio`, `nivel_antes`, `nivel` |
| `prestigio.desfeito` | um prestígio foi desfeito, com os níveis de volta | `numero` (o desfeito), `prestigio` (com quantos ficou), `nivel_antes`, `nivel` |
| `prestigio.corrigido` | um admin, a loja ou o site deu, tirou ou corrigiu | `antes`, `prestigio` |
| `prestigio.pontos` | alguém pôs pontos de prestígio num atributo | `atributo`, `quantos`, `livres` (os que sobram) |
| `prestigio.entrega` | um item ou kit de bônus chegou | `prestigio`, `tipo` (`"item"` ou `"kit"`), `id`, `quantidade` |
| `prestigio.voltou` | o servidor caiu e o mundo voltou a um momento de antes: o prestígio acompanhou | `numero`, `era` (`"fazer"` ou `"desfazer"`) |

Todos têm:

| Campo | O que é |
|---|---|
| `uid`, `nome` | o jogador |
| `quando`, `hora` | em milissegundos Unix, e escrita no fuso da máquina: `"2026-12-31 21:04:05"` |
| `texto` | a frase pronta |

Saem com `enviar` ligado. O mesmo conteúdo vai para o registro do alado-core, com `gravar`.

## No Discord e no site

Quem leva é o [alado-avisos](https://github.com/grolandao/alado-avisos). Copie um arquivo de [`exemplos/avisos/`](../exemplos/avisos/) para
`AladoAvisos/destinos/`. O menor destino possível:

```json
{ "tipo": "discord", "url": "https://discord.com/api/webhooks/COLE/AQUI", "eventos": ["prestigio.feito"] }
```

## As ações da API

Pela API do alado-core (`POST /v1/acoes/<ação>`) ou por outro módulo.

| Ação | Parâmetros | O que faz |
|---|---|---|
| `prestigio.ver` | `quem`¹ | prestígio, pontos ganhos, livres e distribuídos, bônus, XP, títulos e o que espera entrega |
| `prestigio.historico` | `quem`¹ | cada prestígio que fez: quando, o personagem antes e depois, o que pagou |
| `prestigio.ranking` | `quantos` | quem tem mais. No empate, quem chegou antes |
| `prestigio.pode` | `jogador` | `pode`, e por que não |
| `prestigio.fazer` | `jogador`, `sem_custo`, `sem_espera` | o mesmo que o comando, sem o código |
| `prestigio.desfazer` | `jogador`, `devolver_custo` | desfaz o último: nível, XP e pontos voltam, e o custo também |
| `prestigio.dar` | `quem`¹, `quantos`, `com_entregas` | soma prestígios **sem mexer no nível**, com os itens e kits deles |
| `prestigio.tirar` | `quem`¹, `quantos` | tira, sem mexer no nível |
| `prestigio.definir` | `quem`¹, `prestigio`, `com_entregas` | deixa neste número. De fábrica, sem itens nem kits |
| `prestigio.distribuir` | `jogador`, `atributo`, `quantos` | põe pontos de prestígio livres num atributo |
| `prestigio.redistribuir` | `quem`¹ | devolve os pontos de prestígio para distribuir de novo |
| `prestigio.partes` | | o que está ligado |
| `prestigio.diagnostico` | | o que o módulo achou no jogo e quanto já trabalhou |
| `prestigio.recarregar` | | lê os arquivos de novo |

¹ O parâmetro também se chama `jogador`, mas aceita quem está **fora** do servidor: o uid, ou o nome de quem já fez prestígio ou está no servidor. Nas outras, é o
uid de quem está no servidor.

**Para vender ou premiar com prestígio**, use `prestigio.dar` com o uid. Duas chamadas dão duas vezes: quem chama guarda que já pagou.

Os erros mais comuns, no campo `erro`:

| Erro | O que é |
|---|---|
| `desligado` | a parte está desligada no `config.json` |
| `jogador_offline`, `jogador_sem_corpo` | precisa estar no servidor, vivo e de pé |
| `nao_conferido` | acabou de entrar: tente de novo em alguns segundos |
| `nada_para_desfazer` | o último prestígio dele foi dado por um admin. Use `prestigio.tirar` |
| `dados_invalidos`, `gravacao` | o `dados/prestigio.json` não pôde ser lido ou gravado. Nada foi feito |
| `jogo_mudou` | uma atualização do Palworld mudou algo que esta parte usa |

## O serviço, para outro módulo

O alado-prestigio publica o serviço `prestigio`, versão 1. Copie o [`alado_prestigio.h`](../AladoPrestigio/include/alado_prestigio.h), diga `prestigio` em "usa" na
ficha do seu módulo e:

```cpp
const auto* p = servico<AladoPrestigio>("prestigio", ALADO_PRESTIGIO_VERSAO); // nulo: o alado-prestigio não está ligado
if (p && p->prestigios(uid.c_str()) >= 5) { /* ... */ }
```

| Função | O que faz |
|---|---|
| `prestigios(uid)` | quantos ele tem. Vale para quem está fora |
| `maximo()` | quantos existem. `0` = sem fim |
| `pontos(uid, atributo)` | os pontos de prestígio que valem agora naquele atributo |
| `dano(uid, bate, apanha)` | o que os bônus dele fazem no golpe que ele dá: `1.2` = 20% a mais |
| `dano_recebido(uid, bate, apanha)` | o mesmo, no golpe que ele leva: `0.8` = 20% a menos |

`dano` e `dano_recebido` são para **mostrar**: o golpe que passa pelo jogo já sai com eles.

## A ordem no golpe

O alado-core chama quem muda o valor de um golpe em ordem. O alado-ajustes usa 100 (dano) e 200 (teto); este módulo usa **300**. O que outro módulo barrou não chega
aqui.
