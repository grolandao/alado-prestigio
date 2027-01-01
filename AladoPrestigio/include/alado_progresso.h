/* alado_progresso.h: põe o multiplicador de XP do seu módulo na conta do alado-progresso. Copie este arquivo para o seu.
 *
 *   const auto* p = servico<AladoProgresso>("progresso", ALADO_PROGRESSO_VERSAO);   // nulo: o alado-progresso não está ligado
 *   if (p) p->multiplicador("prestigio", uid, 0.8);                                 // este jogador ganha 80% do XP
 *
 * Cada módulo tem um valor por jogador, com o próprio nome, e todos se multiplicam: mudar o seu não mexe no dos outros. O XP já sai certo da
 * função do jogo que soma; não meça nem dê XP por fora para corrigir. A taxa do mundo e os outros jogadores não são tocados.
 *
 * Só na thread do jogo. uid: 32 letras hexadecimais; serve para quem está fora do servidor. O valor não fica gravado: ponha de novo toda vez que o
 * servidor ligar. Diga "progresso" em "usa", na ficha do seu módulo, para ele iniciar depois.
 */
#ifndef ALADO_PROGRESSO_H
#define ALADO_PROGRESSO_H

#include <stdint.h>

#define ALADO_PROGRESSO_VERSAO 1

typedef struct AladoProgresso
{
    uint32_t tamanho;     /* sizeof(AladoProgresso) de quem publicou */
    int32_t (*pronto)(void); /* 1 = esta versão do jogo deixa mudar o XP. 0 = o log diz o que faltou */
    /* quem: o nome do seu módulo, até 32 letras. valor de 0 (nada) a 100; 1 = tira o seu. 1 = certo; 0 = não deu, ou um parâmetro errado */
    int32_t (*multiplicador)(const char* quem, const char* uid, double valor);
    double (*final)(const char* uid); /* o produto de todos, fora o boost e o xp_repetido. 1 = ninguém mexe */
} AladoProgresso;

#endif
