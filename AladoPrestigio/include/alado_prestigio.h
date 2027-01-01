/* alado_prestigio.h: a consulta rápida do alado-prestigio, para outro módulo em C ou C++. Copie este arquivo para o seu.
 *
 *   #include "alado_prestigio.h"
 *   const AladoPrestigio* p = servico<AladoPrestigio>("prestigio", ALADO_PRESTIGIO_VERSAO);
 *   if (p && p->prestigios(uid.c_str()) >= 5) ...
 *
 * Ponha "prestigio" no "usa" do seu ALADO_MODULO: ele liga antes do seu, se estiver instalado. Só na thread do jogo.
 * Mudança que quebra quem já usa vira ALADO_PRESTIGIO_VERSAO 2. Campo novo entra no fim: confira o "tamanho".
 */
#ifndef ALADO_PRESTIGIO_H
#define ALADO_PRESTIGIO_H

#include <stdint.h>

#define ALADO_PRESTIGIO_VERSAO 1

enum { ALADO_PRESTIGIO_VIDA = 0, ALADO_PRESTIGIO_STAMINA = 1, ALADO_PRESTIGIO_ATAQUE = 2, ALADO_PRESTIGIO_TRABALHO = 3, ALADO_PRESTIGIO_PESO = 4, ALADO_PRESTIGIO_DEFESA = 5 };

/* Os lados de um golpe */
enum { ALADO_PRESTIGIO_JOGADOR = 0, ALADO_PRESTIGIO_PAL_EM_CAMPO = 1, ALADO_PRESTIGIO_PAL_DE_BASE = 2, ALADO_PRESTIGIO_SELVAGEM = 3 };

typedef struct AladoPrestigio
{
    uint32_t tamanho; /* sizeof(AladoPrestigio) de quem publicou */
    int32_t (*prestigios)(const char* uid); /* quantos ele fez; vale também para quem está fora do servidor */
    int32_t (*maximo)(void);                /* 0 = sem fim */
    int32_t (*pontos)(const char* uid, int32_t atributo); /* os pontos de prestígio que valem agora naquele atributo */
    /* O que os bônus de uid fazem num golpe: 1.2 = +20%; 0.8 = -20%; 1 = nada. Já está no golpe que passa pelo jogo: é para mostrar, não para multiplicar.
       bate e apanha: ALADO_PRESTIGIO_JOGADOR... uid é quem bate em "dano", e quem apanha em "dano_recebido" */
    double (*dano)(const char* uid, int32_t bate, int32_t apanha);
    double (*dano_recebido)(const char* uid, int32_t bate, int32_t apanha);
} AladoPrestigio;

#endif
