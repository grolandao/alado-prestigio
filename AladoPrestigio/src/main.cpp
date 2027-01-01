// alado-prestigio: cuida do arquivo dos perfis, faz e desfaz o prestígio pelas ações do alado-core, e põe cada bônus no lugar dele.
#include <chrono>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <random>
#include <sstream>

#include <alado/alado.hpp>

#include "../include/alado_prestigio.h"
#include "../include/alado_progresso.h"
#include "../include/alado_pvp.h"
#include "../include/alado_zonas.h"
#include "jogo.hpp"
#include "leitor.hpp"
#include "regras.hpp"

using namespace prestigio;
using alado::Resposta;

namespace
{
    constexpr int ORDEM_DO_GOLPE = 300;    // ALADO_VALOR: depois do alado-ajustes (100 e 200), antes de quem lê o valor pronto (1000)
    constexpr size_t PAGINA = 950;         // a janela do jogo leva 1000 caracteres
    constexpr int64_t REPETIR_AVISO_MS = 600000;
    const char* const CLIQUE = "/Script/Pal.PalPlayerController:AddPlayerStatusPoint_ToServer";

    int64_t agora_ms() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count(); }
    std::string hora_de(int64_t ms)
    {
        const std::time_t t = static_cast<std::time_t>(ms / 1000);
        std::tm q{};
        localtime_r(&t, &q);
        char b[24];
        std::strftime(b, sizeof(b), "%Y-%m-%d %H:%M:%S", &q);
        return b;
    }
    bool ler_arquivo(const std::string& p, std::string& s)
    {
        std::ifstream f(p, std::ios::binary);
        if (!f) return false;
        std::ostringstream o;
        o << f.rdbuf();
        s = o.str();
        return true;
    }
    std::string texto_de(const Json& j, const char* k) { return j.is_object() && j.contains(k) && j[k].is_string() ? j[k].get<std::string>() : ""; }
    std::string mensagem_de(const Resposta& r) { return r.corpo.value("mensagem", r.erro()); }
    std::string n(int64_t v) { return std::to_string(v); }
    bool e_uid(const std::string& s) { return s.size() == 32 && s.find_first_not_of("0123456789ABCDEF") == std::string::npos; }
}

struct Prestigio : alado::Modulo
{
    Config c;
    std::map<std::string, Perfil> gente;  // por uid
    std::map<std::string, Dano> danos;    // só de quem tem bônus de dano
    std::set<std::string> conferidos;     // já vi nesta partida, e o perfil combina com o mundo
    std::set<std::string> na_casa;        // quem está no servidor, com o mundo carregado
    std::set<std::string> xp_posto, ditos;
    std::map<std::string, int> niveis;    // para notar quem subiu jogando
    std::map<std::string, std::string> nomes;
    std::map<std::string, int64_t> sem_lugar;
    struct Pedido { std::string codigo; int64_t ate; int numero; };
    std::map<std::string, Pedido> pedidos;
    std::vector<std::string> falta_regras, falta_pontos, falta_golpes;
    const AladoPvp* pvp = nullptr;
    const AladoZonas* zonas = nullptr;
    const AladoProgresso* progresso = nullptr;
    int64_t partida = 0, salvo = 0;
    int tela = 0, tique = 0; // tela: o limite de pontos por atributo que veio do jogo
    bool pode_gravar = true, sujo = false, falhou = false, gancho_golpe = false, gancho_clique = false;
    uint64_t golpes = 0, mudados = 0;
    static Prestigio*& eu() { static Prestigio* p = nullptr; return p; }

    void iniciar() override
    {
        eu() = this;
        partida = agora_ms(), salvo = jogo::mundo_salvo_ms();
        c = ler_config(config), ler_bonus_da_pasta(c);
        for (const auto& t : c.ruim) aviso(t);
        falta_regras = jogo::iniciar_regras(), falta_pontos = jogo::iniciar_pontos(), falta_golpes = jogo::iniciar_golpes();
        pvp = servico<AladoPvp>("pvp", ALADO_PVP_VERSAO), zonas = servico<AladoZonas>("zonas", ALADO_ZONAS_VERSAO), progresso = servico<AladoProgresso>("progresso", ALADO_PROGRESSO_VERSAO);
        carregar();
        criar_acoes(), criar_comandos(), publicar_servico(), criar_ganchos();
        for (const auto& t : avisos_da_configuracao()) aviso(t);
        refazer_danos(), por_xp_de_todos();

        ouvir("jogador.pronto", [this](const std::string&, const Json& d) { entrou(texto_de(d, "uid"), texto_de(d, "nome")); });
        ouvir("jogador.saiu", [this](const std::string&, const Json& d) { saiu(texto_de(d, "uid")); });
        a_cada(5000, [this] { passou(); });
        info(resumo());
    }

    // --- Configuração ------------------------------------------------------------------------------------------------------

    bool ligado() const { return c.ativo; }
    bool pontos_ligados() const { return c.ativo && c.pontos.ativo && falta_pontos.empty(); }
    std::string resumo() const
    {
        if (!c.ativo) return "desligado no config.json";
        std::vector<std::string> l, b;
        if (c.fazer.ativo) l.push_back("fazer prestígio" + (c.fazer.nivel ? " a partir do nível " + n(c.fazer.nivel) : std::string(" no último nível")));
        if (pontos_ligados()) l.push_back("pontos de atributo");
        if (c.xp.ativo && progresso) l.push_back("XP por prestígio");
        if (c.ranking.ativo) l.push_back("ranking");
        for (const auto& x : c.bonus) if (x.ativo) b.push_back(x.id);
        if (!b.empty()) l.push_back("bônus: " + juntar(b));
        return l.empty() ? "nenhuma parte ligada" : juntar(l, "; ");
    }
    std::vector<std::string> avisos_da_configuracao() const
    {
        std::vector<std::string> r;
        if (!c.ativo) return r;
        if (c.fazer.ativo && !falta_regras.empty()) r.push_back("esta versão do jogo mudou, e o prestígio não pode ser feito: " + juntar(falta_regras));
        if (c.pontos.ativo && !falta_pontos.empty()) r.push_back("esta versão do jogo mudou, e os pontos de prestígio ficam desligados: " + juntar(falta_pontos));
        if (c.muda_dano() && !falta_golpes.empty()) r.push_back("esta versão do jogo mudou, e os bônus de dano ficam desligados: " + juntar(falta_golpes));
        else if (c.muda_dano() && !gancho_golpe) r.push_back("os bônus de dano estavam desligados na partida: reinicie o servidor para eles valerem");
        if (c.pontos.ativo && c.pontos.completar && falta_pontos.empty() && !gancho_clique) r.push_back("o \"completar_normais\" estava desligado na partida: até reiniciar, ele só age quando o jogador entra ou sobe de nível");
        if (c.algum(Tipo::PONTOS) && !c.pontos.ativo) r.push_back("há bônus de pontos ligado, mas o \"pontos\" do config.json está desligado: ninguém recebe");
        if (c.pontos.ativo && !c.algum(Tipo::PONTOS)) r.push_back("o \"pontos\" está ligado, mas nenhum arquivo de bonus/ dá pontos");
        if (c.xp.ativo && !progresso) r.push_back("o \"xp\" está ligado, mas precisa do alado-progresso, que não está instalado: o XP fica igual");
        else if (c.xp.ativo && !progresso->pronto()) r.push_back("o \"xp\" está ligado, mas o alado-progresso não consegue mudar o XP nesta versão do jogo");
        if (!zonas && !(c.fazer.nao_nas_zonas.empty() && c.fazer.so_nas_zonas.empty())) r.push_back("\"nas_zonas\" e \"so_nas_zonas\" precisam do alado-zonas, que não está instalado: não valem");
        return r;
    }
    void ler_bonus_da_pasta(Config& x) const
    {
        std::vector<std::filesystem::path> l;
        std::error_code e;
        for (std::filesystem::directory_iterator i(pasta() + "/bonus", e), fim; !e && i != fim; i.increment(e))
            if (i->path().extension() == ".json" && i->path().stem().string()[0] != '_') l.push_back(i->path());
        std::sort(l.begin(), l.end());
        for (const auto& a : l)
        {
            std::string t;
            Json j;
            Bonus b;
            const std::string ruim = ler_arquivo(a.string(), t) ? ler_json(t, j) : "não consegui ler";
            if (!ruim.empty()) x.ruim.push_back("bonus/" + a.filename().string() + ": " + ruim + ". Este bônus fica de fora");
            else if (ler_bonus(a.stem().string(), j, b, x.ruim)) x.bonus.push_back(std::move(b));
        }
    }
    Resposta recarregar(const std::string& uid)
    {
        std::string t;
        Json j;
        std::string e = ler_arquivo(pasta() + "/config.json", t) ? ler_json(t, j) : "não consegui ler";
        if (e.empty() && !Json::accept(t, true)) e = "há uma vírgula sobrando antes de uma chave que fecha"; // o core não aceita: no próximo reinício o módulo não ligaria
        if (!e.empty()) return aviso("config.json: " + e), alado::falha(422, "config_invalido", "config.json: " + e + ". Nada mudou");
        Config nova = ler_config(j);
        ler_bonus_da_pasta(nova);
        if (std::any_of(nova.ruim.begin(), nova.ruim.end(), [](const auto& x) { return x.rfind("bonus/", 0) == 0; }) && !gente.empty())
        {
            // Um bônus que some por erro de digitação tiraria os pontos de quem está jogando
            for (const auto& x : nova.ruim) aviso(x);
            if (!uid.empty()) janela(uid, "AladoPrestigio", "Nada mudou. Corrija e recarregue:\n\n- " + juntar(nova.ruim, "\n- "));
            return alado::falha(422, "config_invalido", nova.ruim.front() + ". Nada mudou");
        }
        c = std::move(nova), ditos.clear();
        std::vector<std::string> l = c.ruim;
        const auto mais = avisos_da_configuracao();
        l.insert(l.end(), mais.begin(), mais.end());
        for (const auto& x : l) aviso(x);
        criar_comandos(), refazer_danos(), por_xp_de_todos();
        for (const auto& x : std::set<std::string>(na_casa)) acertar(x);
        if (!l.empty() && !uid.empty()) janela(uid, "AladoPrestigio", "Confira:\n\n- " + juntar(l, "\n- "));
        info("recarregado: " + resumo());
        return alado::certo({{"problemas", l}, {"mensagem", "Recarregado: " + resumo() + "."}});
    }

