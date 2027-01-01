#include "config.hpp"

#include "leitor.hpp"

namespace prestigio
{
    using nlohmann::json;

    namespace
    {
        constexpr int MAIOR_PRESTIGIO = 1000;
        const std::map<std::string, std::string> COMANDOS = {{"prestigio", "prestigio"}, {"pontos", "meuspontos"}, {"ranking", "prestigioranking"}, {"admin", "prestigioadmin"}, {"recarregar", "prestigiorecarregar"}};

        std::vector<std::string> com_aspas(const std::vector<std::string>& l)
        {
            std::vector<std::string> r;
            for (const auto& x : l) r.push_back("\"" + x + "\"");
            return r;
        }
        // Um número, ou uma lista com um por prestígio. Errado: fica como estava, e devolve false
        bool por_prestigio(Leitor& l, const std::string& k, std::vector<double>& v, double menor, double maior, bool inteiro)
        {
            const json* x = l.pegar(k);
            if (!x) return true;
            const auto serve = [&](const json& i) { return i.is_number() && i.get<double>() >= menor && i.get<double>() <= maior && (!inteiro || i.get<double>() == std::floor(i.get<double>())); };
            const bool certo = x->is_array() ? !x->empty() && x->size() <= 1000 && std::all_of(x->begin(), x->end(), serve) : serve(*x);
            if (!certo)
                return l.erro(k, std::string("é um número ") + (inteiro ? "inteiro " : "") + "sem aspas, de " + Leitor::escrito(menor) + " a " + Leitor::escrito(maior) + ", ou uma lista com um para cada prestígio, como [2, 2, 3]"), false;
            v = x->is_array() ? x->get<std::vector<double>>() : std::vector<double>{x->get<double>()};
            return true;
        }
        void nomes(Leitor& l, const std::string& k, std::vector<std::string>& v, const char* que)
        {
            const json* x = l.pegar(k);
            if (!x) return;
            if (x->is_array() && std::all_of(x->begin(), x->end(), [](const json& i) { return i.is_string() && !i.get<std::string>().empty(); })) v = x->get<std::vector<std::string>>();
            else l.erro(k, std::string("é uma lista entre [ ] de ") + que + "; vazia = nenhuma");
        }
        void palavra(Leitor& l, const char* k, bool& v, const char* sim, const char* nao)
        {
            std::string s = v ? sim : nao;
            l.escolha(k, s, {sim, nao});
            v = s == sim;
        }
        template <typename F>
        void grupo(Leitor& l, const char* k, F f)
        {
            const json* x = l.pegar(k);
            if (!x) return;
            Leitor d = l.dentro(k, *x);
            f(d), d.resto();
        }
        double do_indice(const std::vector<double>& v, int i) { return v.empty() || i < 0 ? 0 : v[std::min(static_cast<size_t>(i), v.size() - 1)]; }
    }

    int atributo_de(const std::string& escrito)
    {
        static const std::map<std::string, int> OUTROS = {{"hp", VIDA}, {"estamina", STAMINA}, {"vigor", STAMINA}, {"atk", ATAQUE}, {"dano", ATAQUE}, {"forca", ATAQUE}, {"work", TRABALHO}, {"carga", PESO}, {"def", DEFESA}};
        const std::string s = simples(aparar(escrito));
        for (int a = 0; a < ATRIBUTOS; ++a) if (s == ATRIBUTO[static_cast<size_t>(a)]) return a;
        const auto i = OUTROS.find(s);
        return i == OUTROS.end() ? -1 : i->second;
    }

    std::string numero(double v)
    {
        std::string s = Leitor::escrito(std::round(v * 100) / 100);
        std::replace(s.begin(), s.end(), '.', ',');
        return s;
    }

