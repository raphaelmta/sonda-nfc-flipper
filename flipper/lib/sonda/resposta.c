#include "resposta.h"

#include <string.h>

#include "texto.h"

SondaResultado sonda_classificar(const uint8_t* resp, size_t n) {
    SondaResultado r = {SondaSemResposta, 0};
    if(!resp || n == 0) return r;
    if(n == 1) {
        /* Um byte só não chega a ser um status. */
        r.classe = SondaInvalida;
        return r;
    }

    r.sw = (uint16_t)((resp[n - 2] << 8) | resp[n - 1]);
    uint8_t sw1 = resp[n - 2];
    /* 61xx (há mais dados) e 62xx/63xx (avisos) também dizem que a aplicação
     * existe e atendeu à seleção; para a medição de exposição contam igual a 9000. */
    if(r.sw == 0x9000 || sw1 == 0x61 || sw1 == 0x62 || sw1 == 0x63) {
        r.classe = SondaRespondeu;
    } else {
        r.classe = SondaRecusou;
    }
    return r;
}

/* ------------------------------------------------- diretório de pagamento */

/* Campos construídos uns dentro dos outros, sem contar a entrada 61. A resposta
 * normal usa três (6F, A5, BF0C). */
#define NIVEIS_MAX 4

typedef enum { CabOk, CabFim, CabRuim } Cab;

/* Lê um cabeçalho TLV de d[*pos..n). Com CabOk, *pos fica no primeiro byte do
 * valor e vale *pos + *tam <= n: quem chama pode ler o valor inteiro sem
 * conferir de novo. Todo índice é comparado com n antes de cada leitura, e a
 * conta do que resta é sempre n - *pos com *pos <= n, que não dá a volta. */
static Cab cabecalho(const uint8_t* d, size_t n, size_t* pos, uint32_t* tag, size_t* tam) {
    size_t p = *pos;
    /* Bytes 00 entre os campos são enchimento. */
    while(p < n && d[p] == 0x00) p++;
    if(p >= n) return CabFim;

    uint32_t t = d[p++];
    if((t & 0x1F) == 0x1F) {
        /* Tag de mais de um byte: continua enquanto o bit alto estiver ligado.
         * Aceita até 3 bytes no total. */
        unsigned extras = 0;
        uint8_t b;
        do {
            if(p >= n || extras == 2) return CabRuim;
            b = d[p++];
            t = (t << 8) | b;
            extras++;
        } while(b & 0x80);
    }

    if(p >= n) return CabRuim;
    size_t l = d[p++];
    if(l == 0x81) {
        if(n - p < 1) return CabRuim;
        l = d[p++];
    } else if(l == 0x82) {
        if(n - p < 2) return CabRuim;
        l = ((size_t)d[p] << 8) | d[p + 1];
        p += 2;
    } else if(l >= 0x80) {
        /* 80 (tamanho indefinido) e 83 em diante não são aceitos. */
        return CabRuim;
    }
    if(l > n - p) return CabRuim;

    *pos = p;
    *tag = t;
    *tam = l;
    return CabOk;
}

/* O conteúdo de uma entrada 61. Devolve false se a leitura deve parar. */
static bool entrada(const uint8_t* d, size_t n, SondaDiretorio* out) {
    SondaDirItem item;
    memset(&item, 0, sizeof item);
    bool tem_aid = false, aid_ruim = false, tem_rotulo = false, inteira = true;

    size_t pos = 0;
    for(;;) {
        uint32_t tag;
        size_t tam;
        Cab c = cabecalho(d, n, &pos, &tag, &tam);
        if(c == CabFim) break;
        if(c == CabRuim) {
            out->truncado = true;
            inteira = false;
            break;
        }
        const uint8_t* v = d + pos;
        pos += tam;

        if(tag == 0x4F && !tem_aid && !aid_ruim) {
            if(tam == 0 || tam > SONDA_AID_MAX) {
                aid_ruim = true;
            } else {
                memcpy(item.aid, v, tam);
                item.aid_n = (uint8_t)tam;
                tem_aid = true;
            }
        } else if(tag == 0x50 && !tem_rotulo) {
            /* sonda_texto_limpo corta no tamanho do destino (16 + terminador). */
            sonda_texto_limpo((const char*)v, tam, item.rotulo, sizeof item.rotulo);
            tem_rotulo = true;
        }
        /* Os outros campos, construídos ou não, são pulados pelo tamanho. */
    }

    if(tem_aid) {
        if(out->n >= SONDA_DIR_MAX) {
            out->truncado = true;
            return false;
        }
        out->itens[out->n++] = item;
    }
    return inteira;
}