    // --- O arquivo --------------------------------------------------------------------------------------------------------------

    void carregar()
    {
        const std::string arq = pasta() + "/dados/prestigio.json";
        std::error_code e;
        if (!std::filesystem::exists(arq, e)) return;
        std::string t;
        try
        {
            if (!ler_arquivo(arq, t)) throw std::runtime_error("não consegui ler");
            const Json j = Json::parse(t);
            std::map<std::string, Perfil> l;
            for (const auto& [uid, x] : j.at("jogadores").items()) l[uid] = Perfil::de(x);
            gente = std::move(l);
        }
        catch (const std::exception& x)
        {
            // Começar do zero daria os bônus por perdidos e deixaria refazer: melhor parar até alguém olhar
            pode_gravar = false;
            erro(std::string("dados/prestigio.json não dá para ler (") + x.what() + "). Nada muda até ele ser corrigido: ninguém faz prestígio, e o arquivo fica como está. Há uma cópia da partida anterior em dados/prestigio.json.anterior");
            return;
        }
        std::filesystem::copy_file(arq, arq + ".anterior", std::filesystem::copy_options::overwrite_existing, e);
        for (auto& [uid, p] : gente) ao_ligar(p, partida, salvo), nomes[uid] = p.nome;
    }
    bool gravar()
    {
        if (!pode_gravar) return false;
        Json l = Json::object();
        for (const auto& [uid, p] : gente) if (!p.vazio()) l[uid] = p.json();
        const std::string dir = pasta() + "/dados", arq = dir + "/prestigio.json";
        std::error_code e;
        std::filesystem::create_directories(dir, e);
        bool certo = false;
        {
            std::ofstream f(arq + ".novo", std::ios::binary | std::ios::trunc);
            f << Json{{"versao", 1}, {"jogadores", l}}.dump(1, ' ', false, Json::error_handler_t::replace) << "\n";
            f.flush(), certo = f.good();
        }
        if (certo) std::filesystem::rename(arq + ".novo", arq, e), certo = !e;
        if (!certo && !falhou) erro("não consegui gravar dados/prestigio.json: disco cheio, ou sem permissão na pasta. Tento de novo a cada 5 segundos");
        falhou = !certo, sujo = !certo;
        return certo;
    }

    // --- O personagem -------------------------------------------------------------------------------------------------------------

    std::optional<Estado> estado(const std::string& uid, Resposta* porque = nullptr) const
    {
        const Resposta r = chamar("jogador.atributos", {{"jogador", uid}});
        if (!r.ok()) { if (porque) *porque = r; return {}; }
        Estado e;
        const std::string ruim = ler_estado(r.dados(), e);
        if (ruim.empty()) return e;
        erro("a leitura dos atributos de " + uid + " veio " + ruim + ": não mexo nele");
        if (porque) *porque = alado::falha(503, "leitura_invalida", "a leitura dos atributos do jogador não faz sentido; veja o log");
        return {};
    }
    bool mudar_pontos(const std::string& uid, const Json& pontos, const char* modo = "definir") const
    {
        if (!pontos.is_object() || pontos.empty()) return true;
        Json d = pontos;
        d["jogador"] = uid, d["modo"] = modo;
        const Resposta r = chamar("jogador.mudar_atributos", d);
        if (!r.ok()) aviso("não consegui acertar os pontos de " + nome(uid) + ": " + mensagem_de(r));
        return r.ok();
    }
    std::string nome(const std::string& uid) const
    {
        const auto i = nomes.find(uid);
        return i == nomes.end() || i->second.empty() ? uid : i->second;
    }

    void entrou(const std::string& uid, const std::string& como)
    {
        if (uid.empty()) return;
        na_casa.insert(uid);
        if (!como.empty()) nomes[uid] = como;
        if (const auto i = gente.find(uid); i != gente.end() && !como.empty() && i->second.nome != como) i->second.nome = como, sujo = true;
        acertar(uid), completar(uid);
        const auto i = gente.find(uid);
        if (i == gente.end() || !c.avisos.ao_entrar || !pontos_ligados()) return;
        if (const int l = pontos_livres(c, i->second); l > 0) avisar(uid, "tem_livres", {{"livres", n(l)}, {"comando", "!" + c.comandos["prestigio"]}});
    }
    void saiu(const std::string& uid)
    {
        if (const auto i = gente.find(uid); i != gente.end() && niveis.count(uid) && niveis[uid] && i->second.nivel != niveis[uid]) i->second.nivel = niveis[uid], sujo = true;
        na_casa.erase(uid), niveis.erase(uid), pedidos.erase(uid), sem_lugar.erase(uid);
    }
    // Tudo o que o jogador deve ter agora: depois de entrar, de um prestígio, de uma correção ou de recarregar
    void acertar(const std::string& uid)
    {
        if (!pode_gravar) return;
        if (!conferidos.count(uid) && !conferir_com_o_mundo(uid)) return;
        por_dano(uid), por_xp(uid);
        if (!gente.count(uid)) return;
        if (na_casa.count(uid)) por_acerto(uid), por_pontos(uid), entregar(uid);
        por_titulos(uid);
        if (sujo) gravar();
    }

    // O servidor pode ter caído depois de um prestígio e aberto um mundo de antes dele, ou caído bem no meio
    bool conferir_com_o_mundo(const std::string& uid)
    {
        const auto i = gente.find(uid);
        if (i == gente.end() || (i->second.mudancas.empty() && !i->second.andamento)) return conferidos.insert(uid), true;
        Perfil& p = i->second;
        const auto e = estado(uid);
        if (!e) return false;
        std::vector<Voltou> voltou;
        if (p.andamento)
        {
            const Andamento a = *p.andamento;
            p.andamento.reset();
            if (!aconteceu(a, e->nivel, c.fazer.volta))
            {
                aviso("o servidor caiu no meio de um prestígio de " + nome(uid) + ", e o mundo salvo é de antes: não aconteceu");
                voltou = conferir(c, p, partida, e->xp);
            }
            else if (!a.desfazer)
            {
                aviso("o servidor caiu no meio de um prestígio de " + nome(uid) + ", e o nível já tinha mudado: terminei agora");
                p.mudancas.clear();
                terminar_de_fazer(uid, a, *e);
            }
            else if (!p.feitos.empty())
            {
                p.mudancas.clear();
                retirar(c, p);
            }
        }
        else voltou = conferir(c, p, partida, e->xp);
        conferidos.insert(uid), sujo = true;
        for (const auto& v : voltou)
        {
            aviso("o mundo que o servidor abriu é de antes de " + std::string(v.desfazer ? "desfazer o prestígio " : "fazer o prestígio ") + n(v.numero) + " de " + nome(uid) + ": voltei o perfil também");
            fato("prestigio.voltou", uid, {{"numero", v.numero}, {"era", v.desfazer ? "desfazer" : "fazer"}}, nome(uid) + ": o servidor voltou a um momento de antes do prestígio " + n(v.numero));
            if (!v.desfazer) avisar(uid, "mundo_voltou", {{"prestigio", n(v.numero)}});
        }
        return true;
    }

    // --- Fazer --------------------------------------------------------------------------------------------------------------------

