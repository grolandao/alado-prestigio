// O jogo de mentira: jogo_falso.cpp entra no lugar de jogo.cpp e pergunta tudo ao teste, por esta tabela.
#pragma once

#include <array>
#include <map>
#include <set>
#include <string>

#include "../AladoPrestigio/src/jogo.hpp"

struct Pessoa
{
    std::string nome;
    int nivel = 1;
    int64_t xp = 0;
    int livres = 0, captura = 2, tecnologia = 0, antiga = 3;
    std::array<int, 5> normais{}, extras{}; // na ordem de prestigio::Atributo
    std::map<std::string, int> itens;
};
struct JogoFalso
{
    std::map<std::string, Pessoa> mundo; // por uid: o que o jogo grava
    std::set<std::string> mortos;
    prestigio::jogo::Golpe golpe;
    double fator = 1;  // o que mudar_dano recebeu
    int limite = 50, por_nivel = 1, tec_por_nivel = 2, trocas_de_limite = 0;
    int64_t salvo = 0; // quando o mundo foi gravado
    std::vector<std::string> falta;
};
extern "C" JogoFalso* jogo_falso();
