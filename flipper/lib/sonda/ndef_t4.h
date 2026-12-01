#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SONDA_NDEF_URI_PADRAO "https://example.invalid/sonda-nfc"
#define SONDA_NDEF_URI_MAX 96
#define SONDA_NDEF_ARQUIVO_MAX 256

typedef struct {
    uint16_t select_app;
    uint16_t select_cc;
    uint16_t read_cc;
    uint16_t select_ndef;
    uint16_t read_ndef;
    uint16_t escrita_recusada;
    uint16_t comando_nao_suportado;
    bool mensagem_completa;
} SondaNdefStats;

typedef struct {
    uint8_t arquivo_ndef[SONDA_NDEF_ARQUIVO_MAX];
    size_t arquivo_n;
    uint8_t cobertura[SONDA_NDEF_ARQUIVO_MAX / 8];
    bool app_selecionado;
    uint8_t arquivo_selecionado; /* 0 nenhum, 1 CC, 2 NDEF */
    SondaNdefStats stats;
} SondaNdefT4;

bool sonda_ndef_uri_validar(const char* uri, size_t n);
bool sonda_ndef_iniciar(SondaNdefT4* tag, const char* uri, size_t n);
bool sonda_ndef_iniciar_imagem(SondaNdefT4* tag, uint8_t estado);
void sonda_ndef_campo_desligado(SondaNdefT4* tag);
size_t sonda_ndef_responder(
    SondaNdefT4* tag, const uint8_t* apdu, size_t apdu_n, uint8_t* out, size_t max);

#ifdef __cplusplus
}
#endif
