// Carrega o AladoComandos e o AladoPrestigio compilados num core de mentira, digita no chat, faz prestígio, derruba o servidor em cada passo e desfaz.
// O registro de ações é o de verdade, do alado-core: os parâmetros são conferidos como no servidor. O relógio é falso: o tempo passa quando o teste manda.
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <sstream>

#include <dlfcn.h>
#include <time.h>

#include "../AladoPrestigio/include/alado_prestigio.h"
#include "../AladoPrestigio/include/alado_progresso.h"
#include "../AladoPrestigio/include/alado_pvp.h"
#include "../AladoPrestigio/include/alado_zonas.h"
#include "alado/alado.h"
#include "jogo_falso.hpp"
#include "puro/acoes.hpp"

using alado::Json;
using S = std::string;
static int certas = 0, erradas = 0;
#define CONFERE(x) ((x) ? void(++certas) : void((++erradas, std::cout << "ERRO linha " << __LINE__ << ": " #x "\n")))
template <typename A, typename B>
void igual(const A& a, const B& b, int linha)
{
    if (a == b) ++certas;
    else ++erradas, std::cout << "ERRO linha " << linha << ": veio [" << a << "], era [" << b << "]\n";
}
#define IGUAL(a, b) igual(S(a), S(b), __LINE__)

struct AladoModulo { S nome, config, pasta; };
static const S ADM = "A0000000000000000000000000000001", ANA = "B0000000000000000000000000000002", BIA = "C0000000000000000000000000000003";
static const char* const ATR[] = {"vida", "stamina", "ataque", "trabalho", "peso"};

struct Gancho { S funcao; int fase, ordem; AladoGanchoFn f; void* meu; };
struct Relogio { int64_t ms, proximo; AladoTempoFn f; void* meu; };
struct Mundo
{
    AladoModulo m, eu;
    alado::Acoes acoes;
    std::vector<S> log;
    std::vector<std::pair<S, Json>> registros, eventos;
    std::vector<std::pair<S, S>> avisos, janelas;
    std::vector<S> anuncios;
    std::vector<std::pair<AladoTempoFn, void*>> tarefas;
    std::vector<Relogio> relogios;
    std::vector<std::tuple<S, AladoEventoFn, void*>> ouvintes;
    std::vector<Gancho> ganchos;
    AladoGanchoFn chat = nullptr;
    void* chat_meu = nullptr;
    std::set<S> online, montados;
    bool vizinhos = true;
    int combate = 0, cabem = 1000000;
    S zona, falha; // falha: a ação que o core recusa
    std::map<S, double> xp;
    std::map<S, std::set<S>> titulos;
    std::vector<S> kits;
    const AladoPrestigio* servico = nullptr;
    std::function<void(const S&)> a_cada_acao; // para fotografar o disco no meio de um prestígio
};
static Mundo* w = nullptr;
static JogoFalso g;
extern "C" JogoFalso* jogo_falso() { return &g; }

static int64_t g_ms = 1700000000000;
extern "C" int clock_gettime(clockid_t, struct timespec* t)
{
    t->tv_sec = g_ms / 1000, t->tv_nsec = g_ms % 1000 * 1000000;
    return 0;
}

static int32_t chamar(const S& nome, const Json& d, Json* corpo = nullptr)
{
    if (w->a_cada_acao) w->a_cada_acao(nome);
    const alado::Resposta r = w->falha == nome ? alado::Resposta::falha(422, "recusado_pelo_jogo", "o teste mandou falhar") : w->acoes.executar(nome, d, {alado::Origem::modulo, "comandos", {}}, 0);
    if (corpo) *corpo = r.corpo;
    return r.codigo;
}
struct Digitou { S uid, texto; };

static const AladoApi API = {
    ALADO_CONTRATO, sizeof(AladoApi),
    [](AladoModulo* m, int32_t, const char* t) { w->log.push_back(m->nome + ": " + t); },
    [](AladoModulo*, const char* tipo, const char* d) -> int32_t { w->registros.push_back({tipo, Json::parse(d)}); return 1; },
    [](AladoModulo* m) -> const char* { return m->config.c_str(); },
    [](AladoModulo* m) -> const char* { return m->pasta.c_str(); },
    [](AladoModulo* m, const char* nome, const char* def, AladoAcaoFn f, void* meu) -> int32_t {
        const S e = w->acoes.criar(nome, m->nome, def, true, [f, meu](const Json& d, const alado::Origem&) {
            alado::Resposta r;
            f(d.dump().c_str(), "", [](void* p, int32_t c, const char* j) { static_cast<alado::Resposta*>(p)->codigo = c, static_cast<alado::Resposta*>(p)->corpo = Json::parse(j); }, &r, meu);
            return r;
        });
        if (!e.empty()) ++erradas, std::cout << "ação recusada: " << e << "\n";
        return e.empty();
    },
    [](AladoModulo*, const char* nome, const char* d, AladoDevolver receber, void* para) -> int32_t {
        Json c;
        const int32_t r = chamar(nome, Json::parse(d), &c);
        if (receber) receber(para, r, c.dump().c_str());
        return r;
    },
    [](AladoModulo*, const char* n, AladoEventoFn f, void* meu) -> int32_t { w->ouvintes.push_back({n, f, meu}); return 1; },
    [](AladoModulo*, const char* n, const char* d) -> int32_t { w->eventos.push_back({n, Json::parse(d)}); return 1; },
    [](AladoModulo*, const char* n, uint32_t v, const void* t) -> int32_t { if (S(n) == "prestigio" && v == ALADO_PRESTIGIO_VERSAO) w->servico = static_cast<const AladoPrestigio*>(t); return 1; },
    [](AladoModulo*, const char* n, uint32_t) -> const void* {
        static AladoPvp pvp{}; static AladoZonas zonas{}; static AladoProgresso xp{};
        pvp.tamanho = sizeof(pvp), pvp.em_combate = [](const char*) -> int32_t { return w->combate; };
        zonas.zona_do_jogador = [](const char*, AladoZona* z) -> int32_t { if (w->zona.empty()) return 0; std::snprintf(z->id, sizeof(z->id), "%s", w->zona.c_str()); return 1; };
        zonas.tem_etiqueta = [](const char* id, const char* e) -> int32_t { return S(id) == "templo-1" && S(e) == "templos"; };
        xp.pronto = []() -> int32_t { return 1; };
        xp.multiplicador = [](const char*, const char* uid, double v) -> int32_t { v == 1 ? void(w->xp.erase(uid)) : void(w->xp[uid] = v); return 1; };
        return !w->vizinhos ? nullptr : S(n) == "pvp" ? static_cast<const void*>(&pvp) : S(n) == "zonas" ? static_cast<const void*>(&zonas) : S(n) == "progresso" ? &xp : nullptr;
    },
    [](AladoModulo*, uint32_t ms, AladoTempoFn f, void* meu) -> int32_t { w->relogios.push_back({ms, g_ms + ms, f, meu}); return 1; },
    [](AladoModulo*, uint32_t, AladoTempoFn f, void* meu) -> int32_t { w->tarefas.push_back({f, meu}); return 1; },
    [](AladoModulo*, int32_t) {},
    [](AladoModulo*, const char* f, int32_t fase, int32_t ordem, AladoGanchoFn fn, void* meu) -> int32_t {
        if (S(f) == "/Script/Pal.PalPlayerController:EnterChat_Receive") w->chat = fn, w->chat_meu = meu;
        else w->ganchos.push_back({f, fase, ordem, fn, meu});
        return 1;
    },
    [](const AladoChamada*, const char*, int32_t* t) -> void* { *t = 0; return nullptr; },
    [](const AladoChamada* c, const char* nome, char* destino, int32_t cabe) -> int32_t {
        if (S(nome) != "Message") return -1;
        const S& t = static_cast<Digitou*>(c->parametros)->texto;
        if (destino && cabe > 0) std::snprintf(destino, static_cast<size_t>(cabe), "%s", t.c_str());
        return static_cast<int32_t>(t.size());
    },
    [](void* o, char d[33]) -> int32_t { std::snprintf(d, 33, "%s", static_cast<Digitou*>(o)->uid.c_str()); return d[0] != 0; },
    [](const char* uid, int32_t) -> void* { const auto i = w->online.find(uid); return i == w->online.end() ? nullptr : const_cast<char*>(i->c_str()); },
};

