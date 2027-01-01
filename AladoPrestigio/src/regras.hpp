// Quem tem quantos prestígios, o que isso vale, e a conta de cada mudança. Não conhece o core nem o jogo: compila nos testes.
//
// O perfil fica num arquivo deste módulo, e o nível fica no mundo salvo do jogo. Os dois não são gravados na mesma hora: se o servidor cai, o mundo pode
// voltar a um momento de antes do prestígio. Por isso cada mudança de nível é anotada (Andamento antes, Mudanca depois) e conferida na próxima partida.
#pragma once

#include <optional>
#include <set>

#include "config.hpp"

namespace prestigio
{
    using Json = nlohmann::json;
    using Cinco = std::array<int, DO_JOGO>;
    using Seis = std::array<int, ATRIBUTOS>;

    // O personagem, como a ação jogador.atributos conta
    struct Estado
    {
        int nivel = 0;
        int64_t xp = 0;
        bool no_ultimo_nivel = false;
        int livres = 0, captura = 0, tecnologia = 0, tecnologia_antiga = 0;
        Cinco normais{}, extras{};

        int total() const; // livres + distribuídos, sem os de captura, que vêm das estátuas
        Json json() const;
    };
    // Vazio = certo. Número impossível é recusado: um ponto lido errado, gravado de volta, estraga o personagem
    std::string ler_estado(const Json& j, Estado& e);

    struct Gasto { std::string item; int quantos = 0; };
    // Um prestígio que aconteceu, com o que é preciso para desfazer
    struct Feito
    {
        int numero = 0;
        int64_t quando = 0, ultimo_antes = 0; // ultimo_antes: quando tinha sido o anterior, para a espera
        Estado antes, depois;
        Seis distribuidos{};
        std::vector<Gasto> gasto;
    };
    struct Entrega { int numero = 0; bool kit = false; std::string qual; int quantos = 0; int64_t entregue = 0; bool repetida = false; };
    struct Andamento { bool desfazer = false; int64_t quando = 0; Estado antes; std::vector<Gasto> gasto; };
    struct Mudanca
    {
        bool desfazer = false;
        int64_t quando = 0, partida = 0, xp_antes = 0, xp_depois = 0;
        bool fora = false; // o mundo que o servidor abriu é de antes dela
        std::optional<Feito> feito; // o que o desfazer tirou
    };
    struct Perfil
    {
        std::string nome;
        int prestigios = 0, nivel = 0;
        int64_t ultimo = 0, xp = 0; // xp: o último visto
        Seis distribuidos{};
        Cinco postos{}, de_fora{}; // pontos extras que o módulo pôs no personagem, e os que já eram dele (elixires)
        std::vector<Feito> feitos;
        std::vector<Entrega> entregas;
        std::set<std::string> titulos; // os que este módulo deu
        std::vector<Mudanca> mudancas; // as que ainda não sobreviveram a um reinício
        std::optional<Andamento> andamento;
        Json acerto; // pontos que faltou pôr no personagem (jogador.mudar_atributos)

        bool vazio() const;
        Json json() const;
        static Perfil de(const Json& j); // lança se não dá para ler
    };

    // --- O que os prestígios valem ---------------------------------------------------------------------------------------

    int pontos_ganhos(const Config& c, int n);              // os que o jogador distribui
    int pontos_livres(const Config& c, const Perfil& p);
    Seis pontos_que_valem(const Config& c, const Perfil& p); // distribuídos + os de atributo fixo. Se a configuração encolheu, só até onde dá
    Cinco extras_do_jogo(const Config& c, const Perfil& p);  // o que isso vira no personagem
    struct Dano
    {
        // em %, já no limite. [lado][0 = o próprio jogador, 1 = o Pal dele]
        std::array<std::array<double, 2>, LADOS> mais{}, menos{};
        bool algum = false;
    };
    Dano dano(const Config& c, const Perfil& p);
    // O multiplicador de um golpe. Nulo = aquele lado não tem prestígio. de, em: o que bate e o que apanha
    double fator(const Dano* de_quem_bate, const Dano* de_quem_apanha, Lado bate, Lado apanha);
    std::set<std::string> titulos(const Config& c, int n);
    std::vector<Entrega> entregas(const Config& c, int n); // só as do prestígio n
    struct Linha { std::string texto; std::map<std::string, std::string> campos; }; // o nome de um texto e o que vai nele
    std::vector<Linha> linhas_do_bonus(const Config& c, int n, bool so_este); // so_este: o que o prestígio n acrescenta; senão, tudo o que n dão

    // --- Pode? -------------------------------------------------------------------------------------------------------------

    enum Motivo { PODE, DESLIGADO, NO_MAXIMO, ESPERE, FALTA_NIVEL };
    Motivo pode(const Config& c, const Perfil& p, const Estado& e, int64_t agora, bool sem_espera, int64_t* falta_s = nullptr);

    // --- As mudanças ------------------------------------------------------------------------------------------------------------

    void registrar(const Config& c, Perfil& p, Feito f);      // conta o prestígio e põe as entregas na fila
    Feito retirar(const Config& c, Perfil& p);                // o último; feitos não pode estar vazio
    void devolver_se_passou(const Config& c, Perfil& p);      // distribuiu mais do que tem: volta tudo a livre
    // Os pontos do personagem depois do prestígio. Vazio = o core já deixou certo
    Json acerto_ao_fazer(const Config& c, const Estado& antes, const Estado& depois, int pontos_por_nivel);
    // E como ficam ao desfazer: o nível e os pontos de antes, mais o que ele ganhou por fora nesse meio tempo
    struct Volta { int nivel = 0; int64_t xp = 0; Json pontos; };
    Volta ao_desfazer(const Feito& f, const Estado& agora, int pontos_por_nivel, int tecnologia_por_nivel);

    // --- Depois de um reinício ------------------------------------------------------------------------------------------------

    bool aconteceu(const Andamento& a, int nivel_agora, int volta); // o servidor caiu no meio: o nível mudou ou não?
    // Ao ligar: o que foi feito depois de o mundo ser salvo não está nele. salvo 0 = não sei
    void ao_ligar(Perfil& p, int64_t partida, int64_t salvo);
    // Na primeira vez que vejo o jogador: desfaz aqui o que o mundo não tem. Devolve o que voltou atrás
    struct Voltou { bool desfazer; int numero; };
    std::vector<Voltou> conferir(const Config& c, Perfil& p, int64_t partida, int64_t xp_agora);
    void ver_xp(Perfil& p, int64_t partida, int64_t xp, int nivel); // de tempos em tempos, com ele no servidor

    // Quantos pontos extras o personagem deve ter. tem: os de agora; posto: os que o módulo já pôs; de_fora: os dele, atualizado
    int extras_certos(int tem, int posto, int& de_fora, int alvo);
    // Pontos livres que vão para um atributo que a tela do jogo já mostra cheio por causa do prestígio
    Cinco completar(const Cinco& normais, const Cinco& extras, const Cinco& do_prestigio, int livres, int tela);
}
