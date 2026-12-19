/*
 * BOXEO WII - Etapa 2: sala de practica
 *
 * Wii Remote 1 = mano DERECHA, Wii Remote 2 = mano IZQUIERDA.
 *
 * Fases:
 *   1) Calibracion de golpes (cada mano: recto, gancho, uppercut)
 *   2) Calibracion de esquivas (los dos controles a la vez)
 *   3) Practica: un rival recibe tus golpes y te ataca; tienes que esquivar.
 *
 * Botones (control 1):
 *   D-pad Arriba/Abajo   : menos / mas sensibilidad de golpes
 *   D-pad Izq/Der        : mas / menos sensibilidad de esquivas
 *   2                    : recalibrar esquivas
 *   1 (de cada control)  : recalibrar golpes
 *   A                    : (en calibracion de esquivas) saltarla
 *   HOME                 : salir
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>
#include <gccore.h>
#include <wiiuse/wpad.h>
#include "video.h"
#include "input.h"

#define ANIM_FR 14

typedef enum { FASE_CAL_GOLPES, FASE_CAL_ESQUIVA, FASE_JUEGO } Fase;
typedef enum { R_IDLE, R_AVISO, R_ATAQUE, R_GOLPEADO, R_KO } EstadoRival;

static Fase fase = FASE_CAL_GOLPES;
static int frame_global = 0;

static int vida_j = 100, vida_r = 100;
static EstadoRival rs = R_IDLE;
static int rt = 90, r_lado = 0, r_flash = 0, r_shake = 0, r_hit_tipo = 0, r_hit_mano = 0;
static int j_esq = -1, j_esq_t = 0, j_dano_t = 0;
static float cam_x = 0.0f, cam_y = 0.0f;
static int anim_t[NUM_MANOS], anim_tipo[NUM_MANOS];
static char popup[24];
static int popup_t = 0, popup_col = C_BLANCO;
static int n_golpes = 0, n_esquivas = 0, n_recibidos = 0, n_contra = 0;
static char info_golpe[NUM_MANOS][24];
static char info_esq[24];
static int fin = 0, fin_t = 0;   /* fin: 0 jugando, 1 victoria, 2 derrota */

/* ====================== logica ====================== */

static const char *nombre_fuerza(float p) {
    return p < 2.0f ? "LEVE" : (p < 2.8f ? "MEDIO" : "FUERTE");
}

static void popup_set(const char *s, int col) {
    snprintf(popup, sizeof(popup), "%s", s);
    popup_t = 60;
    popup_col = col;
}

static void reiniciar_pelea(void) {
    vida_j = 100; vida_r = 100;
    rs = R_IDLE; rt = 90;
    r_flash = 0; r_shake = 0;
    j_esq = -1; j_esq_t = 0; j_dano_t = 0;
    fin = 0; fin_t = 0;
    anim_t[0] = anim_t[1] = 0;
    popup_t = 0;
    n_golpes = n_esquivas = n_recibidos = n_contra = 0;
    snprintf(info_golpe[0], sizeof(info_golpe[0]), "-");
    snprintf(info_golpe[1], sizeof(info_golpe[1]), "-");
    snprintf(info_esq, sizeof(info_esq), "-");
}

static void aplicar_golpe(int mano, int tipo, float fuerza) {
    if (fin) return;
    int dmg = (fuerza < 2.0f) ? 4 : ((fuerza < 2.8f) ? 7 : 11);
    if (rs == R_AVISO) {                 /* le pegas mientras prepara el ataque */
        dmg = dmg * 3 / 2;
        n_contra++;
        popup_set("CONTRAGOLPE!", C_AMARILLO);
        rs = R_GOLPEADO; rt = 16;
    } else if (rs == R_IDLE) {
        rs = R_GOLPEADO; rt = 12;
    }
    vida_r -= dmg;
    r_flash = 4;
    r_shake = 8;
    r_hit_tipo = (tipo < 0) ? 0 : tipo;
    r_hit_mano = mano;
    n_golpes++;
    if (vida_r <= 0) { vida_r = 0; rs = R_KO; fin = 1; fin_t = 200; }
}

