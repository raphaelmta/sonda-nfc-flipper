#include "gpo.h"

#include <string.h>

/* Lê um TLV BER limitado. *pos termina no valor, nunca além de n. */
static bool tlv(
    const uint8_t* d, size_t n, size_t* pos, uint32_t* tag, size_t* len, uint8_t* primeiro) {
    size_t p = *pos;
    if(p >= n) return false;
    *primeiro = d[p++];
    uint32_t t = *primeiro;
    if((t & 0x1F) == 0x1F) {
        unsigned extras = 0;
        uint8_t b;
        do {
            if(p >= n || extras == 2) return false;
            b = d[p++];
            t = (t << 8) | b;
            extras++;
        } while(b & 0x80);
    }
    if(p >= n) return false;
    size_t l = d[p++];
    if(l == 0x81) {
        if(p >= n) return false;
        l = d[p++];
    } else if(l == 0x82) {
        if(n - p < 2) return false;
        l = ((size_t)d[p] << 8) | d[p + 1];
        p += 2;
    } else if(l >= 0x80) {
        return false;
    }
    if(l > n - p) return false;
    *pos = p;
    *tag = t;
    *len = l;
    return true;
}

static bool pdol_validar(const uint8_t* d, size_t n) {
    size_t p = 0, total = 0;
    while(p < n) {
        uint8_t b = d[p++];
        if((b & 0x1F) == 0x1F) {
            unsigned extras = 0;
            do {
                if(p >= n || extras == 2) return false;
                b = d[p++];
                extras++;
            } while(b & 0x80);
        }
        if(p >= n) return false;
        size_t len = d[p++];
        if(len > SONDA_PDOL_MAX - total) return false;
        total += len;
    }
    return true;
}

static bool procurar_pdol(const uint8_t* d, size_t n, unsigned nivel, SondaPdol* out) {
    size_t p = 0;
    while(p < n) {
        uint32_t tag;
        size_t len;
        uint8_t primeiro;
        if(!tlv(d, n, &p, &tag, &len, &primeiro)) return false;
        const uint8_t* v = d + p;
        p += len;
        if(tag == 0x9F38) {
            if(out->presente || len > SONDA_PDOL_MAX || !pdol_validar(v, len)) return false;
            memcpy(out->bytes, v, len);
            out->n = (uint8_t)len;
            out->presente = true;
        } else if(primeiro & 0x20) {
            if(nivel == 4 || !procurar_pdol(v, len, nivel + 1, out)) return false;
        }
    }
    return true;
}

void sonda_pdol_ler(const uint8_t* fci, size_t n, SondaPdol* out) {
    if(!out) return;
    memset(out, 0, sizeof *out);
    if(!fci || !n) return;
    out->valido = procurar_pdol(fci, n, 0, out);
}

static void valor_terminal(
    uint32_t tag, const SondaTerminalDados* t, const uint8_t** valor, size_t* n) {
    *valor = NULL;
    *n = 0;
    switch(tag) {
    case 0x9F66: *valor = t->ttq; *n = 4; break;
    case 0x9F37: *valor = t->imprevisivel; *n = 4; break;
    case 0x9F1A: *valor = t->pais; *n = 2; break;
    case 0x5F2A: *valor = t->moeda; *n = 2; break;
    case 0x9A: *valor = t->data; *n = 3; break;
    default: break; /* valor ausente: zeros */
    }
}

