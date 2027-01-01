// O config.json e os arquivos de bonus/. Não conhece o core nem o jogo: compila nos testes.
#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace prestigio
{
    // Os cinco primeiros são atributos do jogo. A defesa não existe no jogo: é dano a menos, por ponto
    enum Atributo { VIDA, STAMINA, ATAQUE, TRABALHO, PESO, DO_JOGO, DEFESA = DO_JOGO, ATRIBUTOS };
    inline constexpr std::array<const char*, ATRIBUTOS> ATRIBUTO = {"vida", "stamina", "ataque", "trabalho", "peso", "defesa"};
    int atributo_de(const std::string& escrito); // aceita como se diz no chat: "hp", "força"... -1 = nenhum

    // Os dois lados de um golpe
    enum Lado { JOGADOR, PAL_EM_CAMPO, PAL_DE_BASE, SELVAGEM, LADOS };
    inline constexpr std::array<const char*, LADOS> LADO = {"jogador", "pal_em_campo", "pal_de_base", "selvagem"};

    enum class Tipo { PONTOS, MAIS_DANO, MENOS_DANO, ITEM, KIT, TITULO };
    inline constexpr std::array<const char*, 6> TIPO = {"pontos_de_atributo", "mais_dano", "menos_dano_recebido", "item", "kit", "titulo"};

    // Um arquivo de bonus/
    struct Bonus
    {
        std::string id, nome; // id: o nome do arquivo, sem .json
        bool ativo = false;
        Tipo tipo = Tipo::PONTOS;
        int de = 1, ate = 0;              // em que prestígios vale; ate 0 = sem fim
        std::vector<double> por = {1};    // por prestígio, a partir de "de"; depois do fim da lista vale o último
        double maximo = 0;                // da soma; 0 = sem teto
        int atributo = -1;                // PONTOS: -1 = o jogador escolhe
        std::array<bool, LADOS> lados{};  // MAIS_DANO: em quem; MENOS_DANO: de quem
        bool com_pal = false;             // MAIS_DANO: o Pal dele também bate mais; MENOS_DANO: o Pal dele também apanha menos
        std::string qual;                 // ITEM, KIT, TITULO: o id

        bool vale(int n) const { return ativo && n >= de && (!ate || n <= ate); }
        double soma(int n) const;                                   // o que n prestígios dão, já com o teto
        double no(int n) const { return soma(n) - soma(n - 1); }    // o que o prestígio n acrescenta
    };

    struct Config
    {
        bool ativo = true, enviar = true, gravar = true;
        struct Custo { std::string item; std::vector<double> quantos; };
        struct Fazer
        {
            bool ativo = false;
            int nivel = 0, volta = 1, maximo = 10; // nivel 0 = o último do jogo; maximo 0 = sem fim
            int64_t espera = 0;
            std::vector<Custo> custo;
            bool confirmar = true;
            int64_t confirmar_tempo = 60;
            int digitos = 4;
            bool nao_em_combate = true, nao_montado = false;
            std::vector<std::string> nao_nas_zonas, so_nas_zonas; // id ou etiqueta
            bool atributos_ficam = false, tecnologia_fica = false, de_fora_ficam = true, recolher_pal = false;
            int quanto(const Custo& c, int n) const; // do prestígio n
        } fazer;
        struct Pontos
        {
            struct Um { bool ativo = true; double vale = 1; int maximo = 0; };
            bool ativo = false;
            std::array<Um, ATRIBUTOS> um{};
            int limite_do_jogo = 0; // 0 = não mexe no do jogo
            bool refazer = false, completar = false;
        } pontos;
        double mais_dano = 100, menos_dano = 50; // os tetos da soma de todos os bônus, em %
        struct { bool ativo = false; std::vector<double> porcento = {100}; } xp;
        struct { bool ativo = false; int quantos = 10; } ranking;
        struct { bool ativo = true, ao_entrar = true; std::string para_todos = "nao"; } avisos;
        std::map<std::string, std::string> comandos, textos;
        std::vector<Bonus> bonus;
        std::vector<std::string> ruim; // o que está errado, pronto para mostrar

        bool algum(Tipo t) const;
        bool muda_dano() const;
        double xp_de(int n) const; // fração: 0.8 = ganha 80%
    };

    Config ler_config(const nlohmann::json& j);
    // Um arquivo de bonus/. false = não serve (o motivo vai para ruim), e fica de fora
    bool ler_bonus(const std::string& id, const nlohmann::json& j, Bonus& b, std::vector<std::string>& ruim);
    struct Texto;
    const std::map<std::string, Texto>& textos_de_fabrica();
    std::string numero(double v); // 2.5 -> "2,5"; 10 -> "10"
}
