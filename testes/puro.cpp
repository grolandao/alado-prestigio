// As regras sem o jogo: o que cada prestígio dá, a conta dos pontos, a queda do servidor em cada passo, a configuração, os exemplos e os documentos.
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>

#include "../AladoPrestigio/src/regras.hpp"
#include "../AladoPrestigio/src/texto.hpp"
#include "../AladoPrestigio/src/leitor.hpp"

using namespace prestigio;
using S = std::string;
static int certas = 0, erradas = 0;
#define CONFERE(x) ((x) ? void(++certas) : void((++erradas, std::cout << "ERRO linha " << __LINE__ << ": " #x "\n")))
template <typename A, typename B>
void igual(const A& a, const B& b, int linha)
{
    if (a == b) ++certas;
    else ++erradas, std::cout << "ERRO linha " << linha << ": veio [" << a << "], era [" << b << "]\n";
}
#define IGUAL(a, b) igual(a, b, __LINE__)
#define RUIM(j, t) { const Config x = ler_config(Json::parse(j)); CONFERE(x.ruim.size() == 1); igual(x.ruim.empty() ? S() : x.ruim[0], S(t), __LINE__); }

static S ler(const std::filesystem::path& p)
{
    std::ostringstream o;
    o << std::ifstream(p, std::ios::binary).rdbuf();
    return o.str();
}
static Config pasta(const std::filesystem::path& p, bool tudo_ligado = false) // config.json + bonus/
{
    const auto abrir = [&](const std::filesystem::path& a) {
        S t = ler(a);
        if (tudo_ligado) for (size_t i; (i = t.find("\"ativo\": false")) != S::npos;) t.replace(i, 14, "\"ativo\": true");
        Json j;
        IGUAL(ler_json(t, j), "");
        return j;
    };
    Config c = ler_config(abrir(p / "config.json"));
    std::vector<std::filesystem::path> l;
    for (const auto& a : std::filesystem::directory_iterator(p / "bonus")) if (a.path().stem().string()[0] != '_') l.push_back(a.path());
    std::sort(l.begin(), l.end());
    for (const auto& a : l)
    {
        Bonus b;
        CONFERE(ler_bonus(a.stem().string(), abrir(a), b, c.ruim));
        c.bonus.push_back(b);
    }
    for (const auto& x : c.ruim) std::cout << p << ": " << x << "\n";
    CONFERE(c.ruim.empty());
    return c;
}
static Bonus bonus(const S& j)
{
    Bonus b;
    std::vector<S> ruim;
    CONFERE(ler_bonus("x", Json::parse(j), b, ruim));
    for (const auto& x : ruim) std::cout << x << "\n";
    return b;
}
static S bonus_ruim(const S& j)
{
    Bonus b;
    std::vector<S> ruim;
    CONFERE(!ler_bonus("x", Json::parse(j), b, ruim));
    return ruim.empty() ? "" : ruim[0];
}
static Estado gente(int nivel, int64_t xp, int livres = 0, Cinco normais = {}, int tecnologia = 0)
{
    Estado e;
    e.nivel = nivel, e.xp = xp, e.livres = livres, e.normais = normais, e.tecnologia = tecnologia, e.no_ultimo_nivel = nivel == 80;
    return e;
}

