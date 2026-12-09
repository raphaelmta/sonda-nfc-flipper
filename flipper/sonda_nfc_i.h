/* Sonda NFC — contexto do aplicativo e modelo de dados. */
#pragma once

#include <furi.h>
#include <furi_hal.h>
#include <gui/gui.h>
#include <gui/view_dispatcher.h>
#include <gui/view.h>
#include <gui/modules/text_input.h>
#include <notification/notification.h>
#include <notification/notification_messages.h>
#include <storage/storage.h>

#include "lib/sonda/aids.h"
#include "lib/sonda/comando.h"
#include "lib/sonda/resposta.h"
#include "lib/sonda/gpo.h"
#include "lib/sonda/interpretacao.h"
#include "lib/sonda/identificacao.h"
#include "lib/sonda/ndef_t4.h"
#include "lib/sonda/ndef_avaliacao.h"
#include "lib/sonda/relatorio.h"
#include "lib/sonda/exposicao.h"
#include "lib/sonda/texto.h"

#define SONDA_VERSAO "0.9.0"
#define SONDA_ROTULO_ENTRADA 32
#define SONDA_DIR_SONDA "/ext/apps_data/sonda_nfc"

typedef enum {
    SondaTelaAbertura,
    SondaTelaAjuda,
    SondaTelaConsentimento,
    SondaTelaRotulo,
    SondaTelaInstrucao,
    SondaTelaMedindo,
    SondaTelaResultado,
    SondaTelaDetalhe,
    SondaTelaSalvo,
    SondaTelaNdefInstrucao,
    SondaTelaNdefAtivo,
    SondaTelaNdefResultado,
    SondaTelaIdentInstrucao,
    SondaTelaIdentAtivo,
    SondaTelaIdentResultado,
} SondaTela;

typedef enum {
    SondaModoLeitor,
    SondaModoEtiquetaNdef,
    SondaModoEtiquetaImagem,
    SondaModoIdentificacao,
} SondaModo;

typedef enum {
    SondaViewCanvas,
    SondaViewTexto,
} SondaViewId;

typedef enum {
    SondaEvTick = 100, /* do timer: redesenhar e avancar consentimento */
    SondaEvMedicaoFim, /* do worker NFC: a medicao do estado terminou */
    SondaEvIdentDetectado,
} SondaEvento;

struct SondaScan;
struct SondaNdefEmulador;
struct SondaIdentScanner;

typedef struct {
    Gui* gui;
    ViewDispatcher* vd;
    View* canvas;
    TextInput* texto;
    NotificationApp* notif;
    Storage* storage;
    FuriTimer* timer;

    SondaTela tela;
    SondaModo modo;
    SondaEstado estado_atual;
    char rotulo[SONDA_ROTULO_ENTRADA];
    char ndef_uri[SONDA_NDEF_URI_MAX + 1];
    bool ndef_uri_customizada;
    SondaNdefT4 ndef_tag;
    SondaNdefStats ndef_stats[SondaEstadosN];
    SondaNdefObservacao ndef_observacao[SondaEstadosN];
    bool ndef_feito[SondaEstadosN];
    struct SondaNdefEmulador* ndef_emulador;
    SondaIdentificacao identificacao;
    struct SondaIdentScanner* ident_scanner;
    uint8_t ident_scroll;

    SondaLista catalogo;
    SondaMedicaoEstado med[SondaEstadosN];
    SondaDiretorio dir[SondaEstadosN];
    bool dir_tem[SondaEstadosN];
    SondaFci fci[SondaEstadosN][SONDA_AIDS_MAX]; /* dado exposto no SELECT, por estado/AID */
    SondaGpoResumo gpo[SondaEstadosN][SONDA_AIDS_MAX][SONDA_REPETICOES];

    /* observaveis por estado e repeticao (dado bruto, nunca "modelo") */
    SondaObservaveis obs[SondaEstadosN][SONDA_REPETICOES];

    /* consentimento: segurar OK por 2 s */
    uint32_t consent_inicio;

    /* estado ao vivo da medicao (escrito pelo worker, lido pelo desenho) */
    struct SondaScan* scan;
    volatile uint8_t scan_rep;
    volatile uint8_t scan_idx;
    volatile bool scan_ativou;
    volatile bool scan_cancel;
    volatile bool scan_detectou; /* alvo reagiu (erro != NotPresent) mas nao ativou 4A */
    uint32_t medindo_inicio; /* tick ao entrar em Medindo, para o aviso de "sem ativacao" */
    bool estado_detectou[SondaEstadosN]; /* por estado: reagiu sem ativar (ex.: iPhone) */

    /* niveis de atencao, calculados ao entrar no resultado */
    SondaAtencao nivel[SONDA_AIDS_MAX];
    SondaAtencao nivel_sessao;
    uint8_t nivel_pior_aid;

    uint8_t result_scroll;
    uint8_t detalhe_aid;
    uint8_t detalhe_scroll;
    uint8_t ajuda_scroll;

    char caminho_salvo[112];
    bool salvou_ok;
} SondaApp;

/* modelo da view de desenho: so leva o ponteiro do app */
typedef struct {
    SondaApp* app;
} SondaCanvasModel;

/* worker NFC (sonda_scan.c) */
void sonda_scan_iniciar(SondaApp* app, SondaEstado estado);
void sonda_scan_parar(SondaApp* app);
bool sonda_ndef_emular_iniciar(SondaApp* app);
void sonda_ndef_emular_parar(SondaApp* app);
bool sonda_ident_iniciar(SondaApp* app);
void sonda_ident_parar(SondaApp* app);
