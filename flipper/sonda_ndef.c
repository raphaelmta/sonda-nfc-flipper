/* Etiqueta NFC Forum Type 4A de leitura apenas. A logica de APDU vive em
 * lib/sonda/ndef_t4.c para ser testada sem o Flipper. */
#include "sonda_nfc_i.h"

#include <nfc/nfc.h>
#include <nfc/nfc_listener.h>
#include <nfc/protocols/iso14443_4a/iso14443_4a.h>
#include <nfc/protocols/iso14443_4a/iso14443_4a_listener.h>
#include <nfc/protocols/iso14443_3a/iso14443_3a.h>
#include <toolbox/bit_buffer.h>

typedef struct SondaNdefEmulador {
    SondaApp* app;
    Nfc* nfc;
    NfcListener* listener;
    Iso14443_4aData* data;
    BitBuffer* tx;
} SondaNdefEmulador;

static NfcCommand sonda_ndef_cb(NfcGenericEvent event, void* ctx) {
    SondaNdefEmulador* em = ctx;
    if(event.protocol != NfcProtocolIso14443_4a) return NfcCommandContinue;
    const Iso14443_4aListenerEvent* ev = event.event_data;
    if(ev->type == Iso14443_4aListenerEventTypeFieldOff ||
       ev->type == Iso14443_4aListenerEventTypeHalted) {
        sonda_ndef_campo_desligado(&em->app->ndef_tag);
        return NfcCommandContinue;
    }
    if(ev->type != Iso14443_4aListenerEventTypeReceivedData || !ev->data || !ev->data->buffer)
        return NfcCommandContinue;

    uint8_t resposta[SONDA_NDEF_ARQUIVO_MAX + 2];
    size_t n = sonda_ndef_responder(
        &em->app->ndef_tag, bit_buffer_get_data(ev->data->buffer),
        bit_buffer_get_size_bytes(ev->data->buffer), resposta, sizeof(resposta));
    if(n) {
        bit_buffer_copy_bytes(em->tx, resposta, n);
        iso14443_4a_listener_send_block(event.instance, em->tx);
    }
    return NfcCommandContinue;
}

bool sonda_ndef_emular_iniciar(SondaApp* app) {
    if(!app || app->ndef_emulador) return false;
    if(app->modo == SondaModoEtiquetaImagem) {
        if(!sonda_ndef_iniciar_imagem(&app->ndef_tag, app->estado_atual)) return false;
    } else if(!sonda_ndef_iniciar(&app->ndef_tag, app->ndef_uri, strlen(app->ndef_uri))) {
        return false;
    }

    SondaNdefEmulador* em = malloc(sizeof(SondaNdefEmulador));
    if(!em) return false;
    memset(em, 0, sizeof(*em));
    em->app = app;
    em->nfc = nfc_alloc();
    em->data = iso14443_4a_alloc();
    em->tx = bit_buffer_alloc(SONDA_NDEF_ARQUIVO_MAX + 2);
    if(!em->nfc || !em->data || !em->tx) {
        if(em->tx) bit_buffer_free(em->tx);
        if(em->data) iso14443_4a_free(em->data);
        if(em->nfc) nfc_free(em->nfc);
        free(em);
        return false;
    }

    uint8_t uid[4] = {0x08, 0, 0, 0}; /* UID aleatorio ISO, nao identidade do alvo */
    furi_hal_random_fill_buf(uid + 1, 3);
    iso14443_4a_set_uid(em->data, uid, sizeof(uid));
    uint8_t atqa[2] = {0x04, 0x00};
    iso14443_3a_set_atqa(em->data->iso14443_3a_data, atqa);
    iso14443_3a_set_sak(em->data->iso14443_3a_data, 0x20);
    em->data->ats_data.tl = 2;
    em->data->ats_data.t0 = 0x08; /* sem bytes opcionais, FSC 256 */
    em->listener = nfc_listener_alloc(em->nfc, NfcProtocolIso14443_4a, em->data);
    if(!em->listener) {
        bit_buffer_free(em->tx);
        iso14443_4a_free(em->data);
        nfc_free(em->nfc);
        free(em);
        return false;
    }
    app->ndef_emulador = em;
    nfc_listener_start(em->listener, sonda_ndef_cb, em);
    return true;
}

void sonda_ndef_emular_parar(SondaApp* app) {
    if(!app || !app->ndef_emulador) return;
    SondaNdefEmulador* em = app->ndef_emulador;
    app->ndef_emulador = NULL;
    nfc_listener_stop(em->listener);
    nfc_listener_free(em->listener);
    bit_buffer_free(em->tx);
    iso14443_4a_free(em->data);
    nfc_free(em->nfc);
    free(em);
}