    Resposta nao(const char* codigo, const std::string& qual, const std::map<std::string, std::string>& v = {}) const { return alado::falha(409, codigo, dizer(qual, v)); }
    // Pode fazer agora? Vazio = pode
    std::optional<Resposta> barra(const std::string& uid, const Perfil& p, const Estado& e, bool sem_custo, bool sem_espera) const
    {
        const auto& f = c.fazer;
        int64_t falta = 0;
        switch (pode(c, p, e, agora_ms(), sem_espera, &falta))
        {
        case DESLIGADO: return nao("desligado", "desligado");
        case NO_MAXIMO: return nao("no_maximo", "no_maximo", {{"maximo", n(f.maximo)}});
        case ESPERE: return nao("espere", "espere", {{"tempo", tempo(falta)}});
        case FALTA_NIVEL: return f.nivel ? nao("falta_nivel", "falta_nivel", {{"nivel", n(f.nivel)}, {"agora", n(e.nivel)}}) : nao("falta_nivel", "falta_ultimo_nivel", {{"agora", n(e.nivel)}});
        case PODE: break;
        }
        if (!jogo::de_pe(objeto(uid, ALADO_CORPO))) return nao("sem_corpo", "morto");
        if (f.nao_em_combate && pvp)
            if (const int s = pvp->em_combate(uid.c_str()); s > 0) return nao("em_combate", "em_combate", {{"tempo", tempo(s)}});
        if (f.nao_montado && montado(uid)) return nao("montado", "montado");
        if (!lugar_serve(uid)) return nao("zona", "zona");
        if (!sem_custo)
            for (const auto& x : f.custo)
            {
                const int q = f.quanto(x, p.prestigios + 1);
                if (q <= 0) continue;
                const Resposta r = chamar("item.contar", {{"jogador", uid}, {"item", x.item}});
                if (!r.ok()) return aviso("custo: " + x.item + ": " + mensagem_de(r)), nao("defeito", "defeito");
                if (const int tem = r.dados().value("tem", 0); tem < q) return nao("falta_item", "falta_item", {{"quantos", n(q - tem)}, {"item", nome_do_item(x.item)}});
            }
        return {};
    }
    bool montado(const std::string& uid) const
    {
        const Json l = chamar("jogador.listar").dados();
        return l.is_array() && std::any_of(l.begin(), l.end(), [&](const Json& x) { return texto_de(x, "uid") == uid && x.value("montado", false); });
    }
    bool lugar_serve(const std::string& uid) const
    {
        const auto &nas = c.fazer.nao_nas_zonas, &so = c.fazer.so_nas_zonas;
        if (!zonas || (nas.empty() && so.empty())) return true;
        AladoZona z{};
        const bool em = zonas->zona_do_jogador(uid.c_str(), &z) == 1;
        const auto esta = [&](const std::vector<std::string>& l) { return em && std::any_of(l.begin(), l.end(), [&](const auto& x) { return x == z.id || zonas->tem_etiqueta(z.id, x.c_str()) == 1; }); };
        return !esta(nas) && (so.empty() || esta(so));
    }
    std::string nome_do_item(const std::string& id) const
    {
        const std::string x = texto_de(chamar("item.ver", {{"item", id}}).dados(), "nome");
        return x.empty() ? id : x;
    }
    void devolver(const std::string& uid, const std::vector<Gasto>& l)
    {
        for (const auto& g : l)
        {
            const Resposta r = chamar("item.dar", {{"jogador", uid}, {"item", g.item}, {"quantidade", g.quantos}});
            const int falta = r.ok() ? r.dados().value("faltou", 0) : g.quantos;
            if (falta > 0) gente[uid].entregas.push_back({0, false, g.item, falta, 0, false}), sujo = true; // espera lugar no inventário
        }
    }

    // Tudo numa volta só da thread do jogo: o jogo não grava o mundo no meio. Se o servidor cair aqui dentro, o andamento que está no disco conta o que houve
    Resposta fazer(const std::string& uid, bool sem_custo, bool sem_espera)
    {
        if (!pode_gravar) return alado::falha(503, "dados_invalidos", "o arquivo dos prestígios não abriu; veja o log");
        if (!falta_regras.empty()) return alado::falha(503, "jogo_mudou", dizer("defeito"));
        Resposta porque;
        if (!conferidos.count(uid) && !conferir_com_o_mundo(uid)) return alado::falha(503, "nao_conferido", dizer("defeito"));
        const auto antes = estado(uid, &porque);
        if (!antes) return porque;
        const bool novo = !gente.count(uid);
        Perfil& p = gente[uid];
        if (novo) p.nome = nome(uid);
        if (auto r = barra(uid, p, *antes, sem_custo, sem_espera)) return *r;
        if (jogo::pontos_por_nivel() <= 0) return alado::falha(503, "jogo_mudou", dizer("defeito"));

        Andamento a{false, agora_ms(), *antes, {}};
        if (!sem_custo)
            for (const auto& x : c.fazer.custo) if (const int q = c.fazer.quanto(x, p.prestigios + 1); q > 0) a.gasto.push_back({x.item, q});
        p.andamento = a;
        const auto desistir = [&](const std::vector<Gasto>& pagos, const std::string& porque_nao) {
            aviso("o prestígio de " + nome(uid) + " não foi feito: " + porque_nao);
            p.andamento.reset(), devolver(uid, pagos), gravar();
            return alado::falha(503, "defeito", dizer("defeito"));
        };
        if (!gravar()) return desistir({}, "não consegui gravar");
        std::vector<Gasto> pagos;
        for (const auto& g : a.gasto)
        {
            const Resposta r = chamar("item.cobrar", {{"jogador", uid}, {"item", g.item}, {"quantidade", g.quantos}});
            if (!r.ok()) return desistir(pagos, "custo: " + mensagem_de(r));
            pagos.push_back(g);
        }
        if (c.fazer.recolher_pal) chamar("jogador.recolher_pal", {{"jogador", uid}});
        const Resposta r = chamar("jogador.mudar_nivel", {{"jogador", uid}, {"nivel", c.fazer.volta}});
        const auto agora = estado(uid);
        if (!agora || agora->nivel != c.fazer.volta) return desistir(pagos, "o nível não mudou: " + mensagem_de(r));
        p.andamento.reset();
        terminar_de_fazer(uid, a, *agora);
        p.mudancas.push_back({false, a.quando, partida, a.antes.xp, p.feitos.back().depois.xp, false, {}});
        gravar(); // se não der, tenta de novo a cada 5 s, e o andamento que ficou no disco termina o serviço se cair antes
        contar_o_prestigio(uid);
        acertar(uid);
        return alado::certo({{"uid", uid}, {"nome", nome(uid)}, {"prestigio", p.prestigios}, {"nivel_antes", a.antes.nivel}, {"nivel", p.nivel}, {"pontos_livres", pontos_livres(c, p)}, {"mensagem", dizer("feito", {{"prestigio", n(p.prestigios)}, {"volta", n(c.fazer.volta)}})}});
    }
    // O nível já mudou: os pontos, e o registro
    void terminar_de_fazer(const std::string& uid, const Andamento& a, const Estado& agora)
    {
        Perfil& p = gente[uid];
        const Json pontos = acerto_ao_fazer(c, a.antes, agora, jogo::pontos_por_nivel());
        p.acerto = nullptr;
        if (!mudar_pontos(uid, pontos)) p.acerto = pontos;
        Feito f;
        f.quando = a.quando, f.antes = a.antes, f.gasto = a.gasto, f.depois = estado(uid).value_or(agora);
        p.xp = f.depois.xp, p.nivel = f.depois.nivel;
        prestigio::registrar(c, p, std::move(f));
        niveis[uid] = p.nivel, sujo = true;
    }
    void contar_o_prestigio(const std::string& uid)
    {
        const Perfil& p = gente[uid];
        const Feito& f = p.feitos.back();
        const std::string para_todos = dizer("feito_para_todos", {{"nome", nome(uid)}, {"prestigio", n(p.prestigios)}});
        info(nome(uid) + " fez o prestígio " + n(p.prestigios) + ": do nível " + n(f.antes.nivel) + " ao " + n(f.depois.nivel));
        fato("prestigio.feito", uid, {{"prestigio", p.prestigios}, {"nivel_antes", f.antes.nivel}, {"nivel", f.depois.nivel}}, para_todos.empty() ? nome(uid) + " fez o prestígio " + n(p.prestigios) : para_todos);
        if (c.avisos.ativo && c.avisos.para_todos != "nao" && !para_todos.empty()) chamar("mensagem.anunciar", {{"texto", cortar(para_todos, 280)}, {"onde", c.avisos.para_todos}});
    }

    // --- Desfazer, e as correções do admin ----------------------------------------------------------------------------------------