static void resolver_ataque(void) {
    int necesaria = (r_lado == 0) ? E_DER : ((r_lado == 1) ? E_IZQ : E_AGACHAR);
    if (j_esq == necesaria && j_esq_t > 0) {
        n_esquivas++;
        popup_set("ESQUIVADO!", C_VERDE);
    } else {
        vida_j -= 10;
        j_dano_t = 12;
        n_recibidos++;
        popup_set("AUCH!", C_ROJO);
        in_vibrar(0, 14);
        in_vibrar(1, 14);
        if (vida_j <= 0) { vida_j = 0; fin = 2; fin_t = 200; }
    }
}

static void actualizar_rival(void) {
    if (fin) return;
    switch (rs) {
    case R_IDLE:
        if (--rt <= 0) { r_lado = rand() % 3; rs = R_AVISO; rt = 60; }
        break;
    case R_AVISO:
        if (--rt <= 0) { resolver_ataque(); if (!fin) { rs = R_ATAQUE; rt = 14; } }
        break;
    case R_ATAQUE:
        if (--rt <= 0) { rs = R_IDLE; rt = 40 + rand() % 60; }
        break;
    case R_GOLPEADO:
        if (--rt <= 0) { rs = R_IDLE; rt = 30; }
        break;
    case R_KO:
        break;
    }
}

static void actualizar_juego(void) {
    for (int i = 0; i < NUM_MANOS; i++) {
        Mano *m = &manos[i];
        if (m->golpe_nuevo) {
            anim_t[i] = ANIM_FR;
            anim_tipo[i] = m->golpe_tipo;
            snprintf(info_golpe[i], sizeof(info_golpe[i]), "%s %s",
                     m->golpe_tipo >= 0 ? NOMBRES_GOLPE[m->golpe_tipo] : "GOLPE?",
                     nombre_fuerza(m->golpe_fuerza));
            aplicar_golpe(i, m->golpe_tipo, m->golpe_fuerza);
        }
        if (anim_t[i] > 0) anim_t[i]--;
    }

    if (esquiva_nueva >= 0) {
        j_esq = esquiva_nueva;
        j_esq_t = 45;
        snprintf(info_esq, sizeof(info_esq), "%s", NOMBRES_ESQ[j_esq]);
    }
    if (j_esq_t > 0) { j_esq_t--; if (j_esq_t == 0) j_esq = -1; }
    if (j_dano_t > 0) j_dano_t--;
    if (r_flash > 0) r_flash--;
    if (r_shake > 0) r_shake--;
    if (popup_t > 0) popup_t--;

    float tx = 0.0f, ty = 0.0f;
    if (j_esq == E_IZQ) tx = 14.0f;
    else if (j_esq == E_DER) tx = -14.0f;
    else if (j_esq == E_AGACHAR) ty = -10.0f;
    cam_x += (tx - cam_x) * 0.3f;
    cam_y += (ty - cam_y) * 0.3f;

    if (fin && --fin_t <= 0) reiniciar_pelea();

    actualizar_rival();
}

/* ====================== dibujo ====================== */

static int li(int a, int b, float p) { return a + (int)((float)(b - a) * p); }

static void guante(int x, int y, int s, int col, int cuff) {
    v_rect(x, y, s, s, col);
    v_rect(x + 1, y + 1, s / 3 + 1, s / 4 + 1, col == C_BLANCO ? C_GRIS : C_BLANCO);
    v_rect(x, y + s - 3, s, 3, cuff);
}

