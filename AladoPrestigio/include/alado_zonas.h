/* alado_zonas.h: a consulta rápida do alado-zonas, para outro módulo em C ou C++. Copie este arquivo para o seu.
 *
 *   const auto* z = servico<AladoZonas>("zonas", ALADO_ZONAS_VERSAO);   // nulo: o alado-zonas não está ligado
 *   if (z && z->pvp_entre(atacante, vitima) == ALADO_ZONAS_LIBERADO) return; // ali todos podem lutar
 *
 * Só na thread do jogo. uid: 32 letras hexadecimais. Coordenadas do jogo, em centímetros. Dá para chamar em todo golpe:
 * não passa por JSON, e olha só as zonas perto do ponto.
 */
#ifndef ALADO_ZONAS_H
#define ALADO_ZONAS_H

#include <stdint.h>

#define ALADO_ZONAS_VERSAO 1

enum { ALADO_ZONAS_NORMAL = 0, ALADO_ZONAS_PROIBIDO = 1, ALADO_ZONAS_LIBERADO = 2 };
enum { ALADO_ZONAS_TODOS = 0, ALADO_ZONAS_NINGUEM = 1, ALADO_ZONAS_ADMIN = 2, ALADO_ZONAS_DONO = 3 };

typedef struct AladoZona
{
    char id[33];
    char nome[161];
    int32_t pvp;       /* ALADO_ZONAS_NORMAL, _PROIBIDO ou _LIBERADO */
    int32_t construir; /* ALADO_ZONAS_TODOS, _NINGUEM ou _ADMIN */
    int32_t montar, pal, desgaste; /* 1 = como no jogo; 0 = a zona proíbe */
} AladoZona;

typedef struct AladoZonas
{
    uint32_t tamanho;                                                    /* sizeof(AladoZonas) de quem publicou */
    int32_t (*zona_em)(double x, double y, double z, AladoZona* destino); /* 1 = há uma zona ali. destino pode ser nulo */
    int32_t (*zona_do_jogador)(const char* uid, AladoZona* destino);      /* onde ele está agora. 0 = em nenhuma, ou sem corpo */
    int32_t (*pvp_entre)(const char* atacante, const char* vitima);       /* proibido: um dos dois está em zona sem PvP. liberado: os dois em zona liberada */
    int32_t (*tem_etiqueta)(const char* id, const char* etiqueta);        /* 1 = a zona ligada tem a etiqueta */
    int32_t (*desmontar_em)(double x, double y, double z);                /* quem desmonta o que está ali: ALADO_ZONAS_TODOS (também fora de zona), _DONO, _ADMIN ou _NINGUEM */
} AladoZonas;

#endif