    double Bonus::soma(int n) const
    {
        if (!ativo || n < de) return 0;
        if (ate) n = std::min(n, ate);
        const int vezes = n - de + 1, na_lista = std::min(vezes, static_cast<int>(por.size()));
        double s = 0;
        for (int i = 0; i < na_lista; ++i) s += por[static_cast<size_t>(i)];
        if (!por.empty()) s += por.back() * (vezes - na_lista);
        return maximo > 0 ? std::min(s, maximo) : s;
    }
    int Config::Fazer::quanto(const Custo& c, int n) const { return static_cast<int>(do_indice(c.quantos, n - 1)); }
    bool Config::algum(Tipo t) const
    {
        return std::any_of(bonus.begin(), bonus.end(), [&](const Bonus& b) { return b.ativo && b.tipo == t; });
    }
    bool Config::muda_dano() const { return ativo && (algum(Tipo::MAIS_DANO) || algum(Tipo::MENOS_DANO) || (pontos.ativo && pontos.um[DEFESA].ativo && pontos.um[DEFESA].vale > 0)); }
    double Config::xp_de(int n) const { return ativo && xp.ativo ? do_indice(xp.porcento, n) / 100 : 1; }

    const std::map<std::string, Texto>& textos_de_fabrica()
    {
        static const std::map<std::string, Texto> t = {
            {"titulo", {"Prestígio", {"nome"}}},
            {"quanto", {"Prestígio {prestigio}[ de {maximo}]", {"prestigio", "maximo"}}},
            {"pode", {"Você já pode fazer o próximo: digite {comando} subir", {"comando"}}},
            {"bonus_de_agora", {"O que você já ganhou:", {}}},
            {"bonus_do_proximo", {"O próximo dá:", {}}},
            {"linha_pontos", {"{quantos} pontos de prestígio[ em {atributo}]", {"quantos", "atributo"}}},
            {"linha_mais_dano", {"+{porcento}% de dano", {"porcento"}}},
            {"linha_menos_dano", {"-{porcento}% de dano recebido", {"porcento"}}},
            {"linha_item", {"{quantos}x {item}", {"quantos", "item"}}},
            {"linha_kit", {"Kit {kit}", {"kit"}}},
            {"linha_titulo", {"Título {titulo}", {"titulo"}}},
            {"linha_xp", {"XP: você ganha {porcento}%", {"porcento"}}},
            {"distribuir", {"Pontos de prestígio livres: {livres}. Para usar: {comando} <atributo> <quantos>", {"livres", "comando"}}},
            {"atributo", {"{atributo}: {pontos}[ de {maximo}] (+{valor})", {"atributo", "pontos", "maximo", "valor"}}},
            {"atributo_defesa", {"{atributo}: {pontos}[ de {maximo}] (-{valor}% de dano recebido)", {"atributo", "pontos", "maximo", "valor"}}},
            {"esperando_lugar", {"Há {quantos} entregas esperando lugar no seu inventário.", {"quantos"}}},
            {"confirmar_titulo", {"Fazer o prestígio {prestigio}", {"prestigio"}}},
            {"volta", {"Você volta do nível {nivel} ao nível {volta}.", {"nivel", "volta"}}},
            {"atributos_zeram", {"Os pontos de atributo voltam: ficam só os do nível {volta}.", {"volta"}}},
            {"atributos_ficam", {"Os seus pontos de atributo ficam.", {}}},
            {"fica", {"Itens, Pals e tecnologias liberadas ficam com você.", {}}},
            {"custa", {"Custa: {itens}", {"itens"}}},
            {"codigo", {"Para confirmar, digite em até {tempo}:\n{comando} subir {codigo}", {"tempo", "comando", "codigo"}}},
            {"codigo_errado", {"O código não é esse, ou já venceu. Digite {comando} subir para ver um novo.", {"comando"}}},
            {"feito", {"Prestígio {prestigio}! Você voltou ao nível {volta}.", {"prestigio", "volta"}}},
            {"feito_para_todos", {"{nome} alcançou o prestígio {prestigio}!", {"nome", "prestigio"}}},
            {"falta_nivel", {"Falta chegar ao nível {nivel} para fazer prestígio. Você está no {agora}.", {"nivel", "agora"}}},
            {"falta_ultimo_nivel", {"Falta chegar ao último nível do jogo para fazer prestígio. Você está no {agora}.", {"agora"}}},
            {"no_maximo", {"Você já fez os {maximo} prestígios que existem.", {"maximo"}}},
            {"espere", {"O próximo prestígio só daqui a {tempo}.", {"tempo"}}},
            {"em_combate", {"Em combate não dá. Espere {tempo}.", {"tempo"}}},
            {"montado", {"Desça da montaria antes.", {}}},
            {"zona", {"Aqui não dá para fazer prestígio.", {}}},
            {"morto", {"Você precisa estar de pé.", {}}},
            {"falta_item", {"Falta {quantos}x {item}.", {"quantos", "item"}}},
            {"desligado", {"O prestígio está desligado neste servidor.", {}}},
            {"defeito", {"Não deu para fazer o prestígio agora. Nada mudou.", {}}},
            {"entregue", {"Prestígio {prestigio}: você recebeu {o_que}.", {"prestigio", "o_que"}}},
            {"sem_lugar", {"Esvazie o inventário: {o_que} do seu prestígio está esperando.", {"o_que"}}},
            {"distribuiu", {"{atributo}: {pontos} pontos de prestígio. Restam {livres}.", {"atributo", "pontos", "livres"}}},
            {"sem_livres", {"Você tem {livres} pontos de prestígio livres.", {"livres"}}},
            {"atributo_cheio", {"{atributo} aceita até {maximo} pontos de prestígio.", {"atributo", "maximo"}}},
            {"atributo_no_limite", {"O jogo não aceita mais pontos em {atributo}.", {"atributo"}}},
            {"atributo_desconhecido", {"Os atributos são: {atributos}.", {"atributos"}}},
            {"refez", {"Os seus pontos de prestígio estão livres: {livres}.", {"livres"}}},
            {"tem_livres", {"Você tem {livres} pontos de prestígio para usar: {comando}", {"livres", "comando"}}},
            {"normais", {"{atributo}: {pontos} pontos normais. Restam {livres}.", {"atributo", "pontos", "livres"}}},
            {"normais_como", {"{comando} <atributo> <quantos> põe os seus pontos livres onde a tela do jogo não deixa mais. Você tem {livres}.", {"comando", "livres"}}},
            {"normais_cheio", {"{atributo} já tem os {maximo} pontos normais.", {"atributo", "maximo"}}},
            {"normais_sem_livres", {"Você não tem pontos livres.", {}}},
            {"desfeito", {"O seu prestígio {prestigio} foi desfeito. Você voltou ao nível {nivel}.", {"prestigio", "nivel"}}},
            {"mundo_voltou", {"O servidor voltou a um momento de antes do seu prestígio {prestigio}. Ele não aconteceu, e você pode fazer de novo.", {"prestigio"}}},
            {"corrigido", {"O seu prestígio agora é {prestigio}.", {"prestigio"}}},
            {"ranking_titulo", {"Ranking de prestígio", {}}},
            {"ranking_linha", {"{lugar}. {nome}: prestígio {prestigio}[, nível {nivel}]", {"lugar", "nome", "prestigio", "nivel"}}},
            {"ranking_vazio", {"Ninguém fez prestígio ainda.", {}}},
            {"nome_vida", {"Vida", {}}},
            {"nome_stamina", {"Stamina", {}}},
            {"nome_ataque", {"Ataque", {}}},
            {"nome_trabalho", {"Trabalho", {}}},
            {"nome_peso", {"Peso", {}}},
            {"nome_defesa", {"Defesa", {}}},
        };
        return t;
    }