static void dibujar_fondo(int ox, int oy) {
    v_clear(C_FONDO);

    /* publico (se mueve menos: efecto de profundidad) */
    for (int fila = 0; fila < 3; fila++) {
        int y = 12 + fila * 8 + oy / 2;
        for (int x = -8; x < 170; x += 7) {
            int h = (((x + 16) * 13 + fila * 7 + 5) % 5);
            int col = (h == 0) ? C_ROJO_OSC : (h == 1) ? C_VERDE_OSC :
                      (h == 2) ? C_PURPURA : (h == 3) ? C_MARRON : C_GRIS_OSC;
            int xx = x + ox / 2 + (fila & 1) * 3;
            v_rect(xx + 1, y, 3, 3, C_PIEL_OSC);
            v_rect(xx, y + 3, 5, 4, col);
        }
    }

    /* lona del ring */
    v_rect(-20 + ox, 80 + oy, 200, 60, C_LONA);
    for (int i = 0; i < 5; i++) v_rect(-20 + ox, 82 + oy + i * 9, 200, 1, C_LONA_OSC);

    /* cuerdas y postes */
    v_rect(-20 + ox, 52 + oy, 200, 3, C_ROJO);
    v_rect(-20 + ox, 62 + oy, 200, 3, C_BLANCO);
    v_rect(-20 + ox, 72 + oy, 200, 3, C_AZUL);
    v_rect(6 + ox, 40 + oy, 4, 46, C_GRIS);
    v_rect(150 + ox, 40 + oy, 4, 46, C_GRIS);
}

#define K(c) (r_flash > 0 ? C_BLANCO : (c))

static void ojo_x(int x, int y) {
    v_rect(x, y, 1, 1, C_NEGRO);
    v_rect(x + 2, y, 1, 1, C_NEGRO);
    v_rect(x + 1, y + 1, 1, 1, C_NEGRO);
    v_rect(x, y + 2, 1, 1, C_NEGRO);
    v_rect(x + 2, y + 2, 1, 1, C_NEGRO);
}

static void dibujar_rival(int ox, int oy) {
    int cx = 80 + ox + ((r_shake > 0) ? ((r_shake & 1) ? 2 : -2) : 0);
    int by = oy + (((frame_global / 20) & 1) ? 1 : 0);
    int blink = (frame_global / 4) & 1;
    if (rs == R_KO) by += 28;

    /* piernas, zapatos y short */
    v_rect(cx - 10, by + 78, 8, 18, K(C_PIEL_OSC));
    v_rect(cx + 2, by + 78, 8, 18, K(C_PIEL_OSC));
    v_rect(cx - 11, by + 94, 10, 4, K(C_NEGRO));
    v_rect(cx + 1, by + 94, 10, 4, K(C_NEGRO));
    v_rect(cx - 14, by + 66, 28, 14, K(C_ROJO));
    v_rect(cx - 14, by + 66, 28, 2, K(C_AMARILLO));

    /* torso */
    v_rect(cx - 14, by + 40, 28, 26, K(C_PIEL));
    v_rect(cx - 1, by + 43, 2, 18, K(C_PIEL_OSC));
    v_rect(cx - 9, by + 44, 7, 3, K(C_PIEL_OSC));
    v_rect(cx + 2, by + 44, 7, 3, K(C_PIEL_OSC));

    /* brazos */
    v_rect(cx - 20, by + 38, 6, 16, K(C_PIEL));
    v_rect(cx + 14, by + 38, 6, 16, K(C_PIEL));

    /* cuello y cabeza */
    v_rect(cx - 3, by + 38, 6, 3, K(C_PIEL_OSC));
    v_rect(cx - 8, by + 20, 16, 19, K(C_PIEL));
    v_rect(cx - 9, by + 18, 18, 6, K(C_NEGRO));
    v_rect(cx - 1, by + 31, 2, 3, K(C_PIEL_OSC));

    if (rs == R_KO) {
        ojo_x(cx - 6, by + 27);
        ojo_x(cx + 3, by + 27);
    } else if (rs == R_GOLPEADO) {
        v_rect(cx - 6, by + 29, 4, 1, K(C_NEGRO));
        v_rect(cx + 2, by + 29, 4, 1, K(C_NEGRO));
    } else {
        int pupila = (rs == R_AVISO) ? C_ROJO : C_NEGRO;
        v_rect(cx - 6, by + 28, 4, 3, K(C_BLANCO));
        v_rect(cx + 2, by + 28, 4, 3, K(C_BLANCO));
        v_rect(cx - 5, by + 29, 2, 2, K(pupila));
        v_rect(cx + 3, by + 29, 2, 2, K(pupila));
    }
    if (rs == R_GOLPEADO || rs == R_KO) v_rect(cx - 3, by + 34, 6, 3, K(C_NEGRO));
    else v_rect(cx - 3, by + 35, 6, 1, K(C_ROJO_OSC));

    /* guantes */
    int ocup_l = 0, ocup_r = 0;
    if (rs == R_AVISO) {
        int col = blink ? C_AMARILLO : C_ROJO;
        if (r_lado == 0)      { guante(cx - 36, by + 46, 14, col, C_BLANCO); ocup_l = 1; }
        else if (r_lado == 1) { guante(cx + 22, by + 46, 14, col, C_BLANCO); ocup_r = 1; }
        else {
            guante(cx - 16, by + 4, 12, col, C_BLANCO);
            guante(cx + 4, by + 4, 12, col, C_BLANCO);
            ocup_l = ocup_r = 1;
        }
    } else if (rs == R_ATAQUE) {
        float p = 1.0f - (float)rt / 14.0f;
        if (r_lado == 0) {
            guante(li(cx - 36, cx - 30, p), li(by + 46, by + 58, p), li(14, 28, p), C_ROJO, C_BLANCO);
            ocup_l = 1;
        } else if (r_lado == 1) {
            guante(li(cx + 22, cx + 2, p), li(by + 46, by + 58, p), li(14, 28, p), C_ROJO, C_BLANCO);
            ocup_r = 1;
        } else {
            guante(li(cx - 16, cx - 14, p), li(by + 4, by + 36, p), li(12, 28, p), C_ROJO, C_BLANCO);
            ocup_l = 1;
        }
    }
    if (!ocup_l) guante(cx - 22, by + 26, 12, K(C_ROJO), K(C_BLANCO));
    if (!ocup_r) guante(cx + 10, by + 26, 12, K(C_ROJO), K(C_BLANCO));

    /* estrella de impacto */
    if (r_flash > 0) {
        int sx = cx, sy = by + 30;
        if (r_hit_tipo == G_GANCHO) { sx += (r_hit_mano == MANO_DERECHA) ? -6 : 6; sy = by + 28; }
        else if (r_hit_tipo == G_UPPERCUT) { sy = by + 36; }
        else { sy = by + 46; }
        v_rect(sx - 5, sy - 1, 11, 3, C_AMARILLO);
        v_rect(sx - 1, sy - 5, 3, 11, C_AMARILLO);
        v_rect(sx - 2, sy - 2, 5, 5, C_BLANCO);
    }
}

