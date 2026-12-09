/* Sonda NFC — worker de leitura NFC.
 *
 * O Flipper age como LEITOR. Para o estado pedido, ativa o alvo e, numa unica
 * ativacao, percorre o catalogo com SELECT. Apos SELECT 9000 de um aplicativo
 * de pagamento, envia GPO com PDOL limitado. Nao envia READ RECORD ou GENERATE AC.
 */
#include "sonda_nfc_i.h"

#include <nfc/nfc.h>
#include <nfc/nfc_poller.h>
#include <nfc/protocols/nfc_protocol.h>
#include <nfc/protocols/iso14443_4a/iso14443_4a.h>
#include <nfc/protocols/iso14443_4a/iso14443_4a_poller.h>
#include <nfc/protocols/iso14443_3a/iso14443_3a.h>
#include <toolbox/bit_buffer.h>

typedef struct SondaScan {
    SondaApp* app;
    Nfc* nfc;
    NfcPoller* poller;
    BitBuffer* tx;
    BitBuffer* rx;
    SondaEstado estado;
    bool concluiu;
} SondaScan;

/* bytes do PPSE (2PAY.SYS.DDF01), para reconhecer a entrada do diretorio */
static const uint8_t PPSE[] =
    {0x32, 0x50, 0x41, 0x59, 0x2E, 0x53, 0x59, 0x53, 0x2E, 0x44, 0x44, 0x46, 0x30, 0x31};

static bool sonda_eh_ppse(const SondaAid* a) {
    if(a->aid_n != sizeof(PPSE)) return false;
    return memcmp(a->aid, PPSE, sizeof(PPSE)) == 0;
}

static bool sonda_eh_pagamento(const SondaScan* s, const SondaAid* a) {
    if(a->aid_n < 5) return false;
    /* Apps do diretorio PPSE, inclusive AIDs acrescentados pelo operador. */
    const SondaDiretorio* d = &s->app->dir[s->estado];
    for(uint8_t i = 0; i < d->n; i++)
        if(d->itens[i].aid_n == a->aid_n && memcmp(d->itens[i].aid, a->aid, a->aid_n) == 0)
            return true;
    /* AIDs de pagamento embutidos, quando PPSE nao responde. */
    static const uint8_t visa[] = {0xA0, 0, 0, 0, 0x03};
    static const uint8_t mc[] = {0xA0, 0, 0, 0, 0x04};
    static const uint8_t amex[] = {0xA0, 0, 0, 0, 0x25};
    return memcmp(a->aid, visa, 5) == 0 || memcmp(a->aid, mc, 5) == 0 ||
           memcmp(a->aid, amex, 5) == 0;
}

static uint8_t bcd(unsigned v) {
    return (uint8_t)(((v / 10) << 4) | (v % 10));
}

static void sonda_enviar_gpo(
    Iso14443_4aPoller* poller,
    SondaScan* s,
    const uint8_t* fci,
    size_t fci_n,
    uint8_t indice,
    uint8_t rep) {
    SondaGpoResumo* resumo = &s->app->gpo[s->estado][indice][rep];
    SondaPdol pdol;
    sonda_pdol_ler(fci, fci_n, &pdol);
    if(!pdol.valido) {
        resumo->pulo = SondaGpoPuloPdolInvalido;
        return;
    }

    DateTime dt;
    furi_hal_rtc_get_datetime(&dt);
    SondaTerminalDados t = {0};
    if(dt.year >= 2000 && dt.year <= 2099 && dt.month >= 1 && dt.month <= 12 &&
       dt.day >= 1 && dt.day <= 31) {
        t.data[0] = bcd(dt.year % 100);
        t.data[1] = bcd(dt.month);
        t.data[2] = bcd(dt.day);
    }
    furi_hal_random_fill_buf(t.imprevisivel, sizeof(t.imprevisivel));
    /* Perfil de bancada: qVSDC suportado, sem alegar PIN ou autorizacao online. */
    t.ttq[0] = 0x20;
    t.pais[1] = 0x76;  /* Brasil 076 */
    t.moeda[0] = 0x09;
    t.moeda[1] = 0x86; /* BRL 986 */

    uint8_t cmd[SONDA_GPO_MAX];
    SondaPdolInfo info;
    size_t clen = sonda_montar_gpo_detalhado(&pdol, &t, cmd, sizeof(cmd), &info);
    if(!clen || !sonda_gpo_permitido(cmd, clen)) {
        resumo->pulo = SondaGpoPuloComandoNaoMontado;
        return;
    }

    resumo->pulo = SondaGpoPuloSemMotivo;
    resumo->tentou = true;
    bit_buffer_reset(s->tx);
    bit_buffer_append_bytes(s->tx, cmd, clen);
    bit_buffer_reset(s->rx);
    if(iso14443_4a_poller_send_block(poller, s->tx, s->rx) != Iso14443_4aErrorNone) {
        resumo->resultado.classe = SondaSemResposta;
    } else {
        sonda_gpo_resumir(bit_buffer_get_data(s->rx), bit_buffer_get_size_bytes(s->rx), resumo);
    }
    resumo->pdol_presente = pdol.presente;
    resumo->pdol_info = info;
}