    Resposta desfazer(const std::string& uid, bool devolver_custo)
    {
        if (!pode_gravar) return alado::falha(503, "dados_invalidos", "o arquivo dos prestígios não abriu; veja o log");
        if (!na_casa.count(uid)) return alado::falha(409, "jogador_offline", "o jogador precisa estar no servidor para receber os níveis de volta");
        if (!conferidos.count(uid) && !conferir_com_o_mundo(uid)) return alado::falha(503, "nao_conferido", "não consegui ler o personagem");
        const auto i = gente.find(uid);
        if (i == gente.end() || i->second.feitos.empty() || i->second.feitos.back().numero != i->second.prestigios)
            return alado::falha(409, "nada_para_desfazer", "o último prestígio dele não foi feito jogando; use prestigio.tirar, que não mexe no nível");
        Perfil& p = i->second;
        const auto agora = estado(uid);
        if (!agora || !jogo::de_pe(objeto(uid, ALADO_CORPO))) return alado::falha(409, "jogador_sem_corpo", "o jogador está morto ou em viagem");
        const int por_nivel = jogo::pontos_por_nivel();
        if (por_nivel <= 0) return alado::falha(503, "jogo_mudou", "não consegui ler as regras do jogo");
        const Feito f = p.feitos.back();
        const Volta v = ao_desfazer(f, *agora, por_nivel, jogo::tecnologia_por_nivel());
        p.andamento = Andamento{true, agora_ms(), *agora, {}};
        if (!gravar()) return p.andamento.reset(), alado::falha(503, "gravacao", "não consegui gravar; nada mudou");
        if (v.nivel > agora->nivel)
            if (const Resposta r = chamar("jogador.mudar_nivel", {{"jogador", uid}, {"nivel", v.nivel}}); !r.ok())
            {
                chamar("jogador.mudar_nivel", {{"jogador", uid}, {"nivel", agora->nivel}});
                Json pontos = {{"livres", agora->livres}, {"tecnologia", agora->tecnologia}};
                for (size_t a = 0; a < DO_JOGO; ++a) pontos[ATRIBUTO[a]] = agora->normais[a];
                mudar_pontos(uid, pontos);
                p.andamento.reset(), gravar();
                return alado::falha(503, "defeito", "o jogo não devolveu os níveis: " + mensagem_de(r) + ". O prestígio continua");
            }
        if (const auto x = estado(uid); x && x->xp < v.xp && !x->no_ultimo_nivel) chamar("jogador.dar_xp", {{"jogador", uid}, {"quantidade", std::min<int64_t>(v.xp - x->xp, 1000000000)}});
        p.acerto = nullptr;
        if (!mudar_pontos(uid, v.pontos)) p.acerto = v.pontos;
        p.andamento.reset(), retirar(c, p);
        const Estado ficou = estado(uid).value_or(*agora);
        p.mudancas.push_back({true, agora_ms(), partida, agora->xp, ficou.xp, false, f});
        p.xp = ficou.xp, p.nivel = ficou.nivel, niveis[uid] = ficou.nivel;
        if (devolver_custo) devolver(uid, f.gasto);
        gravar(), acertar(uid);
        info("desfeito: o prestígio " + n(f.numero) + " de " + nome(uid) + ", que voltou ao nível " + n(ficou.nivel));
        fato("prestigio.desfeito", uid, {{"numero", f.numero}, {"prestigio", p.prestigios}, {"nivel_antes", agora->nivel}, {"nivel", ficou.nivel}}, "O prestígio " + n(f.numero) + " de " + nome(uid) + " foi desfeito");
        avisar(uid, "desfeito", {{"prestigio", n(f.numero)}, {"nivel", n(ficou.nivel)}});
        return alado::certo({{"uid", uid}, {"nome", nome(uid)}, {"prestigio", p.prestigios}, {"nivel", ficou.nivel}, {"mensagem", "Desfeito: " + nome(uid) + " está no prestígio " + n(p.prestigios) + ", nível " + n(ficou.nivel) + "."}});
    }
    // Muda só a conta: não mexe no nível. Vale para quem está fora
    Resposta definir(const std::string& uid, int quantos, bool com_entregas)
    {
        if (!pode_gravar) return alado::falha(503, "dados_invalidos", "o arquivo dos prestígios não abriu; veja o log");
        if (na_casa.count(uid) && !conferidos.count(uid) && !conferir_com_o_mundo(uid)) return alado::falha(503, "nao_conferido", "não consegui ler o personagem");
        const int maior = c.fazer.maximo ? c.fazer.maximo : 1000;
        if (quantos < 0 || quantos > maior) return alado::falha(400, "parametro_invalido", "o prestígio vai de 0 a " + n(maior));
        Perfil& p = gente[uid];
        if (p.nome.empty()) p.nome = nome(uid) == uid ? "" : nome(uid);
        const int antes = p.prestigios;
        if (com_entregas) for (int x = antes + 1; x <= quantos; ++x) for (auto& e : entregas(c, x)) p.entregas.push_back(std::move(e));
        p.prestigios = quantos;
        std::erase_if(p.feitos, [&](const Feito& f) { return f.numero > quantos; });
        std::erase_if(p.entregas, [&](const Entrega& e) { return e.numero > quantos; });
        p.mudancas.clear(), devolver_se_passou(c, p);
        const bool gravou = gravar();
        acertar(uid);
        if (antes != quantos)
        {
            info("corrigido: " + nome(uid) + " foi do prestígio " + n(antes) + " ao " + n(quantos));
            fato("prestigio.corrigido", uid, {{"antes", antes}, {"prestigio", quantos}}, nome(uid) + " agora está no prestígio " + n(quantos));
            avisar(uid, "corrigido", {{"prestigio", n(quantos)}});
        }
        return alado::certo({{"uid", uid}, {"nome", nome(uid)}, {"antes", antes}, {"prestigio", quantos}, {"gravado", gravou}, {"mensagem", nome(uid) + ": prestígio " + n(quantos) + "."}});
    }

    // --- Os bônus -----------------------------------------------------------------------------------------------------------------

    void por_dano(const std::string& uid)
    {
        const auto i = gente.find(uid);
        const Dano d = i == gente.end() ? Dano{} : dano(c, i->second);
        if (d.algum) danos[uid] = d;
        else danos.erase(uid);
    }
    void refazer_danos()
    {
        danos.clear();
        for (const auto& [uid, p] : gente) por_dano(uid);
    }
    void golpe(const jogo::Golpe& g)
    {
        if (!g.certo) return;
        const auto de = [&](const std::string& uid) { const auto i = uid.empty() ? danos.end() : danos.find(uid); return i == danos.end() ? nullptr : &i->second; };
        ++golpes;
        const double f = fator(de(g.uid_bate), de(g.uid_apanha), g.bate, g.apanha);
        if (f != 1) jogo::mudar_dano(g.dados, f), ++mudados;
    }
    void criar_ganchos()
    {
        if (c.muda_dano() && falta_golpes.empty())
        {
            gancho_golpe = true;
            for (const jogo::Via v : {jogo::EM_INIMIGO, jogo::EM_NPC, jogo::EM_MIM})
                if (!gancho(jogo::FUNCAO_DO_GOLPE[v], ALADO_VALOR, [this, v](alado::Chamada& x) { if (!danos.empty()) golpe(jogo::ler_golpe(v, x.objeto(), x.parametro<void*>(jogo::QUEM_LEVA[v]))); }, ORDEM_DO_GOLPE)) gancho_golpe = false;
        }
        if (pontos_ligados() && c.pontos.completar)
            gancho_clique = gancho(CLIQUE, ALADO_DEPOIS, [this](alado::Chamada& x) {
                const std::string uid = x.uid();
                if (c.pontos.completar && gente.count(uid)) depois(300, [this, uid] { if (na_casa.count(uid)) completar(uid, true); }); // o jogo pode mandar vários cliques juntos
            });
    }

    void por_xp(const std::string& uid)
    {
        if (!progresso) return;
        const auto i = gente.find(uid);
        const double v = c.xp_de(i == gente.end() ? 0 : i->second.prestigios);
        if (v == 1 && !xp_posto.count(uid)) return;
        if (progresso->multiplicador("prestigio", uid.c_str(), std::min(v, 100.0)) == 1) v == 1 ? void(xp_posto.erase(uid)) : void(xp_posto.insert(uid));
        else if (ditos.insert("xp").second) aviso("o alado-progresso não aceitou o XP por prestígio");
    }
    void por_xp_de_todos()
    {
        std::set<std::string> l = xp_posto;
        l.insert(na_casa.begin(), na_casa.end());
        for (const auto& [uid, p] : gente) l.insert(uid);
        for (const auto& uid : l) por_xp(uid);
    }

    void por_limite()
    {
        if (!falta_pontos.empty()) return;
        const int agora = jogo::limite();
        if (agora <= 0) return; // o mundo ainda não carregou
        if (!tela) tela = agora;
        const int quer = pontos_ligados() && c.pontos.limite_do_jogo ? std::max(c.pontos.limite_do_jogo, tela) : tela;
        if (agora != quer && jogo::por_limite(quer)) info("limite de pontos por atributo: de " + n(agora) + " para " + n(quer));
    }
    // Os que faltou pôr no personagem quando o nível mudou
    void por_acerto(const std::string& uid)
    {
        Perfil& p = gente[uid];
        if (!p.acerto.is_object() || !mudar_pontos(uid, p.acerto)) return;
        p.acerto = nullptr, sujo = true;
    }
    void por_pontos(const std::string& uid)
    {
        Perfil& p = gente[uid];
        if (!falta_pontos.empty()) return;
        const Cinco alvo = extras_do_jogo(c, p);
        if (alvo == Cinco{} && p.postos == Cinco{}) return;
        por_limite();
        const auto e = estado(uid);
        const int cabe = jogo::limite();
        if (!e || cabe <= 0) return;
        bool mexi = false;
        for (size_t a = 0; a < DO_JOGO; ++a)
        {
            if (!alvo[a] && !p.postos[a]) continue;
            const int certo = extras_certos(e->extras[a], p.postos[a], p.de_fora[a], alvo[a]);
            const int vai = std::max(std::min(certo, cabe - e->normais[a]), p.de_fora[a]); // acima do limite o jogo recusa
            if (vai != e->extras[a]) mexi = jogo::por_extra(objeto(uid, ALADO_PLAYERSTATE), static_cast<int>(a), vai) || mexi;
        }
        const auto f = mexi ? estado(uid) : e;
        if (!f) return;
        for (size_t a = 0; a < DO_JOGO; ++a)
        {
            const int posto = alvo[a] || p.postos[a] ? std::max(0, f->extras[a] - p.de_fora[a]) : 0;
            if (posto < alvo[a] && ditos.insert("cabe" + uid + n(static_cast<int64_t>(a))).second)
                aviso(nome(uid) + ": só cabem " + n(posto) + " dos " + n(alvo[a]) + " pontos extras de " + ATRIBUTO[a] + ", porque o jogo aceita " + n(cabe) + " por atributo. Veja \"limite_do_jogo\" em docs/configuracao.md");
            if (posto != p.postos[a]) p.postos[a] = posto, sujo = true;
        }
    }
    // A tela do jogo para de aceitar pontos quando normais + extras chegam ao limite que ela conhece: os de prestígio tomariam o lugar dos normais
    void completar(const std::string& uid, bool clicou = false)
    {
        const auto i = gente.find(uid);
        if (i == gente.end() || !pontos_ligados() || !c.pontos.completar || !tela || i->second.postos == Cinco{}) return;
        const auto e = estado(uid);
        if (!e) return;
        Json d = Json::object();
        int livres = e->livres;
        Cinco normais = e->normais;
        for (size_t a = 0; clicou && c.pontos.limite_do_jogo && a < DO_JOGO; ++a) // com o limite maior, o servidor aceitaria normais além da tela
            if (normais[a] > tela) livres += normais[a] - tela, normais[a] = tela;
        const Cinco mais = prestigio::completar(normais, e->extras, i->second.postos, livres, tela);
        for (size_t a = 0; a < DO_JOGO; ++a) if (const int v = normais[a] + mais[a]; v != e->normais[a]) d[ATRIBUTO[a]] = v, livres -= mais[a];
        if (d.empty()) return;
        d["livres"] = livres;
        if (!mudar_pontos(uid, d)) return;
        for (size_t a = 0; a < DO_JOGO; ++a) if (mais[a]) avisar(uid, "normais", {{"atributo", nome_do(static_cast<int>(a))}, {"pontos", n(normais[a] + mais[a])}, {"livres", n(livres)}});
    }