static void dibujar_guantes(void) {
    for (int m = 0; m < NUM_MANOS; m++) {
        int sx = (m == MANO_DERECHA) ? 1 : -1;
        int rx = 80 + sx * 30 - 12;
        int ry = 92;
        int tx = rx, ty = ry, ts = 24;
        float p = 0.0f;

        if (anim_t[m] > 0) {
            float t = 1.0f - (float)anim_t[m] / (float)ANIM_FR;
            p = 1.0f - fabsf(t * 2.0f - 1.0f);
        }
        int tipo = anim_tipo[m];
        if (tipo == G_GANCHO)        { tx = 80 - sx * 8 - 9; ty = 62; ts = 18; }
        else if (tipo == G_UPPERCUT) { tx = 80 + sx * 8 - 9; ty = 36; ts = 18; }
        else                         { tx = 80 + sx * 6 - 8; ty = 52; ts = 16; }

        int x = li(rx, tx, p), y = li(ry, ty, p), s = li(24, ts, p);
        int colg = manos[m].conectado ? C_AZUL : C_GRIS_OSC;

        v_rect(x + s / 4, y + s - 2, s / 2, V_LH - (y + s - 2), C_PIEL);
        guante(x, y, s, colg, C_BLANCO);
    }
}

static void dibujar_hud(void) {
    int vj = vida_j < 0 ? 0 : vida_j, vr = vida_r < 0 ? 0 : vida_r;
    char l1[96], l2[96];

    v_rect(3, 3, 64, 7, C_NEGRO);
    v_rect(4, 4, 62, 5, C_GRIS_OSC);
    v_rect(4, 4, 62 * vj / 100, 5, C_VERDE);
    v_rect(93, 3, 64, 7, C_NEGRO);
    v_rect(94, 4, 62, 5, C_GRIS_OSC);
    v_rect(94 + 62 - 62 * vr / 100, 4, 62 * vr / 100, 5, C_ROJO);
    v_texto_l(4, 11, "JUGADOR", C_BLANCO, 2);
    v_texto_l(146, 11, "RIVAL", C_BLANCO, 2);

    /* ayuda del ataque del rival */
    if (rs == R_AVISO && !fin) {
        const char *t = (r_lado == 0) ? "ESQUIVA A LA DERECHA >>" :
                        (r_lado == 1) ? "<< ESQUIVA A LA IZQUIERDA" : "AGACHATE!";
        v_texto_c(v_oy() + 44, t, ((frame_global / 4) & 1) ? C_AMARILLO : C_BLANCO, 4);
    }
    if (popup_t > 0) v_texto_c(v_oy() + 290, popup, popup_col, 6);
    if (fin == 1) v_texto_c(v_oy() + 200, "VICTORIA!", C_AMARILLO, 8);
    if (fin == 2) v_texto_c(v_oy() + 200, "DERROTA", C_ROJO, 8);

    /* franja inferior con datos */
    v_rect(0, 108, 160, 12, C_NEGRO);
    snprintf(l1, sizeof(l1), "D:%s  I:%s  ESQ:%s",
             info_golpe[MANO_DERECHA], info_golpe[MANO_IZQUIERDA],
             esq_cal_tipo >= NUM_ESQ ? info_esq : "SIN CALIBRAR");
    snprintf(l2, sizeof(l2), "GOLPES:%d ESQ:%d RECIB:%d CONTRA:%d | UMB G:%.1f E:%.2f MOV:%.2f",
             n_golpes, n_esquivas, n_recibidos, n_contra,
             (double)umbral_golpe, (double)umbral_esquiva, (double)esq_prom);
    v_texto_l(1, 109, l1, C_BLANCO, 2);
    v_texto_l(1, 114, l2, C_CELESTE, 2);
}