// --- As ações do core, com a mesma conta do de verdade (src/jogo/progresso.cpp) ------------------------------------------------

static int64_t total_de(int nivel) { return static_cast<int64_t>(nivel - 1) * (nivel - 1) * 100; }
static void evento(const S& n, const Json& d)
{
    const auto l = w->ouvintes;
    for (const auto& [nome, f, meu] : l) if (nome == n) f(n.c_str(), d.dump().c_str(), meu);
}
static Json atributos(const S& uid)
{
    const Pessoa& p = g.mundo[uid];
    Json a = {{"captura", p.captura}}, x = {{"captura", 0}};
    for (size_t i = 0; i < 5; ++i) a[ATR[i]] = p.normais[i], x[ATR[i]] = p.extras[i];
    return {{"jogador", uid}, {"nome", p.nome}, {"nivel", p.nivel}, {"xp", p.xp}, {"falta_para_subir", p.nivel >= 80 ? Json() : Json(total_de(p.nivel + 1) - p.xp)}, {"pontos_livres", p.livres}, {"atributos", a}, {"extras", x}, {"tecnologia", p.tecnologia}, {"tecnologia_antiga", p.antiga}};
}
static void ganha_xp(Pessoa& p, int64_t q)
{
    p.xp += q;
    while (p.nivel < 80 && p.xp >= total_de(p.nivel + 1)) ++p.nivel, p.livres += g.por_nivel, p.tecnologia += g.tec_por_nivel;
}
static void acoes_do_core(bool vizinhos)
{
    using alado::Origem;
    using alado::Resposta;
    auto& a = w->acoes;
    a.tipo("jogador", [](Json& v, Resposta& r) {
        if (v.is_string() && w->online.count(v)) return true;
        r = Resposta::falha(409, "jogador_offline", "o jogador não está no servidor");
        return false;
    });
    const S J = R"("jogador":{"tipo":"jogador","obrigatorio":true})", I = R"("item":{"tipo":"texto","obrigatorio":true})";
    const auto criar = [&](const char* n, const S& def, std::function<Resposta(const Json&)> f) {
        const S e = a.criar(n, "core", def, true, [f](const Json& d, const Origem&) { return f(d); });
        if (!e.empty()) ++erradas, std::cout << "ERRO: " << e << "\n";
    };
    criar("jogador.atributos", "{\"parametros\":{" + J + "}}", [](const Json& d) { return Resposta::certo(atributos(d["jogador"])); });
    criar("jogador.ver", "{\"parametros\":{" + J + "}}", [](const Json& d) { return Resposta::certo({{"uid", d["jogador"]}, {"nome", g.mundo[d["jogador"]].nome}}); });
    criar("jogador.mudar_nivel", "{\"parametros\":{" + J + R"(,"nivel":{"tipo":"inteiro","min":1,"max":250,"obrigatorio":true}}})", [](const Json& d) {
        Pessoa& p = g.mundo[d["jogador"]];
        const int alvo = d["nivel"], antes = p.nivel;
        if (alvo > antes) ganha_xp(p, total_de(alvo) - p.xp);
        else if (alvo < antes) p.normais = {}, p.tecnologia = std::max(0, p.tecnologia - g.tec_por_nivel * (antes - alvo)), p.nivel = alvo, p.xp = total_de(alvo), p.livres = (alvo - 1) * g.por_nivel;
        evento("jogador.nivel", {{"uid", d["jogador"]}, {"antes", antes}, {"agora", p.nivel}});
        return Resposta::certo({{"antes", antes}, {"agora", atributos(d["jogador"])}});
    });
    criar("jogador.dar_xp", "{\"parametros\":{" + J + R"(,"quantidade":{"tipo":"inteiro","min":1,"max":1000000000,"obrigatorio":true}}})", [](const Json& d) { ganha_xp(g.mundo[d["jogador"]], d["quantidade"]); return Resposta::certo(); });
    S campos;
    for (const char* x : {"vida", "stamina", "ataque", "peso", "trabalho", "captura", "livres", "tecnologia", "tecnologia_antiga"}) campos += S(",\"") + x + R"(":{"tipo":"inteiro","min":-9999,"max":9999})";
    criar("jogador.mudar_atributos", "{\"parametros\":{" + J + R"(,"modo":{"tipo":"texto","valores":["definir","somar"],"padrao":"definir"})" + campos + "}}", [](const Json& d) {
        Pessoa& p = g.mundo[d["jogador"]];
        const auto muda = [&](const char* k, int& v) { if (d.contains(k)) v = std::max(0, d[k].get<int>() + (d["modo"] == "somar" ? v : 0)); };
        for (size_t i = 0; i < 5; ++i) muda(ATR[i], p.normais[i]);
        muda("captura", p.captura), muda("livres", p.livres), muda("tecnologia", p.tecnologia), muda("tecnologia_antiga", p.antiga);
        return Resposta::certo();
    });
    criar("jogador.listar", R"({"leitura":true})", [](const Json&) {
        Json l = Json::array();
        for (const auto& u : w->online) l.push_back({{"uid", u}, {"nome", g.mundo[u].nome}, {"pronto", true}, {"montado", w->montados.count(u) == 1}, {"nivel", w->montados.count(u) ? Json() : Json(g.mundo[u].nivel)}});
        return Resposta::certo(l);
    });
    criar("jogador.buscar", R"({"parametros":{"texto":{"tipo":"texto","obrigatorio":true}}})", [](const Json& d) {
        Json l = Json::array();
        for (const auto& [u, p] : g.mundo) if (p.nome.find(d["texto"].get<S>()) != S::npos) l.push_back({{"uid", u}, {"nome", p.nome}});
        return Resposta::certo(l);
    });
    criar("jogador.recolher_pal", "{\"parametros\":{" + J + "}}", [](const Json&) { return Resposta::certo(); });
    criar("item.ver", "{\"parametros\":{" + I + "}}", [](const Json& d) { return Resposta::certo({{"nome", d["item"] == "Wood" ? "Madeira" : d["item"]}}); });
    criar("item.contar", "{\"parametros\":{" + J + "," + I + "}}", [](const Json& d) { return Resposta::certo({{"tem", g.mundo[d["jogador"]].itens[d["item"]]}}); });
    criar("item.cobrar", "{\"parametros\":{" + J + "," + I + R"(,"quantidade":{"tipo":"inteiro","min":1,"obrigatorio":true}}})", [](const Json& d) {
        int& tem = g.mundo[d["jogador"]].itens[d["item"]];
        if (tem < d["quantidade"].get<int>()) return Resposta::falha(409, "item_insuficiente", "falta item");
        tem -= d["quantidade"].get<int>();
        return Resposta::certo();
    });
    criar("item.dar", "{\"parametros\":{" + J + "," + I + R"(,"quantidade":{"tipo":"inteiro","min":1,"max":9999,"padrao":1}}})", [](const Json& d) {
        const int q = d["quantidade"], cabe = std::min(q, w->cabem);
        if (!cabe) return Resposta::falha(409, "inventario_cheio", "sem espaço");
        w->cabem -= cabe, g.mundo[d["jogador"]].itens[d["item"]] += cabe;
        return Resposta::certo({{"entregue", cabe}, {"faltou", q - cabe}});
    });
    criar("mensagem.anunciar", R"({"parametros":{"texto":{"tipo":"texto","min":1,"obrigatorio":true},"onde":{"tipo":"texto","valores":["tela","chat"],"padrao":"tela"}}})", [](const Json& d) { w->anuncios.push_back(d["onde"].get<S>() + ": " + d["texto"].get<S>()); return Resposta::certo(); });
    criar("mensagem.avisar", "{\"parametros\":{" + J + R"(,"texto":{"tipo":"texto","min":1,"obrigatorio":true}}})", [](const Json& d) { w->avisos.push_back({d["jogador"], d["texto"]}); return Resposta::certo(); });
    criar("mensagem.janela", "{\"parametros\":{" + J + R"(,"texto":{"tipo":"texto","obrigatorio":true},"titulo":{"tipo":"texto","padrao":""}}})", [](const Json& d) { w->janelas.push_back({d["jogador"], d["titulo"].get<S>() + "|" + d["texto"].get<S>()}); return Resposta::certo(); });
    if (!vizinhos) return;
    criar("kits.dar", "{\"parametros\":{" + J + R"(,"kit":{"tipo":"texto","obrigatorio":true}}})", [](const Json& d) {
        if (d["kit"] != "vip") return Resposta::falha(404, "kit_desconhecido", "não existe o kit");
        w->kits.push_back(d["jogador"]);
        return Resposta::certo();
    });
    criar("identidade.dar_titulo", R"({"parametros":{"uid":{"tipo":"texto","obrigatorio":true},"titulo":{"tipo":"texto","obrigatorio":true},"tempo":{"tipo":"texto","obrigatorio":true}}})", [](const Json& d) { return Resposta::certo({{"novo", w->titulos[d["uid"]].insert(d["titulo"].get<S>()).second}}); });
    criar("identidade.tirar_titulo", R"({"parametros":{"uid":{"tipo":"texto","obrigatorio":true},"titulo":{"tipo":"texto","obrigatorio":true}}})", [](const Json& d) { return w->titulos[d["uid"]].erase(d["titulo"]) ? Resposta::certo() : Resposta::falha(404, "nao_tem_titulo", "não tem"); });
}

