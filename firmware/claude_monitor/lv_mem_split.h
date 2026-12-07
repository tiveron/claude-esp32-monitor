#pragma once
// Memória da LVGL (objetos, textos, estilos): RAM interna enquanto sobrar bastante para o Wi-Fi,
// depois PSRAM. Sem isso, as telas ocupavam a RAM interna e o Wi-Fi não conseguia iniciar
// ("wifi:Expected to init 4 rx buffer, actual is 3").
#include <stdlib.h>
#ifdef ESP_PLATFORM
#ifdef __cplusplus
extern "C" {
#endif
void *lvm_alloc(size_t n);
void *lvm_realloc(void *p, size_t n);
void lvm_free(void *p);
#ifdef __cplusplus
}
#endif
#else   // simulador no PC
#define lvm_alloc malloc
#define lvm_realloc realloc
#define lvm_free free
#endif