static void dibujar_juego(void) {
    int ox = (int)cam_x, oy = (int)cam_y;
    dibujar_fondo(ox, oy);
    dibujar_rival(ox, oy);
    dibujar_guantes();
    if (j_dano_t > 0) {
        v_rect(0, 0, 160, 3, C_ROJO);
        v_rect(0, 117, 160, 3, C_ROJO);
        v_rect(0, 0, 3, 120, C_ROJO);
        v_rect(157, 0, 3, 120, C_ROJO);
    }
    dibujar_hud();
}

static void dibujar_cal_golpes(void) {
    char t[64];
    v_clear(C_FONDO);
    v_texto_c(20, "CALIBRACION DE GOLPES", C_AMARILLO, 4);

    for (int i = 0; i < NUM_MANOS; i++) {
        Mano *m = &manos[i];
        int y = 90 + i * 130;
        snprintf(t, sizeof(t), "MANO %s - WII REMOTE %d",
                 i == MANO_DERECHA ? "DERECHA" : "IZQUIERDA", i + 1);
        v_texto_c(y, t, C_BLANCO, 4);
        if (!m->conectado) {
            v_texto_c(y + 36, "NO CONECTADO: PULSA 1 Y 2", C_ROJO, 4);
        } else if (m->cal_tipo < NUM_GOLPES) {
            int k = m->cal_tipo;
            snprintf(t, sizeof(t), "DA UN %s  (%d/%d)", NOMBRES_GOLPE[k], m->cal_rep + 1, REPS_CALIB);
            v_texto_c(y + 36, t, C_CELESTE, 4);
            v_texto_c(y + 66, AYUDA_GOLPE[k], C_GRIS, 2);
        } else {
            v_texto_c(y + 36, "LISTO!", C_VERDE, 4);
        }
    }
    v_texto_c(370, "AGARRA LOS CONTROLES COMO QUIERAS Y NO LOS CAMBIES", C_GRIS, 2);
    v_texto_c(396, "1: RECALIBRAR ESA MANO    HOME: SALIR", C_GRIS, 2);
}