/* Monta e envia um unico SELECT. Devolve a classificacao da resposta. Em copia_dir
 * != NULL e resposta 9000, tenta ler o diretorio de pagamento. */
static SondaResultado sonda_enviar_select(
    Iso14443_4aPoller* poller,
    SondaScan* s,
    const SondaAid* a,
    SondaFci* fci_out,
    uint8_t indice,
    uint8_t rep) {
    SondaResultado r = {SondaSemResposta, 0};
    bool elegivel = sonda_eh_pagamento(s, a);
    s->app->gpo[s->estado][indice][rep].pulo =
        elegivel ? SondaGpoPuloSelectNaoAceito : SondaGpoPuloNaoElegivel;

    uint8_t cmd[SONDA_SELECT_MAX];
    size_t clen = sonda_montar_select(a->aid, a->aid_n, cmd, sizeof(cmd));
    /* trava de seguranca: so o SELECT exato sai do aparelho */
    if(clen == 0 || !sonda_comando_permitido(cmd, clen)) {
        return r; /* nunca transmite */
    }

    bit_buffer_reset(s->tx);
    bit_buffer_append_bytes(s->tx, cmd, clen);
    bit_buffer_reset(s->rx);

    Iso14443_4aError err = iso14443_4a_poller_send_block(poller, s->tx, s->rx);
    if(err != Iso14443_4aErrorNone) {
        return r; /* sem resposta util nesta repeticao */
    }

    size_t n = bit_buffer_get_size_bytes(s->rx);
    const uint8_t* resp = bit_buffer_get_data(s->rx);
    r = sonda_classificar(resp, n);

    /* So extrai do que o alvo ja devolveu na resposta ao SELECT; nenhum comando
     * novo. Do PPSE sai o inventario de cartoes; dos demais, o rotulo do FCI. */
    if(r.classe == SondaRespondeu && n >= 2) {
        if(sonda_eh_ppse(a)) {
            if(!s->app->dir_tem[s->estado]) {
                sonda_diretorio_ler(resp, n - 2, &s->app->dir[s->estado]);
                s->app->dir_tem[s->estado] = true;
            }
        } else if(fci_out) {
            sonda_fci_ler(resp, n - 2, fci_out);
            if(r.sw == 0x9000 && elegivel) {
                if(s->app->scan_cancel)
                    s->app->gpo[s->estado][indice][rep].pulo = SondaGpoPuloCancelado;
                else
                    sonda_enviar_gpo(poller, s, resp, n - 2, indice, rep);
            }
        }
    }
    return r;
}

static void sonda_ler_observaveis(SondaScan* s) {
    SondaApp* app = s->app;
    SondaObservaveis* obs = &app->obs[s->estado][app->scan_rep];
    const Iso14443_4aData* d = (const Iso14443_4aData*)nfc_poller_get_data(s->poller);
    if(!d) return;
    size_t uid_n = 0;
    const uint8_t* uid = iso14443_4a_get_uid(d, &uid_n);
    if(!uid || !uid_n || uid_n > sizeof(obs->uid)) return;
    memcpy(obs->uid, uid, uid_n);
    obs->uid_n = (uint8_t)uid_n;
    const Iso14443_3aData* base = iso14443_4a_get_base_data(d);
    if(base) {
        iso14443_3a_get_atqa(base, obs->atqa);
        obs->sak = iso14443_3a_get_sak(base);
    }
    obs->tem = base != NULL;
}