    void entregar(const std::string& uid)
    {
        Perfil& p = gente[uid];
        if (!ligado()) return;
        std::vector<std::string> esperando;
        for (auto& x : p.entregas)
        {
            if (x.entregue) continue;
            const std::string id = x.kit ? "kit " + x.qual : x.qual;
            Resposta r = x.kit ? chamar("kits.dar", {{"jogador", uid}, {"kit", x.qual}}) : chamar("item.dar", {{"jogador", uid}, {"item", x.qual}, {"quantidade", std::min(x.quantos, 9999)}});
            const int veio = !r.ok() ? 0 : x.kit ? 1 : r.dados().value("entregue", x.quantos);
            const std::string como = nome_da_entrega(x);
            if (veio > 0)
            {
                x.quantos -= veio, sujo = true;
                if (x.quantos <= 0) x.quantos = veio, x.entregue = agora_ms();
                const std::string o_que = x.kit ? como : n(veio) + "x " + como;
                fato("prestigio.entrega", uid, {{"prestigio", x.numero}, {"tipo", x.kit ? "kit" : "item"}, {"id", x.qual}, {"quantidade", veio}}, nome(uid) + " recebeu " + o_que + " pelo prestígio");
                avisar(uid, "entregue", {{"prestigio", n(x.numero)}, {"o_que", o_que}});
            }
            if (x.entregue) continue;
            esperando.push_back(como);
            if (!r.ok() && r.codigo != 409 && r.codigo != 422 && ditos.insert("entrega " + id).second) aviso("não consegui entregar " + id + ": " + (r.codigo == 404 && x.kit && r.erro() == "acao_desconhecida" ? "o alado-kits não está instalado" : mensagem_de(r)) + ". Fica na fila, e tento de novo");
        }
        if (esperando.empty()) return void(sem_lugar.erase(uid));
        int64_t& ate = sem_lugar[uid];
        if (agora_ms() < ate) return;
        ate = agora_ms() + REPETIR_AVISO_MS;
        avisar(uid, "sem_lugar", {{"o_que", juntar(esperando)}});
    }
    std::string nome_da_entrega(const Entrega& x) const
    {
        for (const auto& b : c.bonus) if (b.qual == x.qual && !b.nome.empty() && b.tipo == (x.kit ? Tipo::KIT : Tipo::ITEM)) return b.nome;
        return x.kit ? x.qual : nome_do_item(x.qual);
    }

    void por_titulos(const std::string& uid)
    {
        Perfil& p = gente[uid];
        const std::set<std::string> quer = c.ativo ? titulos(c, p.prestigios) : std::set<std::string>{};
        for (const auto& t : quer)
        {
            if (p.titulos.count(t)) continue;
            const Resposta r = chamar("identidade.dar_titulo", {{"uid", uid}, {"titulo", t}, {"tempo", "sempre"}});
            if (r.ok()) { if (r.dados().value("novo", false)) p.titulos.insert(t), sujo = true; } // o que ele já tinha não é nosso, e não sai depois
            else if (ditos.insert("titulo " + t).second) aviso("não consegui dar o título " + t + ": " + (r.erro() == "acao_desconhecida" ? "o alado-identidade não está instalado" : mensagem_de(r)));
        }
        for (const auto& t : std::set<std::string>(p.titulos))
        {
            if (quer.count(t)) continue;
            const Resposta r = chamar("identidade.tirar_titulo", {{"uid", uid}, {"titulo", t}});
            if (r.ok() || r.erro() == "nao_tem_titulo" || r.erro() == "titulo_desconhecido") p.titulos.erase(t), sujo = true;
        }
    }

    // --- De 5 em 5 segundos ---------------------------------------------------------------------------------------------------------

    void passou()
    {
        ++tique;
        if (sujo) gravar();
        if (tique % 2 == 1) por_limite();
        for (const auto& uid : std::set<std::string>(na_casa)) if (!conferidos.count(uid)) acertar(uid); // não deu para ler quando entrou
        if (tique % 6) return;
        const Json l = chamar("jogador.listar").dados(); // de meio em meio minuto
        for (const auto& x : l.is_array() ? l : Json::array())
        {
            const std::string uid = texto_de(x, "uid");
            const auto i = gente.find(uid);
            if (i == gente.end() || !na_casa.count(uid) || !conferidos.count(uid)) continue;
            Perfil& p = i->second;
            int nivel = x.contains("nivel") && x["nivel"].is_number_integer() ? x["nivel"].get<int>() : 0;
            if (!p.mudancas.empty())
                if (const auto e = estado(uid)) ver_xp(p, partida, e->xp, nivel = e->nivel), sujo = true;
            int& era = niveis[uid];
            if (nivel && nivel != era) { const bool subiu = era && nivel > era; era = nivel; if (subiu) completar(uid); }
            if (!p.acerto.is_null()) por_acerto(uid);
            if (std::any_of(p.entregas.begin(), p.entregas.end(), [](const Entrega& e) { return !e.entregue; })) entregar(uid);
        }
        if (sujo) gravar();
    }

    // --- Dizer ------------------------------------------------------------------------------------------------------------------------

    std::string dizer(const std::string& qual, const std::map<std::string, std::string>& v = {}) const
    {
        const auto i = c.textos.find(qual);
        return i == c.textos.end() ? "" : montar(i->second, v);
    }
    std::string nome_do(int atributo) const { return dizer(std::string("nome_") + ATRIBUTO[static_cast<size_t>(atributo)]); }
    void avisar(const std::string& uid, const std::string& qual, const std::map<std::string, std::string>& v) const
    {
        const std::string t = c.avisos.ativo && na_casa.count(uid) ? dizer(qual, v) : "";
        if (!t.empty()) chamar("mensagem.avisar", {{"jogador", uid}, {"texto", t}});
    }
    void janela(const std::string& uid, const std::string& titulo, const std::string& t) const { chamar("mensagem.janela", {{"jogador", uid}, {"titulo", titulo}, {"texto", cortar(t, PAGINA)}}); }
    void fato(const std::string& evento, const std::string& uid, Json d, const std::string& texto) const
    {
        const int64_t t = agora_ms();
        d["uid"] = uid, d["nome"] = nome(uid), d["quando"] = t, d["hora"] = hora_de(t), d["texto"] = texto;
        if (c.enviar) emitir(evento, d);
        if (c.gravar) d["evento"] = evento, registrar_dado(d);
    }
    void registrar_dado(const Json& d) const { Modulo::registrar("prestigio", d); }

    std::vector<std::string> linhas(int numero, bool so_este) const
    {
        std::vector<std::string> r;
        for (const auto& l : linhas_do_bonus(c, numero, so_este))
        {
            auto v = l.campos;
            if (const auto i = v.find("atributo"); i != v.end() && !i->second.empty()) i->second = nome_do(atributo_de(i->second));
            if (l.texto == "linha_item" && std::none_of(c.bonus.begin(), c.bonus.end(), [&](const Bonus& b) { return b.nome == v["item"]; })) v["item"] = nome_do_item(v["item"]);
            if (const std::string t = dizer(l.texto, v); !t.empty()) r.push_back("- " + t);
        }
        return r;
    }
    Resposta em_janela(const std::string& uid, const std::string& titulo, const std::vector<std::string>& l, Json dados = Json::object()) const
    {
        std::string t = juntar(l, "\n");
        janela(uid, titulo, t);
        dados["mensagem"] = "";
        return alado::certo(dados);
    }
    std::vector<std::string> linhas_dos_pontos(const Perfil& p) const
    {
        std::vector<std::string> r;
        const Seis v = pontos_que_valem(c, p);
        static const int GANHO[DO_JOGO] = {100, 10, 2, 50, 50}; // o que 1 ponto do jogo soma
        for (int a = 0; a < ATRIBUTOS; ++a)
        {
            const auto& um = c.pontos.um[static_cast<size_t>(a)];
            const int q = v[static_cast<size_t>(a)];
            if (!um.ativo) continue;
            const double vale = a == DEFESA ? std::min(q * um.vale, c.menos_dano) : q * um.vale * GANHO[a];
            r.push_back("- " + dizer(a == DEFESA ? "atributo_defesa" : "atributo", {{"atributo", nome_do(a)}, {"pontos", n(q)}, {"maximo", um.maximo ? n(um.maximo) : ""}, {"valor", numero(vale)}}));
        }
        return r;
    }

    // --- O que o jogador digita ------------------------------------------------------------------------------------------------------

