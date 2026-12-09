/* Identificacao pelos pollers do SDK. Nao fornece chaves ou senhas. */
#include "sonda_nfc_i.h"

#include <nfc/nfc.h>
#include <nfc/nfc_scanner.h>
#include <nfc/protocols/nfc_protocol.h>

typedef struct SondaIdentScanner {
    SondaApp* app;
    Nfc* nfc;
    NfcScanner* scanner;
} SondaIdentScanner;

static SondaProtocolo sonda_proto_converter(NfcProtocol p) {
    switch(p) {
    case NfcProtocolIso14443_3a: return SondaProtoIso14443_3a;
    case NfcProtocolIso14443_3b: return SondaProtoIso14443_3b;
    case NfcProtocolIso14443_4a: return SondaProtoIso14443_4a;
    case NfcProtocolIso14443_4b: return SondaProtoIso14443_4b;
    case NfcProtocolIso15693_3: return SondaProtoIso15693_3;
    case NfcProtocolFelica: return SondaProtoFelica;
    case NfcProtocolMfUltralight: return SondaProtoMfUltralight;
    case NfcProtocolMfClassic: return SondaProtoMfClassic;
    case NfcProtocolMfPlus: return SondaProtoMfPlus;
    case NfcProtocolMfDesfire: return SondaProtoMfDesfire;
    case NfcProtocolSlix: return SondaProtoSlix;
    case NfcProtocolSt25tb: return SondaProtoSt25tb;
    case NfcProtocolNtag4xx: return SondaProtoNtag4xx;
    case NfcProtocolType4Tag: return SondaProtoType4Tag;
    case NfcProtocolEmv: return SondaProtoEmv;
    default: return SondaProtoN;
    }
}

static void sonda_ident_cb(NfcScannerEvent event, void* ctx) {
    SondaIdentScanner* s = ctx;
    if(event.type != NfcScannerEventTypeDetected) return;
    /* O SDK d3f89dfe copia apenas protocol_num bytes da lista filtrada, nao
     * protocol_num * sizeof(NfcProtocol). O primeiro valor e confiavel;
     * valores adicionais podem estar corrompidos. */
    if(event.data.protocol_num > 1) s->app->identificacao.incompleto = true;
    for(size_t i = 0; event.data.protocols && i < event.data.protocol_num && i < 1; i++) {
        NfcProtocol p = event.data.protocols[i];
        if((unsigned)p >= NfcProtocolNum) continue;
        SondaProtocolo codigo = sonda_proto_converter(p);
        uint8_t tecnologias = sonda_ident_tecnologias(codigo);
        if(codigo < SondaProtoN && tecnologias)
            sonda_ident_adicionar(&s->app->identificacao, codigo, tecnologias);
    }
    if(s->app->identificacao.detectou)
        view_dispatcher_send_custom_event(s->app->vd, SondaEvIdentDetectado);
}

bool sonda_ident_iniciar(SondaApp* app) {
    if(app->ident_scanner) sonda_ident_parar(app);
    SondaIdentScanner* s = malloc(sizeof(*s));
    if(!s) return false;
    s->app = app;
    s->nfc = nfc_alloc();
    s->scanner = nfc_scanner_alloc(s->nfc);
    app->ident_scanner = s;
    memset(&app->identificacao, 0, sizeof(app->identificacao));
    nfc_scanner_start(s->scanner, sonda_ident_cb, s);
    return true;
}

void sonda_ident_parar(SondaApp* app) {
    SondaIdentScanner* s = app->ident_scanner;
    if(!s) return;
    app->ident_scanner = NULL;
    nfc_scanner_stop(s->scanner);
    nfc_scanner_free(s->scanner);
    nfc_free(s->nfc);
    free(s);
}
