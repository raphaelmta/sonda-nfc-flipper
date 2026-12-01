#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "resposta.h"

#ifdef __cplusplus
extern "C" {
#endif

#define SONDA_PDOL_MAX 128
#define SONDA_PDOL_DETALHES_MAX 12
#define SONDA_GPO_MAX (4 + 1 + 2 + SONDA_PDOL_MAX + 1)

typedef struct {
    uint8_t bytes[SONDA_PDOL_MAX];
    uint8_t n;
    bool presente;
    bool valido;
} SondaPdol;

/* FCI sem SW. Ausencia de 9F38 e valida e produz um PDOL vazio. */
void sonda_pdol_ler(const uint8_t* fci, size_t n, SondaPdol* out);

typedef struct {
    uint8_t data[3];        /* YY MM DD em BCD */
    uint8_t imprevisivel[4];
    uint8_t ttq[4];         /* capacidades reais do perfil de terminal */
    uint8_t pais[2];        /* codigo numerico ISO 3166 em BCD */
    uint8_t moeda[2];       /* codigo numerico ISO 4217 em BCD */
} SondaTerminalDados;

typedef enum {
    SondaPdolValorDisponivel,
    SondaPdolTagSemValor,
    SondaPdolComprimentoIncompativel,
} SondaPdolOrigem;

typedef struct {
    uint32_t tag;
    uint8_t comprimento;
    SondaPdolOrigem origem;
} SondaPdolItem;

typedef struct {
    uint8_t itens; /* objetos pedidos pelo PDOL */
    uint8_t itens_zerados; /* terminal nao tinha valor deste tamanho */
    uint8_t bytes; /* total de valores enviados, sem tags */
    uint8_t detalhe_n;
    bool detalhe_truncado;
    SondaPdolItem detalhes[SONDA_PDOL_DETALHES_MAX];
} SondaPdolInfo;

/* 80 A8 00 00 Lc 83 len <valores PDOL> 00. Tags nao disponiveis no
 * terminal sao preenchidas com zero, conforme a regra de DOL do EMV. */
size_t sonda_montar_gpo(
    const SondaPdol* pdol, const SondaTerminalDados* terminal, uint8_t* out, size_t max);
size_t sonda_montar_gpo_detalhado(
    const SondaPdol* pdol, const SondaTerminalDados* terminal, uint8_t* out, size_t max,
    SondaPdolInfo* info);
bool sonda_gpo_permitido(const uint8_t* cmd, size_t n);

typedef enum {
    SondaGpoPuloSemMotivo,
    SondaGpoPuloNaoElegivel,
    SondaGpoPuloSelectNaoAceito,
    SondaGpoPuloPdolInvalido,
    SondaGpoPuloCancelado,
    SondaGpoPuloComandoNaoMontado,
    SondaGpoPuloAlvoNaoAtivou,
} SondaGpoPulo;

typedef struct {
    bool tentou;
    SondaGpoPulo pulo; /* motivo quando nao houve envio */
    SondaResultado resultado;
    bool estrutura_valida;
    uint8_t aip[2];
    uint8_t afl_entradas;
    bool pdol_presente;
    SondaPdolInfo pdol_info;
} SondaGpoResumo;

/* Aceita templates 80 e 77; nunca copia nem registra PAN, Track 2 ou outros
 * campos da resposta. A resposta inclui SW1 SW2. */
void sonda_gpo_resumir(const uint8_t* resp, size_t n, SondaGpoResumo* out);

#ifdef __cplusplus
}
#endif
