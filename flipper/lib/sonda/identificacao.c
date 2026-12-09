#include "identificacao.h"

#include <stdio.h>

static const char* const nomes[SondaProtoN] = {
    "iso14443_3a", "iso14443_3b", "iso14443_4a", "iso14443_4b",
    "iso15693_3", "felica", "mifare_ultralight", "mifare_classic",
    "mifare_plus", "mifare_desfire", "slix", "st25tb", "ntag4xx",
    "type4_tag", "emv",
};

/* A hierarquia acompanha o SDK Momentum d3f89dfe. ST25TB e raiz separada
 * no SDK, mas sua camada de RF e ISO 14443-2 Type B. */
static const uint8_t tecnologias_por_protocolo[SondaProtoN] = {
    SondaTecA, SondaTecB, SondaTecA, SondaTecB, SondaTecV,
    SondaTecF, SondaTecA, SondaTecA, SondaTecA, SondaTecA,
    SondaTecV, SondaTecB, SondaTecA, SondaTecA, SondaTecA,
};

uint8_t sonda_ident_tecnologias(SondaProtocolo protocolo) {
    return (unsigned)protocolo < SondaProtoN ? tecnologias_por_protocolo[protocolo] : 0;
}

const char* sonda_ident_nome(SondaProtocolo protocolo) {
    return (unsigned)protocolo < SondaProtoN ? nomes[protocolo] : NULL;
}

bool sonda_ident_adicionar(SondaIdentificacao* id, SondaProtocolo protocolo, uint8_t tecnologias) {
    if(!id || (unsigned)protocolo >= SondaProtoN || !tecnologias || (tecnologias & ~0x0F)) return false;
    id->protocolos |= (uint32_t)1u << protocolo;
    id->tecnologias |= tecnologias;
    id->detectou = true;
    return true;
}

uint8_t sonda_ident_contar(const SondaIdentificacao* id) {
    if(!id) return 0;
    uint8_t n = 0;
    for(uint8_t i = 0; i < SondaProtoN; i++)
        if(id->protocolos & ((uint32_t)1u << i)) n++;
    return n;
}

/* Textos fixos, sem dados do alvo. Deixa dst vazio se nao couber a linha inteira. */
static bool acrescentar(char* dst, size_t max, size_t* pos, const char* texto) {
    if(*pos >= max) return false;
    int n = snprintf(dst + *pos, max - *pos, "%s", texto);
    if(n < 0 || (size_t)n >= max - *pos) return false;
    *pos += (size_t)n;
    return true;
}

size_t sonda_json_identificacao(char* dst, size_t max, const SondaIdentificacao* id) {
    if(!dst || !max || !id) return 0;
    dst[0] = '\0';
    if(id->protocolos >> SondaProtoN || (id->tecnologias & ~0x0F)) return 0;
    size_t pos = 0;
    if(!acrescentar(dst, max, &pos,
        id->detectou ? "{\"ev\":\"identificacao\",\"detectou\":true,\"protocolos\":[" :
                       "{\"ev\":\"identificacao\",\"detectou\":false,\"protocolos\":[")) goto falha;
    bool primeiro = true;
    for(uint8_t i = 0; i < SondaProtoN; i++) {
        if(!(id->protocolos & ((uint32_t)1u << i))) continue;
        if(!acrescentar(dst, max, &pos, primeiro ? "\"" : ",\"")) goto falha;
        if(!acrescentar(dst, max, &pos, nomes[i])) goto falha;
        if(!acrescentar(dst, max, &pos, "\"")) goto falha;
        primeiro = false;
    }
    if(!acrescentar(dst, max, &pos, "],\"tecnologias\":[")) goto falha;
    static const char* const tecnologias[] = {"A", "B", "V", "F"};
    primeiro = true;
    for(uint8_t i = 0; i < 4; i++) {
        if(!(id->tecnologias & (1u << i))) continue;
        if(!acrescentar(dst, max, &pos, primeiro ? "\"" : ",\"")) goto falha;
        if(!acrescentar(dst, max, &pos, tecnologias[i])) goto falha;
        if(!acrescentar(dst, max, &pos, "\"")) goto falha;
        primeiro = false;
    }
    if(!acrescentar(dst, max, &pos,
        id->incompleto ? "],\"incompleto\":true," : "],\"incompleto\":false,")) goto falha;
    if(!acrescentar(dst, max, &pos,
        "\"limite\":\"Deteccao de protocolo nao comprova acesso ou vulnerabilidade.\"}\n")) goto falha;
    return pos;
falha:
    dst[0] = '\0';
    return 0;
}
