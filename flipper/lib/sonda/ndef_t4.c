#include "ndef_t4.h"
#include "ndef_marca_png.h"

#include <string.h>

static const uint8_t NDEF_AID[] = {0xD2, 0x76, 0x00, 0x00, 0x85, 0x01, 0x01};
/* CC 2.0, arquivo E104 com ate 256 bytes, leitura livre e escrita vedada. */
static const uint8_t CC[] = {
    0x00, 0x0F, 0x20, 0x00, 0x7F, 0x00, 0x7F, 0x04,
    0x06, 0xE1, 0x04, 0x01, 0x00, 0x00, 0xFF,
};

static void incrementar(uint16_t* n) {
    if(*n != UINT16_MAX) (*n)++;
}

bool sonda_ndef_uri_validar(const char* uri, size_t n) {
    if(!uri || n == 0 || n > SONDA_NDEF_URI_MAX) return false;
    for(size_t i = 0; i < n; i++)
        if(uri[i] < 0x21 || uri[i] > 0x7E) return false;
    if(n >= 9 && memcmp(uri, "https://", 8) == 0) return true;

    /* Esquema de aplicativo. Exclui protocolos com efeitos externos conhecidos. */
    size_t p = 0;
    if(uri[0] < 'a' || uri[0] > 'z') return false;
    while(p < n && uri[p] != ':') {
        char c = uri[p++];
        if(!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '+' || c == '-' || c == '.'))
            return false;
    }
    if(p + 3 >= n || memcmp(uri + p, "://", 3) != 0) return false;
    static const char* proibidos[] = {
        "http", "intent", "javascript", "file", "content", "data", "market", "tel",
        "sms", "smsto", "mailto", "geo",
    };
    for(size_t i = 0; i < sizeof(proibidos) / sizeof(proibidos[0]); i++)
        if(strlen(proibidos[i]) == p && memcmp(uri, proibidos[i], p) == 0) return false;
    return true;
}

bool sonda_ndef_iniciar(SondaNdefT4* tag, const char* uri, size_t n) {
    if(!tag || !sonda_ndef_uri_validar(uri, n) || n + 7 > SONDA_NDEF_ARQUIVO_MAX) return false;
    memset(tag, 0, sizeof(*tag));
    size_t ndef_n = n + 5;
    tag->arquivo_ndef[0] = (uint8_t)(ndef_n >> 8);
    tag->arquivo_ndef[1] = (uint8_t)ndef_n;
    tag->arquivo_ndef[2] = 0xD1; /* MB, ME, SR, TNF well-known */
    tag->arquivo_ndef[3] = 0x01; /* tipo de um byte */
    tag->arquivo_ndef[4] = (uint8_t)(n + 1); /* prefixo + URI */
    tag->arquivo_ndef[5] = 'U';
    tag->arquivo_ndef[6] = 0x00; /* URI sem compressao */
    memcpy(tag->arquivo_ndef + 7, uri, n);
    tag->arquivo_n = ndef_n + 2;
    return true;
}

bool sonda_ndef_iniciar_imagem(SondaNdefT4* tag, uint8_t estado) {
    static const char mime[] = "image/png";
    const uint8_t* png = NULL;
    size_t png_n = 0;
    switch(estado) {
    case 0: png = SONDA_NDEF_MARCA_PNG_1; png_n = sizeof(SONDA_NDEF_MARCA_PNG_1); break;
    case 1: png = SONDA_NDEF_MARCA_PNG_2; png_n = sizeof(SONDA_NDEF_MARCA_PNG_2); break;
    case 2: png = SONDA_NDEF_MARCA_PNG_3; png_n = sizeof(SONDA_NDEF_MARCA_PNG_3); break;
    default: return false;
    }
    const size_t ndef_n = 3 + sizeof(mime) - 1 + png_n;
    if(!tag || png_n > UINT8_MAX || ndef_n + 2 > SONDA_NDEF_ARQUIVO_MAX) return false;
    memset(tag, 0, sizeof(*tag));
    tag->arquivo_ndef[0] = (uint8_t)(ndef_n >> 8);
    tag->arquivo_ndef[1] = (uint8_t)ndef_n;
    tag->arquivo_ndef[2] = 0xD2; /* MB, ME, SR, TNF MIME media */
    tag->arquivo_ndef[3] = sizeof(mime) - 1;
    tag->arquivo_ndef[4] = (uint8_t)png_n;
    memcpy(tag->arquivo_ndef + 5, mime, sizeof(mime) - 1);
    memcpy(tag->arquivo_ndef + 5 + sizeof(mime) - 1, png, png_n);
    tag->arquivo_n = ndef_n + 2;
    return true;
}

