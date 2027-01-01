#include "jogo_base.hpp"

#include <cstdio>

namespace prestigio::jogo
{
    namespace
    {
        struct P
        {
            UClass *ator, *estado, *controle, *peao, *personagem, *pal, *montador;
            int32_t uid, controle_estado, peao_estado, dono, instigador, parametros, treinador, individuo, salvo, dono_uid;
            UFunction *componente, *montado, *montaria;
            int32_t c_classe, c_volta, m_volta, r_volta;
        } p{};

        UObject* estado_do_peao(UObject* o) // o corpo a pé, ou a montaria que o jogador controla
        {
            if (!e(o, p.peao)) return nullptr;
            UObject* r = apontado(o, p.peao_estado);
            return r ? (e(r, p.estado) ? r : nullptr) : estado_do_controle(apontado(o, p.dono));
        }
        UObject* treinador(UObject* pal) // o corpo do dono de um Pal que está fora da esfera ou é montaria. Pal de base não tem
        {
            if (!e(pal, p.pal) || e(pal, p.personagem)) return nullptr;
            UObject* c = apontado(pal, p.parametros);
            return c ? apontado(c, p.treinador) : nullptr;
        }
        UObject* montaria_do_corpo(UObject* corpo)
        {
            if (!e(corpo, p.personagem) || !p.montador || p.c_classe < 0) return nullptr;
            UObject* c = chamar_com<UObject*>(corpo, p.componente, p.c_volta, {{p.c_classe, &p.montador, sizeof(p.montador)}});
            if (!vivo(c) || !chamar<bool>(c, p.montado, p.m_volta)) return nullptr;
            UObject* m = chamar<UObject*>(c, p.montaria, p.r_volta);
            return vivo(m) ? m : nullptr;
        }
        // Montado, o corpo do jogador fica sem PlayerState: quem sabe é a montaria
        UObject* estado_do_montado(UObject* corpo)
        {
            UObject* m = montaria_do_corpo(corpo);
            if (!m) return nullptr;
            if (UObject* r = estado_do_peao(m)) return r;
            return estado_do_peao(treinador(m));
        }
        UObject* quem_mandou(UObject* o) // de um projétil: Instigator, depois Owner
        {
            // Os dois campos são do Actor, a classe de tudo o que existe no mundo
            if (!e(o, p.ator)) return nullptr;
            UObject* acima = apontado(o, p.instigador);
            return acima ? acima : apontado(o, p.dono);
        }
    }

    bool vivo(UObject* o)
    {
        if (!o) return false;
        const int32_t i = o->GetInternalIndex();
        if (i < 0 || i >= FUObjectArray::GetNumElements()) return false;
        auto* item = FUObjectArray::IndexToObject(i);
        return item && item->GetUObject() == o && FUObjectArray::IsValid(item, false);
    }

    std::string Busca::escrito(const char16_t* c)
    {
        std::string r;
        for (; *c; ++c) r += static_cast<char>(*c);
        return r;
    }
    void Busca::pos(int32_t& onde, UStruct* dono, const char16_t* campo)
    {
        auto* q = dono ? dono->GetPropertyByNameInChain(campo) : nullptr;
        onde = q ? q->GetOffset_Internal() : -1;
        if (!q) falta.push_back(escrito(campo));
    }
    const std::vector<std::string>& iniciar_base()
    {
        static bool ja = false;
        static Busca b;
        if (ja) return b.falta;
        ja = true;
        b.achar(p.ator, u"/Script/Engine.Actor");
        b.achar(p.estado, u"/Script/Pal.PalPlayerState");
        b.achar(p.controle, u"/Script/Engine.Controller");
        b.achar(p.peao, u"/Script/Engine.Pawn");
        b.achar(p.personagem, u"/Script/Pal.PalPlayerCharacter");
        b.achar(p.pal, u"/Script/Pal.PalCharacter");
        b.achar(p.montador, u"/Script/Pal.PalRiderComponent");
        b.pos(p.uid, p.estado, u"PlayerUId");
        b.pos(p.controle_estado, p.controle, u"PlayerState");
        b.pos(p.peao_estado, p.peao, u"PlayerState");
        b.pos(p.dono, p.ator, u"Owner");
        b.pos(p.instigador, p.ator, u"Instigator");
        b.pos(p.parametros, p.pal, u"CharacterParameterComponent");
        UClass *c = nullptr, *i = nullptr;
        b.achar(c, u"/Script/Pal.PalCharacterParameterComponent");
        b.pos(p.treinador, c, u"Trainer");
        b.pos(p.individuo, c, u"IndividualParameter");
        b.achar(i, u"/Script/Pal.PalIndividualCharacterParameter");
        b.pos(p.salvo, i, u"SaveParameter");
        UStruct* s = nullptr;
        b.achar(s, u"/Script/Pal.PalIndividualCharacterSaveParameter");
        b.pos(p.dono_uid, s, u"OwnerPlayerUId");
        b.achar(p.componente, u"/Script/Engine.Actor:GetComponentByClass");
        b.pos(p.c_classe, p.componente, u"ComponentClass");
        b.pos(p.c_volta, p.componente, u"ReturnValue");
        b.achar(p.montado, u"/Script/Pal.PalRiderComponent:IsRiding");
        b.pos(p.m_volta, p.montado, u"ReturnValue");
        b.achar(p.montaria, u"/Script/Pal.PalRiderComponent:GetRindingActor"); // escrito assim no jogo
        b.pos(p.r_volta, p.montaria, u"ReturnValue");
        return b.falta;
    }

    UObject* estado_do_controle(UObject* c)
    {
        UObject* r = e(c, p.controle) ? apontado(c, p.controle_estado) : nullptr;
        return e(r, p.estado) ? r : nullptr;
    }
    UObject* estado_do_corpo(UObject* corpo)
    {
        UObject* r = estado_do_peao(corpo);
        return r ? r : estado_do_montado(corpo);
    }
    UObject* autor(UObject* quem)
    {
        for (int i = 0; vivo(quem) && i < 3; ++i)
        {
            if (e(quem, p.pal)) return quem; // o corpo do jogador também é um PalCharacter
            quem = quem_mandou(quem);
        }
        return nullptr;
    }
    UObject* responsavel(UObject* quem)
    {
        quem = autor(quem);
        if (!quem || e(quem, p.personagem)) return estado_do_corpo(quem);
        UObject* r = estado_do_peao(quem); // a montaria, conduzida pelo jogador
        return r ? r : estado_do_corpo(treinador(quem));
    }
    std::string Id::escrito() const
    {
        if (!*this) return {};
        char t[33];
        std::snprintf(t, sizeof(t), "%08X%08X%08X%08X", a, b, c, d);
        return t;
    }
    std::string uid_de(UObject* estado) { return ler<Id>(estado, p.uid, {}).escrito(); }
    bool e_jogador(UObject* corpo) { return e(corpo, p.personagem); }
    UObject* parametros_do(UObject* corpo) { return vivo(corpo) && e(corpo, p.pal) ? apontado(corpo, p.parametros) : nullptr; }
    bool pal_de_base(UObject* pal)
    {
        if (!vivo(pal) || !e(pal, p.pal) || e(pal, p.personagem) || treinador(pal)) return false;
        UObject* i = apontado(parametros_do(pal), p.individuo);
        return i && ler<Id>(reinterpret_cast<const uint8_t*>(i) + p.salvo, p.dono_uid, {});
    }
}
