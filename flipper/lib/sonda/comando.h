#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SONDA_AID_MIN 5
#define SONDA_AID_MAX 16
#define SONDA_SELECT_MAX (5 + SONDA_AID_MAX + 1)

/* Monta 00 A4 04 00 Lc AID 00. Devolve o tamanho, ou 0 (sem escrever nada) se
 * o AID não tiver de 5 a 16 bytes ou o comando não couber em out_max. */
size_t sonda_montar_select(const uint8_t* aid, size_t aid_n, uint8_t* out, size_t out_max);

/* true só para um buffer com exatamente a forma acima. É a conferência feita
 * antes de todo envio: o que ela recusa não vai para o campo. */
bool sonda_comando_permitido(const uint8_t* cmd, size_t n);

#ifdef __cplusplus
}
#endif
