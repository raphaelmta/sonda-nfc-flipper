#include "texto.h"

void sonda_texto_limpo(const char* src, size_t n, char* dst, size_t dst_max) {
    if(!dst || dst_max == 0) return;
    if(!src) n = 0;
    if(n > dst_max - 1) n = dst_max - 1;
    for(size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)src[i];
        dst[i] = (c >= 0x20 && c <= 0x7E) ? (char)c : '?';
    }
    dst[n] = '\0';
}
