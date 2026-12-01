#include "aids.h"

#include <stdbool.h>
#include <string.h>

#include "texto.h"

static void por(SondaLista* l, const uint8_t* aid, size_t aid_n, const char* rotulo, size_t rotulo_n) {
    SondaAid* a = &l->itens[l->n++];
    memset(a, 0, sizeof *a);
    memcpy(a->aid, aid, aid_n);
    a->aid_n = (uint8_t)aid_n;
    sonda_texto_limpo(rotulo, rotulo_n, a->rotulo, sizeof a->rotulo);
}

/* Catálogo embutido. AIDs de documentação pública de EMV/NFC (lista de AIDs
 * da EFTlab, especificação NFC Forum Type 4 Tag, FIDO U2F NFC, yubikit da
 * Yubico). É dado, não promessa de cobertura. */
typedef struct {
    uint8_t aid[SONDA_AID_MAX];
    uint8_t aid_n;
    const char* rotulo;
} Embutido;

static const Embutido embutidos[SONDA_AIDS_EMBUTIDOS] = {
    {{0xA0, 0x00, 0x00, 0x09, 0x40, 0xBC, 0xB0, 0x00}, 8, "Pix aprox."},
    /* "2PAY.SYS.DDF01" (PPSE, por aproximação) */
    {{0x32, 0x50, 0x41, 0x59, 0x2E, 0x53, 0x59, 0x53, 0x2E, 0x44, 0x44, 0x46, 0x30, 0x31},
     14,
     "Diretorio pag."},
    /* "1PAY.SYS.DDF01" (PSE, com contato) */
    {{0x31, 0x50, 0x41, 0x59, 0x2E, 0x53, 0x59, 0x53, 0x2E, 0x44, 0x44, 0x46, 0x30, 0x31},
     14,
     "Dir. pag. contato"},
    {{0xA0, 0x00, 0x00, 0x00, 0x03, 0x10, 0x10}, 7, "Visa"},
    {{0xA0, 0x00, 0x00, 0x00, 0x04, 0x10, 0x10}, 7, "Mastercard"},
    {{0xA0, 0x00, 0x00, 0x00, 0x25, 0x01}, 6, "Amex"},
    {{0xD2, 0x76, 0x00, 0x00, 0x85, 0x01, 0x01}, 7, "NDEF"},
    {{0xA0, 0x00, 0x00, 0x06, 0x47, 0x2F, 0x00, 0x01}, 8, "FIDO U2F/chave"},
    {{0xA0, 0x00, 0x00, 0x05, 0x27, 0x20, 0x01}, 7, "YubiKey OTP"},
};

void sonda_lista_embutida(SondaLista* l) {
    if(!l) return;
    memset(l, 0, sizeof *l);
    for(size_t i = 0; i < SONDA_AIDS_EMBUTIDOS; i++) {
        const Embutido* e = &embutidos[i];
        por(l, e->aid, e->aid_n, e->rotulo, strlen(e->rotulo));
    }
}

static bool branco(char c) {
    return c == ' ' || c == '\t' || c == '\r';
}

static int hexa(char c) {
    if(c >= '0' && c <= '9') return c - '0';
    if(c >= 'a' && c <= 'f') return c - 'a' + 10;
    if(c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static void recusar(SondaLista* l) {
    if(l->recusadas < UINT8_MAX) l->recusadas++;
}

static bool ja_esta(const SondaLista* l, const uint8_t* aid, size_t aid_n) {
    for(size_t i = 0; i < l->n; i++) {
        if(l->itens[i].aid_n == aid_n && memcmp(l->itens[i].aid, aid, aid_n) == 0) return true;
    }
    return false;
}

/* Uma linha, sem o '\n'. O arquivo vem do cartão SD e pode conter qualquer
 * coisa: todo índice é conferido contra n antes da leitura. */
static void linha(SondaLista* l, const char* s, size_t n) {
    while(n > 0 && branco(s[0])) s++, n--;
    while(n > 0 && branco(s[n - 1])) n--;
    if(n == 0 || s[0] == '#') return;

    size_t hex_n = 0;
    while(hex_n < n && !branco(s[hex_n])) hex_n++;

    /* O tamanho é conferido antes da conversão, que escreve em aid[]. */
    if(hex_n % 2 != 0 || hex_n < 2 * SONDA_AID_MIN || hex_n > 2 * SONDA_AID_MAX) {
        recusar(l);
        return;
    }
    uint8_t aid[SONDA_AID_MAX];
    size_t aid_n = hex_n / 2;
    for(size_t i = 0; i < aid_n; i++) {
        int alto = hexa(s[2 * i]);
        int baixo = hexa(s[2 * i + 1]);
        if(alto < 0 || baixo < 0) {
            recusar(l);
            return;
        }
        aid[i] = (uint8_t)((alto << 4) | baixo);
    }

    if(l->n >= SONDA_AIDS_MAX || ja_esta(l, aid, aid_n)) {
        recusar(l);
        return;
    }

    size_t rotulo = hex_n;
    while(rotulo < n && branco(s[rotulo])) rotulo++;
    por(l, aid, aid_n, s + rotulo, n - rotulo);
}

void sonda_lista_acrescentar(SondaLista* l, const char* texto, size_t n) {
    if(!l || !texto) return;
    size_t i = 0;
    while(i < n) {
        size_t fim = i;
        while(fim < n && texto[fim] != '\n') fim++;
        linha(l, texto + i, fim - i);
        i = fim + 1;
    }
}