    Resposta no_chat(const std::string& uid, const std::string& o_que, const std::string& valor)
    {
        if (!ligado() || (!c.fazer.ativo && !c.pontos.ativo && c.bonus.empty())) return alado::falha(409, "desligado", dizer("desligado"));
        const std::string q = simples(o_que);
        if (q.empty()) return painel(uid);
        if (q == "subir") return subir(uid, valor);
        if (q == "refazer") return refazer(uid, false);
        int64_t quantos = 1;
        if (!valor.empty())
        {
            if (valor.size() > 4 || valor.find_first_not_of("0123456789") != std::string::npos) return painel(uid);
            quantos = std::stoll(valor);
        }
        return distribuir(uid, q, static_cast<int>(quantos));
    }
    Resposta painel(const std::string& uid) const
    {
        static const Perfil NINGUEM;
        const auto i = gente.find(uid);
        const Perfil& p = i == gente.end() ? NINGUEM : i->second;
        const std::string cmd = "!" + c.comandos.at("prestigio");
        std::vector<std::string> l = {dizer("quanto", {{"prestigio", n(p.prestigios)}, {"maximo", c.fazer.maximo ? n(c.fazer.maximo) : ""}})};
        if (c.fazer.ativo)
            if (const auto e = estado(uid))
            {
                const auto r = barra(uid, p, *e, false, false);
                l.push_back(r ? mensagem_de(*r) : dizer("pode", {{"comando", cmd}}));
            }
        const auto parte = [&](const char* titulo, std::vector<std::string> x) { if (!x.empty()) l.push_back(""), l.push_back(dizer(titulo)), l.insert(l.end(), x.begin(), x.end()); };
        parte("bonus_de_agora", linhas(p.prestigios, false));
        if (c.fazer.ativo && (!c.fazer.maximo || p.prestigios < c.fazer.maximo)) parte("bonus_do_proximo", linhas(p.prestigios + 1, true));
        if (pontos_ligados() && p.prestigios)
        {
            l.push_back(""), l.push_back(dizer("distribuir", {{"livres", n(pontos_livres(c, p))}, {"comando", cmd}}));
            for (const auto& x : linhas_dos_pontos(p)) l.push_back(x);
        }
        const auto espera = std::count_if(p.entregas.begin(), p.entregas.end(), [](const Entrega& x) { return !x.entregue; });
        if (espera) l.push_back(""), l.push_back(dizer("esperando_lugar", {{"quantos", n(espera)}}));
        return em_janela(uid, dizer("titulo", {{"nome", nome(uid)}}), l);
    }
    Resposta subir(const std::string& uid, const std::string& codigo)
    {
        const auto e = estado(uid);
        if (!e) return alado::falha(503, "defeito", dizer("defeito"));
        static const Perfil NINGUEM;
        const auto i = gente.find(uid);
        const Perfil& p = i == gente.end() ? NINGUEM : i->second;
        const auto k = pedidos.find(uid);
        if (!codigo.empty() && c.fazer.confirmar)
        {
            const bool certo = k != pedidos.end() && k->second.codigo == codigo && agora_ms() <= k->second.ate && k->second.numero == p.prestigios + 1;
            if (k != pedidos.end()) pedidos.erase(k); // um código, uma tentativa
            return certo ? fazer(uid, false, false) : alado::falha(409, "codigo_errado", dizer("codigo_errado", {{"comando", "!" + c.comandos.at("prestigio")}}));
        }
        if (const auto r = barra(uid, p, *e, false, false)) return *r;
        if (!c.fazer.confirmar) return fazer(uid, false, false);
        static std::mt19937 sorte{std::random_device{}()};
        std::string novo;
        for (int d = 0; d < c.fazer.digitos; ++d) novo += static_cast<char>('0' + std::uniform_int_distribution<int>(0, 9)(sorte));
        pedidos[uid] = {novo, agora_ms() + c.fazer.confirmar_tempo * 1000, p.prestigios + 1};

        std::vector<std::string> l = {dizer("volta", {{"nivel", n(e->nivel)}, {"volta", n(c.fazer.volta)}}), dizer(c.fazer.atributos_ficam ? "atributos_ficam" : "atributos_zeram", {{"volta", n(c.fazer.volta)}}), dizer("fica")};
        std::vector<std::string> custo;
        for (const auto& x : c.fazer.custo) if (const int q = c.fazer.quanto(x, p.prestigios + 1); q > 0) custo.push_back(n(q) + "x " + nome_do_item(x.item));
        if (!custo.empty()) l.push_back(dizer("custa", {{"itens", juntar(custo)}}));
        if (const auto b = linhas(p.prestigios + 1, true); !b.empty()) l.push_back(""), l.push_back(dizer("bonus_do_proximo")), l.insert(l.end(), b.begin(), b.end());
        l.push_back(""), l.push_back(dizer("codigo", {{"tempo", tempo(c.fazer.confirmar_tempo)}, {"comando", "!" + c.comandos.at("prestigio")}, {"codigo", novo}}));
        return em_janela(uid, dizer("confirmar_titulo", {{"prestigio", n(p.prestigios + 1)}}), l);
    }
    std::string os_atributos(bool com_defesa) const
    {
        std::vector<std::string> l;
        for (size_t a = 0; a < (com_defesa ? static_cast<size_t>(ATRIBUTOS) : static_cast<size_t>(DO_JOGO)); ++a) if (!com_defesa || c.pontos.um[a].ativo) l.push_back(ATRIBUTO[a]);
        return juntar(l);
    }
    Resposta distribuir(const std::string& uid, const std::string& qual, int quantos)
    {
        const int a = atributo_de(qual);
        if (!pode_gravar) return alado::falha(503, "dados_invalidos", dizer("defeito"));
        if (!pontos_ligados()) return alado::falha(409, "desligado", dizer("desligado"));
        if (a < 0 || !c.pontos.um[static_cast<size_t>(a)].ativo) return alado::falha(400, "atributo_desconhecido", dizer("atributo_desconhecido", {{"atributos", os_atributos(true)}}));
        const auto i = gente.find(uid);
        const int livres = i == gente.end() ? 0 : pontos_livres(c, i->second);
        if (quantos < 1 || quantos > livres) return nao("sem_livres", "sem_livres", {{"livres", n(livres)}});
        Perfil& p = i->second;
        const auto& um = c.pontos.um[static_cast<size_t>(a)];
        const int tem = pontos_que_valem(c, p)[static_cast<size_t>(a)];
        if (um.maximo && tem + quantos > um.maximo) return nao("atributo_cheio", "atributo_cheio", {{"atributo", nome_do(a)}, {"maximo", n(um.maximo)}});
        if (a != DEFESA)
        {
            por_limite();
            const auto e = estado(uid);
            const int cabe = jogo::limite(), tecnico = quantos * static_cast<int>(um.vale);
            if (!e || cabe <= 0) return alado::falha(503, "defeito", dizer("defeito"));
            if (e->normais[static_cast<size_t>(a)] + e->extras[static_cast<size_t>(a)] + tecnico > cabe) return nao("atributo_no_limite", "atributo_no_limite", {{"atributo", nome_do(a)}});
        }
        p.distribuidos[static_cast<size_t>(a)] += quantos;
        if (!gravar()) return p.distribuidos[static_cast<size_t>(a)] -= quantos, alado::falha(503, "gravacao", dizer("defeito"));
        acertar(uid);
        fato("prestigio.pontos", uid, {{"atributo", ATRIBUTO[static_cast<size_t>(a)]}, {"quantos", quantos}, {"livres", pontos_livres(c, p)}}, nome(uid) + " pôs " + n(quantos) + " pontos de prestígio em " + nome_do(a));
        return alado::certo({{"uid", uid}, {"atributo", ATRIBUTO[static_cast<size_t>(a)]}, {"pontos", tem + quantos}, {"livres", pontos_livres(c, p)}, {"mensagem", dizer("distribuiu", {{"atributo", nome_do(a)}, {"pontos", n(tem + quantos)}, {"livres", n(pontos_livres(c, p))}})}});
    }
    Resposta refazer(const std::string& uid, bool admin)
    {
        if (!pode_gravar) return alado::falha(503, "dados_invalidos", dizer("defeito"));
        if (!admin && (!pontos_ligados() || !c.pontos.refazer)) return alado::falha(409, "desligado", dizer("desligado"));
        const auto i = gente.find(uid);
        if (i == gente.end()) return nao("sem_livres", "sem_livres", {{"livres", "0"}});
        i->second.distribuidos = {};
        gravar(), acertar(uid);
        const int l = pontos_livres(c, i->second);
        return alado::certo({{"uid", uid}, {"livres", l}, {"mensagem", dizer("refez", {{"livres", n(l)}})}});
    }
    // Pontos normais onde a tela do jogo já mostra o atributo cheio
    Resposta normais(const std::string& uid, const std::string& qual, int quantos)
    {
        if (!pontos_ligados()) return alado::falha(409, "desligado", dizer("desligado"));
        por_limite();
        const auto e = estado(uid);
        if (!e || !tela) return alado::falha(503, "defeito", dizer("defeito"));
        if (qual.empty()) return alado::certo({{"mensagem", dizer("normais_como", {{"comando", "!" + c.comandos["pontos"]}, {"livres", n(e->livres)}})}});
        const int a = atributo_de(qual);
        if (a < 0 || a >= DO_JOGO) return alado::falha(400, "atributo_desconhecido", dizer("atributo_desconhecido", {{"atributos", os_atributos(false)}}));
        const int tem = e->normais[static_cast<size_t>(a)], vai = std::min({quantos, e->livres, std::min(tela, jogo::limite() - e->extras[static_cast<size_t>(a)]) - tem});
        if (e->livres <= 0) return nao("sem_livres", "normais_sem_livres");
        if (quantos < 1 || vai < 1) return nao("atributo_cheio", "normais_cheio", {{"atributo", nome_do(a)}, {"maximo", n(tem)}});
        if (!mudar_pontos(uid, {{ATRIBUTO[static_cast<size_t>(a)], vai}, {"livres", -vai}}, "somar")) return alado::falha(503, "defeito", dizer("defeito"));
        return alado::certo({{"uid", uid}, {"pontos", tem + vai}, {"livres", e->livres - vai}, {"mensagem", dizer("normais", {{"atributo", nome_do(a)}, {"pontos", n(tem + vai)}, {"livres", n(e->livres - vai)}})}});
    }
    std::vector<std::string> os_melhores(size_t quantos) const
    {
        std::vector<std::string> l;
        for (const auto& [uid, p] : gente) if (p.prestigios > 0) l.push_back(uid);
        std::sort(l.begin(), l.end(), [&](const auto& a, const auto& b) {
            const Perfil &x = gente.at(a), &y = gente.at(b);
            return x.prestigios != y.prestigios ? x.prestigios > y.prestigios : x.ultimo != y.ultimo ? x.ultimo < y.ultimo : a < b; // quem chegou antes fica na frente
        });
        if (l.size() > quantos) l.resize(quantos);
        return l;
    }
    Json ranking(size_t quantos) const
    {
        Json r = Json::array();
        for (const auto& uid : os_melhores(quantos)) { const Perfil& p = gente.at(uid); r.push_back({{"lugar", r.size() + 1}, {"uid", uid}, {"nome", nome(uid)}, {"prestigio", p.prestigios}, {"nivel", p.nivel ? Json(p.nivel) : Json()}, {"desde", p.ultimo}}); }
        return r;
    }
    Resposta ranking_no_chat(const std::string& uid) const
    {
        if (!ligado() || !c.ranking.ativo) return alado::falha(409, "desligado", dizer("desligado"));
        std::vector<std::string> l;
        for (const auto& x : ranking(static_cast<size_t>(c.ranking.quantos)))
            l.push_back(dizer("ranking_linha", {{"lugar", n(x["lugar"].get<int>())}, {"nome", x["nome"]}, {"prestigio", n(x["prestigio"].get<int>())}, {"nivel", x["nivel"].is_null() ? "" : n(x["nivel"].get<int>())}}));
        if (l.empty()) return alado::certo({{"mensagem", dizer("ranking_vazio")}});
        return em_janela(uid, dizer("ranking_titulo"), l);
    }