    Config ler_config(const json& j)
    {
        Config c;
        Leitor l(j, "", c.ruim);
        l.sim("ativo", c.ativo), l.sim("enviar", c.enviar), l.sim("gravar", c.gravar);
        grupo(l, "fazer", [&](Leitor& d) {
            auto& f = c.fazer;
            d.sim("ativo", f.ativo);
            d.inteiro("nivel", f.nivel, 0, 250), d.inteiro("volta_ao_nivel", f.volta, 1, 249), d.inteiro("maximo", f.maximo, 0, MAIOR_PRESTIGIO);
            if (f.nivel && f.volta >= f.nivel) d.erro("volta_ao_nivel", "tem de ser menor que o \"nivel\"; a parte fica desligada"), f.ativo = false;
            d.tempo("espera", f.espera, 0, 366 * 86400);
            if (const json* x = d.pegar("custo"))
            {
                if (!x->is_array()) d.erro("custo", "é uma lista entre [ ], como [{ \"item\": \"AncientParts2\", \"quantidade\": 10 }]; a parte fica desligada"), f.ativo = false;
                else
                    for (size_t i = 0; i < x->size(); ++i)
                    {
                        Leitor u = d.dentro("custo." + std::to_string(i + 1), (*x)[i]);
                        Config::Custo k{"", {1}};
                        const json* item = u.pegar("item");
                        bool certo = item && item->is_string() && !item->get<std::string>().empty();
                        if (!certo) u.erro("item", "é o id de um item, entre aspas; a parte fica desligada");
                        else k.item = *item;
                        if (!por_prestigio(u, "quantidade", k.quantos, 0, 999999, true)) certo = false;
                        u.resto();
                        if (certo) f.custo.push_back(k);
                        else f.ativo = false; // prestígio de graça por engano não: só com o custo certo
                    }
            }
            grupo(d, "confirmar", [&](Leitor& e) { e.sim("ativo", f.confirmar), e.tempo("tempo", f.confirmar_tempo, 10, 3600), e.inteiro("digitos", f.digitos, 2, 8); });
            grupo(d, "nao_pode", [&](Leitor& e) { e.sim("em_combate", f.nao_em_combate), e.sim("montado", f.nao_montado), nomes(e, "nas_zonas", f.nao_nas_zonas, "ids ou etiquetas de zona"); });
            nomes(d, "so_nas_zonas", f.so_nas_zonas, "ids ou etiquetas de zona");
            grupo(d, "ao_fazer", [&](Leitor& e) {
                palavra(e, "pontos_de_atributo", f.atributos_ficam, "ficam", "os_do_nivel");
                palavra(e, "pontos_de_tecnologia", f.tecnologia_fica, "ficam", "os_do_nivel");
                palavra(e, "pontos_ganhos_por_fora", f.de_fora_ficam, "ficam", "somem");
                e.sim("recolher_pal", f.recolher_pal);
            });
        });
        grupo(l, "pontos", [&](Leitor& d) {
            auto& p = c.pontos;
            d.sim("ativo", p.ativo);
            d.inteiro("limite_do_jogo", p.limite_do_jogo, 0, 9999);
            d.sim("jogador_pode_refazer", p.refazer), d.sim("completar_normais", p.completar);
            grupo(d, "atributos", [&](Leitor& e) {
                for (size_t a = 0; a < ATRIBUTOS; ++a)
                    grupo(e, ATRIBUTO[a], [&](Leitor& u) {
                        u.sim("ativo", p.um[a].ativo), u.inteiro("maximo", p.um[a].maximo, 0, 9999);
                        if (a == DEFESA) return u.numero("porcento", p.um[a].vale, 0, 90);
                        int v = static_cast<int>(p.um[a].vale);
                        u.inteiro("vale", v, 1, 100), p.um[a].vale = v;
                    });
            });
        });
        grupo(l, "limites", [&](Leitor& d) { d.numero("mais_dano", c.mais_dano, 0, 900), d.numero("menos_dano_recebido", c.menos_dano, 0, 90); });
        grupo(l, "xp", [&](Leitor& d) {
            d.sim("ativo", c.xp.ativo);
            if (!por_prestigio(d, "porcento", c.xp.porcento, 0, 10000, false)) c.xp.ativo = false;
        });
        grupo(l, "ranking", [&](Leitor& d) { d.sim("ativo", c.ranking.ativo), d.inteiro("quantos", c.ranking.quantos, 1, 20); });
        grupo(l, "avisos", [&](Leitor& d) { d.sim("ativo", c.avisos.ativo), d.sim("ao_entrar", c.avisos.ao_entrar), d.escolha("para_todos", c.avisos.para_todos, {"nao", "chat", "tela"}); });
        c.comandos = COMANDOS;
        grupo(l, "comandos", [&](Leitor& d) {
            for (auto& [k, v] : c.comandos)
                if (const json* x = d.pegar(k))
                {
                    if (x->is_string() && x->get<std::string>().find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_") == std::string::npos) v = *x;
                    else d.erro(k, "é o nome do comando sem o !, só com letras minúsculas e números; \"\" = não criar");
                }
        });
        c.textos = ler_textos(l, textos_de_fabrica());
        l.resto();
        return c;
    }

    bool ler_bonus(const std::string& id, const json& j, Bonus& b, std::vector<std::string>& ruim)
    {
        b = {};
        b.id = id;
        std::vector<std::string> e;
        Leitor l(j, "", e);
        const size_t nada = e.size();
        l.sim("ativo", b.ativo);
        std::string tipo;
        const std::vector<std::string> tipos(TIPO.begin(), TIPO.end());
        if (const json* x = l.pegar("tipo"))
        {
            if (*x == "grupo") l.erro("tipo", "\"grupo\" não existe: o alado-comandos só lê os grupos do config.json dele");
            else if (x->is_string() && !std::count(tipos.begin(), tipos.end(), x->get<std::string>()) && !parecido(*x, tipos).empty()) l.erro("tipo", "não existe; você quis dizer \"" + parecido(*x, tipos) + "\"?");
            else l.escolha("tipo", tipo, tipos);
        }
        else l.erro("tipo", "falta. Pode ser " + juntar(com_aspas(tipos), " ou "));
        for (size_t t = 0; t < TIPO.size(); ++t) if (tipo == TIPO[t]) b.tipo = static_cast<Tipo>(t);
        const auto texto = [&](const char* k, std::string& v) {
            if (const json* x = l.pegar(k)) x->is_string() ? void(v = aparar(*x)) : l.erro(k, "é um texto entre aspas");
        };
        texto("nome", b.nome);
        l.inteiro("do_prestigio", b.de, 1, MAIOR_PRESTIGIO), l.inteiro("ate_o_prestigio", b.ate, 0, MAIOR_PRESTIGIO);
        if (b.ate && b.ate < b.de) l.erro("ate_o_prestigio", "tem de ser 0 (sem fim), ou a partir do \"do_prestigio\"");
        // Os lados de um golpe
        const auto lados = [&](const char* k) {
            b.lados.fill(true);
            const json* x = l.pegar(k);
            if (!x) return;
            const std::vector<std::string> pode(LADO.begin(), LADO.end());
            b.lados.fill(false);
            if (!x->is_array() || x->empty()) return l.erro(k, "é uma lista entre [ ] com " + juntar(com_aspas(pode)));
            for (const auto& i : *x)
            {
                const std::string s = i.is_string() ? i.get<std::string>() : "";
                const auto p = std::find(pode.begin(), pode.end(), s);
                if (p != pode.end()) b.lados[static_cast<size_t>(p - pode.begin())] = true;
                else l.erro(k, "não aceita " + i.dump() + "; só " + juntar(com_aspas(pode)));
            }
        };
        const auto id_de = [&](const char* k, const char* que) {
            texto(k, b.qual);
            if (b.qual.empty()) l.erro(k, std::string("falta: é ") + que);
        };
        if (!tipo.empty())
            switch (b.tipo)
            {
            case Tipo::PONTOS:
            {
                por_prestigio(l, "por_prestigio", b.por, 0, 1000, true), l.numero("maximo", b.maximo, 0, 9999);
                std::string a = "livre";
                std::vector<std::string> pode = {"livre"};
                pode.insert(pode.end(), ATRIBUTO.begin(), ATRIBUTO.end());
                l.escolha("atributo", a, pode);
                b.atributo = a == "livre" ? -1 : atributo_de(a);
                break;
            }
            case Tipo::MAIS_DANO:
                por_prestigio(l, "por_prestigio", b.por, 0, 900, false), l.numero("maximo", b.maximo, 0, 900), lados("em"), l.sim("vale_para_o_pal", b.com_pal);
                break;
            case Tipo::MENOS_DANO:
                por_prestigio(l, "por_prestigio", b.por, 0, 90, false), l.numero("maximo", b.maximo, 0, 90), lados("de"), l.sim("vale_para_o_pal", b.com_pal);
                break;
            case Tipo::ITEM:
                por_prestigio(l, "por_prestigio", b.por, 0, 9999, true), l.numero("maximo", b.maximo, 0, 999999), id_de("item", "o id de um item, como \"PalSphere_Mega\"");
                break;
            case Tipo::KIT: id_de("kit", "o nome de um kit do alado-kits"); break;
            case Tipo::TITULO: id_de("titulo", "o nome de um arquivo de titulos/ do alado-identidade, sem .json"); break;
            }
        if (!tipo.empty()) l.resto();
        for (const auto& t : e) ruim.push_back("bonus/" + id + ".json: " + t);
        return e.size() == nada && (j.is_object());
    }
}