int main(int, char** v)
{
    const std::filesystem::path repo = v[1];

    // --- De fábrica: nada ligado; e tudo ligado também é válido
    Config f = pasta(repo / "AladoPrestigio"), t = pasta(repo / "AladoPrestigio", true);
    CONFERE(!f.fazer.ativo && !f.pontos.ativo && !f.xp.ativo && !f.ranking.ativo && !f.muda_dano() && f.xp_de(5) == 1);
    Perfil dez;
    dez.prestigios = 10;
    CONFERE(!dano(f, dez).algum && extras_do_jogo(f, dez) == Cinco{} && titulos(f, 10).empty() && entregas(f, 10).empty() && linhas_do_bonus(f, 10, false).empty());
    CONFERE(t.fazer.ativo && t.pontos.ativo && t.muda_dano() && pontos_ganhos(t, 10) == 20 && t.xp_de(3) == 0.7 && t.xp_de(99) == 0.5);
    CONFERE(ler_config(Json::object()).ruim.empty());

    // --- Erros de configuração: cada um diz o que fazer
    RUIM(R"({"fazr":{}})", "\"fazr\" não existe; você quis dizer \"fazer\"?");
    RUIM(R"({"fazer":{"espera":"2 dias"}})", "\"fazer.espera\" é um tempo de \"0s\" a \"366d\", com o número colado na unidade (s, min, h, d): escreva \"2d\"");
    RUIM(R"({"fazer":{"ao_fazer":{"pontos_de_atributo":"somem"}}})", "\"fazer.ao_fazer.pontos_de_atributo\" só pode ser \"ficam\" ou \"os_do_nivel\"");
    RUIM(R"({"fazer":{"ativo":true,"nivel":10,"volta_ao_nivel":10}})", "\"fazer.volta_ao_nivel\" tem de ser menor que o \"nivel\"; a parte fica desligada");
    RUIM(R"({"xp":{"porcento":[100,"80"]}})", "\"xp.porcento\" é um número sem aspas, de 0 a 10000, ou uma lista com um para cada prestígio, como [2, 2, 3]");
    RUIM(R"({"textos":{"feito":"{nivel}!"}})", "\"textos.feito\" não conhece {nivel}; os campos dele são {prestigio}, {volta}");
    RUIM(R"({"comandos":{"pontos":"Pontos!"}})", "\"comandos.pontos\" é o nome do comando sem o !, só com letras minúsculas e números; \"\" = não criar");
    // custo errado não vira prestígio de graça
    for (const char* x : {R"({"fazer":{"ativo":true,"custo":[{"itm":"Wood"}]}})", R"({"fazer":{"ativo":true,"custo":"Wood"}})", R"({"fazer":{"ativo":true,"custo":[{"item":"Wood","quantidade":-1}]}})"}) CONFERE(!ler_config(Json::parse(x)).fazer.ativo);
    IGUAL(bonus_ruim(R"({"ativo":true})"), "bonus/x.json: \"tipo\" falta. Pode ser \"pontos_de_atributo\" ou \"mais_dano\" ou \"menos_dano_recebido\" ou \"item\" ou \"kit\" ou \"titulo\"");
    IGUAL(bonus_ruim(R"({"tipo":"grupo"})"), "bonus/x.json: \"tipo\" \"grupo\" não existe: o alado-comandos só lê os grupos do config.json dele");
    IGUAL(bonus_ruim(R"({"tipo":"mais_dno"})"), "bonus/x.json: \"tipo\" não existe; você quis dizer \"mais_dano\"?");
    IGUAL(bonus_ruim(R"({"tipo":"item"})"), "bonus/x.json: \"item\" falta: é o id de um item, como \"PalSphere_Mega\"");
    IGUAL(bonus_ruim(R"({"tipo":"mais_dano","em":["todos"]})"), "bonus/x.json: \"em\" não aceita \"todos\"; só \"jogador\", \"pal_em_campo\", \"pal_de_base\", \"selvagem\"");
    CONFERE(bonus_ruim(R"({"tipo":"kit","kit":"vip","item":"x"})").find("\"item\" não existe") != S::npos);
    IGUAL(bonus_ruim(R"({"tipo":"titulo","titulo":"x","do_prestigio":5,"ate_o_prestigio":3})"), "bonus/x.json: \"ate_o_prestigio\" tem de ser 0 (sem fim), ou a partir do \"do_prestigio\"");

    // --- Quanto um bônus soma
    const Bonus lista = bonus(R"({"ativo":true,"tipo":"pontos_de_atributo","por_prestigio":[2,2,2,3,3,3,4,6,6,6]})");
    const int SOMA[] = {0, 2, 4, 6, 9, 12, 15, 19, 25, 31, 37, 43, 49};
    for (int n = 0; n <= 12; ++n) CONFERE(lista.soma(n) == SOMA[n]);
    const Bonus meio = bonus(R"({"ativo":true,"tipo":"item","item":"Wood","do_prestigio":3,"ate_o_prestigio":5,"por_prestigio":[10,20],"maximo":45})");
    CONFERE(meio.soma(2) == 0 && meio.soma(3) == 10 && meio.soma(4) == 30 && meio.soma(5) == 45 && meio.soma(9) == 45 && meio.no(5) == 15 && meio.no(6) == 0);
    CONFERE(bonus(R"({"tipo":"item","item":"Wood"})").soma(5) == 0);
    CONFERE(bonus(R"({"ativo":true,"tipo":"item","item":"Wood"})").soma(1000) == 1000);

    // --- Os valores do Domínio Alado
    const Config d = pasta(repo / "exemplos/dominio-alado");
    CONFERE(pontos_ganhos(d, 10) == 37 && d.fazer.nivel == 80 && d.fazer.volta == 1 && d.fazer.maximo == 10 && d.pontos.limite_do_jogo == 200 && d.pontos.completar);
    dez.distribuidos = {5, 5, 5, 2, 0, 20};
    CONFERE(extras_do_jogo(d, dez) == (Cinco{20, 10, 5, 4, 0}) && pontos_livres(d, dez) == 0);
    Dano dd = dano(d, dez);
    CONFERE(dd.algum && dd.menos[JOGADOR][0] == 40 && dd.menos[SELVAGEM][0] == 40 && dd.menos[SELVAGEM][1] == 0 && dd.mais[JOGADOR][0] == 0);
    CONFERE(std::abs(fator(nullptr, &dd, SELVAGEM, JOGADOR) - 0.6) < 1e-9 && fator(nullptr, &dd, SELVAGEM, PAL_EM_CAMPO) == 1 && fator(&dd, nullptr, JOGADOR, JOGADOR) == 1);
    dez.distribuidos = {0, 0, 0, 0, 0, 30}, CONFERE(dano(d, dez).menos[JOGADOR][0] == 40); // o máximo do atributo
    const double XP[] = {1, .8, .7, .6, .5, .4, .3, .2, .08, .04, .02};
    for (int n = 0; n <= 10; ++n) CONFERE(std::abs(d.xp_de(n) - XP[n]) < 1e-9);
    Config menos = d;
    menos.bonus[0].por = {1}; // a configuração encolheu: só vale o que cabe, e nada vira negativo
    dez.distribuidos = {8, 8, 0, 0, 0, 0};
    CONFERE(pontos_que_valem(menos, dez) == (Seis{8, 2, 0, 0, 0, 0}) && pontos_livres(menos, dez) == 0);

    // --- Bônus de dano somados, com o limite de todos
    Config c;
    c.bonus = {bonus(R"({"ativo":true,"tipo":"mais_dano","por_prestigio":5,"maximo":30,"em":["selvagem","pal_de_base"]})"), bonus(R"({"ativo":true,"tipo":"mais_dano","por_prestigio":10,"em":["selvagem"],"vale_para_o_pal":true})"),
               bonus(R"({"ativo":true,"tipo":"menos_dano_recebido","por_prestigio":10,"de":["jogador"],"vale_para_o_pal":true})")};
    Perfil p;
    p.prestigios = 4;
    dd = dano(c, p);
    CONFERE(dd.mais[SELVAGEM][0] == 60 && dd.mais[SELVAGEM][1] == 40 && dd.mais[PAL_DE_BASE][0] == 20 && dd.mais[JOGADOR][0] == 0 && dd.menos[JOGADOR][0] == 40 && dd.menos[JOGADOR][1] == 40 && dd.menos[SELVAGEM][0] == 0);
    CONFERE(std::abs(fator(&dd, nullptr, JOGADOR, SELVAGEM) - 1.6) < 1e-9 && std::abs(fator(&dd, &dd, JOGADOR, JOGADOR) - 0.6) < 1e-9 && fator(&dd, nullptr, PAL_DE_BASE, SELVAGEM) == 1);
    p.prestigios = 50, dd = dano(c, p), CONFERE(dd.mais[SELVAGEM][0] == 100 && dd.menos[JOGADOR][0] == 50);
    c.ativo = false, CONFERE(!dano(c, p).algum), c.ativo = true;

    // --- Pode?
    c.fazer.ativo = true, c.fazer.nivel = 0, c.fazer.maximo = 3, c.fazer.espera = 100;
    p = {};
    int64_t falta = 0;
    CONFERE(pode(f, p, gente(80, 1), 0, false) == DESLIGADO && pode(c, p, gente(79, 1), 0, false) == FALTA_NIVEL && pode(c, p, gente(80, 1), 0, false) == PODE);
    p.ultimo = 1000, CONFERE(pode(c, p, gente(80, 1), 50500, false, &falta) == ESPERE && falta == 51 && pode(c, p, gente(80, 1), 50500, true) == PODE && pode(c, p, gente(80, 1), 101000, false) == PODE);
    p.prestigios = 3, CONFERE(pode(c, p, gente(80, 1), 999999, true) == NO_MAXIMO), c.fazer.maximo = 0, CONFERE(pode(c, p, gente(80, 1), 999999, true) == PODE);
    c.fazer.nivel = 50, CONFERE(pode(c, p, gente(50, 1), 999999, true) == PODE && pode(c, p, gente(49, 1), 999999, true) == FALTA_NIVEL);

    // --- Os pontos antes e depois. 1 ponto por nível: no 80 são 79; este tem 5 a mais, que um admin deu
    const Estado alto = gente(80, 1000000, 4, {30, 10, 30, 5, 5}, 120), baixo = gente(1, 0, 0, {}, 41);
    Config k;
    CONFERE(alto.total() == 84), IGUAL(acerto_ao_fazer(k, alto, baixo, 1).dump(), R"({"livres":5})");
    CONFERE(acerto_ao_fazer(k, alto, gente(1, 0, 5), 1).is_null()); // feito de novo depois de uma queda: não soma duas vezes
    k.fazer.de_fora_ficam = false, CONFERE(acerto_ao_fazer(k, alto, baixo, 1).is_null());
    k.fazer.atributos_ficam = k.fazer.tecnologia_fica = true;
    IGUAL(acerto_ao_fazer(k, alto, baixo, 1).dump(), R"({"ataque":30,"livres":4,"peso":5,"stamina":10,"tecnologia":120,"trabalho":5,"vida":30})");
    CONFERE(acerto_ao_fazer(Config{}, gente(80, 1, 79), baixo, 1).is_null()); // sem nada por fora, o core já deixou certo

    // --- Desfazer: volta ao que era, sem perder o que ele ganhou nesse meio tempo
    Feito feito;
    feito.antes = alto, feito.depois = gente(1, 0, 5, {}, 41);
    Volta r = ao_desfazer(feito, feito.depois, 1, 1);
    IGUAL(r.pontos.dump(), R"({"ataque":30,"livres":4,"peso":5,"stamina":10,"tecnologia":120,"trabalho":5,"vida":30})"), CONFERE(r.nivel == 80 && r.xp == 1000000);
    r = ao_desfazer(feito, gente(21, 5000, 10, {18, 0, 0, 0, 0}, 50), 1, 1); // subiu 20, ganhou 3 por fora e gastou 11 de tecnologia
    CONFERE(r.nivel == 80 && r.pontos["livres"] == 7 && r.pontos["tecnologia"] == 109);
    feito.antes = gente(50, 900, 0, {49, 0, 0, 0, 0}, 10), feito.depois = gente(1, 0, 0, {}, 0); // passou do nível de antes: fica onde está
    r = ao_desfazer(feito, gente(60, 1500, 59, {}, 59), 1, 1), CONFERE(r.nivel == 60 && r.xp == 1500 && r.pontos["vida"] == 49 && r.pontos["livres"] == 10 && r.pontos["tecnologia"] == 20);

    // --- Ler o personagem: número impossível não entra na conta
    Json a = {{"nivel", 80}, {"xp", 5}, {"falta_para_subir", nullptr}, {"pontos_livres", 3}, {"atributos", {{"vida", 1}, {"stamina", 2}, {"ataque", 3}, {"peso", 4}, {"trabalho", 5}, {"captura", 6}}}, {"extras", {{"vida", 7}, {"stamina", 0}, {"ataque", 0}, {"peso", 8}, {"trabalho", 0}, {"captura", 0}}}, {"tecnologia", 9}, {"tecnologia_antiga", 10}};
    Estado e;
    IGUAL(ler_estado(a, e), ""), CONFERE(e.normais == (Cinco{1, 2, 3, 5, 4}) && e.extras == (Cinco{7, 0, 0, 0, 8}) && e.total() == 18 && e.no_ultimo_nivel);
    a["pontos_livres"] = 65535, IGUAL(ler_estado(a, e), "\"pontos_livres\" com 65535, que não existe"), a["pontos_livres"] = 3;
    a["atributos"]["ataque"] = 26600000, CONFERE(!ler_estado(a, e).empty()), a["atributos"].erase("ataque"), IGUAL(ler_estado(a, e), "sem \"ataque\""), CONFERE(!ler_estado(Json(), e).empty());

    // --- Registrar, gravar, ler de volta, retirar
    c = pasta(repo / "AladoPrestigio", true), c.fazer.maximo = 0;
    p = {}, p.nome = "Ana";
    for (int n = 1; n <= 3; ++n)
    {
        Feito x;
        x.quando = n * 1000, x.antes = alto, x.depois = baixo, x.gasto = {{"Wood", n}};
        registrar(c, p, x);
        p.distribuidos[VIDA] += 2;
    }
    CONFERE(p.prestigios == 3 && p.ultimo == 3000 && p.entregas.size() == 3 && p.entregas[2].quantos == 15 && p.entregas[2].numero == 3 && p.feitos[2].distribuidos[VIDA] == 4 && p.feitos[2].ultimo_antes == 2000);
    p.andamento = Andamento{true, 77, alto, {{"Wood", 2}}}, p.acerto = {{"livres", 3}}, p.mudancas.push_back({true, 1, 2, 3, 4, true, p.feitos[0]}), p.titulos = {"x"}, p.postos = {1, 2, 3, 4, 5}, p.de_fora = {5, 4, 3, 2, 1};
    IGUAL(Perfil::de(Json::parse(p.json().dump())).json().dump(), p.json().dump());
    CONFERE(!p.vazio() && Perfil{}.vazio());
    for (const char* x : {"{}", R"({"prestigios":"dez"})", R"({"prestigios":-1})", R"({"prestigios":1,"feitos":[{}]})"}) { bool lancou = false; try { Perfil::de(Json::parse(x)); } catch (const std::exception&) { lancou = true; } CONFERE(lancou); }
    p.andamento.reset(), p.mudancas.clear(), p.acerto = nullptr;
    p.entregas[1].entregue = 5; // a do segundo já foi
    feito = retirar(c, p), CONFERE(feito.numero == 3 && p.prestigios == 2 && p.ultimo == 2000 && p.entregas.size() == 2 && p.distribuidos[VIDA] == 4);
    retirar(c, p), CONFERE(p.prestigios == 1 && p.distribuidos[VIDA] == 2 && p.entregas.size() == 2); // entregue não some do registro

    // --- A queda do servidor. O prestígio leva de 1.000.000 de XP a 0, na partida 1
    Config q;
    q.fazer.ativo = true;
    q.bonus = {bonus(R"({"ativo":true,"tipo":"pontos_de_atributo","por_prestigio":2})"), bonus(R"({"ativo":true,"tipo":"item","item":"Wood","por_prestigio":5})")};
    const auto fez = [&] {
        Perfil x;
        x.xp = 1000000;
        Feito y;
        y.quando = 5000, y.antes = alto, y.depois = baixo;
        registrar(q, x, y);
        x.mudancas.push_back({false, 5000, 1, 1000000, 0, false, {}}), x.xp = 0;
        return x;
    };
    // no meio: o andamento ficou no disco. O nível diz se aconteceu
    Andamento an{false, 1, alto, {}};
    CONFERE(!aconteceu(an, 80, 1) && !aconteceu(an, 79, 1) && aconteceu(an, 1, 1) && aconteceu(an, 3, 1));
    an.desfazer = true, an.antes = gente(3, 50), CONFERE(!aconteceu(an, 3, 1) && !aconteceu(an, 4, 1) && aconteceu(an, 80, 1));
    // depois, e o mundo salvo já o tinha
    p = fez(), ao_ligar(p, 2, 9000), CONFERE(!p.mudancas[0].fora), CONFERE(conferir(q, p, 2, 0).empty() && p.prestigios == 1 && p.mudancas.empty());
    p = fez(), ao_ligar(p, 2, 9000), CONFERE(conferir(q, p, 2, 800).empty() && p.prestigios == 1 && p.xp == 800);
    // depois, e o mundo voltou a antes dele: o prestígio sai e a entrega também
    p = fez(), ao_ligar(p, 2, 4000), CONFERE(p.mudancas[0].fora);
    auto voltou = conferir(q, p, 2, 1000000);
    CONFERE(voltou.size() == 1 && voltou[0].numero == 1 && !voltou[0].desfazer && p.prestigios == 0 && p.feitos.empty() && p.entregas.empty() && p.ultimo == 0 && p.xp == 1000000);
    // sem saber a hora do mundo salvo, o XP decide; no mesmo servidor ligado, ninguém julga
    p = fez(), ao_ligar(p, 2, 0), CONFERE(conferir(q, p, 2, 999000).size() == 1 && p.prestigios == 0);
    p = fez(), CONFERE(conferir(q, p, 1, 1000000).empty() && p.prestigios == 1 && p.mudancas.size() == 1);
    // dois prestígios seguidos, e o mundo é de antes dos dois, ou só do segundo
    const auto dois = [&] {
        Perfil x = fez();
        x.xp = 900000, x.mudancas.push_back({false, 8000, 1, 900000, 0, false, {}});
        Feito y;
        y.quando = 8000, y.antes = gente(78, 900000, 77), y.depois = baixo;
        registrar(q, x, y), x.xp = 0;
        return x;
    };
    p = dois(), ao_ligar(p, 2, 4000), CONFERE(conferir(q, p, 2, 1000000).size() == 2 && p.prestigios == 0);
    p = dois(), ao_ligar(p, 2, 7000), CONFERE(conferir(q, p, 2, 890000).size() == 1 && p.prestigios == 1 && p.mudancas.empty() && p.ultimo == 5000);
    // o desfazer também volta
    p = fez(), p.mudancas.clear();
    { const Feito y = retirar(q, p); p.mudancas.push_back({true, 9000, 1, 20, 1000000, false, y}), p.xp = 1000000; }
    Perfil desfez = p;
    ao_ligar(p, 2, 8000), voltou = conferir(q, p, 2, 20), CONFERE(voltou.size() == 1 && voltou[0].desfazer && p.prestigios == 1 && p.feitos.size() == 1);
    p = desfez, ao_ligar(p, 2, 10000), CONFERE(conferir(q, p, 2, 1000000).empty() && p.prestigios == 0 && p.mudancas.empty());
    // o que foi entregue e sumiu com o mundo volta à fila uma vez só
    p = fez(), p.entregas[0].entregue = 6000, ao_ligar(p, 2, 9000), CONFERE(p.entregas.empty());
    p = fez(), p.entregas[0].entregue = 6000, ao_ligar(p, 2, 5500), CONFERE(p.entregas.size() == 1 && !p.entregas[0].entregue && p.entregas[0].repetida);
    p.entregas[0].entregue = 9500, ao_ligar(p, 3, 9000), CONFERE(p.entregas.empty());
    // jogou muito desde então: a mudança já não precisa de prova
    p = fez(), ver_xp(p, 1, 1000, 5), CONFERE(p.mudancas.size() == 1), ver_xp(p, 1, 500001, 60), CONFERE(p.mudancas.empty());

    // --- Pontos extras: o que é de elixir nunca se perde
    int fora = 0;
    CONFERE(extras_certos(3, 0, fora, 20) == 23 && fora == 3 && extras_certos(23, 20, fora, 24) == 27 && fora == 3 && extras_certos(28, 24, fora, 24) == 28 && fora == 4);
    CONFERE(extras_certos(4, 24, fora, 24) == 28 && fora == 4); // o mundo voltou: os do módulo sumiram, os 4 dele não
    CONFERE(extras_certos(28, 24, fora, 0) == 4 && extras_certos(0, 24, fora, 24) == 24 && fora == 0);
    // --- Completar: só onde a tela do jogo já não deixa
    CONFERE(completar({45, 10, 0, 0, 0}, {5, 8, 0, 0, 0}, {5, 8, 0, 0, 0}, 9, 50) == (Cinco{5, 0, 0, 0, 0}) && completar({45, 0, 0, 0, 0}, {5, 0, 0, 0, 0}, {0, 0, 0, 0, 0}, 9, 50) == Cinco{});
    CONFERE(completar({48, 47, 0, 0, 0}, {2, 3, 0, 0, 0}, {2, 3, 0, 0, 0}, 4, 50) == (Cinco{2, 2, 0, 0, 0}) && completar({50, 0, 0, 0, 0}, {9, 0, 0, 0, 0}, {9, 0, 0, 0, 0}, 4, 50) == Cinco{});

    CONFERE(atributo_de("Força") == ATAQUE && atributo_de(" HP ") == VIDA && atributo_de("defesa") == DEFESA && atributo_de("sorte") == -1);
    IGUAL(numero(2.5), "2,5"), IGUAL(numero(10), "10");

    // --- Os textos só usam os campos que declaram, e os documentos conhecem todas as chaves
    for (const auto& [n, x] : textos_de_fabrica()) for (const auto& y : campos(x.padrao)) CONFERE(std::count(x.campos.begin(), x.campos.end(), y) == 1);
    const S doc = ler(repo / "docs/configuracao.md");
    for (const auto& [n, x] : textos_de_fabrica()) if (doc.find("`" + n + "`") == S::npos) ++erradas, std::cout << "docs/configuracao.md não fala do texto " << n << "\n";
    const std::function<void(const Json&)> chaves = [&](const Json& j) {
        for (const auto& [n, x] : j.items()) { if (doc.find("`" + n + "`") == S::npos && doc.find("." + n + "`") == S::npos) ++erradas, std::cout << "docs/configuracao.md não fala da chave " << n << "\n"; if (x.is_object()) chaves(x); }
    };
    Json cj;
    ler_json(ler(repo / "AladoPrestigio/config.json"), cj), chaves(cj);
    for (const auto& x : TIPO) CONFERE(doc.find("`" + S(x) + "`") != S::npos);
    for (const auto& pa : std::filesystem::directory_iterator(repo / "exemplos/bonus"))
    {
        Json j; Bonus b; std::vector<S> ruim;
        IGUAL(ler_json(ler(pa.path()), j), ""), CONFERE(ler_bonus(pa.path().stem().string(), j, b, ruim));
        for (const auto& x : ruim) std::cout << x << "\n";
    }

    std::cout << "puro: " << certas << " certas, " << erradas << " erradas\n";
    return erradas != 0;
}
