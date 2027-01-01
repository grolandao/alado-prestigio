// O que o jogo.cpp usa do Unreal: ler campos com cuidado e descobrir de quem é um corpo, um Pal ou um projétil.
// Regras (em C++ não há pcall: ponteiro errado derruba o servidor): posição de campo só pelo nome, perguntada ao jogo na partida; vivo() em
// todo ponteiro lido de um campo; nenhum objeto do jogo usado depois sem conferir de novo.
#pragma once

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/FProperty.hpp>
#include <Unreal/NameTypes.hpp>
#include <Unreal/UClass.hpp>
#include <Unreal/UFunctionStructs.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectArray.hpp>
#include <Unreal/UObjectGlobals.hpp>

#include "texto.hpp"

namespace prestigio::jogo
{
    using namespace RC::Unreal;

    bool vivo(UObject* o);
    inline bool e(UObject* o, UClass* c) { return o && c && o->IsA(c); }

    template <typename T>
    T ler(const void* base, int32_t pos, T senao)
    {
        if (!base || pos < 0) return senao;
        T v;
        std::memcpy(&v, static_cast<const uint8_t*>(base) + pos, sizeof(T));
        return v;
    }
    inline UObject* apontado(const void* base, int32_t pos) // o objeto que um campo guarda, só se ainda existe
    {
        UObject* o = ler<UObject*>(base, pos, nullptr);
        return vivo(o) ? o : nullptr;
    }

    // Procura classes, funções e campos pelo nome e anota o que não existe mais
    struct Busca
    {
        std::vector<std::string> falta;
        template <typename T>
        void achar(T*& onde, const char16_t* caminho)
        {
            onde = UObjectGlobals::StaticFindObject<T*>(nullptr, nullptr, caminho);
            if (!onde) falta.push_back(escrito(caminho));
        }
        void pos(int32_t& onde, UStruct* dono, const char16_t* campo);
        static std::string escrito(const char16_t* c);
    };

    struct Id // FGuid
    {
        uint32_t a = 0, b = 0, c = 0, d = 0;
        explicit operator bool() const { return a | b | c | d; }
        std::string escrito() const; // 32 letras e números, como o alado-core escreve um uid. Vazio = nenhum
    };

    // Um parâmetro de uma função do jogo: onde fica e o que vai
    struct Vai { int32_t pos; const void* de; size_t bytes; };
    // Chama uma função do jogo e devolve o valor dela (ou o parâmetro de saída que está em volta)
    template <typename V>
    V chamar_com(UObject* o, UFunction* f, int32_t volta, std::initializer_list<Vai> l)
    {
        alignas(16) uint8_t b[128] = {};
        const auto cabe = [&](int32_t pos, size_t n) { return pos >= 0 && static_cast<size_t>(pos) + n <= sizeof(b); };
        if (!vivo(o) || !f || f->GetStructureSize() > static_cast<int32_t>(sizeof(b)) || !cabe(volta, sizeof(V))) return V{};
        for (const Vai& x : l)
        {
            if (!cabe(x.pos, x.bytes)) return V{};
            std::memcpy(b + x.pos, x.de, x.bytes);
        }
        o->ProcessEvent(f, b);
        V v{};
        std::memcpy(&v, b + volta, sizeof(V));
        return v;
    }

    template <typename V>
    V chamar(UObject* o, UFunction* f, int32_t volta) { return chamar_com<V>(o, f, volta, {}); }
    template <typename V>
    void dizer(UObject* o, UFunction* f, int32_t pos, const V& v) { chamar_com<uint8_t>(o, f, 0, {{pos, &v, sizeof(V)}}); } // função sem retorno

    // Acha o que as funções daqui para baixo usam. Procura uma vez só
    const std::vector<std::string>& iniciar_base();

    // Todas devolvem o PlayerState, ou nulo
    UObject* estado_do_controle(UObject* controle);
    UObject* estado_do_corpo(UObject* corpo); // a pé, montado, ou a própria montaria que o jogador controla
    UObject* responsavel(UObject* quem);      // o jogador, o dono do Pal, o dono do projétil. Selvagem, chefe e Pal de base: nulo
    std::string uid_de(UObject* estado);

    UObject* autor(UObject* quem);        // o próprio, se for jogador ou Pal; de um projétil, quem lançou
    bool e_jogador(UObject* corpo);

    // O Pal tem dono, e não está fora da esfera com ele: é de base
    bool pal_de_base(UObject* pal);
    UObject* parametros_do(UObject* corpo);    // CharacterParameterComponent, de jogador ou de Pal
}