/* Uma passada do catalogo por ativacao. Entre as repeticoes devolve
 * NfcCommandContinue, e o leitor re-ativa o alvo: isso reseta o estado do
 * celular e e mais robusto que emendar as 27 trocas numa ativacao so. O
 * sinalizador scan_cancel permite ao Back encerrar entre uma troca e outra;
 * uma troca que o firmware trave no meio (limitacao do leitor) nao da para
 * interromper, so reiniciando o Flipper. */
static NfcCommand sonda_scan_cb(NfcGenericEvent event, void* ctx) {
    SondaScan* s = ctx;
    SondaApp* app = s->app;
    const Iso14443_4aPollerEvent* ev = event.event_data;
    Iso14443_4aPoller* poller = event.instance;

    if(app->scan_cancel) return NfcCommandStop; /* cancelado: sai sem avisar a tela */

    if(ev->type != Iso14443_4aPollerEventTypeReady) {
        /* nao ativou. Um erro que nao seja "ausente" indica que um alvo reagiu
         * ao campo mas a ativacao 4A nao completou (tipico de iPhone sem
         * desbloqueio: a carteira acorda, mas nada e selecionavel). */
        if(ev->data && ev->data->error != Iso14443_4aErrorNotPresent) app->scan_detectou = true;
        return NfcCommandContinue;
    }

    app->scan_ativou = true;
    sonda_ler_observaveis(s);

    uint8_t rep = app->scan_rep;
    SondaMedicaoEstado* m = &app->med[s->estado];
    for(uint8_t i = 0; i < app->catalogo.n; i++) {
        if(app->scan_cancel) break;
        app->scan_idx = i;
        m->r[i][rep] =
            sonda_enviar_select(
                poller, s, &app->catalogo.itens[i], &app->fci[s->estado][i], i, rep);
    }
    m->ativou[rep] = true;

    if(app->scan_cancel) return NfcCommandStop;

    if(rep + 1 < SONDA_REPETICOES) {
        app->scan_rep = rep + 1;
        app->scan_idx = 0;
        return NfcCommandContinue; /* re-ativa o alvo para a proxima repeticao */
    }

    m->feito = true;
    s->concluiu = true;
    view_dispatcher_send_custom_event(app->vd, SondaEvMedicaoFim);
    return NfcCommandStop;
}

void sonda_scan_iniciar(SondaApp* app, SondaEstado estado) {
    if(app->scan) sonda_scan_parar(app);

    SondaScan* s = malloc(sizeof(SondaScan));
    memset(s, 0, sizeof(SondaScan));
    s->app = app;
    s->estado = estado;
    s->nfc = nfc_alloc();
    s->poller = nfc_poller_alloc(s->nfc, NfcProtocolIso14443_4a);
    s->tx = bit_buffer_alloc(SONDA_GPO_MAX);
    s->rx = bit_buffer_alloc(264);

    /* zera a medicao deste estado */
    sonda_medicao_iniciar(&app->med[estado]);
    app->dir_tem[estado] = false;
    memset(&app->dir[estado], 0, sizeof(SondaDiretorio));
    memset(app->fci[estado], 0, sizeof(app->fci[estado]));
    memset(app->gpo[estado], 0, sizeof(app->gpo[estado]));
    memset(app->obs[estado], 0, sizeof(app->obs[estado]));

    app->scan = s;
    app->scan_ativou = false;
    app->scan_cancel = false;
    app->scan_detectou = false;
    app->scan_rep = 0;
    app->scan_idx = 0;

    nfc_poller_start(s->poller, sonda_scan_cb, s);
}

void sonda_scan_parar(SondaApp* app) {
    SondaScan* s = app->scan;
    if(!s) return;
    app->scan = NULL;
    nfc_poller_stop(s->poller); /* junta o worker antes de liberar */
    nfc_poller_free(s->poller);
    nfc_free(s->nfc);
    bit_buffer_free(s->tx);
    bit_buffer_free(s->rx);
    free(s);
}
