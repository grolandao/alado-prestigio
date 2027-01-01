#include "jogo.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>

#include "jogo_base.hpp"

namespace prestigio::jogo
{
    namespace
    {
        struct G
        {
            UObject *util, *define;
            UFunction *regras, *personagens, *parametro, *por_extra, *caido, *morto;
            int32_t r_mundo, r_volta, p_mundo, p_volta, i_id, i_volta, e_nome, e_ponto, c_volta, m_volta;
            int32_t individuo, limite, por_nivel, tec_por_nivel;
            FName nomes[DO_JOGO];
            int32_t info[3], leva[3], dano, redirecionado, taxa, usa_dano, atacante;
        } g{};
        UObject* g_mundo = nullptr; // o GameState, para as funções que pedem um objeto do mundo

        UObject* obj(void* o) { return static_cast<UObject*>(o); }
        template <typename T>
        void escrever(void* base, int32_t pos, T v)
        {
            if (base && pos >= 0) std::memcpy(static_cast<uint8_t*>(base) + pos, &v, sizeof(T));
        }
        UObject* mundo()
        {
            if (!vivo(g_mundo)) g_mundo = UObjectGlobals::FindFirstOf(u"PalGameStateInGame");
            return vivo(g_mundo) ? g_mundo : nullptr;
        }
        UObject* regras()
        {
            UObject* m = mundo();
            UObject* r = m ? chamar_com<UObject*>(g.util, g.regras, g.r_volta, {{g.r_mundo, &m, sizeof(m)}}) : nullptr;
            return vivo(r) ? r : nullptr;
        }
        UObject* parametro_de(UObject* estado) // vale a pé, montado e morto
        {
            UObject* m = mundo();
            if (!vivo(estado) || !m) return nullptr;
            UObject* todos = chamar_com<UObject*>(g.util, g.personagens, g.p_volta, {{g.p_mundo, &m, sizeof(m)}});
            struct { Id jogador, instancia; } id;
            std::memcpy(&id, reinterpret_cast<const uint8_t*>(estado) + g.individuo, sizeof(id));
            UObject* p = vivo(todos) ? chamar_com<UObject*>(todos, g.parametro, g.i_volta, {{g.i_id, &id, sizeof(id)}}) : nullptr;
            return vivo(p) ? p : nullptr;
        }
    }