void sonda_ndef_campo_desligado(SondaNdefT4* tag) {
    if(!tag) return;
    tag->app_selecionado = false;
    tag->arquivo_selecionado = 0;
    memset(tag->cobertura, 0, sizeof(tag->cobertura));
}

static size_t status(uint8_t* out, size_t max, uint16_t sw) {
    if(!out || max < 2) return 0;
    out[0] = (uint8_t)(sw >> 8);
    out[1] = (uint8_t)sw;
    return 2;
}

static void cobertura_marcar(SondaNdefT4* tag, size_t de, size_t ate) {
    for(size_t i = de; i < ate; i++) tag->cobertura[i / 8] |= (uint8_t)(1U << (i % 8));
    bool completo = true;
    for(size_t i = 2; i < tag->arquivo_n; i++)
        if(!(tag->cobertura[i / 8] & (1U << (i % 8)))) { completo = false; break; }
    if(completo) tag->stats.mensagem_completa = true;
}

size_t sonda_ndef_responder(
    SondaNdefT4* tag, const uint8_t* apdu, size_t apdu_n, uint8_t* out, size_t max) {
    if(!tag || !apdu || !out || max < 2) return 0;
    if(apdu_n < 4) return status(out, max, 0x6700);
    if(apdu[0] != 0x00) return status(out, max, 0x6E00);

    if(apdu[1] == 0xD6) {
        incrementar(&tag->stats.escrita_recusada);
        return status(out, max, 0x6986);
    }
    if(apdu[1] == 0xA4) {
        if(apdu[2] == 0x04 && apdu[3] == 0x00) {
            if((apdu_n != 12 && apdu_n != 13) || apdu[4] != sizeof(NDEF_AID) ||
               memcmp(apdu + 5, NDEF_AID, sizeof(NDEF_AID)) != 0 ||
               (apdu_n == 13 && apdu[12] != 0x00))
                return status(out, max, 0x6A82);
            tag->app_selecionado = true;
            tag->arquivo_selecionado = 0;
            memset(tag->cobertura, 0, sizeof(tag->cobertura));
            incrementar(&tag->stats.select_app);
            return status(out, max, 0x9000);
        }
        if(apdu[2] == 0x00 && apdu[3] == 0x0C) {
            if(!tag->app_selecionado) return status(out, max, 0x6985);
            if(apdu_n != 7 || apdu[4] != 2 || apdu[5] != 0xE1)
                return status(out, max, 0x6700);
            if(apdu[6] == 0x03) {
                tag->arquivo_selecionado = 1;
                incrementar(&tag->stats.select_cc);
            } else if(apdu[6] == 0x04) {
                tag->arquivo_selecionado = 2;
                incrementar(&tag->stats.select_ndef);
            } else return status(out, max, 0x6A82);
            return status(out, max, 0x9000);
        }
        return status(out, max, 0x6A86);
    }
    if(apdu[1] == 0xB0) {
        if(apdu_n != 5) return status(out, max, 0x6700);
        if(!tag->app_selecionado || !tag->arquivo_selecionado)
            return status(out, max, 0x6985);
        const uint8_t* arquivo = tag->arquivo_selecionado == 1 ? CC : tag->arquivo_ndef;
        size_t arquivo_n = tag->arquivo_selecionado == 1 ? sizeof(CC) : tag->arquivo_n;
        size_t offset = ((size_t)apdu[2] << 8) | apdu[3];
        if(offset >= arquivo_n) return status(out, max, 0x6B00);
        size_t pedido = apdu[4] ? apdu[4] : 256;
        size_t n = arquivo_n - offset;
        if(n > pedido) n = pedido;
        if(n + 2 > max) return 0;
        memcpy(out, arquivo + offset, n);
        out[n] = 0x90;
        out[n + 1] = 0x00;
        if(tag->arquivo_selecionado == 1) incrementar(&tag->stats.read_cc);
        else {
            incrementar(&tag->stats.read_ndef);
            cobertura_marcar(tag, offset, offset + n);
        }
        return n + 2;
    }
    incrementar(&tag->stats.comando_nao_suportado);
    return status(out, max, 0x6D00);
}
