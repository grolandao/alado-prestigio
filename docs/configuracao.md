# Configuração

Dois lugares: o `config.json`, com as regras, e a pasta `bonus/`, com o que cada prestígio dá. Mudou um deles? Digite `!prestigiorecarregar` no jogo.

Errou uma chave? O log e uma janela no jogo dizem o arquivo, a chave e como escrever. No `config.json`, o que está errado fica no valor de fábrica. Num arquivo de
`bonus/`, o recarregar inteiro é recusado e nada muda, para um erro de digitação não tirar os pontos de ninguém.

- [Geral](#geral) · [Fazer prestígio](#fazer-prestígio) · [Os bônus](#os-bônus) · [Pontos de atributo](#pontos-de-atributo) · [Limites](#limites) · [XP](#xp) ·
  [Ranking e avisos](#ranking-e-avisos) · [Comandos](#comandos) · [Textos](#textos) · [Os dados](#os-dados)

## Geral

| Chave | De fábrica | O que faz |
|---|---|---|
| `ativo` | `true` | `false` desliga tudo: os bônus saem dos jogadores, e os prestígios ficam guardados |
| `enviar` | `true` | manda os [eventos](eventos-e-api.md), que o alado-avisos leva ao Discord |
| `gravar` | `true` | guarda cada acontecimento em `logs/registros/prestigio-<dia>.jsonl` do alado-core |

O tempo é o número colado na unidade: `"30s"`, `"5min"`, `"24h"`, `"7d"`, `"1d 12h"`.

## Fazer prestígio

No grupo `fazer`:

| Chave | De fábrica | O que faz |
|---|---|---|
| `fazer.ativo` | `false` | liga o `!prestigio subir` |
| `nivel` | `0` | o nível que precisa ter. `0` = o último nível do jogo, seja qual for |
| `volta_ao_nivel` | `1` | para onde volta |
| `maximo` | `10` | quantos prestígios existem. `0` = sem fim |
| `espera` | `"0s"` | entre um prestígio e o próximo |
| `custo` | `[]` | itens cobrados. `[{ "item": "AncientParts2", "quantidade": 10 }]`. A quantidade também pode ser uma lista, uma para cada prestígio: `[10, 20, 40]` |
| `confirmar` | | `ativo` (`true`), `tempo` (`"1min"`) e `digitos` (`4`): o comando mostra o que vai acontecer e pede um código. Cada código vale uma tentativa |
| `nao_pode`: `em_combate` | `true` | recusa quem está em combate. Quem sabe disso é o alado-pvp; sem ele, não vale |
| `nao_pode`: `montado` | `false` | recusa quem está montado |
| `nao_pode`: `nas_zonas` | `[]` | ids ou etiquetas de zona do alado-zonas onde não pode |
| `so_nas_zonas` | `[]` | só pode nestas. Serve para um templo, por exemplo |

Os ids dos itens estão em `AladoCore/tabelas/itens.json`. Custo escrito errado desliga a parte: ninguém faz prestígio de graça por engano.

### O que fica e o que volta

**Ficam sempre:** itens, Pals, tecnologias já liberadas, pontos de captura, pontos de tecnologia antiga e os pontos de elixir. O módulo não tem chave para apagar
nenhum deles.

No grupo `ao_fazer`:

| Chave | De fábrica | O que faz |
|---|---|---|
| `pontos_de_atributo` | `"os_do_nivel"` | os distribuídos voltam, e ficam só os que o nível novo dá. `"ficam"` = ele volta ao nível 1 com os atributos que tinha |
| `pontos_de_tecnologia` | `"os_do_nivel"` | saem os que os níveis perdidos deram, sem passar de zero. `"ficam"` = não mexe |
| `pontos_ganhos_por_fora` | `"ficam"` | os que ele tinha a mais do que o nível dá, como um presente do admin, voltam como pontos livres. `"somem"` = não voltam |
| `recolher_pal` | `false` | guarda o Pal que está fora da esfera |

Com `"ficam"` em `pontos_de_atributo`, subir de novo dá os pontos outra vez, e o total cresce a cada prestígio.

## Os bônus

Um arquivo `.json` por bônus em `bonus/`. Para criar, copie o `_modelo.json` com outro nome, sem o `_`. Arquivo que começa com `_` não é lido.

| Chave | De fábrica | O que faz |
|---|---|---|
| `ativo` | `false` | liga este bônus |
| `nome` | | como o jogador vê. Vazio = o nome do item, ou o id |
| `tipo` | | um da tabela abaixo |
| `do_prestigio` | `1` | a partir de qual vale |
| `ate_o_prestigio` | `0` | até qual conta. `0` = sem fim |
| `por_prestigio` | `1` | quanto cada prestígio soma. Um número, ou uma lista: `[2, 2, 3]`. Depois do fim da lista, vale o último |
| `maximo` | `0` | até onde a soma deste arquivo chega. `0` = sem limite |

| Tipo | O que dá | Chaves só dele |
|---|---|---|
| `pontos_de_atributo` | pontos extras, além dos do nível | `atributo`: `"livre"` (o jogador escolhe), ou `"vida"`, `"stamina"`, `"ataque"`, `"trabalho"`, `"peso"`, `"defesa"` |
| `mais_dano` | % a mais no golpe dele | `em`: em quem; `vale_para_o_pal` |
| `menos_dano_recebido` | % a menos no golpe que ele leva | `de`: de quem; `vale_para_o_pal` |
| `item` | um item em cada prestígio | `item`: o id |
| `kit` | um kit do alado-kits em cada prestígio | `kit`: o nome do arquivo, sem `.json` |
| `titulo` | um título do alado-identidade, enquanto o prestígio valer | `titulo`: o nome do arquivo, sem `.json` |

`em` e `de` são listas com `"jogador"`, `"pal_em_campo"` (o Pal de alguém, fora da esfera), `"pal_de_base"` e `"selvagem"`. Sem a chave, valem todos.

Cada arquivo soma com os outros do mesmo tipo. **Um exemplo de conta:** `por_prestigio: [2, 2, 3]` no prestígio 5 dá 2 + 2 + 3 + 3 + 3 = 13.

- **Item e kit** que não cabem esperam lugar no inventário: o módulo tenta de novo a cada 30 segundos, e a fila fica gravada.
- **Título** que o jogador já tinha, comprado ou dado, não sai se ele perder o prestígio. Só sai o que este módulo deu.
- **Dano:** o servidor precisa reiniciar uma vez se nenhum bônus de dano estava ligado quando ele subiu. Os Pals que lutam soltos contra Pals selvagens são conta do
  próprio servidor e não passam pelo caminho que este módulo muda: `vale_para_o_pal` vale na montaria, e entre jogadores.

Prontos para copiar: [`exemplos/bonus/`](../exemplos/bonus/).

## Pontos de atributo

Os bônus do tipo `pontos_de_atributo` precisam do grupo `pontos` ligado:

| Chave | De fábrica | O que faz |
|---|---|---|
| `pontos.ativo` | `false` | liga os pontos. Desligar tira os extras de todos, e ligar devolve |
| `atributos`: `<nome>.ativo` | `true` | `false` = este atributo não aceita |
| `atributos.<nome>.vale` | `1` | quantos pontos do jogo cada ponto de prestígio vale |
| `atributos.<nome>.maximo` | `0` | quantos pontos de prestígio cabem nele. `0` = sem limite |
| `atributos.defesa.porcento` | `1` | a `defesa` não existe no jogo: cada ponto é este tanto de % a menos de dano recebido, de qualquer um |
| `limite_do_jogo` | `0` | o jogo aceita 50 pontos por atributo, normais e extras juntos. Um número maior sobe esse limite no servidor. `0` = não mexe |
| `jogador_pode_refazer` | `false` | o jogador pode digitar `!prestigio refazer` e distribuir de novo |
| `completar_normais` | `false` | veja abaixo |

Um ponto do jogo soma 100 de `vida`, 10 de `stamina`, 2 de `ataque`, 50 de `trabalho` ou 50 de `peso`.

**A tela do jogo não conhece o limite novo.** Ela continua em 50 e conta os extras junto: com 8 extras em vida, ela só deixa pôr 42 normais, e mostra o valor cortado.
Quem manda é o servidor, que usa todos. Para os normais não ficarem presos:

- `!meuspontos vida 8` põe pontos normais onde a tela não deixa mais, até os 50.
- Com `completar_normais`, isso acontece sozinho quando o jogador clica num atributo, entra ou sobe de nível: o atributo que o prestígio encheu recebe os pontos livres
  que faltam para 50. O jogador vê um aviso. Com ele e um `limite_do_jogo` ligados, normais acima de 50 voltam a livres no clique seguinte.

## Limites

No grupo `limites`, até onde vai a **soma** de todos os bônus, em %:

| Chave | De fábrica |
|---|---|
| `limites.mais_dano` | `100` |
| `limites.menos_dano_recebido` | `50`, e nunca mais de 90 |

O golpe sai assim: `dano × (1 + mais dano de quem bate) × (1 − menos dano de quem apanha)`. Com o [alado-ajustes](https://github.com/grolandao/alado-ajustes), a conta
dele vem antes, e o teto por golpe dele continua valendo por cima.

## XP

No grupo `xp`, que precisa do [alado-progresso](https://github.com/grolandao/alado-progresso):

| Chave | De fábrica | O que faz |
|---|---|---|
| `xp.ativo` | `false` | liga |
| `porcento` | `[100, 90, 80, 70, 60, 50]` | quanto do XP ele ganha. O primeiro é de quem **não tem** prestígio, o segundo é do prestígio 1, e assim por diante. Depois do fim, vale o último |

Menos de 100 deixa cada volta mais longa. Mais de 100 também vale. Entra na mesma conta das punições e dos boosts, e aparece no `!meuxp`.

## Ranking e avisos

Nos grupos `ranking` e `avisos`:

| Chave | De fábrica | O que faz |
|---|---|---|
| `ranking.ativo` | `false` | liga o comando |
| `quantos` | `10` | quantos aparecem, até 20 |
| `avisos.ativo` | `true` | `false` = o módulo não manda nenhum aviso. As respostas dos comandos continuam |
| `ao_entrar` | `true` | avisa quem entra com pontos por distribuir |
| `para_todos` | `"nao"` | anuncia cada prestígio: `"chat"`, `"tela"` ou `"nao"` |

## Comandos

No grupo `comandos`, o nome de cada um, sem o `!`. `""` = não criar. Mudar o nome de um que já existe pede um reinício.

| Chave | De fábrica | Quem | Existe se |
|---|---|---|---|
| `prestigio` | `prestigio` | todos | `fazer`, `pontos` ou algum bônus estiver ligado |
| `pontos` | `meuspontos` | todos | o grupo `pontos` estiver ligado |
| `ranking` | `prestigioranking` | todos | o ranking estiver ligado |
| `admin` | `prestigioadmin` | admin | sempre |
| `recarregar` | `prestigiorecarregar` | admin | sempre |

Dois módulos não podem ter o mesmo comando: o segundo é recusado, e o log diz de quem é o nome. Troque um deles.

Para mudar quem pode, use o `config.json` do [alado-comandos](https://github.com/grolandao/alado-comandos).

## Textos

No grupo `textos`, só os que você quiser trocar. Os campos entre `{ }` são trocados pelo valor; o que está entre `[ ]` some se o campo de dentro estiver vazio. Texto
vazio (`""`) = não dizer.

| Nome | De fábrica |
|---|---|
| `titulo` | Prestígio |
| `quanto` | Prestígio {prestigio}[ de {maximo}] |
| `pode` | Você já pode fazer o próximo: digite {comando} subir |
| `bonus_de_agora` | O que você já ganhou: |
| `bonus_do_proximo` | O próximo dá: |
| `linha_pontos` | {quantos} pontos de prestígio[ em {atributo}] |
| `linha_mais_dano` | +{porcento}% de dano |
| `linha_menos_dano` | -{porcento}% de dano recebido |
| `linha_item` | {quantos}x {item} |
| `linha_kit` | Kit {kit} |
| `linha_titulo` | Título {titulo} |
| `linha_xp` | XP: você ganha {porcento}% |
| `distribuir` | Pontos de prestígio livres: {livres}. Para usar: {comando} &lt;atributo> &lt;quantos> |
| `atributo` | {atributo}: {pontos}[ de {maximo}] (+{valor}) |
| `atributo_defesa` | {atributo}: {pontos}[ de {maximo}] (-{valor}% de dano recebido) |
| `esperando_lugar` | Há {quantos} entregas esperando lugar no seu inventário. |
| `confirmar_titulo` | Fazer o prestígio {prestigio} |
| `volta` | Você volta do nível {nivel} ao nível {volta}. |
| `atributos_zeram` | Os pontos de atributo voltam: ficam só os do nível {volta}. |
| `atributos_ficam` | Os seus pontos de atributo ficam. |
| `fica` | Itens, Pals e tecnologias liberadas ficam com você. |
| `custa` | Custa: {itens} |
| `codigo` | Para confirmar, digite em até {tempo}:<br>{comando} subir {codigo} |
| `codigo_errado` | O código não é esse, ou já venceu. Digite {comando} subir para ver um novo. |
| `feito` | Prestígio {prestigio}! Você voltou ao nível {volta}. |
| `feito_para_todos` | {nome} alcançou o prestígio {prestigio}! |
| `falta_nivel` | Falta chegar ao nível {nivel} para fazer prestígio. Você está no {agora}. |
| `falta_ultimo_nivel` | Falta chegar ao último nível do jogo para fazer prestígio. Você está no {agora}. |
| `no_maximo` | Você já fez os {maximo} prestígios que existem. |
| `espere` | O próximo prestígio só daqui a {tempo}. |
| `em_combate` | Em combate não dá. Espere {tempo}. |
| `montado` | Desça da montaria antes. |
| `zona` | Aqui não dá para fazer prestígio. |
| `morto` | Você precisa estar de pé. |
| `falta_item` | Falta {quantos}x {item}. |
| `desligado` | O prestígio está desligado neste servidor. |
| `defeito` | Não deu para fazer o prestígio agora. Nada mudou. |
| `entregue` | Prestígio {prestigio}: você recebeu {o_que}. |
| `sem_lugar` | Esvazie o inventário: {o_que} do seu prestígio está esperando. |
| `distribuiu` | {atributo}: {pontos} pontos de prestígio. Restam {livres}. |
| `sem_livres` | Você tem {livres} pontos de prestígio livres. |
| `atributo_cheio` | {atributo} aceita até {maximo} pontos de prestígio. |
| `atributo_no_limite` | O jogo não aceita mais pontos em {atributo}. |
| `atributo_desconhecido` | Os atributos são: {atributos}. |
| `refez` | Os seus pontos de prestígio estão livres: {livres}. |
| `tem_livres` | Você tem {livres} pontos de prestígio para usar: {comando} |
| `normais` | {atributo}: {pontos} pontos normais. Restam {livres}. |
| `normais_como` | {comando} &lt;atributo> &lt;quantos> põe os seus pontos livres onde a tela do jogo não deixa mais. Você tem {livres}. |
| `normais_cheio` | {atributo} já tem os {maximo} pontos normais. |
| `normais_sem_livres` | Você não tem pontos livres. |
| `desfeito` | O seu prestígio {prestigio} foi desfeito. Você voltou ao nível {nivel}. |
| `mundo_voltou` | O servidor voltou a um momento de antes do seu prestígio {prestigio}. Ele não aconteceu, e você pode fazer de novo. |
| `corrigido` | O seu prestígio agora é {prestigio}. |
| `ranking_titulo` | Ranking de prestígio |
| `ranking_linha` | {lugar}. {nome}: prestígio {prestigio}[, nível {nivel}] |
| `ranking_vazio` | Ninguém fez prestígio ainda. |
| `nome_vida` | Vida |
| `nome_stamina` | Stamina |
| `nome_ataque` | Ataque |
| `nome_trabalho` | Trabalho |
| `nome_peso` | Peso |
| `nome_defesa` | Defesa |

## Os dados

`AladoPrestigio/dados/prestigio.json` guarda os prestígios, os pontos distribuídos e o histórico de todos. Não edite com o servidor ligado: use os comandos de admin.

- **Faça cópia dele junto com a do mundo**, e restaure os dois juntos. O nível fica no mundo; o prestígio, aqui.
- **O servidor caiu?** O mundo pode voltar alguns minutos. Na volta, quando o jogador entra, o módulo compara o XP dele com o que anotou: se o mundo é de antes do
  prestígio, o prestígio também volta atrás, e ele pode fazer de novo. Se caiu bem no meio, termina ou desiste, conforme o nível que ele tem. Um mundo **mais velho**,
  que você restaurou de uma cópia, só é reconhecido se a cópia dos dados for junto.
- `prestigio.json.anterior` é a cópia feita quando o servidor ligou. Se o arquivo estragar, o módulo não mexe em nada até você trocar um pelo outro e reiniciar.
