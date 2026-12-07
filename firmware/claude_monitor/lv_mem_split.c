// Ver lv_mem_split.h.
#include "lv_mem_split.h"
#ifdef ESP_PLATFORM
#include <esp_heap_caps.h>
#include <esp_memory_utils.h>
#include <string.h>

// RAM interna que a LVGL deixa livre (Wi-Fi, pilhas das tarefas, servidor web, gravação na flash).
#define LVM_KEEP_INTERNAL (80 * 1024)
#define LVM_INTERNAL (MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)

void *lvm_alloc(size_t n) {
    if (n <= 2048 && heap_caps_get_free_size(LVM_INTERNAL) > LVM_KEEP_INTERNAL + n) {
        void *p = heap_caps_malloc(n, LVM_INTERNAL);
        if (p) return p;
    }
    void *p = heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    return p ? p : heap_caps_malloc(n, LVM_INTERNAL);
}

void *lvm_realloc(void *p, size_t n) {
    if (!p) return lvm_alloc(n);
    if (esp_ptr_external_ram(p)) {
        void *q = heap_caps_realloc(p, n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (q || !n) return q;
    }
    if (!esp_ptr_external_ram(p) && heap_caps_get_free_size(LVM_INTERNAL) > LVM_KEEP_INTERNAL + n) {
        void *q = heap_caps_realloc(p, n, LVM_INTERNAL);
        if (q) return q;
    }
    // muda de lugar: copia para a PSRAM
    void *q = lvm_alloc(n);
    if (!q) return NULL;
    size_t old = heap_caps_get_allocated_size(p);
    memcpy(q, p, old < n ? old : n);
    heap_caps_free(p);
    return q;
}

void lvm_free(void *p) { heap_caps_free(p); }
#endif
