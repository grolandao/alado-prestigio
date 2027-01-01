#include "jogo_falso.hpp"

// O objeto de mentira de alguém é o uid dele
namespace prestigio::jogo
{
    std::vector<std::string> iniciar_regras() { return jogo_falso()->falta; }
    std::vector<std::string> iniciar_pontos() { return jogo_falso()->falta; }
    std::vector<std::string> iniciar_golpes() { return jogo_falso()->falta; }
    int pontos_por_nivel() { return jogo_falso()->por_nivel; }
    int tecnologia_por_nivel() { return jogo_falso()->tec_por_nivel; }
    int limite() { return jogo_falso()->limite; }
    bool por_limite(int v) { return jogo_falso()->limite = v, ++jogo_falso()->trocas_de_limite, true; }
    bool por_extra(void* estado, int a, int pontos)
    {
        if (!estado) return false;
        Pessoa& p = jogo_falso()->mundo[static_cast<const char*>(estado)];
        if (p.normais[static_cast<size_t>(a)] + pontos <= jogo_falso()->limite) p.extras[static_cast<size_t>(a)] = pontos; // acima do limite o jogo recusa
        return true;
    }
    bool de_pe(void* corpo) { return corpo && !jogo_falso()->mortos.count(static_cast<const char*>(corpo)); }
    Golpe ler_golpe(Via, void*, void**) { return jogo_falso()->golpe; }
    void mudar_dano(void*, double f) { jogo_falso()->fator *= f; }
    int64_t mundo_salvo_ms() { return jogo_falso()->salvo; }
}
