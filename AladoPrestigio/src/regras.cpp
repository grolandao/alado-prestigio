#include "regras.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace prestigio
{
    namespace
    {
        constexpr int PONTOS_MAXIMOS = 1000, LIVRES_MAXIMOS = 5000;

        template <size_t N>
        Json lista(const std::array<int, N>& a)
        {
            Json j = Json::object();
            for (size_t i = 0; i < N; ++i) if (a[i]) j[ATRIBUTO[i]] = a[i];
            return j;
        }
        template <size_t N>
        std::array<int, N> de_lista(const Json& j, const char* k)
        {
            std::array<int, N> a{};
            if (!j.contains(k)) return a;
            for (size_t i = 0; i < N; ++i) a[i] = j.at(k).value(ATRIBUTO[i], 0);
            return a;
        }
        template <size_t N>
        int soma(const std::array<int, N>& a)
        {
            int s = 0;
            for (const int x : a) s += x;
            return s;
        }
        Json json_de(const std::vector<Gasto>& l)
        {
            Json j = Json::array();
            for (const auto& g : l) j.push_back({{"item", g.item}, {"quantidade", g.quantos}});
            return j;
        }
        std::vector<Gasto> gastos_de(const Json& j)
        {
            std::vector<Gasto> r;
            const auto i = j.find("gasto");
            if (i != j.end()) for (const auto& g : *i) r.push_back({g.at("item"), g.at("quantidade")});
            return r;
        }
        Estado estado_de(const Json& j)
        {
            Estado e;
            e.nivel = j.value("nivel", 0), e.xp = j.value("xp", int64_t{0}), e.livres = j.value("livres", 0), e.captura = j.value("captura", 0);
            e.tecnologia = j.value("tecnologia", 0), e.tecnologia_antiga = j.value("tecnologia_antiga", 0);
            e.normais = de_lista<DO_JOGO>(j, "normais"), e.extras = de_lista<DO_JOGO>(j, "extras");
            return e;
        }
        Json json_de(const Feito& f)
        {
            return {{"numero", f.numero}, {"quando", f.quando}, {"ultimo_antes", f.ultimo_antes}, {"antes", f.antes.json()}, {"depois", f.depois.json()}, {"distribuidos", lista(f.distribuidos)}, {"gasto", json_de(f.gasto)}};
        }
        Feito feito_de(const Json& j)
        {
            Feito f;
            f.numero = j.at("numero"), f.quando = j.at("quando"), f.ultimo_antes = j.value("ultimo_antes", int64_t{0});
            f.antes = estado_de(j.at("antes")), f.depois = estado_de(j.at("depois"));
            f.distribuidos = de_lista<ATRIBUTOS>(j, "distribuidos"), f.gasto = gastos_de(j);
            return f;
        }
    }

    // --- O personagem ------------------------------------------------------------------------------------------------------

    int Estado::total() const { return livres + soma(normais); }
    Json Estado::json() const
    {
        return {{"nivel", nivel}, {"xp", xp}, {"livres", livres}, {"captura", captura}, {"tecnologia", tecnologia}, {"tecnologia_antiga", tecnologia_antiga}, {"normais", lista(normais)}, {"extras", lista(extras)}};
    }
    std::string ler_estado(const Json& j, Estado& e)
    {
        e = {};
        std::string ruim;
        const auto ler = [&](const Json& de, const char* k, int64_t maior) -> int64_t {
            if (!de.is_object() || !de.contains(k) || !de[k].is_number_integer()) return ruim = std::string("sem \"") + k + "\"", 0;
            const int64_t v = de[k];
            if (v < 0 || v > maior) return ruim = std::string("\"") + k + "\" com " + std::to_string(v) + ", que não existe", 0;
            return v;
        };
        static const Json NADA = Json::object();
        const Json& a = j.is_object() && j.contains("atributos") ? j["atributos"] : NADA;
        const Json& x = j.is_object() && j.contains("extras") ? j["extras"] : NADA;
        e.nivel = static_cast<int>(ler(j, "nivel", 250)), e.xp = ler(j, "xp", INT64_MAX);
        e.livres = static_cast<int>(ler(j, "pontos_livres", LIVRES_MAXIMOS)), e.captura = static_cast<int>(ler(a, "captura", PONTOS_MAXIMOS));
        e.tecnologia = static_cast<int>(ler(j, "tecnologia", 1000000)), e.tecnologia_antiga = static_cast<int>(ler(j, "tecnologia_antiga", 1000000));
        for (size_t i = 0; i < DO_JOGO; ++i) e.normais[i] = static_cast<int>(ler(a, ATRIBUTO[i], PONTOS_MAXIMOS)), e.extras[i] = static_cast<int>(ler(x, ATRIBUTO[i], PONTOS_MAXIMOS));
        if (ruim.empty() && e.nivel < 1) ruim = "sem nível";
        e.no_ultimo_nivel = ruim.empty() && j.contains("falta_para_subir") && j["falta_para_subir"].is_null();
        return ruim;
    }

    // --- O arquivo ------------------------------------------------------------------------------------------------------------

    bool Perfil::vazio() const
    {
        return !prestigios && feitos.empty() && entregas.empty() && titulos.empty() && mudancas.empty() && !andamento && acerto.is_null() && !soma(distribuidos) && !soma(postos);
    }
    Json Perfil::json() const
    {
        Json j = {{"nome", nome}, {"prestigios", prestigios}, {"nivel", nivel}, {"xp", xp}, {"ultimo", ultimo}, {"distribuidos", lista(distribuidos)}, {"postos", lista(postos)}, {"de_fora", lista(de_fora)}, {"titulos", titulos}};
        Json f = Json::array(), e = Json::array(), m = Json::array();
        for (const auto& x : feitos) f.push_back(json_de(x));
        for (const auto& x : entregas) e.push_back({{"numero", x.numero}, {"kit", x.kit}, {"qual", x.qual}, {"quantos", x.quantos}, {"entregue", x.entregue}, {"repetida", x.repetida}});
        for (const auto& x : mudancas)
        {
            m.push_back({{"desfazer", x.desfazer}, {"quando", x.quando}, {"partida", x.partida}, {"xp_antes", x.xp_antes}, {"xp_depois", x.xp_depois}, {"fora", x.fora}});
            if (x.feito) m.back()["feito"] = json_de(*x.feito);
        }
        j["feitos"] = f, j["entregas"] = e, j["mudancas"] = m;
        if (andamento) j["andamento"] = {{"desfazer", andamento->desfazer}, {"quando", andamento->quando}, {"antes", andamento->antes.json()}, {"gasto", json_de(andamento->gasto)}};
        if (!acerto.is_null()) j["acerto"] = acerto;
        return j;
    }
    Perfil Perfil::de(const Json& j)
    {
        Perfil p;
        p.nome = j.value("nome", ""), p.prestigios = j.at("prestigios"), p.nivel = j.value("nivel", 0), p.xp = j.value("xp", int64_t{0}), p.ultimo = j.value("ultimo", int64_t{0});
        if (p.prestigios < 0) throw std::runtime_error("prestígio negativo");
        p.distribuidos = de_lista<ATRIBUTOS>(j, "distribuidos"), p.postos = de_lista<DO_JOGO>(j, "postos"), p.de_fora = de_lista<DO_JOGO>(j, "de_fora");
        if (j.contains("titulos")) p.titulos = j["titulos"].get<std::set<std::string>>();
        if (j.contains("feitos")) for (const auto& x : j["feitos"]) p.feitos.push_back(feito_de(x));
        if (j.contains("entregas")) for (const auto& x : j["entregas"]) p.entregas.push_back({x.at("numero"), x.at("kit"), x.at("qual"), x.at("quantos"), x.value("entregue", int64_t{0}), x.value("repetida", false)});
        if (j.contains("mudancas"))
            for (const auto& x : j["mudancas"])
            {
                Mudanca m{x.at("desfazer"), x.at("quando"), x.at("partida"), x.at("xp_antes"), x.at("xp_depois"), x.value("fora", false), {}};
                if (x.contains("feito")) m.feito = feito_de(x["feito"]);
                p.mudancas.push_back(m);
            }
        if (j.contains("andamento")) p.andamento = Andamento{j["andamento"].at("desfazer"), j["andamento"].at("quando"), estado_de(j["andamento"].at("antes")), gastos_de(j["andamento"])};
        if (j.contains("acerto")) p.acerto = j["acerto"];
        return p;
    }

    // --- O que os prestígios valem ----------------------------------------------------------------------------------------

    int pontos_ganhos(const Config& c, int n)
    {
        double s = 0;
        for (const auto& b : c.bonus) if (b.tipo == Tipo::PONTOS && b.atributo < 0) s += b.soma(n);
        return static_cast<int>(s);
    }
    int pontos_livres(const Config& c, const Perfil& p) { return std::max(0, pontos_ganhos(c, p.prestigios) - soma(p.distribuidos)); }
    Seis pontos_que_valem(const Config& c, const Perfil& p)
    {
        Seis r{};
        if (!c.ativo || !c.pontos.ativo) return r;
        int sobra = pontos_ganhos(c, p.prestigios);
        for (size_t a = 0; a < ATRIBUTOS; ++a)
        {
            const auto& um = c.pontos.um[a];
            int v = std::min(p.distribuidos[a], sobra);
            sobra -= v;
            for (const auto& b : c.bonus) if (b.tipo == Tipo::PONTOS && b.atributo == static_cast<int>(a)) v += static_cast<int>(b.soma(p.prestigios));
            r[a] = !um.ativo ? 0 : um.maximo ? std::min(v, um.maximo) : v;
        }
        return r;
    }
    Cinco extras_do_jogo(const Config& c, const Perfil& p)
    {
        const Seis v = pontos_que_valem(c, p);
        Cinco r{};
        for (size_t a = 0; a < DO_JOGO; ++a) r[a] = v[a] * static_cast<int>(c.pontos.um[a].vale);
        return r;
    }
    Dano dano(const Config& c, const Perfil& p)
    {
        Dano d;
        if (!c.ativo) return d;
        const double pela_defesa = pontos_que_valem(c, p)[DEFESA] * c.pontos.um[DEFESA].vale;
        for (size_t l = 0; l < LADOS; ++l)
            for (size_t pal = 0; pal < 2; ++pal)
            {
                double mais = 0, menos = pal ? 0 : pela_defesa;
                for (const auto& b : c.bonus)
                {
                    if (!b.lados[l] || (pal && !b.com_pal)) continue;
                    if (b.tipo == Tipo::MAIS_DANO) mais += b.soma(p.prestigios);
                    if (b.tipo == Tipo::MENOS_DANO) menos += b.soma(p.prestigios);
                }
                d.mais[l][pal] = std::min(mais, c.mais_dano), d.menos[l][pal] = std::min(menos, c.menos_dano);
                d.algum = d.algum || d.mais[l][pal] > 0 || d.menos[l][pal] > 0;
            }
        return d;
    }
    double fator(const Dano* quem_bate, const Dano* quem_apanha, Lado bate, Lado apanha)
    {
        double f = 1;
        if (quem_bate && (bate == JOGADOR || bate == PAL_EM_CAMPO)) f *= 1 + quem_bate->mais[apanha][bate == PAL_EM_CAMPO] / 100;
        if (quem_apanha && (apanha == JOGADOR || apanha == PAL_EM_CAMPO)) f *= 1 - quem_apanha->menos[bate][apanha == PAL_EM_CAMPO] / 100;
        return f;
    }
    std::set<std::string> titulos(const Config& c, int n)
    {
        std::set<std::string> r;
        for (const auto& b : c.bonus) if (b.tipo == Tipo::TITULO && b.vale(n)) r.insert(b.qual);
        return r;
    }
    std::vector<Entrega> entregas(const Config& c, int n)
    {
        std::vector<Entrega> r;
        for (const auto& b : c.bonus)
        {
            if (b.tipo == Tipo::KIT && b.vale(n)) r.push_back({n, true, b.qual, 1, 0, false});
            if (const int q = b.tipo == Tipo::ITEM ? static_cast<int>(b.no(n)) : 0; q > 0) r.push_back({n, false, b.qual, q, 0, false});
        }
        return r;
    }
    std::vector<Linha> linhas_do_bonus(const Config& c, int n, bool so_este)
    {
        std::vector<Linha> r;
        if (!c.ativo || n < 1) return r;
        for (const auto& b : c.bonus)
        {
            const double v = so_este ? b.no(n) : b.soma(n);
            switch (b.tipo)
            {
            case Tipo::PONTOS:
                if (v > 0 && c.pontos.ativo) r.push_back({"linha_pontos", {{"quantos", numero(v)}, {"atributo", b.atributo < 0 ? "" : ATRIBUTO[static_cast<size_t>(b.atributo)]}}});
                break;
            case Tipo::MAIS_DANO: if (v > 0) r.push_back({"linha_mais_dano", {{"porcento", numero(v)}}}); break;
            case Tipo::MENOS_DANO: if (v > 0) r.push_back({"linha_menos_dano", {{"porcento", numero(v)}}}); break;
            case Tipo::ITEM: if (v > 0 && so_este) r.push_back({"linha_item", {{"quantos", numero(v)}, {"item", b.nome.empty() ? b.qual : b.nome}}}); break;
            case Tipo::KIT: if (b.vale(n) && so_este) r.push_back({"linha_kit", {{"kit", b.nome.empty() ? b.qual : b.nome}}}); break;
            case Tipo::TITULO: if (b.vale(n) && (!so_este || n == b.de)) r.push_back({"linha_titulo", {{"titulo", b.nome.empty() ? b.qual : b.nome}}}); break;
            }
        }
        if (c.xp.ativo && (!so_este || c.xp_de(n) != c.xp_de(n - 1))) r.push_back({"linha_xp", {{"porcento", numero(c.xp_de(n) * 100)}}});
        return r;
    }

    // --- Pode? ---------------------------------------------------------------------------------------------------------------

    Motivo pode(const Config& c, const Perfil& p, const Estado& e, int64_t agora, bool sem_espera, int64_t* falta)
    {
        const auto& f = c.fazer;
        if (!c.ativo || !f.ativo) return DESLIGADO;
        if (f.maximo && p.prestigios >= f.maximo) return NO_MAXIMO;
        if (f.nivel ? e.nivel < f.nivel : !e.no_ultimo_nivel) return FALTA_NIVEL;
        if (e.nivel <= f.volta) return FALTA_NIVEL;
        const int64_t ate = p.ultimo ? p.ultimo + f.espera * 1000 : 0;
        if (!sem_espera && f.espera && ate > agora)
        {
            if (falta) *falta = (ate - agora + 999) / 1000;
            return ESPERE;
        }
        return PODE;
    }

    // --- As mudanças ------------------------------------------------------------------------------------------------------------

    void registrar(const Config& c, Perfil& p, Feito f)
    {
        f.numero = ++p.prestigios, f.ultimo_antes = p.ultimo, f.distribuidos = p.distribuidos;
        p.ultimo = f.quando;
        for (auto& e : entregas(c, f.numero)) p.entregas.push_back(std::move(e));
        p.feitos.push_back(std::move(f));
    }
    Feito retirar(const Config& c, Perfil& p)
    {
        Feito f = p.feitos.back();
        p.feitos.pop_back();
        p.prestigios = std::max(0, p.prestigios - 1), p.ultimo = f.ultimo_antes;
        std::erase_if(p.entregas, [&](const Entrega& e) { return e.numero == f.numero && !e.entregue; });
        if (soma(p.distribuidos) > pontos_ganhos(c, p.prestigios)) p.distribuidos = f.distribuidos;
        devolver_se_passou(c, p);
        return f;
    }
    void devolver_se_passou(const Config& c, Perfil& p)
    {
        if (soma(p.distribuidos) > pontos_ganhos(c, p.prestigios)) p.distribuidos = {};
    }

    Json acerto_ao_fazer(const Config& c, const Estado& antes, const Estado& depois, int por_nivel)
    {
        Json r;
        const auto& f = c.fazer;
        if (f.atributos_ficam)
        {
            for (size_t a = 0; a < DO_JOGO; ++a) r[ATRIBUTO[a]] = antes.normais[a];
            r["livres"] = antes.livres;
        }
        else if (f.de_fora_ficam && por_nivel > 0)
        {
            const int fora = antes.total() - (antes.nivel - 1) * por_nivel;
            // Pelo total, e não somando: se o servidor caiu e este passo já tinha sido feito, não soma de novo
            if (const int falta = (depois.nivel - 1) * por_nivel + fora - depois.total(); fora > 0 && falta > 0) r["livres"] = depois.livres + falta;
        }
        if (f.tecnologia_fica) r["tecnologia"] = antes.tecnologia;
        return r;
    }
    Volta ao_desfazer(const Feito& f, const Estado& agora, int por_nivel, int tecnologia_por_nivel)
    {
        Volta v{std::max(f.antes.nivel, agora.nivel), std::max(f.antes.xp, agora.xp), {}};
        const int subiu = std::max(0, agora.nivel - f.depois.nivel), acima = std::max(0, agora.nivel - f.antes.nivel);
        const int por_fora = std::max(0, agora.total() - f.depois.total() - subiu * por_nivel);
        for (size_t a = 0; a < DO_JOGO; ++a) v.pontos[ATRIBUTO[a]] = f.antes.normais[a];
        v.pontos["livres"] = f.antes.livres + por_fora + acima * por_nivel;
        v.pontos["tecnologia"] = std::max(0, agora.tecnologia - subiu * tecnologia_por_nivel + f.antes.tecnologia - f.depois.tecnologia + acima * tecnologia_por_nivel);
        return v;
    }

    // --- Depois de um reinício --------------------------------------------------------------------------------------------------

    bool aconteceu(const Andamento& a, int nivel, int volta)
    {
        // desfazer: "antes" é o nível baixo, e o de destino não está aqui; subir um nível jogando não conta
        return a.desfazer ? nivel > a.antes.nivel + 1 : nivel * 2 <= a.antes.nivel + volta;
    }
    void ao_ligar(Perfil& p, int64_t partida, int64_t salvo)
    {
        for (auto& m : p.mudancas) if (m.partida != partida && salvo && m.quando > salvo) m.fora = true;
        for (auto& e : p.entregas) if (e.entregue && salvo && e.entregue > salvo && !e.repetida) e.entregue = 0, e.repetida = true; // o item sumiu com o mundo que não foi salvo
        std::erase_if(p.entregas, [](const Entrega& e) { return e.entregue != 0; });
    }
    std::vector<Voltou> conferir(const Config& c, Perfil& p, int64_t partida, int64_t xp_agora)
    {
        std::vector<Voltou> r;
        // XP nunca diminui sozinho. Mais perto do que tinha antes da mudança do que da última vez que o vi = o mundo é de antes dela
        while (!p.mudancas.empty() && p.mudancas.back().partida != partida)
        {
            const Mudanca m = p.mudancas.back();
            const bool nao_esta = r.empty() ? std::abs(xp_agora - m.xp_antes) < std::abs(xp_agora - p.xp) : m.fora;
            if (!nao_esta || (!m.desfazer && p.feitos.empty())) break;
            p.mudancas.pop_back();
            if (m.desfazer && m.feito)
            {
                p.prestigios++, p.ultimo = m.feito->quando, p.feitos.push_back(*m.feito);
                r.push_back({true, p.prestigios});
            }
            else r.push_back({false, retirar(c, p).numero});
            p.xp = m.xp_antes;
        }
        std::erase_if(p.mudancas, [&](const Mudanca& m) { return m.partida != partida; }); // o mundo que abriu já as tem
        if (!r.empty()) p.acerto = nullptr;
        p.xp = xp_agora;
        return r;
    }
    void ver_xp(Perfil& p, int64_t partida, int64_t xp, int nivel)
    {
        p.xp = xp, p.nivel = nivel;
        // Andou metade do caminho de volta: o jogo salvou o mundo muitas vezes desde então
        std::erase_if(p.mudancas, [&](const Mudanca& m) { return m.partida == partida && std::abs(xp - m.xp_depois) * 2 >= std::abs(m.xp_antes - m.xp_depois) && std::abs(xp - m.xp_antes) * 2 <= std::abs(m.xp_antes - m.xp_depois); });
    }

    int extras_certos(int tem, int posto, int& de_fora, int alvo)
    {
        // Os dele são o que sobra. Se o mundo voltou atrás, sobra menos do que já vi: os pontos do módulo é que sumiram, não os dele
        de_fora = std::max(std::max(0, tem - posto), std::min(tem, de_fora));
        return de_fora + alvo;
    }
    Cinco completar(const Cinco& normais, const Cinco& extras, const Cinco& meus, int livres, int tela)
    {
        Cinco r{};
        for (size_t a = 0; a < DO_JOGO; ++a)
        {
            if (!meus[a] || normais[a] >= tela || normais[a] + extras[a] < tela) continue;
            r[a] = std::max(0, std::min({tela - normais[a], livres, meus[a]}));
            livres -= r[a];
        }
        return r;
    }
}