    // --- Para o admin e para outros programas --------------------------------------------------------------------------------------

    // uid, ou um pedaço do nome. Vale para quem está fora
    std::string achar(const std::string& quem, Resposta& ruim) const
    {
        if (e_uid(quem)) return quem;
        const std::string s = simples(aparar(quem));
        std::map<std::string, std::string> l, iguais;
        const auto ver = [&](const std::string& uid, const std::string& como) {
            if (uid.empty() || s.empty() || simples(como).find(s) == std::string::npos) return;
            l[uid] = como;
            if (simples(como) == s) iguais[uid] = como;
        };
        for (const auto& [uid, como] : nomes) ver(uid, como);
        const Json d = chamar("jogador.buscar", {{"texto", quem}}).dados();
        for (const auto& x : d.is_array() ? d : Json::array()) ver(texto_de(x, "uid"), texto_de(x, "nome"));
        if (iguais.size() == 1) return iguais.begin()->first;
        if (l.size() == 1) return l.begin()->first;
        std::vector<std::string> v;
        for (const auto& [uid, como] : l) if (v.size() < 5) v.push_back(como + " (" + uid + ")");
        ruim = l.empty() ? alado::falha(404, "jogador_desconhecido", "não achei \"" + quem + "\"; use o uid") : alado::falha(409, "jogador_ambiguo", "mais de um serve: " + juntar(v));
        return "";
    }
    Json ver(const std::string& uid) const
    {
        static const Perfil NINGUEM;
        const auto i = gente.find(uid);
        const Perfil& p = i == gente.end() ? NINGUEM : i->second;
        Json d = Json::object(), v = Json::object(), b = Json::array(), e = Json::array();
        const Seis valem = pontos_que_valem(c, p);
        for (size_t a = 0; a < ATRIBUTOS; ++a) d[ATRIBUTO[a]] = p.distribuidos[a], v[ATRIBUTO[a]] = valem[a];
        for (const auto& x : linhas(p.prestigios, false)) b.push_back(x.substr(2));
        for (const auto& x : p.entregas) if (!x.entregue) e.push_back({{"prestigio", x.numero}, {"tipo", x.kit ? "kit" : "item"}, {"id", x.qual}, {"quantidade", x.quantos}});
        return {{"uid", uid}, {"nome", nome(uid)}, {"online", na_casa.count(uid) == 1}, {"prestigio", p.prestigios}, {"maximo", c.fazer.maximo}, {"ultimo", p.ultimo}, {"pontos", {{"ganhos", pontos_ganhos(c, p.prestigios)}, {"livres", pontos_livres(c, p)}, {"distribuidos", d}, {"valem", v}}},
                {"bonus", b}, {"xp", c.xp_de(p.prestigios)}, {"titulos", p.titulos}, {"entregas", e}, {"pode_desfazer", !p.feitos.empty() && p.feitos.back().numero == p.prestigios}};
    }
    Json historico(const std::string& uid) const
    {
        Json r = Json::array();
        if (const auto i = gente.find(uid); i != gente.end())
            for (const auto& f : i->second.feitos)
            {
                Json g = Json::array();
                for (const auto& x : f.gasto) g.push_back({{"item", x.item}, {"quantidade", x.quantos}});
                r.push_back({{"prestigio", f.numero}, {"quando", f.quando}, {"antes", f.antes.json()}, {"depois", f.depois.json()}, {"custo", g}});
            }
        return r;
    }
    Json partes() const
    {
        Json b = Json::object();
        for (const auto& x : c.bonus) b[x.id] = {{"ativo", x.ativo}, {"tipo", TIPO[static_cast<size_t>(x.tipo)]}};
        return {{"modulo", c.ativo}, {"fazer", c.ativo && c.fazer.ativo && falta_regras.empty()}, {"pontos", pontos_ligados()}, {"xp", c.ativo && c.xp.ativo && progresso != nullptr}, {"dano", c.muda_dano() && gancho_golpe}, {"ranking", c.ativo && c.ranking.ativo}, {"bonus", b}};
    }
    Json diagnostico() const
    {
        int64_t esperando = 0, por_confirmar = 0;
        for (const auto& [uid, p] : gente) esperando += std::count_if(p.entregas.begin(), p.entregas.end(), [](const Entrega& x) { return !x.entregue; }), por_confirmar += static_cast<int64_t>(p.mudancas.size());
        return {{"partes", partes()}, {"jogo", {{"falta_regras", falta_regras}, {"falta_pontos", falta_pontos}, {"falta_golpes", falta_golpes}, {"limite_do_jogo", tela}, {"limite_agora", falta_regras.empty() ? jogo::limite() : 0}, {"pontos_por_nivel", falta_regras.empty() ? jogo::pontos_por_nivel() : 0}, {"tecnologia_por_nivel", falta_regras.empty() ? jogo::tecnologia_por_nivel() : 0}}},
                {"servicos", {{"progresso", progresso != nullptr}, {"pvp", pvp != nullptr}, {"zonas", zonas != nullptr}}}, {"ganchos", {{"golpe", gancho_golpe}, {"clique", gancho_clique}}}, {"jogadores", gente.size()}, {"com_bonus_de_dano", danos.size()}, {"com_xp_mudado", xp_posto.size()},
                {"golpes", golpes}, {"golpes_mudados", mudados}, {"entregas_esperando", esperando}, {"mudancas_por_confirmar", por_confirmar}, {"mundo_salvo", salvo}, {"gravando", pode_gravar && !falhou}};
    }

