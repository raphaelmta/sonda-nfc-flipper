#pragma once

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Copia até n bytes de src para dst como string terminada, cortando em
 * dst_max - 1. Só passam 0x20..0x7E; o resto (inclusive o byte zero) vira '?'.
 * É por aqui que passa todo texto vindo do cartão SD ou do alvo antes de ir
 * para a tela ou para o relatório. */
void sonda_texto_limpo(const char* src, size_t n, char* dst, size_t dst_max);

#ifdef __cplusplus
}
#endif
