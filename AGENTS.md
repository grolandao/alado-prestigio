# AGENTS.md — alado-prestigio

Machine-oriented context for coding agents. Human docs are in Portuguese. When this file and a source file disagree, the source file
wins: report the mismatch.

## 0. FACTS

```yaml
what: alado-core module (C++ .so). Prestige: back to level 1 in exchange for permanent bonuses
runs_on: {palworld: 1.1.1, alado_ue4ss: 1.0.0, alado_core: 1.0.0, contract: 1}
module_name: prestigio
uses: [comandos, progresso, pvp, zonas, identidade, kits]   # all optional; a part that needs a missing one stays off and says so
installed_at: Pal/Binaries/Linux/ue4ss/Mods/AladoPrestigio/   # listed in AladoCore/modulos.json, not in mods.txt
parts: {config.json: [fazer, pontos, xp, ranking, avisos], "bonus/*.json": one bonus each}   # all off when shipped
bonus_types: [pontos_de_atributo, mais_dano, menos_dano_recebido, item, kit, titulo]   # closed list
reads: [config.json, "bonus/*.json"]   # at start and on !prestigiorecarregar
writes: [dados/prestigio.json, dados/prestigio.json.anterior]   # the second is a copy made at every start
service: {name: prestigio, version: 1, header: AladoPrestigio/include/alado_prestigio.h}   # grows at the end only
consumes_services: {progresso: 1, pvp: 1, zonas: 1}
actions: [ver, historico, ranking, pode, fazer, desfazer, dar, tirar, definir, distribuir, redistribuir, partes, diagnostico, recarregar]   # prestigio.*
internal_actions: [no_chat, ranking_no_chat, normais, admin]   # "api": false
events: [feito, desfeito, corrigido, pontos, entrega, voltou]   # prestigio.*
hooks:   # /Script/Pal.
  hits: PalPlayerController:DamageReactionComponent_ProcessDamage_ToServer_{ToEnemyPlayer,ToNPC,ToSelfPlayer}   # VALOR order 300; only if a damage bonus or "defesa" was on at start
  click: PalPlayerController:AddPlayerStatusPoint_ToServer   # DEPOIS; only with pontos + completar_normais
value_order: {alado-ajustes dano: 100, alado-ajustes teto: 200, this: 300}
```

## 1. HARD RULES

1. Never lose levels without granting the prestige, never grant twice. Every change goes: write the intent, change the game, write the result. `testes/modulo.cpp` kills
   the module at every step of `fazer` and `desfazer`: a new step needs its place in that test.
2. What an interrupted step does next is computed from **totals** (`acerto_ao_fazer`), never from increments: running it twice must give the same character.
3. `dados/prestigio.json` unreadable or not writable = the module changes nothing at all. Never overwrite a file that could not be read.
4. An invalid `bonus/*.json` on reload refuses the whole reload. Dropping it silently would take points from every player.
5. An invalid `custo` turns `fazer` off. Nobody gets a free prestige because of a typo.
6. `src/regras.*`, `src/config.*` and `src/texto.*` never include core or Unreal headers. `src/jogo*.cpp` are the only files that touch Unreal.
7. Extra points live in the game's "ex status" list, shared with elixirs: read, add only the difference to what this module put, never write an absolute value from config.
8. XP only through the `progresso` service. Never measure and correct XP here.
9. Titles: remove only the ones this module gave (`Perfil::titulos`).
10. The shipped files must change nothing: everything `ativo: false` except `avisos` and `confirmar`, which only act inside a part that is on.
11. No JSON and no action call inside a hit: factors come from `danos`, rebuilt when a prestige, a point or the configuration changes.
12. Offsets come from property names at start, never from an SDK dump. `vivo()` on every pointer read from a field. No game object is kept between calls.
13. Functions of the service table catch everything: an exception must not cross to another `.so`.
14. JSON values follow the project standard: closed lists, ids only, durations as `30s`/`5min`/`1h`. A wrong value is reported in Portuguese with the key and how to
    write it.
15. Discord link codes and XP punishments belong to other modules.
16. Do not test on a live server. No IPs, passwords, tokens or player uids in the repository. No AI attribution anywhere. Commit/push only when asked. Say what
    was not tested with a connected player.

## 2. MAP

| Path | Contents |
|---|---|
| `AladoPrestigio/src/regras.*` | `Perfil`, sums of bonuses, points, the damage factor, what comes back after a crash or an older world. No I/O |
| `AladoPrestigio/src/config.*` | JSON to `Config` and `Bonus`, default texts |
| `AladoPrestigio/src/leitor.hpp`, `texto.*` | strict JSON reader and text helpers shared in style with the other modules |
| `AladoPrestigio/src/jogo.*` | extra points, the 50 limit, points per level, the damage info of a hit, when the world was last saved |
| `AladoPrestigio/src/jogo_base.*` | who owns each side of a hit |
| `AladoPrestigio/src/main.cpp` | steps of a prestige, storage, deliveries, actions, commands, service, notices |
| `testes/puro.cpp` | rules, config, examples and docs: every key, text and bonus type must be in `docs/configuracao.md` |
| `testes/modulo.cpp` | the built AladoComandos with this module in a fake core. `jogo_falso.cpp` replaces `jogo.cpp` |

## 3. TASKS

| Task | Do |
|---|---|
| Build | `scripts/compilar.sh` (needs `../alado-core`, `../alado-ue4ss` and Docker) |
| Test | `scripts/testar.sh` (also needs `../alado-comandos`, built) |
| New bonus type | the list in `regras.hpp`, its keys in `ler_bonus`, its line in `linhas()`, `bonus/_modelo.json`, `docs/configuracao.md` and both tests |
| New text | `textos_de_fabrica()` and the table in `docs/configuracao.md` with the exact default |
| Game update | start a server and read `prestigio.diagnostico`: `jogo.falta_regras`, `falta_pontos` and `falta_golpes` must be empty, `limite_do_jogo` is 50 |

## 4. PITFALLS

- `bApplyNativeDamageValue` decides which field counts. False (what clients send): the server recalculates, and the HP lost is proportional to
  `NativeDamageValue` x `DamageRatePerCollision`. True: the value is used as is and the rate is ignored. `mudar_dano` writes **one** of them; writing both applies the
  bonus twice (measured: +50% became +125%). Whoever reads `NativeDamageValue` at order 1000 and up does not see this bonus in the first case.
- The game clamps normal + extra points to its limit per attribute (50) when it computes the status. Raising `limite_do_jogo` is server side: the client keeps 50.
- Normal points above the client limit are refused by the screen, not by the server: that is why `!meuspontos` and `completar_normais` exist.
- `AddPlayerStatusPoint_ToServer` is the only notice of a click. Levelling up by playing has no event: it is noticed every 30 s.
- A world restored from a backup older than the last save notes looks like "the prestige happened and the player lost levels": only restoring `dados/` from the same backup
  solves it.
- Who just joined is not checked yet (`conferidos`): refuse with `nao_conferido` instead of trusting the level.
- Command names are shared by all modules, and some commands exist only when their part is on (`!pontos` belongs to alado-teleportes). Before naming one, start every
  module with every part on and look for `pedido recusado` in the log. Texts never write a command name: they get it from `c.comandos`.
- `config.json` is parsed by the core first, which refuses trailing commas.