    std::vector<std::string> iniciar_regras()
    {
        static bool ja = false;
        static Busca b;
        if (ja) return b.falta;
        ja = true;
        b.falta = iniciar_base();
        b.achar(g.util, u"/Script/Pal.Default__PalUtility");
        b.achar(g.regras, u"/Script/Pal.PalUtility:GetGameSetting");
        b.pos(g.r_mundo, g.regras, u"WorldContextObject"), b.pos(g.r_volta, g.regras, u"ReturnValue");
        UClass* c = nullptr;
        b.achar(c, u"/Script/Pal.PalGameSetting");
        b.pos(g.por_nivel, c, u"StatusPointPerLevel"), b.pos(g.tec_por_nivel, c, u"technologyPointPerLevel");
        b.pos(g.limite, c, u"MaxUseablePoint_SumStatusPointAndExStatusPoint_PerParameter");
        b.achar(g.caido, u"/Script/Pal.PalCharacterParameterComponent:IsDying"), b.pos(g.c_volta, g.caido, u"ReturnValue");
        b.achar(g.morto, u"/Script/Pal.PalCharacterParameterComponent:IsDead"), b.pos(g.m_volta, g.morto, u"ReturnValue");
        return b.falta;
    }
    std::vector<std::string> iniciar_pontos()
    {
        static bool ja = false;
        static Busca b;
        if (ja) return b.falta;
        ja = true;
        b.falta = iniciar_regras();
        b.achar(g.personagens, u"/Script/Pal.PalUtility:GetCharacterManager");
        b.pos(g.p_mundo, g.personagens, u"WorldContextObject"), b.pos(g.p_volta, g.personagens, u"ReturnValue");
        b.achar(g.parametro, u"/Script/Pal.PalCharacterManager:GetIndividualCharacterParameter");
        b.pos(g.i_id, g.parametro, u"IndividualId"), b.pos(g.i_volta, g.parametro, u"ReturnValue");
        UClass* c = nullptr;
        b.achar(c, u"/Script/Pal.PalPlayerState"), b.pos(g.individuo, c, u"IndividualHandleId");
        b.achar(g.por_extra, u"/Script/Pal.PalIndividualCharacterParameter:SetExStatusPoint");
        b.pos(g.e_nome, g.por_extra, u"StatusName"), b.pos(g.e_ponto, g.por_extra, u"Point");
        b.achar(g.define, u"/Script/Pal.Default__PalDefine");
        // Na ordem de Atributo
        const char16_t* const NOMES[DO_JOGO] = {u"/Script/Pal.PalDefine:StatusPointName_AddMaxHP", u"/Script/Pal.PalDefine:StatusPointName_AddMaxSP", u"/Script/Pal.PalDefine:StatusPointName_AddPower", u"/Script/Pal.PalDefine:StatusPointName_AddWorkSpeed",
                                                u"/Script/Pal.PalDefine:StatusPointName_AddMaxInventoryWeight"};
        for (size_t i = 0; i < DO_JOGO; ++i)
        {
            UFunction* f = nullptr;
            int32_t volta = -1;
            b.achar(f, NOMES[i]), b.pos(volta, f, u"ReturnValue");
            g.nomes[i] = chamar<FName>(g.define, f, volta);
            if (g.nomes[i] == FName()) b.falta.push_back(std::string("o nome do atributo ") + ATRIBUTO[i]);
        }
        return b.falta;
    }
    std::vector<std::string> iniciar_golpes()
    {
        static bool ja = false;
        static Busca b;
        if (ja) return b.falta;
        ja = true;
        b.falta = iniciar_base();
        for (int v = 0; v < 3; ++v)
        {
            UFunction* f = nullptr;
            const std::string nome = FUNCAO_DO_GOLPE[v], leva = QUEM_LEVA[v];
            b.achar(f, std::u16string(nome.begin(), nome.end()).c_str());
            b.pos(g.info[v], f, u"Info");
            b.pos(g.leva[v], f, std::u16string(leva.begin(), leva.end()).c_str());
        }
        UStruct* s = nullptr;
        b.achar(s, u"/Script/Pal.PalDamageInfo");
        b.pos(g.dano, s, u"NativeDamageValue"), b.pos(g.redirecionado, s, u"RedirectDamageValue");
        b.pos(g.taxa, s, u"DamageRatePerCollision"), b.pos(g.usa_dano, s, u"bApplyNativeDamageValue"), b.pos(g.atacante, s, u"Attacker");
        return b.falta;
    }

    int pontos_por_nivel() { return ler<int32_t>(regras(), g.por_nivel, 0); }
    int tecnologia_por_nivel() { return ler<int32_t>(regras(), g.tec_por_nivel, 0); }
    int limite() { return ler<int32_t>(regras(), g.limite, 0); }
    bool por_limite(int v)
    {
        UObject* r = regras();
        if (!r || g.limite < 0 || v < 1) return false;
        escrever(r, g.limite, static_cast<int32_t>(v));
        return true;
    }
    bool por_extra(void* estado, int atributo, int pontos)
    {
        UObject* p = atributo >= 0 && atributo < DO_JOGO ? parametro_de(obj(estado)) : nullptr;
        if (!p) return false;
        const int32_t n = pontos;
        chamar_com<uint8_t>(p, g.por_extra, 0, {{g.e_nome, &g.nomes[atributo], sizeof(FName)}, {g.e_ponto, &n, sizeof(n)}});
        return true;
    }
    bool de_pe(void* corpo)
    {
        UObject* x = corpo ? parametros_do(obj(corpo)) : nullptr;
        return x && !chamar<bool>(x, g.caido, g.c_volta) && !chamar<bool>(x, g.morto, g.m_volta);
    }

