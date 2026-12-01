#include "comando.h"

#include <string.h>

/* CLA 00, INS A4 (SELECT), P1 04 (por nome de aplicação), P2 00 (primeira
 * ocorrência, com resposta). */
#define CABECALHO_N 4
static const uint8_t CABECALHO[CABECALHO_N] = {0x00, 0xA4, 0x04, 0x00};

size_t sonda_montar_select(const uint8_t* aid, size_t aid_n, uint8_t* out, size_t out_max) {
    if(!aid || !out) return 0;
    if(aid_n < SONDA_AID_MIN || aid_n > SONDA_AID_MAX) return 0;
    size_t total = CABECALHO_N + 1 + aid_n + 1;
    if(out_max < total) return 0;

    /* O AID sai para um buffer local antes: a origem pode ser o próprio destino. */
    uint8_t copia[SONDA_AID_MAX];
    memcpy(copia, aid, aid_n);

    memcpy(out, CABECALHO, CABECALHO_N);
    out[CABECALHO_N] = (uint8_t)aid_n;
    memcpy(out + CABECALHO_N + 1, copia, aid_n);
    out[total - 1] = 0x00;
    return total;
}

/* Escrita sem reaproveitar sonda_montar_select de propósito: a conferência
 * olha os bytes que vão ser enviados, não a intenção de quem os montou.
 * Cada condição recusa; só chega ao fim o que passou por todas. */
bool sonda_comando_permitido(const uint8_t* cmd, size_t n) {
    if(!cmd) return false;
    /* O tamanho vem primeiro: nenhum byte é lido antes de se saber que existe. */
    if(n < CABECALHO_N + 1 + SONDA_AID_MIN + 1) return false;
    if(n > SONDA_SELECT_MAX) return false;

    if(cmd[0] != 0x00) return false;
    if(cmd[1] != 0xA4) return false;
    if(cmd[2] != 0x04) return false;
    if(cmd[3] != 0x00) return false;

    /* Lc tem de ser o tamanho do AID presente: nem sobra para um segundo
     * comando, nem falta para o Le virar dado. */
    size_t lc = cmd[CABECALHO_N];
    if(lc < SONDA_AID_MIN || lc > SONDA_AID_MAX) return false;
    if(n != CABECALHO_N + 1 + lc + 1) return false;

    if(cmd[n - 1] != 0x00) return false;
    return true;
}