size_t sonda_montar_gpo_detalhado(
    const SondaPdol* pdol, const SondaTerminalDados* terminal, uint8_t* out, size_t max,
    SondaPdolInfo* info) {
    if(info) memset(info, 0, sizeof *info);
    if(!pdol || !pdol->valido || pdol->n > SONDA_PDOL_MAX || !terminal || !out) return 0;
    uint8_t valores[SONDA_PDOL_MAX] = {0};
    size_t p = 0, usados = 0;
    SondaPdolInfo contagem = {0};
    while(p < pdol->n) {
        uint32_t tag = pdol->bytes[p++];
        if((tag & 0x1F) == 0x1F) {
            uint8_t b;
            do {
                if(p >= pdol->n) return 0;
                b = pdol->bytes[p++];
                tag = (tag << 8) | b;
            } while(b & 0x80);
        }
        if(p >= pdol->n) return 0;
        size_t len = pdol->bytes[p++];
        if(len > SONDA_PDOL_MAX - usados) return 0;
        const uint8_t* valor;
        size_t disponivel;
        valor_terminal(tag, terminal, &valor, &disponivel);
        SondaPdolOrigem origem = SondaPdolValorDisponivel;
        if(valor && disponivel == len) memcpy(valores + usados, valor, len);
        else {
            contagem.itens_zerados++;
            origem = valor ? SondaPdolComprimentoIncompativel : SondaPdolTagSemValor;
        }
        if(contagem.detalhe_n < SONDA_PDOL_DETALHES_MAX) {
            contagem.detalhes[contagem.detalhe_n++] =
                (SondaPdolItem){tag, (uint8_t)len, origem};
        } else contagem.detalhe_truncado = true;
        contagem.itens++;
        usados += len;
    }
    size_t total = 4 + 1 + 2 + usados + 1;
    if(max < total) return 0;
    out[0] = 0x80; out[1] = 0xA8; out[2] = 0; out[3] = 0;
    out[4] = (uint8_t)(2 + usados);
    out[5] = 0x83; out[6] = (uint8_t)usados;
    memcpy(out + 7, valores, usados);
    out[total - 1] = 0;
    contagem.bytes = (uint8_t)usados;
    if(info) *info = contagem;
    return total;
}

size_t sonda_montar_gpo(
    const SondaPdol* pdol, const SondaTerminalDados* terminal, uint8_t* out, size_t max) {
    return sonda_montar_gpo_detalhado(pdol, terminal, out, max, NULL);
}

bool sonda_gpo_permitido(const uint8_t* cmd, size_t n) {
    if(!cmd || n < 8 || n > SONDA_GPO_MAX) return false;
    if(cmd[0] != 0x80 || cmd[1] != 0xA8 || cmd[2] || cmd[3]) return false;
    if(cmd[5] != 0x83 || cmd[6] > SONDA_PDOL_MAX) return false;
    return cmd[4] == (size_t)cmd[6] + 2 && n == (size_t)cmd[4] + 6 && cmd[n - 1] == 0;
}

static bool afl_valida(const uint8_t* afl, size_t n) {
    if(n % 4) return false;
    for(size_t p = 0; p < n; p += 4) {
        uint8_t sfi = afl[p] >> 3;
        if((afl[p] & 7) || sfi == 0 || sfi > 30 || afl[p + 1] == 0 ||
           afl[p + 2] < afl[p + 1] || afl[p + 3] > afl[p + 2] - afl[p + 1] + 1)
            return false;
    }
    return true;
}

void sonda_gpo_resumir(const uint8_t* resp, size_t n, SondaGpoResumo* out) {
    if(!out) return;
    memset(out, 0, sizeof *out);
    out->tentou = true;
    out->resultado = sonda_classificar(resp, n);
    if(out->resultado.sw != 0x9000 || n < 4) return;
    size_t p = 0, len;
    uint32_t tag;
    uint8_t primeiro;
    if(!tlv(resp, n - 2, &p, &tag, &len, &primeiro) || p + len != n - 2) return;
    if(tag == 0x80) {
        if(len < 2 || !afl_valida(resp + p + 2, len - 2)) return;
        memcpy(out->aip, resp + p, 2);
        out->afl_entradas = (uint8_t)((len - 2) / 4);
        out->estrutura_valida = true;
    } else if(tag == 0x77) {
        size_t fim = p + len;
        bool tem_aip = false, tem_afl = false;
        while(p < fim) {
            size_t l;
            if(!tlv(resp, fim, &p, &tag, &l, &primeiro)) return;
            if(tag == 0x82) {
                if(tem_aip || l != 2) return;
                memcpy(out->aip, resp + p, 2);
                tem_aip = true;
            } else if(tag == 0x94) {
                if(tem_afl || !afl_valida(resp + p, l)) return;
                out->afl_entradas = (uint8_t)(l / 4);
                tem_afl = true;
            }
            p += l;
        }
        out->estrutura_valida = tem_aip && tem_afl;
    }
}
