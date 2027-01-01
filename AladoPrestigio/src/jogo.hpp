// O que o módulo lê e escreve direto no jogo: pontos extras de atributo, o limite deles, e o dano de um golpe.
// O resto (nível, XP, itens, mensagens) vai pelas ações do alado-core. Os testes trocam jogo.cpp por um jogo de mentira.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "config.hpp"

namespace prestigio::jogo
{
    // Cada um devolve o que falta nesta versão do jogo; vazio = certo
    std::vector<std::string> iniciar_regras();
    std::vector<std::string> iniciar_pontos();
    std::vector<std::string> iniciar_golpes();

    // Pontos que cada nível dá. 0 = o mundo ainda não carregou
    int pontos_por_nivel();
    int tecnologia_por_nivel();
    int limite(); // de pontos por atributo, normais + extras
    bool por_limite(int v);
    bool por_extra(void* estado, int atributo, int pontos);
    bool de_pe(void* corpo); // vivo e sem estar caído

    // As três funções pelas quais o cliente conta um golpe ao servidor, em PalPlayerController
    enum Via { EM_INIMIGO, EM_NPC, EM_MIM };
    inline const char* const FUNCAO_DO_GOLPE[3] = {"/Script/Pal.PalPlayerController:DamageReactionComponent_ProcessDamage_ToServer_ToEnemyPlayer",
                                                   "/Script/Pal.PalPlayerController:DamageReactionComponent_ProcessDamage_ToServer_ToNPC",
                                                   "/Script/Pal.PalPlayerController:DamageReactionComponent_ProcessDamage_ToServer_ToSelfPlayer"};
    inline const char* const QUEM_LEVA[3] = {"Defender", "Defender", "DefenderOtomo"};
    struct Golpe
    {
        bool certo = false; // false = não sei quem bateu, ou os dois lados são a mesma pessoa
        Lado bate = SELVAGEM, apanha = SELVAGEM;
        std::string uid_bate, uid_apanha; // o jogador, ou o dono do Pal em campo. Vazio nos outros lados
        void* dados = nullptr;
    };
    // leva = o endereço do parâmetro QUEM_LEVA[via], dentro da chamada
    Golpe ler_golpe(Via via, void* controle, void** leva);
    void mudar_dano(void* dados, double fator);

    int64_t mundo_salvo_ms(); // quando o jogo gravou o mundo pela última vez. 0 = não achei
}
