#pragma once
// Mascote: robozinho coral desenhado só com objetos LVGL (sem imagens).
#include "lvgl.h"

enum { MASCOT_IDLE = 0,      // dormindo: olhos em arco, "z", respirando
       MASCOT_WORKING = 1,   // verde: olhos focados, piscadas, pontinhos "pensando"
       MASCOT_WAITING = 2 }; // âmbar: olhos arregalados, antena piscando, balançando

typedef struct Mascot Mascot;

// scale 16 = tamanho grande (~140x150 px); 6 cabe no cabeçalho. (x, y) = canto superior esquerdo.
Mascot *mascot_create(lv_obj_t *parent, int scale, lv_coord_t x, lv_coord_t y);
void mascot_set_state(Mascot *m, int state);
// Pausa a animação quando o mascote não está visível (não gasta redesenho à toa).
void mascot_set_active(Mascot *m, bool active);
lv_obj_t *mascot_obj(Mascot *m);