static const S COMANDOS = "/tmp/m/AladoComandos", EU = "/tmp/m/AladoPrestigio", CONFIG = EU + "/config.json", DADOS = EU + "/dados/prestigio.json";
static bool tem(const S& onde, const S& t) { return onde.find(t) != S::npos; }
static bool no_log(const S& t) { return std::any_of(w->log.begin(), w->log.end(), [&](const auto& x) { return tem(x, t); }); }
static S ler(const S& p)
{
    std::ostringstream o;
    o << std::ifstream(p, std::ios::binary).rdbuf();
    return o.str();
}
static Json json_de(const S& p) { return Json::parse(ler(p), nullptr, true, true); }
static void escrever(const S& p, const S& t) { std::filesystem::create_directories(std::filesystem::path(p).parent_path()), std::ofstream(p, std::ios::binary) << t; }
static void limpar() { w->avisos.clear(), w->janelas.clear(), w->anuncios.clear(), w->eventos.clear(); }
static void tarefas()
{
    for (int i = 0; i < 5 && !w->tarefas.empty(); ++i)
    {
        auto t = std::move(w->tarefas);
        w->tarefas.clear();
        for (const auto& [f, meu] : t) f(meu);
    }
}
static S digita(const S& uid, const S& texto)
{
    limpar();
    Digitou d{uid, texto};
    AladoChamada c{&d, &d, nullptr, 0};
    w->chat(&c, w->chat_meu);
    if (!c.cancelada) return "(chat)";
    tarefas();
    S r;
    for (const auto& [u, x] : w->janelas) r += "[" + x + "]";
    for (const auto& [u, x] : w->avisos) r += (r.empty() ? "" : " / ") + (u == uid ? x : "(outro) " + x);
    return r;
}
static void passar(int segundos)
{
    for (; segundos > 0; --segundos)
    {
        g_ms += 1000;
        for (size_t i = 0; i < w->relogios.size(); ++i) if (w->relogios[i].proximo <= g_ms) w->relogios[i].proximo = g_ms + w->relogios[i].ms, w->relogios[i].f(w->relogios[i].meu);
    }
    tarefas();
}
static bool ligar_um(AladoModulo& m, const S& pasta, const Json& config)
{
    static int n = 0;
    m = {m.nome, config.dump(), pasta};
    const S copia = "/tmp/modulo-" + std::to_string(++n) + ".so"; // o módulo é um por processo: cada partida carrega uma cópia
    std::filesystem::copy_file(pasta + "/modulo.so", copia, std::filesystem::copy_options::overwrite_existing);
    void* l = dlopen(copia.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (!l) return std::cout << dlerror() << "\n", false;
    const bool certo = reinterpret_cast<AladoIniciarFn>(dlsym(l, "alado_modulo_iniciar"))(&API, &m) == 1;
    std::filesystem::remove(copia);
    return certo;
}
static void entra(const S& uid) { w->online.insert(uid), evento("jogador.entrou", {{"uid", uid}, {"nome", g.mundo[uid].nome}}), evento("jogador.pronto", {{"uid", uid}, {"nome", g.mundo[uid].nome}}), tarefas(); }
static void sai(const S& uid) { w->online.erase(uid), evento("jogador.saiu", {{"uid", uid}, {"nome", g.mundo[uid].nome}}); }
// Uma partida: um core de mentira novo e os dois módulos. O mundo (g.mundo) e a pasta dados continuam
static void ligar(const Json& config, bool vizinhos = true, bool entram = true)
{
    delete w;
    w = new Mundo;
    g_ms += 60000, g.limite = 50; // o limite volta ao do jogo a cada partida
    w->vizinhos = vizinhos;
    acoes_do_core(vizinhos);
    w->m.nome = "comandos", w->eu.nome = "prestigio";
    Json c = json_de(COMANDOS + "/config.json");
    c["grupos"] = {{"admin", {ADM}}}, c["intervalo_ms"] = 0;
    CONFERE(ligar_um(w->m, COMANDOS, c));
    escrever(CONFIG, config.dump());
    CONFERE(ligar_um(w->eu, EU, config));
    evento("core.pronto", {{"versao", "1.0.0"}});
    if (entram) for (const auto& u : {ADM, ANA, BIA}) entra(u);
}
static Json dados(const S& acao, const Json& d = Json::object(), int codigo = 200)
{
    Json c;
    const int r = chamar(acao, d, &c);
    if (r != codigo) std::cout << acao << ": " << c.dump() << "\n";
    IGUAL(std::to_string(r), std::to_string(codigo));
    return r == 200 ? c["dados"] : c;
}
static int prestigios(const S& uid) { return w->servico->prestigios(uid.c_str()); }
static double golpe(prestigio::Lado b, prestigio::Lado a, const S& ub, const S& ua)
{
    g.golpe = {true, b, a, ub, ua, nullptr}, g.fator = 1;
    Digitou d{ub, ""};
    AladoChamada c{&d, &d, nullptr, 0};
    for (const auto& x : w->ganchos) if (tem(x.funcao, "ToServer_ToNPC")) { CONFERE(x.fase == ALADO_VALOR && x.ordem == 300); x.f(&c, x.meu); }
    CONFERE(!c.cancelada);
    return std::round(g.fator * 10000) / 10000;
}
static void clique(const S& uid)
{
    Digitou d{uid, ""};
    AladoChamada c{&d, &d, nullptr, 0};
    for (const auto& x : w->ganchos) if (tem(x.funcao, "AddPlayerStatusPoint")) x.f(&c, x.meu);
    tarefas();
}
static Pessoa alto(const S& nome) // 79 pontos do nível 80 + 5 que um admin deu; 3 extras de elixir em ataque
{
    Pessoa p;
    p.nome = nome, p.nivel = 80, p.xp = total_de(80) + 500, p.livres = 4, p.normais = {30, 10, 30, 5, 5}, p.extras = {0, 0, 3, 0, 0}, p.tecnologia = 200;
    p.itens["Wood"] = 100;
    return p;
}
static void novo_mundo() { std::filesystem::remove_all(EU + "/dados"), g.mundo = {{ADM, {}}, {ANA, alto("Ana")}, {BIA, alto("Bia Lima")}}, g.mundo[ADM].nome = "Chefe", g.salvo = 0, g.falta.clear(), g.mortos.clear(); }
static void bonus(const S& nome, const Json& j) { escrever(EU + "/bonus/" + nome + ".json", j.dump()); }
static S mostra(const S& uid) // nível, livres, normais, extras, tecnologia
{
    const Pessoa& p = g.mundo[uid];
    S r = std::to_string(p.nivel) + " livres " + std::to_string(p.livres) + " normais";
    for (const int x : p.normais) r += " " + std::to_string(x);
    r += " extras";
    for (const int x : p.extras) r += " " + std::to_string(x);
    return r + " tec " + std::to_string(p.tecnologia);
}
static S codigo(const S& janela) { const size_t i = janela.rfind("subir "); return i == S::npos ? "" : janela.substr(i + 6, 4); }
static S quais_eventos()
{
    S r;
    for (const auto& [n, d] : w->eventos) if (n.rfind("prestigio.", 0) == 0) r += (r.empty() ? "" : " ") + n.substr(10);
    return r;
}

int main()
{
    std::cout << std::unitbuf;
    namespace fs = std::filesystem;
    fs::create_directories("/tmp/m");
    fs::copy("/comandos/saida/AladoComandos", COMANDOS, fs::copy_options::recursive);
    fs::copy("/repo/AladoPrestigio", EU, fs::copy_options::recursive);
    fs::copy_file("/tmp/modulo.so", EU + "/modulo.so");
    const Json FABRICA = json_de(CONFIG);
    using namespace prestigio;
    Json c, d;

    // --- De fábrica: nada muda, e nenhum comando de jogador existe
    novo_mundo(), ligar(FABRICA);
    const S ANTES = mostra(ANA);
    CONFERE(no_log("prestigio: nenhuma parte ligada")), CONFERE(!no_log("config.json")), CONFERE(w->servico && w->servico->tamanho == sizeof(AladoPrestigio) && prestigios(ANA) == 0);
    CONFERE(w->ganchos.empty() && g.limite == 50 && w->xp.empty());
    CONFERE(!tem(digita(ADM, "!ajuda"), "!prestigio ")), CONFERE(tem(digita(ANA, "!prestigiorecarregar"), "não pode usar")), CONFERE(tem(digita(ADM, "!prestigiorecarregar"), "Recarregado: nenhuma parte ligada."));
    IGUAL(dados("prestigio.fazer", {{"jogador", ANA}}, 409)["erro"].get<S>(), "desligado"), IGUAL(mostra(ANA), ANTES);
    passar(120), IGUAL(mostra(ANA), ANTES), CONFERE(!fs::exists(DADOS));

    // --- Ligado por completo
    c = FABRICA;
    for (const char* p : {"fazer", "pontos", "xp", "ranking"}) c[p]["ativo"] = true;
    c["fazer"]["custo"] = {{{"item", "Wood"}, {"quantidade", {10, 20}}}}, c["avisos"]["para_todos"] = "chat", c["xp"]["porcento"] = {100, 80, 70};
    c["pontos"]["atributos"]["vida"] = {{"vale", 4}}, c["pontos"]["atributos"]["defesa"] = {{"porcento", 5}, {"maximo", 2}}, c["pontos"]["limite_do_jogo"] = 200, c["pontos"]["completar_normais"] = true, c["pontos"]["jogador_pode_refazer"] = true;
    for (const char* x : {"pontos", "defesa", "ataque", "esferas"}) fs::remove(EU + "/bonus/" + x + ".json");
    bonus("pontos", {{"ativo", true}, {"tipo", "pontos_de_atributo"}, {"por_prestigio", 5}});
    bonus("dano", {{"ativo", true}, {"tipo", "mais_dano"}, {"por_prestigio", 10}, {"em", {"selvagem"}}});
    bonus("esferas", {{"ativo", true}, {"tipo", "item"}, {"item", "PalSphere"}, {"nome", "Esfera"}, {"por_prestigio", {3, 4}}});
    bonus("kit", {{"ativo", true}, {"tipo", "kit"}, {"kit", "vip"}, {"do_prestigio", 1}, {"ate_o_prestigio", 1}});
    bonus("titulo", {{"ativo", true}, {"tipo", "titulo"}, {"titulo", "lenda"}, {"do_prestigio", 2}});
    novo_mundo(), ligar(c);
    CONFERE(no_log("fazer prestígio no último nível; pontos de atributo; XP por prestígio; ranking; bônus: dano, esferas, kit, pontos, titulo"));
    passar(5), CONFERE(g.limite == 200);
    S t = digita(ANA, "!prestigio");
    CONFERE(tem(t, "Prestígio 0 de 10") && tem(t, "digite !prestigio subir") && tem(t, "- 5 pontos de prestígio") && tem(t, "- +10% de dano") && tem(t, "- 3x Esfera") && tem(t, "- Kit vip") && tem(t, "- XP: você ganha 80%") && !tem(t, "lenda"));
    t = digita(ANA, "!prestigio subir");
    CONFERE(tem(t, "[Fazer o prestígio 1|Você volta do nível 80 ao nível 1.") && tem(t, "Custa: 10x Madeira") && tem(t, "em até 1 min")), IGUAL(mostra(ANA), ANTES);
    const S cod = codigo(t);
    CONFERE(cod.size() == 4);
    CONFERE(tem(digita(ANA, "!prestigio subir 99999"), "O código não é esse")), CONFERE(tem(digita(ANA, "!prestigio subir " + cod), "O código não é esse")), CONFERE(prestigios(ANA) == 0);
    t = codigo(digita(ANA, "!prestigio subir")), passar(61), CONFERE(tem(digita(ANA, "!prestigio subir " + t), "já venceu")), CONFERE(prestigios(ANA) == 0);
    t = codigo(digita(ANA, "!prestigio subir")), t = digita(ANA, "!prestigio subir " + t);
    CONFERE(tem(t, "Prestígio 1! Você voltou ao nível 1.")), CONFERE(tem(t, "você recebeu 3x Esfera")), CONFERE(tem(t, "você recebeu Kit vip") || tem(t, "você recebeu vip"));
    // os 5 pontos por fora ficaram, os de elixir também, e a tecnologia desceu como no core
    IGUAL(mostra(ANA), "1 livres 5 normais 0 0 0 0 0 extras 0 0 3 0 0 tec 42"), CONFERE(g.mundo[ANA].itens["Wood"] == 90 && g.mundo[ANA].itens["PalSphere"] == 3 && w->kits.size() == 1 && g.mundo[ANA].captura == 2 && g.mundo[ANA].antiga == 3);
    IGUAL(quais_eventos(), "feito entrega entrega"), CONFERE(w->anuncios.size() == 1 && w->anuncios[0] == "chat: Ana alcançou o prestígio 1!"), CONFERE(w->xp[ANA] == 0.8 && prestigios(ANA) == 1 && w->servico->maximo() == 10);
    CONFERE(w->eventos[0].second["texto"] == "Ana alcançou o prestígio 1!" && w->eventos[0].second["nivel_antes"] == 80 && w->eventos[0].second["hora"].get<S>().size() == 19);
    CONFERE(tem(digita(ANA, "!prestigio subir"), "Falta chegar ao último nível do jogo")), CONFERE(!w->registros.empty());

    // --- Os pontos de prestígio
    CONFERE(tem(digita(ANA, "!prestigio sorte 1"), "Os atributos são: vida, stamina, ataque, trabalho, peso, defesa.")), CONFERE(tem(digita(ANA, "!prestigio vida 6"), "Você tem 5 pontos de prestígio livres."));
    IGUAL(digita(ANA, "!prestigio vida 2"), "Vida: 2 pontos de prestígio. Restam 3."), IGUAL(digita(ANA, "!prestigio força"), "Ataque: 1 pontos de prestígio. Restam 2."), IGUAL(mostra(ANA), "1 livres 5 normais 0 0 0 0 0 extras 8 0 4 0 0 tec 42");
    CONFERE(tem(digita(ANA, "!prestigio defesa 2"), "Restam 0")), CONFERE(w->servico->pontos(ANA.c_str(), ALADO_PRESTIGIO_VIDA) == 2);
    t = digita(ANA, "!prestigio"), CONFERE(tem(t, "- Vida: 2 (+800)") && tem(t, "- Ataque: 1 (+2)") && tem(t, "- Defesa: 2 de 2 (-10% de dano recebido)"));
    // dano: +10% em selvagem; -10% vindo de qualquer um; nada no Pal dele, nada entre outros
    CONFERE(golpe(JOGADOR, SELVAGEM, ANA, "") == 1.1 && golpe(JOGADOR, JOGADOR, ANA, BIA) == 1 && golpe(PAL_EM_CAMPO, SELVAGEM, ANA, "") == 1 && golpe(SELVAGEM, JOGADOR, "", ANA) == 0.9 && golpe(JOGADOR, JOGADOR, BIA, ANA) == 0.9 && golpe(SELVAGEM, PAL_EM_CAMPO, "", ANA) == 1 && golpe(JOGADOR, SELVAGEM, BIA, "") == 1);
    CONFERE(w->servico->dano(ANA.c_str(), ALADO_PRESTIGIO_JOGADOR, ALADO_PRESTIGIO_SELVAGEM) == 1.1 && w->servico->dano_recebido(ANA.c_str(), ALADO_PRESTIGIO_SELVAGEM, ALADO_PRESTIGIO_JOGADOR) == 0.9 && w->servico->dano("x", 0, 3) == 1 && w->servico->dano(nullptr, 0, 99) == 1 && w->servico->pontos(nullptr, 77) == 0);
    IGUAL(digita(ANA, "!prestigio refazer"), "Os seus pontos de prestígio estão livres: 5."), IGUAL(mostra(ANA), "1 livres 5 normais 0 0 0 0 0 extras 0 0 3 0 0 tec 42");
    digita(ANA, "!prestigio vida 5"), IGUAL(mostra(ANA), "1 livres 5 normais 0 0 0 0 0 extras 20 0 3 0 0 tec 42");
    // elixir tomado depois: entra por cima dos do módulo, e não some
    g.mundo[ANA].extras[0] = 21, digita(ADM, "!prestigiorecarregar"), IGUAL(mostra(ANA), "1 livres 5 normais 0 0 0 0 0 extras 21 0 3 0 0 tec 42");

    // --- A tela do jogo para em 50 - extras: com 21 extras, ela só deixa pôr 29
    g.mundo[ANA].normais[0] = 28, g.mundo[ANA].livres = 30, clique(ANA), IGUAL(mostra(ANA), "1 livres 30 normais 28 0 0 0 0 extras 21 0 3 0 0 tec 42");
    g.mundo[ANA].normais[0] = 29, g.mundo[ANA].livres = 29, limpar(), clique(ANA), IGUAL(mostra(ANA), "1 livres 9 normais 49 0 0 0 0 extras 21 0 3 0 0 tec 42"); // só os 20 que são do prestígio; o 1 de elixir conta como no jogo
    CONFERE(w->avisos.size() == 1 && w->avisos[0].second == "Vida: 49 pontos normais. Restam 9.");
    IGUAL(digita(ANA, "!meuspontos vida 5"), "Vida: 50 pontos normais. Restam 8."), CONFERE(tem(digita(ANA, "!meuspontos vida"), "já tem os 50")), CONFERE(tem(digita(ANA, "!meuspontos defesa"), "Os atributos são: vida, stamina, ataque, trabalho, peso.")), CONFERE(tem(digita(ANA, "!meuspontos"), "Você tem 8."));
    g.mundo[ANA].normais[0] = 60, g.mundo[ANA].livres = 0, clique(ANA), IGUAL(mostra(ANA), "1 livres 10 normais 50 0 0 0 0 extras 21 0 3 0 0 tec 42"); // pedido forjado: além da tela não vale
    g.mundo[ANA].normais[0] = 40, g.mundo[ANA].livres = 0, passar(60), ganha_xp(g.mundo[ANA], total_de(3)), limpar(), passar(60); // subiu jogando: o ponto novo vai sozinho
    CONFERE(g.mundo[ANA].nivel == 3 && g.mundo[ANA].normais[0] == 42 && g.mundo[ANA].livres == 0);

    // --- O segundo: título, custo 20, sem item, sem espaço, em combate, montado, zona, morto
    g.mundo[ANA] = alto("Ana"), g.mundo[ANA].extras = {21, 0, 3, 0, 0}, g.mundo[ANA].itens["Wood"] = 19;
    CONFERE(tem(digita(ANA, "!prestigio subir"), "Falta 1x Madeira.")), CONFERE(dados("prestigio.pode", {{"jogador", ANA}})["motivo"] == "falta_item"), g.mundo[ANA].itens["Wood"] = 20;
    w->combate = 33, CONFERE(tem(digita(ANA, "!prestigio subir"), "Em combate não dá. Espere 33 s.")), w->combate = 0;
    g.mortos.insert(ANA), CONFERE(tem(digita(ANA, "!prestigio subir"), "de pé")), g.mortos.clear();
    c["fazer"]["nao_pode"]["montado"] = true, c["fazer"]["so_nas_zonas"] = {"templos"}, escrever(CONFIG, c.dump()), dados("prestigio.recarregar");
    w->montados.insert(ANA), CONFERE(tem(digita(ANA, "!prestigio subir"), "Desça da montaria")), w->montados.clear(), CONFERE(tem(digita(ANA, "!prestigio subir"), "Aqui não dá")), w->zona = "arena", CONFERE(tem(digita(ANA, "!prestigio subir"), "Aqui não dá")), w->zona = "templo-1", CONFERE(tem(digita(ANA, "!prestigio subir"), "Custa: 20x Madeira"));
    c["fazer"]["so_nas_zonas"] = Json::array(), c["fazer"]["nao_pode"]["montado"] = false, c["fazer"]["espera"] = "1h", escrever(CONFIG, c.dump()), dados("prestigio.recarregar"), CONFERE(tem(digita(ANA, "!prestigio subir"), "só daqui a"));
    w->cabem = 2, limpar(), d = dados("prestigio.fazer", {{"jogador", ANA}, {"sem_espera", true}});
    CONFERE(d["prestigio"] == 2 && d["nivel"] == 1 && g.mundo[ANA].itens["Wood"] == 0 && g.mundo[ANA].itens["PalSphere"] == 2 && w->titulos[ANA].count("lenda") == 1 && w->kits.size() == 1);
    CONFERE(std::any_of(w->avisos.begin(), w->avisos.end(), [](const auto& x) { return x.second == "Esvazie o inventário: Esfera do seu prestígio está esperando."; })), CONFERE(dados("prestigio.ver", {{"jogador", "Ana"}})["entregas"][0]["quantidade"] == 2);
    w->cabem = 100, passar(30), CONFERE(g.mundo[ANA].itens["PalSphere"] == 4 && dados("prestigio.ver", {{"jogador", ANA}})["entregas"].empty()), passar(90), CONFERE(g.mundo[ANA].itens["PalSphere"] == 4);

    // --- Ranking e admin
    dados("prestigio.dar", {{"jogador", "Bia"}, {"quantos", 2}, {"com_entregas", false}}), CONFERE(prestigios(BIA) == 2 && g.mundo[BIA].nivel == 80 && g.mundo[BIA].itens["PalSphere"] == 0);
    t = digita(BIA, "!prestigioranking"), CONFERE(tem(t, "Ranking de prestígio|1. Bia Lima: prestígio 2") || tem(t, "|1. Ana: prestígio 2")), CONFERE(dados("prestigio.ranking").size() == 2);
    CONFERE(tem(digita(ADM, "!prestigioadmin ver \"Bia Lima\""), "[Bia Lima|Prestígio 2")), CONFERE(tem(digita(ADM, "!prestigioadmin voar Ana"), "use ver, dar")), CONFERE(tem(digita(ANA, "!prestigioadmin dar Ana 5"), "não pode usar"));
    digita(ADM, "!prestigioadmin tirar Bia 2"), CONFERE(prestigios(BIA) == 0 && w->titulos[BIA].empty() && !w->xp.count(BIA)), dados("prestigio.definir", {{"jogador", BIA}, {"prestigio", 11}}, 400), dados("prestigio.dar", {{"jogador", "ninguém"}}, 404);
    w->titulos[BIA].insert("lenda"), digita(ADM, "!prestigioadmin dar Bia 2"), digita(ADM, "!prestigioadmin tirar Bia 2"), CONFERE(w->titulos[BIA].count("lenda") == 1); // o que ela já tinha não é do prestígio
    dados("prestigio.desfazer", {{"jogador", BIA}}, 409);
    const int TINHA = g.mundo[BIA].itens["PalSphere"];
    sai(BIA), dados("prestigio.dar", {{"jogador", BIA}}), CONFERE(prestigios(BIA) == 1 && g.mundo[BIA].itens["PalSphere"] == TINHA), entra(BIA), CONFERE(g.mundo[BIA].itens["PalSphere"] == TINHA + 3);

    // --- Desfazer o segundo da Ana, com ela no nível 4
    ganha_xp(g.mundo[ANA], total_de(4)), g.mundo[ANA].livres += 2; // +2 por fora
    d = dados("prestigio.desfazer", {{"jogador", ANA}});
    IGUAL(mostra(ANA), "80 livres 6 normais 30 10 30 5 5 extras 21 0 3 0 0 tec 200"), CONFERE(g.mundo[ANA].xp == total_de(80) && g.mundo[ANA].itens["Wood"] == 20 && prestigios(ANA) == 1 && w->titulos[ANA].empty() && w->xp[ANA] == 0.8);
    CONFERE(dados("prestigio.historico", {{"jogador", ANA}}).size() == 1);

    // --- Recarregar com erro não tira nada de ninguém
    bonus("dano", {{"ativo", true}, {"tipo", "mais_dno"}}), dados("prestigio.recarregar", Json::object(), 422), CONFERE(golpe(JOGADOR, SELVAGEM, ANA, "") == 1.1);
    bonus("dano", {{"ativo", true}, {"tipo", "mais_dano"}, {"por_prestigio", 20}, {"em", {"selvagem"}}}), dados("prestigio.recarregar"), CONFERE(golpe(JOGADOR, SELVAGEM, ANA, "") == 1.2);
    escrever(CONFIG, "{ \"ativo\": true, }"), dados("prestigio.recarregar", Json::object(), 422), escrever(CONFIG, c.dump());
    // desligar o "pontos" devolve o personagem como era, e ligar põe de novo; o limite do jogo também volta
    Json sem = c;
    sem["pontos"]["ativo"] = false, escrever(CONFIG, sem.dump()), dados("prestigio.recarregar"), IGUAL(mostra(ANA), "80 livres 6 normais 30 10 30 5 5 extras 1 0 3 0 0 tec 200"), passar(10), CONFERE(g.limite == 50);
    escrever(CONFIG, c.dump()), dados("prestigio.recarregar"), IGUAL(mostra(ANA), "80 livres 6 normais 30 10 30 5 5 extras 21 0 3 0 0 tec 200");
    sem = c, sem["ativo"] = false, escrever(CONFIG, sem.dump()), dados("prestigio.recarregar"), IGUAL(mostra(ANA), "80 livres 6 normais 30 10 30 5 5 extras 1 0 3 0 0 tec 200"), CONFERE(w->xp.empty() && golpe(JOGADOR, SELVAGEM, ANA, "") == 1);
    escrever(CONFIG, c.dump()), dados("prestigio.recarregar");

    // --- Reiniciar: tudo volta igual, e nada é dado duas vezes
    g.salvo = g_ms + 1, sai(ANA), sai(BIA);
    const auto MUNDO = g.mundo;
    ligar(c), IGUAL(mostra(ANA), "80 livres 0 normais 36 10 30 5 5 extras 21 0 3 0 0 tec 200"), CONFERE(prestigios(ANA) == 1 && prestigios(BIA) == 1 && w->xp[ANA] == 0.8 && g.mundo[BIA].itens["PalSphere"] == TINHA + 3 && w->kits.empty());

    // --- A queda do servidor em cada passo de um prestígio. Cada ação que o módulo chama é uma foto do disco
    c["fazer"]["espera"] = "0s";
    novo_mundo(), g.mundo[ANA].extras = {}, ligar(c);
    const auto COMECO = g.mundo;
    std::vector<std::pair<S, S>> fotos;
    w->a_cada_acao = [&](const S& a) { fotos.push_back({a, ler(DADOS)}); };
    g.salvo = g_ms;
    g_ms += 5000, dados("prestigio.fazer", {{"jogador", ANA}}), w->a_cada_acao = nullptr;
    const auto FIM = g.mundo;
    const S DISCO = ler(DADOS);
    const int64_t SALVO_ANTES = g.salvo, SALVO_DEPOIS = g_ms + 1000;
    fotos.push_back({"(fim)", DISCO});
    CONFERE(fotos.size() > 10 && FIM.at(ANA).nivel == 1);
    const auto reabre = [&](const S& disco, const std::map<S, Pessoa>& mundo, int64_t salvo) {
        fs::remove_all(EU + "/dados");
        if (!disco.empty()) escrever(DADOS, disco);
        g.mundo = mundo, g.salvo = salvo, ligar(c);
    };
    int em_andamento = 0;
    for (const auto& [acao, disco] : fotos)
    {
        // o mundo salvo é de antes: o jogador tem o nível, a madeira e nenhum prêmio. Nunca um prestígio de graça, nunca nível perdido
        reabre(disco, COMECO, SALVO_ANTES);
        if (prestigios(ANA) != 0 || g.mundo[ANA].nivel != 80 || g.mundo[ANA].itens["Wood"] != 100 || g.mundo[ANA].itens["PalSphere"] != 0 || mostra(ANA) != "80 livres 4 normais 30 10 30 5 5 extras 0 0 0 0 0 tec 200") ++erradas, std::cout << "ERRO: queda em " << acao << ", mundo de antes: " << prestigios(ANA) << " prestígios, " << mostra(ANA) << "\n";
        else ++certas;
        // e pode fazer de novo, uma vez
        dados("prestigio.fazer", {{"jogador", ANA}}), CONFERE(prestigios(ANA) == 1 && g.mundo[ANA].itens["Wood"] == 90 && g.mundo[ANA].itens["PalSphere"] == 3);
        // o mundo foi salvo depois, e o disco do módulo ficou no meio (gravação que falhou): o prestígio é dele, uma vez só
        if (disco.empty() || !tem(disco, "andamento")) continue;
        ++em_andamento;
        auto sem_premio = FIM;
        sem_premio[ANA].itens["PalSphere"] = 0;
        reabre(disco, sem_premio, SALVO_DEPOIS);
        if (prestigios(ANA) != 1 || g.mundo[ANA].nivel != 1 || g.mundo[ANA].itens["PalSphere"] != 3 || g.mundo[ANA].livres != 5) ++erradas, std::cout << "ERRO: queda em " << acao << ", mundo de depois: " << prestigios(ANA) << " prestígios, " << mostra(ANA) << "\n";
        else ++certas;
        g.salvo = g_ms + 1, ligar(c), CONFERE(prestigios(ANA) == 1 && g.mundo[ANA].itens["PalSphere"] == 3);
    }
    CONFERE(em_andamento >= 3);
    reabre(DISCO, FIM, SALVO_DEPOIS), CONFERE(prestigios(ANA) == 1 && g.mundo[ANA].itens["PalSphere"] == 3), IGUAL(mostra(ANA), "1 livres 5 normais 0 0 0 0 0 extras 0 0 0 0 0 tec 42");
    // o aviso do que voltou
    reabre(DISCO, COMECO, SALVO_ANTES), CONFERE(no_log("o mundo que o servidor abriu é de antes de fazer o prestígio 1 de Ana")), CONFERE(tem(quais_eventos(), "voltou"));
    reabre(DISCO, COMECO, 0), CONFERE(prestigios(ANA) == 0); // sem saber quando o mundo foi salvo

    // --- E em cada passo do desfazer
    reabre(DISCO, FIM, SALVO_DEPOIS), passar(5), g.salvo = g_ms;
    const auto UM = g.mundo;
    fotos.clear(), w->a_cada_acao = [&](const S& a) { fotos.push_back({a, ler(DADOS)}); };
    g_ms += 5000, dados("prestigio.desfazer", {{"jogador", ANA}}), w->a_cada_acao = nullptr;
    const auto ZERO = g.mundo;
    CONFERE(ZERO.at(ANA).nivel == 80 && ZERO.at(ANA).itens.at("Wood") == 100), IGUAL(mostra(ANA), "80 livres 4 normais 30 10 30 5 5 extras 0 0 0 0 0 tec 200");
    fotos.push_back({"(fim)", ler(DADOS)});
    const int64_t SD = g.salvo, SZ = g_ms + 1000;
    for (const auto& [acao, disco] : fotos)
    {
        reabre(disco, UM, SD);
        if (prestigios(ANA) != 1 || g.mundo[ANA].nivel != 1) ++erradas, std::cout << "ERRO: queda ao desfazer em " << acao << ", mundo de antes: " << prestigios(ANA) << ", " << mostra(ANA) << "\n"; else ++certas;
        if (!tem(disco, "andamento")) continue;
        reabre(disco, ZERO, SZ);
        if (prestigios(ANA) != 0 || g.mundo[ANA].nivel != 80) ++erradas, std::cout << "ERRO: queda ao desfazer em " << acao << ", mundo de depois: " << prestigios(ANA) << ", " << mostra(ANA) << "\n"; else ++certas;
    }

    // --- O jogo recusa no meio: o que foi cobrado volta
    novo_mundo(), ligar(c), w->falha = "jogador.mudar_nivel", dados("prestigio.fazer", {{"jogador", ANA}}, 503), IGUAL(mostra(ANA), ANTES), CONFERE(g.mundo[ANA].itens["Wood"] == 100 && prestigios(ANA) == 0);
    w->falha = "", dados("prestigio.fazer", {{"jogador", ANA}}), CONFERE(prestigios(ANA) == 1);
    w->falha = "jogador.mudar_nivel", dados("prestigio.desfazer", {{"jogador", ANA}}, 503), CONFERE(prestigios(ANA) == 1 && g.mundo[ANA].nivel == 1), w->falha = "";
    // os pontos não entraram na hora: entram depois
    novo_mundo(), ligar(c), w->falha = "jogador.mudar_atributos", dados("prestigio.fazer", {{"jogador", ANA}}), CONFERE(g.mundo[ANA].livres == 0), w->falha = "", passar(30), CONFERE(g.mundo[ANA].livres == 5 && prestigios(ANA) == 1);
    // leitura sem sentido: não mexe
    novo_mundo(), ligar(c), g.mundo[ANA].livres = 65535, dados("prestigio.fazer", {{"jogador", ANA}}, 503), CONFERE(g.mundo[ANA].nivel == 80 && no_log("não mexo nele"));
    // pasta sem permissão de gravar: não faz
    novo_mundo(), ligar(c), fs::create_directories(DADOS + ".novo"), dados("prestigio.fazer", {{"jogador", ANA}}, 503), IGUAL(mostra(ANA), ANTES), CONFERE(no_log("não consegui gravar")), fs::remove_all(DADOS + ".novo");
    // arquivo estragado: fica como está, e ninguém faz
    escrever(DADOS, "{\"jogadores\":{"), ligar(c), dados("prestigio.fazer", {{"jogador", ANA}}, 503), dados("prestigio.dar", {{"jogador", ANA}}, 503), passar(60), IGUAL(ler(DADOS), "{\"jogadores\":{"), CONFERE(no_log("não dá para ler"));

    // --- O que fica, por chave; volta a outro nível; sem confirmar; máximo
    Json k = c;
    k["fazer"]["ao_fazer"] = {{"pontos_de_atributo", "ficam"}, {"pontos_de_tecnologia", "ficam"}}, k["fazer"]["volta_ao_nivel"] = 20, k["fazer"]["nivel"] = 50, k["fazer"]["maximo"] = 1, k["fazer"]["confirmar"] = {{"ativo", false}}, k["fazer"]["custo"] = Json::array();
    novo_mundo(), ligar(k), CONFERE(tem(digita(ANA, "!prestigio subir"), "Você voltou ao nível 20.")), IGUAL(mostra(ANA), "20 livres 4 normais 30 10 30 5 5 extras 0 0 3 0 0 tec 200"), CONFERE(tem(digita(ANA, "!prestigio subir"), "Você já fez os 1 prestígios"));
    // --- Sem os vizinhos: continua, e diz o que falta
    novo_mundo(), ligar(c, false), CONFERE(no_log("precisa do alado-progresso")), dados("prestigio.fazer", {{"jogador", ANA}}), CONFERE(prestigios(ANA) == 1 && no_log("o alado-kits não está instalado") && g.mundo[ANA].itens["PalSphere"] == 3);
    d = dados("prestigio.diagnostico"), CONFERE(d["servicos"]["pvp"] == false && d["entregas_esperando"] == 1 && d["ganchos"]["golpe"] == true);
    // --- O jogo mudou: nada quebra, e nada é feito
    novo_mundo(), g.falta = {"SetExStatusPoint"}, ligar(c), CONFERE(no_log("esta versão do jogo mudou")), dados("prestigio.fazer", {{"jogador", ANA}}, 503), CONFERE(w->ganchos.empty()), IGUAL(mostra(ANA), ANTES);
    // --- 30 prestígios seguidos, subindo de novo: os pontos nunca encolhem nem crescem sozinhos
    Json longo = c;
    longo["fazer"]["maximo"] = 0, longo["fazer"]["custo"] = Json::array(), longo["pontos"]["limite_do_jogo"] = 1000;
    novo_mundo(), ligar(longo), g.mundo[ANA] = alto("Ana");
    for (int i = 1; i <= 30; ++i)
    {
        dados("prestigio.fazer", {{"jogador", ANA}}), passar(60);
        const Pessoa& p = g.mundo[ANA];
        int soma = p.livres;
        for (const int x : p.normais) soma += x;
        if (soma != 5 || p.extras[2] != 3) ++erradas, std::cout << "ERRO: no prestígio " << i << ": " << mostra(ANA) << "\n"; else ++certas;
        dados("prestigio.distribuir", {{"jogador", ANA}, {"atributo", "vida"}, {"quantos", 5}}), CONFERE(p.extras[0] == i * 20);
        ganha_xp(g.mundo[ANA], total_de(80)), passar(30);
    }
    CONFERE(MUNDO.size() == 3);

    std::cout << "modulo: " << certas << " certas, " << erradas << " erradas\n";
    return erradas != 0;
}
