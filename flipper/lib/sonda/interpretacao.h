#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "gpo.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum { SondaDadoNenhum, SondaDadoInventario, SondaDadoRotulo } SondaTipoDado;
typedef enum {
    SondaGpoNaoTentado,
    SondaGpoSemResposta,
    SondaGpoRecusado,
    SondaGpoFormatoInvalido,
    SondaGpoAceito,
} SondaGpoFase;
typedef enum {
    SondaInconclusivo,
    SondaApenasSelecao,
    SondaSelectRecusado,
    SondaGpoNegado,
    SondaProcessamentoAceito,
    SondaMetadadosNoBloqueio,
} SondaAchado;

typedef struct {
    bool medido;
    bool ativou;
    bool reagiu;
    bool sem_desbloqueio;
    SondaResultado selecao;
    SondaTipoDado dado;
    SondaGpoFase gpo;
    SondaGpoPulo gpo_pulo;
    uint16_t gpo_sw;
    uint8_t gpo_tentativas;
    bool gpo_misto;
    SondaAchado achado;
    bool falha_confirmada;
} SondaAvaliacao;

SondaAvaliacao sonda_avaliar(
    SondaResultado selecao, bool medido, bool ativou, bool reagiu,
    bool sem_desbloqueio, SondaTipoDado dado, const SondaGpoResumo* gpo, size_t gpo_n);

/* Sentido generico do SW, sem inferir a causa interna do alvo. */
const char* sonda_sw_codigo(uint16_t sw, bool gpo);
const char* sonda_sw_texto(uint16_t sw, bool gpo);
const char* sonda_dado_codigo(SondaTipoDado dado);
const char* sonda_gpo_codigo(SondaGpoFase gpo);
const char* sonda_gpo_pulo_codigo(SondaGpoPulo pulo);
const char* sonda_gpo_pulo_texto(SondaGpoPulo pulo);
const char* sonda_achado_codigo(SondaAchado a);
const char* sonda_achado_porque(SondaAchado a);

#ifdef __cplusplus
}
#endif
