#include "exposicao.h"

#include <stdbool.h>

#include "texto.h"

/* Só SondaRespondeu conta. O vetor tem SondaEstadosN posições. */
SondaAtencao sonda_atencao_aid(const SondaClasse* resumo_por_estado) {
    if(!resumo_por_estado) return SondaEsperado;
    if(resumo_por_estado[SondaTelaApagada] == SondaRespondeu) return SondaValeInvestigar;
    if(resumo_por_estado[SondaBloqueadoTelaAcesa] == SondaRespondeu) return SondaIncomum;
    return SondaEsperado;
}

/* Valor fora do enum (memória suja, por exemplo) vale como Esperado: o nível
 * só sobe por um valor que o programa reconhece. */
static bool nivel_valido(SondaAtencao a) {
    return a == SondaEsperado || a == SondaIncomum || a == SondaValeInvestigar;
}

SondaAtencao sonda_atencao_sessao(const SondaAtencao* niveis, uint8_t n) {
    SondaAtencao pior = SondaEsperado;
    if(!niveis) return pior;
    for(uint8_t i = 0; i < n; i++) {
        if(nivel_valido(niveis[i]) && niveis[i] > pior) pior = niveis[i];
    }
    return pior;
}

const char* sonda_atencao_nome(SondaAtencao a) {
    switch(a) {
    case SondaIncomum:
        return "Incomum";
    case SondaValeInvestigar:
        return "Vale investigar";
    case SondaEsperado:
    default:
        return "Esperado";
    }
}

/* ------------------------------------------------------------- linha JSON */

/* Mesmo escritor de relatorio.c (lá ele é interno ao arquivo): toda escrita
 * passa por por_c, que confere o limite. Depois do primeiro caractere que não
 * cabe, nada mais é escrito. */
typedef struct {
    char* dst;
    size_t max;
    size_t n;
    bool ok;
} Escritor;

static void por_c(Escritor* w, char c) {
    if(!w->ok) return;
    /* Fica sempre um lugar para o terminador. */
    if(w->n + 1 >= w->max) {
        w->ok = false;
        return;
    }
    w->dst[w->n++] = c;
}

/* Texto fixo do próprio programa. */
static void por_s(Escritor* w, const char* s) {
    while(*s) por_c(w, *s++);
}

static void por_hex(Escritor* w, const uint8_t* b, size_t n) {
    static const char digitos[] = "0123456789ABCDEF";
    por_c(w, '"');
    for(size_t i = 0; i < n; i++) {
        por_c(w, digitos[b[i] >> 4]);
        por_c(w, digitos[b[i] & 0x0F]);
    }
    por_c(w, '"');
}

/* Texto de fora, entre aspas: saneado um caractere por vez e com aspas e
 * barra invertida escapadas. Lê no máximo n caracteres e para no terminador. */
static void por_texto(Escritor* w, const char* s, size_t n) {
    por_c(w, '"');
    for(size_t i = 0; i < n && s[i]; i++) {
        char limpo[2];
        sonda_texto_limpo(&s[i], 1, limpo, sizeof limpo);
        if(limpo[0] == '"' || limpo[0] == '\\') por_c(w, '\\');
        por_c(w, limpo[0]);
    }
    por_c(w, '"');
}

static const char* nome_json(SondaAtencao a) {
    switch(a) {
    case SondaEsperado:
        return "esperado";
    case SondaIncomum:
        return "incomum";
    case SondaValeInvestigar:
        return "vale_investigar";
    default:
        return NULL;
    }
}

size_t sonda_json_atencao(char* dst, size_t max, const SondaAid* a, SondaAtencao nivel) {
    const char* nome = nome_json(nivel);
    if(!dst || !nome || !a || a->aid_n > SONDA_AID_MAX) {
        if(dst && max > 0) dst[0] = '\0';
        return 0;
    }

    Escritor w = {dst, max, 0, true};
    por_s(&w, "{\"ev\":\"atencao\",\"aid\":");
    por_hex(&w, a->aid, a->aid_n);
    por_s(&w, ",\"rotulo\":");
    /* Rótulo vazio: sai o AID em hexadecimal, a mesma regra das outras linhas. */
    if(a->rotulo[0] == '\0') {
        por_hex(&w, a->aid, a->aid_n);
    } else {
        por_texto(&w, a->rotulo, sizeof a->rotulo);
    }
    por_s(&w, ",\"nivel\":\"");
    por_s(&w, nome);
    por_s(&w, "\"}\n");
    if(!w.ok) {
        if(max > 0) dst[0] = '\0';
        return 0;
    }
    dst[w.n] = '\0';
    return w.n;
}
