#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "comando.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum { SondaRespondeu, SondaRecusou, SondaSemResposta, SondaInvalida } SondaClasse;

typedef struct {
    SondaClasse classe;
    uint16_t sw; /* 0 quando não houve status (SemResposta e Invalida) */
} SondaResultado;

/* n == 0 -> SemResposta; n == 1 -> Invalida; SW 9000, 61xx, 62xx ou 63xx ->
 * Respondeu; outro SW -> Recusou. O SW são os dois últimos bytes. */
SondaResultado sonda_classificar(const uint8_t* resp, size_t n);

#define SONDA_DIR_MAX 8

typedef struct {
    uint8_t aid[SONDA_AID_MAX];
    uint8_t aid_n;
    char rotulo[17]; /* vazio quando a entrada não traz o campo 50 */
} SondaDirItem;

typedef struct {
    SondaDirItem itens[SONDA_DIR_MAX];
    uint8_t n;
    bool truncado; /* a leitura parou antes do fim: a lista pode estar incompleta */
} SondaDiretorio;

/* Percorre a resposta ao SELECT do diretório de pagamento (sem o SW) em
 * BER-TLV e recolhe, de cada entrada 61, o AID (4F) e o rótulo (50). Desce
 * nos campos construídos (6F, A5, BF0C), até 4 aninhados; dentro da entrada só
 * olha os filhos diretos. Tamanho em forma curta, 81 xx ou 82 xx xx.
 *
 * Os dados vêm do alvo e podem conter qualquer coisa. Tamanho maior que o
 * restante, outra forma de tamanho (80, 83 em diante), cabeçalho cortado, tag
 * de mais de 3 bytes, aninhamento além do limite ou uma nona entrada encerram
 * a leitura com truncado = true, ficando o que já tinha sido recolhido
 * (inclusive a entrada em curso, se o AID dela já tinha sido lido inteiro).
 *
 * Entrada sem AID, ou com AID vazio ou maior que SONDA_AID_MAX, é ignorada sem
 * marcar truncado. Rótulo saneado e cortado em 16 caracteres. */
void sonda_diretorio_ler(const uint8_t* dados, size_t n, SondaDiretorio* out);

#define SONDA_FCI_TXT 24

typedef struct {
    char label[SONDA_FCI_TXT]; /* tag 50, rotulo do aplicativo, saneado */
    char preferido[SONDA_FCI_TXT]; /* tag 9F12, nome preferido, saneado */
    bool tem; /* true se achou label ou preferido nao vazio */
} SondaFci;

/* Percorre a resposta ao SELECT de um AID (sem o SW) em BER-TLV e extrai o que o
 * alvo divulga na selecao: rotulo do aplicativo (tag 50) e nome preferido
 * (9F12), descendo nos templates construidos (6F, A5, BF0C...) ate 4 niveis.
 * So leitura do que o alvo ja devolveu; nenhum comando novo e enviado. Dado
 * hostil do alvo: mesma robustez de sonda_diretorio_ler (tamanho conferido byte
 * a byte, recursao limitada). Texto saneado e cortado em SONDA_FCI_TXT-1. */
void sonda_fci_ler(const uint8_t* dados, size_t n, SondaFci* out);

#ifdef __cplusplus
}
#endif