    Golpe ler_golpe(Via via, void* controle, void** leva)
    {
        Golpe r;
        if (!leva || g.leva[via] < 0 || g.info[via] < 0) return r;
        r.dados = reinterpret_cast<uint8_t*>(leva) - g.leva[via] + g.info[via];
        UObject *alvo = obj(*leva), *eu = estado_do_controle(obj(controle));
        if (!eu || (alvo && !vivo(alvo))) return r;
        UObject* quem = autor(apontado(r.dados, g.atacante));
        UObject *bate = nullptr, *apanha = nullptr;
        if (via == EM_MIM) // quem conta é a vítima; sem alvo, é ela mesma
        {
            if (!quem) return r; // queda, fogo, veneno
            bate = responsavel(quem), apanha = eu;
            r.bate = e_jogador(quem) ? JOGADOR : bate ? PAL_EM_CAMPO : pal_de_base(quem) ? PAL_DE_BASE : SELVAGEM;
            r.apanha = !alvo || e_jogador(alvo) ? JOGADOR : PAL_EM_CAMPO;
        }
        else
        {
            if (!alvo) return r;
            bate = eu, r.bate = quem && !e_jogador(quem) ? PAL_EM_CAMPO : JOGADOR; // o golpe da montaria vem por quem monta
            apanha = responsavel(alvo);
            r.apanha = e_jogador(alvo) ? JOGADOR : apanha ? PAL_EM_CAMPO : pal_de_base(alvo) ? PAL_DE_BASE : SELVAGEM;
        }
        if (bate == apanha) return r;
        r.uid_bate = uid_de(bate), r.uid_apanha = uid_de(apanha);
        r.certo = true;
        return r;
    }
    void mudar_dano(void* d, double fator)
    {
        const auto vezes = [&](int32_t v) { return static_cast<int32_t>(std::clamp(std::floor(v * fator), v > 0 ? 1.0 : 0.0, 2147483647.0)); };
        // Um campo só: quando o servidor refaz a conta (o normal), a vida tirada é proporcional a valor x taxa, e mudar os dois contaria o bônus
        // duas vezes. Ali vai na taxa, que vale também quando ele troca o valor pelo ataque que calculou. No golpe de valor pronto, a taxa não conta
        if (!ler<uint8_t>(d, g.usa_dano, 0)) return escrever(d, g.taxa, static_cast<float>(ler<float>(d, g.taxa, 1) * fator));
        escrever(d, g.dano, vezes(ler<int32_t>(d, g.dano, 0)));
        if (const int32_t x = ler<int32_t>(d, g.redirecionado, 0); x > 0) escrever(d, g.redirecionado, vezes(x));
    }

    int64_t mundo_salvo_ms()
    {
        namespace fs = std::filesystem;
        std::error_code e;
        // .../Pal/Binaries/Linux/PalServer-Linux-Shipping -> .../Pal/Saved/SaveGames/0/<mundo>/Level.sav
        const fs::path exe = fs::read_symlink("/proc/self/exe", e);
        const fs::path mundos = exe.parent_path().parent_path().parent_path() / "Saved/SaveGames/0";
        int64_t r = 0;
        for (fs::directory_iterator i(mundos, e), fim; !e && i != fim; i.increment(e))
        {
            std::error_code x;
            const auto t = fs::last_write_time(i->path() / "Level.sav", x);
            if (x) continue;
            const auto s = std::chrono::time_point_cast<std::chrono::milliseconds>(std::chrono::file_clock::to_sys(t));
            r = std::max<int64_t>(r, s.time_since_epoch().count());
        }
        return r;
    }
}