/* Devolve false se a leitura deve parar. A recursão é limitada por NIVEIS_MAX. */
static bool percorrer(const uint8_t* d, size_t n, SondaDiretorio* out, unsigned nivel) {
    size_t pos = 0;
    for(;;) {
        uint32_t tag;
        size_t tam;
        Cab c = cabecalho(d, n, &pos, &tag, &tam);
        if(c == CabFim) return true;
        if(c == CabRuim) {
            out->truncado = true;
            return false;
        }
        const uint8_t* v = d + pos;
        pos += tam;

        /* O bit 0x20 do primeiro byte da tag marca campo construído. */
        uint8_t primeiro = tag > 0xFFFF ? (uint8_t)(tag >> 16) :
                           tag > 0xFF   ? (uint8_t)(tag >> 8) :
                                          (uint8_t)tag;
        if(tag == 0x61) {
            if(!entrada(v, tam, out)) return false;
        } else if(primeiro & 0x20) {
            if(nivel >= NIVEIS_MAX) {
                out->truncado = true;
                return false;
            }
            if(!percorrer(v, tam, out, nivel + 1)) return false;
        }
    }
}

void sonda_diretorio_ler(const uint8_t* dados, size_t n, SondaDiretorio* out) {
    if(!out) return;
    memset(out, 0, sizeof *out);
    if(!dados || n == 0) return;
    percorrer(dados, n, out, 0);
}

/* ----------------------------------------------- dado exposto na selecao (FCI) */

/* Procura, descendo nos campos construidos, as tags 50 (rotulo) e 9F12 (nome
 * preferido) que o alvo divulga na resposta ao SELECT. Para no primeiro
 * cabecalho ruim, ficando com o que ja achou. Recursao limitada por NIVEIS_MAX. */
static void fci_percorrer(const uint8_t* d, size_t n, SondaFci* out, unsigned nivel) {
    size_t pos = 0;
    for(;;) {
        uint32_t tag;
        size_t tam;
        Cab c = cabecalho(d, n, &pos, &tag, &tam);
        if(c != CabOk) return;
        const uint8_t* v = d + pos;
        pos += tam;

        if(tag == 0x50 && out->label[0] == '\0') {
            sonda_texto_limpo((const char*)v, tam, out->label, sizeof out->label);
            if(out->label[0]) out->tem = true;
        } else if(tag == 0x9F12 && out->preferido[0] == '\0') {
            sonda_texto_limpo((const char*)v, tam, out->preferido, sizeof out->preferido);
            if(out->preferido[0]) out->tem = true;
        } else {
            uint8_t primeiro = tag > 0xFFFF ? (uint8_t)(tag >> 16) :
                               tag > 0xFF   ? (uint8_t)(tag >> 8) :
                                              (uint8_t)tag;
            if(primeiro & 0x20) {
                if(nivel >= NIVEIS_MAX) return;
                fci_percorrer(v, tam, out, nivel + 1);
            }
        }
    }
}

void sonda_fci_ler(const uint8_t* dados, size_t n, SondaFci* out) {
    if(!out) return;
    memset(out, 0, sizeof *out);
    if(!dados || n == 0) return;
    fci_percorrer(dados, n, out, 0);
}
