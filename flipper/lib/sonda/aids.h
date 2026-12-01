#pragma once

#include <stddef.h>
#include <stdint.h>

#include "comando.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Embutidos mais os acréscimos do operador (aids.txt). */
#define SONDA_AIDS_MAX 32
/* Quantos AIDs sonda_lista_embutida põe na lista. */
#define SONDA_AIDS_EMBUTIDOS 9
#define SONDA_ROTULO_MAX 20

typedef struct {
    uint8_t aid[SONDA_AID_MAX];
    uint8_t aid_n;
    char rotulo[SONDA_ROTULO_MAX];
} SondaAid;

typedef struct {
    SondaAid itens[SONDA_AIDS_MAX];
    uint8_t n;
    uint8_t recusadas; /* para em 255 */
} SondaLista;

/* Preenche com o catálogo embutido (SONDA_AIDS_EMBUTIDOS entradas), nesta ordem:
 *   "Pix aprox."        A000000940BCB000
 *   "Diretorio pag."    325041592E5359532E4444463031  (2PAY.SYS.DDF01, PPSE)
 *   "Dir. pag. contato" 315041592E5359532E4444463031  (1PAY.SYS.DDF01, PSE)
 *   "Visa"              A0000000031010
 *   "Mastercard"        A0000000041010
 *   "Amex"              A00000002501
 *   "NDEF"              D2760000850101
 *   "FIDO U2F/chave"    A0000006472F0001
 *   "YubiKey OTP"       A0000005272001
 * Cada entrada é só um AID a selecionar; nenhuma traz comando. */
void sonda_lista_embutida(SondaLista* l);

/* Acrescenta entradas de um texto com uma "HEX rótulo" por linha. Linha em
 * branco ou começada por '#' é ignorada. Inválida (hexadecimal ímpar ou com
 * outro caractere, AID fora de 5 a 16 bytes), duplicada ou além de
 * SONDA_AIDS_MAX conta em recusadas. O rótulo é o resto da linha depois do
 * primeiro espaço, aparado, saneado e cortado em SONDA_ROTULO_MAX - 1. */
void sonda_lista_acrescentar(SondaLista* l, const char* texto, size_t n);

#ifdef __cplusplus
}
#endif
