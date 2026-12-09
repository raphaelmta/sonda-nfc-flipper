#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Nomes publicos da sonda; independentes da numeracao do SDK do Flipper. */
typedef enum {
    SondaProtoIso14443_3a,
    SondaProtoIso14443_3b,
    SondaProtoIso14443_4a,
    SondaProtoIso14443_4b,
    SondaProtoIso15693_3,
    SondaProtoFelica,
    SondaProtoMfUltralight,
    SondaProtoMfClassic,
    SondaProtoMfPlus,
    SondaProtoMfDesfire,
    SondaProtoSlix,
    SondaProtoSt25tb,
    SondaProtoNtag4xx,
    SondaProtoType4Tag,
    SondaProtoEmv,
    SondaProtoN,
} SondaProtocolo;

enum {
    SondaTecA = 1,
    SondaTecB = 2,
    SondaTecV = 4,
    SondaTecF = 8,
};

typedef struct {
    uint32_t protocolos;
    uint8_t tecnologias;
    bool detectou;
    bool incompleto;
} SondaIdentificacao;

bool sonda_ident_adicionar(SondaIdentificacao* id, SondaProtocolo protocolo, uint8_t tecnologias);
uint8_t sonda_ident_contar(const SondaIdentificacao* id);
const char* sonda_ident_nome(SondaProtocolo protocolo);
uint8_t sonda_ident_tecnologias(SondaProtocolo protocolo);
size_t sonda_json_identificacao(char* dst, size_t max, const SondaIdentificacao* id);

#ifdef __cplusplus
}
#endif
