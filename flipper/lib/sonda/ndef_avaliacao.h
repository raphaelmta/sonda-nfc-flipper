#pragma once

#include "ndef_t4.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    SondaNdefNaoObservado,
    SondaNdefNadaAbriu,
    SondaNdefAviso,
    SondaNdefLinkAutomatico,
    SondaNdefLinkAposToque,
    SondaNdefLinkAposDesbloqueio,
    SondaNdefAcaoSemConfirmacao,
    SondaNdefGaleriaAbriu,
    SondaNdefImagemVisualizada,
    SondaNdefVibrouSemAbertura,
    SondaNdefImagemSalvaSemToque,
    SondaNdefImagemSalvaAposToque,
    SondaNdefImagemSalvaAposDesbloqueio,
    SondaNdefObservacoesN,
} SondaNdefObservacao;

typedef struct {
    SondaNdefObservacao observacao;
    const char* achado;
    const char* porque;
    bool falha_confirmada;
} SondaNdefAvaliacao;

const char* sonda_ndef_observacao_codigo(SondaNdefObservacao observacao);
const char* sonda_ndef_observacao_texto(SondaNdefObservacao observacao);
SondaNdefAvaliacao sonda_ndef_avaliar(
    const SondaNdefStats* stats, SondaNdefObservacao observacao);
SondaNdefAvaliacao sonda_ndef_imagem_avaliar(
    const SondaNdefStats* stats, SondaNdefObservacao observacao);

#ifdef __cplusplus
}
#endif