static void dibujar_cal_esquiva(void) {
    char t[64];
    v_clear(C_FONDO);
    v_texto_c(20, "CALIBRACION DE ESQUIVAS", C_AMARILLO, 4);
    v_texto_c(76, "SUJETA LOS DOS CONTROLES Y MUEVE EL CUERPO RAPIDO,", C_GRIS, 2);
    v_texto_c(94, "LUEGO VUELVE AL CENTRO", C_GRIS, 2);

    if (esq_cal_tipo < NUM_ESQ) {
        snprintf(t, sizeof(t), "ESQUIVA %s (%d/%d)", NOMBRES_ESQ[esq_cal_tipo], esq_cal_rep + 1, REPS_CALIB);
        v_texto_c(140, t, C_CELESTE, 4);
        v_texto_c(172, AYUDA_ESQ[esq_cal_tipo], C_GRIS, 2);
    } else {
        v_texto_c(140, "LISTO!", C_VERDE, 4);
    }

    for (int k = 0; k < NUM_ESQ; k++) {
        snprintf(t, sizeof(t), "%s %s", k < esq_cal_tipo ? "[X]" : "[ ]", NOMBRES_ESQ[k]);
        v_texto_c(220 + k * 34, t, k < esq_cal_tipo ? C_VERDE : C_BLANCO, 4);
    }

    snprintf(t, sizeof(t), "MOVIMIENTO: %.2f   UMBRAL: %.2f", (double)esq_prom, (double)umbral_esquiva);
    v_texto_c(350, t, C_GRIS, 2);
    v_texto_c(376, "IZQ/DER EN EL D-PAD: AJUSTAR SENSIBILIDAD", C_GRIS, 2);
    v_texto_c(396, "A: SALTAR ESTO Y PROBAR SOLO GOLPES", C_GRIS, 2);
}

/* ====================== principal ====================== */

static float limitar(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }

int main(int argc, char **argv) {
    v_init();
    in_init();
    srand((unsigned)time(NULL));
    reiniciar_pelea();

    while (1) {
        in_update();

        u32 b = WPAD_ButtonsDown(0);
        if ((b | WPAD_ButtonsDown(1)) & WPAD_BUTTON_HOME) exit(0);
        if (b & WPAD_BUTTON_UP)    umbral_golpe += 0.1f;
        if (b & WPAD_BUTTON_DOWN)  umbral_golpe -= 0.1f;
        if (b & WPAD_BUTTON_RIGHT) umbral_esquiva += 0.05f;
        if (b & WPAD_BUTTON_LEFT)  umbral_esquiva -= 0.05f;
        umbral_golpe = limitar(umbral_golpe, 0.6f, 2.8f);
        umbral_esquiva = limitar(umbral_esquiva, 0.10f, 1.00f);

        frame_global++;
        v_begin();

        switch (fase) {
        case FASE_CAL_GOLPES:
            esq_modo_cal = 0;
            if (in_golpes_calibrados()) { in_reiniciar_esquiva(); fase = FASE_CAL_ESQUIVA; }
            dibujar_cal_golpes();
            break;

        case FASE_CAL_ESQUIVA:
            esq_modo_cal = 1;
            if (!in_golpes_calibrados()) { fase = FASE_CAL_GOLPES; esq_modo_cal = 0; }
            else if (esq_cal_tipo >= NUM_ESQ || (b & WPAD_BUTTON_A)) {
                esq_modo_cal = 0;
                fase = FASE_JUEGO;
                reiniciar_pelea();
            }
            dibujar_cal_esquiva();
            break;

        case FASE_JUEGO:
            esq_modo_cal = 0;
            if (!in_golpes_calibrados()) { fase = FASE_CAL_GOLPES; }
            else if (b & WPAD_BUTTON_2) { in_reiniciar_esquiva(); fase = FASE_CAL_ESQUIVA; }
            else { actualizar_juego(); }
            dibujar_juego();
            break;
        }

        v_end();
    }
    return 0;
}