    void criar_acoes()
    {
        const std::string QUEM = R"("jogador":{"tipo":"texto","min":1,"max":64,"obrigatorio":true})", NO_SERVIDOR = R"("jogador":{"tipo":"jogador","obrigatorio":true})";
        const auto com = [this](const std::string& nome_, const std::string& descricao, const std::string& parametros, bool leitura, std::function<Resposta(const std::string&, const Json&)> f) {
            acao(nome_, "{\"descricao\":\"" + descricao + "\"," + (leitura ? "\"leitura\":true," : "") + "\"parametros\":{" + parametros + "}}", [this, f](const Json& d) {
                Resposta ruim;
                const std::string uid = achar(d["jogador"], ruim);
                return uid.empty() ? ruim : f(uid, d);
            });
        };
        const auto dentro = [this](const std::string& nome_, const std::string& resto, std::function<Resposta(const Json&)> f) { acao(nome_, resto, std::move(f)); };

        com("prestigio.ver", "o prestígio, os pontos e os bônus de um jogador; vale para quem está fora", QUEM, true, [this](const auto& uid, const Json&) { return alado::certo(ver(uid)); });
        com("prestigio.historico", "cada prestígio que ele fez, com o personagem antes e depois", QUEM, true, [this](const auto& uid, const Json&) { return alado::certo(historico(uid)); });
        dentro("prestigio.ranking", R"({"descricao":"quem tem mais prestígio; no empate, quem chegou antes","leitura":true,"parametros":{"quantos":{"tipo":"inteiro","min":1,"max":1000,"padrao":10}}})", [this](const Json& d) { return alado::certo(ranking(d["quantos"].get<size_t>())); });
        dentro("prestigio.pode", R"({"descricao":"diz se o jogador pode fazer prestígio agora, e por que não","leitura":true,"parametros":{)" + NO_SERVIDOR + "}}", [this](const Json& d) {
            const std::string uid = d["jogador"];
            Resposta porque;
            const auto e = estado(uid, &porque);
            if (!e) return porque;
            static const Perfil NINGUEM;
            const auto i = gente.find(uid);
            const auto r = barra(uid, i == gente.end() ? NINGUEM : i->second, *e, false, false);
            return alado::certo({{"pode", !r}, {"motivo", r ? r->erro() : ""}, {"texto", r ? mensagem_de(*r) : ""}, {"nivel", e->nivel}});
        });
        dentro("prestigio.fazer", R"({"descricao":"faz o prestígio de um jogador que está no servidor, sem pedir código: as mesmas regras do comando","parametros":{)" + NO_SERVIDOR + R"(,"sem_custo":{"tipo":"booleano","padrao":false},"sem_espera":{"tipo":"booleano","padrao":false}}})",
               [this](const Json& d) { return fazer(d["jogador"], d["sem_custo"], d["sem_espera"]); });
        dentro("prestigio.desfazer", R"({"descricao":"desfaz o último prestígio que ele fez e devolve o nível, o XP e os pontos; itens e kits já entregues ficam com ele","parametros":{)" + NO_SERVIDOR + R"(,"devolver_custo":{"tipo":"booleano","padrao":true}}})",
               [this](const Json& d) { return desfazer(d["jogador"], d["devolver_custo"]); });
        com("prestigio.dar", "soma prestígios sem mexer no nível; vale para quem está fora", QUEM + R"(,"quantos":{"tipo":"inteiro","min":1,"max":1000,"padrao":1},"com_entregas":{"tipo":"booleano","padrao":true})", false, [this](const auto& uid, const Json& d) {
            const auto i = gente.find(uid);
            return definir(uid, (i == gente.end() ? 0 : i->second.prestigios) + d["quantos"].get<int>(), d["com_entregas"]);
        });
        com("prestigio.tirar", "tira prestígios sem mexer no nível; vale para quem está fora", QUEM + R"(,"quantos":{"tipo":"inteiro","min":1,"max":1000,"padrao":1})", false, [this](const auto& uid, const Json& d) {
            const auto i = gente.find(uid);
            return definir(uid, std::max(0, (i == gente.end() ? 0 : i->second.prestigios) - d["quantos"].get<int>()), false);
        });
        com("prestigio.definir", "corrige o número de prestígios sem mexer no nível; vale para quem está fora", QUEM + R"(,"prestigio":{"tipo":"inteiro","min":0,"max":1000,"obrigatorio":true},"com_entregas":{"tipo":"booleano","padrao":false})", false,
            [this](const auto& uid, const Json& d) { return definir(uid, d["prestigio"], d["com_entregas"]); });
        dentro("prestigio.distribuir", R"({"descricao":"põe pontos de prestígio livres num atributo","parametros":{)" + NO_SERVIDOR + R"(,"atributo":{"tipo":"texto","valores":["vida","stamina","ataque","trabalho","peso","defesa"],"obrigatorio":true},"quantos":{"tipo":"inteiro","min":1,"max":9999,"padrao":1}}})",
               [this](const Json& d) { return distribuir(d["jogador"], d["atributo"], d["quantos"]); });
        com("prestigio.redistribuir", "devolve os pontos de prestígio para o jogador distribuir de novo; vale para quem está fora", QUEM, false, [this](const auto& uid, const Json&) { return refazer(uid, true); });
        dentro("prestigio.partes", R"({"descricao":"o que está ligado","leitura":true})", [this](const Json&) { return alado::certo(partes()); });
        dentro("prestigio.diagnostico", R"({"descricao":"o que o módulo achou no jogo e quanto já trabalhou","leitura":true})", [this](const Json&) { return alado::certo(diagnostico()); });
        dentro("prestigio.recarregar", R"({"descricao":"lê o config.json e os arquivos de bonus/ de novo, sem reiniciar","parametros":{"jogador":{"tipo":"jogador"}}})", [this](const Json& d) { return recarregar(d.value("jogador", "")); });

        // Os comandos do chat
        dentro("prestigio.no_chat", R"({"api":false,"parametros":{)" + NO_SERVIDOR + R"(,"o_que":{"tipo":"texto","padrao":""},"valor":{"tipo":"texto","padrao":""}}})", [this](const Json& d) { return no_chat(d["jogador"], d["o_que"], aparar(d["valor"])); });
        dentro("prestigio.ranking_no_chat", R"({"api":false,"parametros":{)" + NO_SERVIDOR + "}}", [this](const Json& d) { return ranking_no_chat(d["jogador"]); });
        dentro("prestigio.normais", R"({"api":false,"parametros":{)" + NO_SERVIDOR + R"(,"atributo":{"tipo":"texto","padrao":""},"quantos":{"tipo":"inteiro","min":1,"max":9999,"padrao":1}}})", [this](const Json& d) { return normais(d["jogador"], d["atributo"], d["quantos"]); });
        dentro("prestigio.admin", R"({"api":false,"parametros":{)" + NO_SERVIDOR + R"(,"o_que":{"tipo":"texto","obrigatorio":true},"quem":{"tipo":"texto","obrigatorio":true},"quantos":{"tipo":"inteiro","min":0,"max":1000,"padrao":1}}})", [this](const Json& d) { return admin(d["jogador"], simples(d["o_que"].get<std::string>()), d["quem"], d["quantos"]); });
    }
    Resposta admin(const std::string& eu_, const std::string& o_que, const std::string& quem, int quantos)
    {
        Resposta ruim;
        const std::string uid = quem == "eu" ? eu_ : achar(quem, ruim);
        if (uid.empty()) return ruim;
        const auto i = gente.find(uid);
        const int tem = i == gente.end() ? 0 : i->second.prestigios;
        if (o_que == "dar") return definir(uid, tem + quantos, true);
        if (o_que == "tirar") return definir(uid, std::max(0, tem - quantos), false);
        if (o_que == "definir") return definir(uid, quantos, false);
        if (o_que == "desfazer") return desfazer(uid, true);
        if (o_que == "refazer") return refazer(uid, true);
        if (o_que != "ver") return alado::falha(400, "parametro_invalido", "use ver, dar, tirar, definir, desfazer ou refazer");
        const Json d = ver(uid);
        std::vector<std::string> l = {"Prestígio " + n(tem) + (d["online"] == true ? "" : " (fora do servidor)"), "Pontos livres: " + n(d["pontos"]["livres"].get<int>()) + " de " + n(d["pontos"]["ganhos"].get<int>())};
        for (const auto& x : linhas(tem, false)) l.push_back(x);
        if (i != gente.end()) for (const auto& x : linhas_dos_pontos(i->second)) l.push_back(x);
        return em_janela(eu_, nome(uid), l, d);
    }

    void criar(const char* qual, const std::string& ajuda, const char* quem, Json parametros, const char* acao_)
    {
        const std::string& nome_ = c.comandos[qual];
        if (nome_.empty()) return;
        const Resposta r = chamar("comandos.criar", {{"nome", nome_}, {"ajuda", ajuda}, {"quem", quem}, {"parametros", parametros}, {"acao", acao_}});
        if (!r.ok() && r.codigo != 404 && ditos.insert("comando " + nome_).second) aviso("sem o comando " + nome_ + ": " + mensagem_de(r));
    }
    void criar_comandos()
    {
        if (!c.ativo) return;
        if (c.fazer.ativo || c.pontos.ativo || std::any_of(c.bonus.begin(), c.bonus.end(), [](const Bonus& b) { return b.ativo; })) criar("prestigio", "o seu prestígio; \"subir\" faz o próximo", "todos", {"o_que=", "valor="}, "prestigio.no_chat");
        if (pontos_ligados()) criar("pontos", "põe pontos normais onde a tela do jogo não deixa mais", "todos", {"atributo=", "quantos:inteiro=1"}, "prestigio.normais");
        if (c.ranking.ativo) criar("ranking", "quem tem mais prestígio", "todos", Json::array(), "prestigio.ranking_no_chat");
        criar("admin", "ver, dar, tirar, definir, desfazer ou refazer o prestígio de alguém", "admin", {"o_que", "quem", "quantos:inteiro=1"}, "prestigio.admin");
        criar("recarregar", "lê o config.json e os bônus do AladoPrestigio de novo", "admin", Json::array(), "prestigio.recarregar");
    }

    void publicar_servico()
    {
        static const auto perfil = [](const char* uid) -> const Perfil* {
            const auto i = uid ? eu()->gente.find(uid) : eu()->gente.end();
            return i == eu()->gente.end() ? nullptr : &i->second;
        };
        static const auto um_golpe = [](const char* uid, int32_t bate, int32_t apanha, bool recebe) -> double {
            const auto i = uid ? eu()->danos.find(uid) : eu()->danos.end();
            if (i == eu()->danos.end() || !eu()->gancho_golpe || bate < 0 || bate >= LADOS || apanha < 0 || apanha >= LADOS) return 1;
            return fator(recebe ? nullptr : &i->second, recebe ? &i->second : nullptr, static_cast<Lado>(bate), static_cast<Lado>(apanha));
        };
        static const AladoPrestigio S = {
            sizeof(AladoPrestigio),
            [](const char* uid) -> int32_t { const Perfil* p = perfil(uid); return p ? p->prestigios : 0; },
            []() -> int32_t { return eu()->c.fazer.maximo; },
            [](const char* uid, int32_t a) -> int32_t { const Perfil* p = perfil(uid); return p && a >= 0 && a < ATRIBUTOS ? pontos_que_valem(eu()->c, *p)[static_cast<size_t>(a)] : 0; },
            [](const char* uid, int32_t b, int32_t a) -> double { return um_golpe(uid, b, a, false); },
            [](const char* uid, int32_t b, int32_t a) -> double { return um_golpe(uid, b, a, true); },
        };
        publicar("prestigio", ALADO_PRESTIGIO_VERSAO, &S);
    }
};

ALADO_MODULO(Prestigio, "prestigio", "1.0.0", "", "comandos,progresso,pvp,zonas,identidade,kits")
