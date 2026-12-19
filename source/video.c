#include <string.h>
#include <gccore.h>
#include "video.h"

static u32 *fb[2];
static u32 *back;
static int cur = 0;
static GXRModeObj *rmode;
static int W, H, stride, OX, OY;
static u32 paleta[C_TOTAL];

static const unsigned char rgb[C_TOTAL][3] = {
    {0, 0, 0},        /* NEGRO */
    {255, 255, 255},  /* BLANCO */
    {220, 40, 40},    /* ROJO */
    {140, 20, 30},    /* ROJO_OSC */
    {50, 90, 230},    /* AZUL */
    {20, 25, 70},     /* AZUL_OSC */
    {120, 190, 255},  /* CELESTE */
    {240, 190, 150},  /* PIEL */
    {200, 140, 100},  /* PIEL_OSC */
    {250, 220, 60},   /* AMARILLO */
    {60, 200, 90},    /* VERDE */
    {30, 110, 50},    /* VERDE_OSC */
    {150, 150, 160},  /* GRIS */
    {70, 70, 85},     /* GRIS_OSC */
    {245, 140, 40},   /* NARANJA */
    {12, 14, 40},     /* FONDO */
    {90, 110, 170},   /* LONA */
    {60, 75, 130},    /* LONA_OSC */
    {110, 70, 40},    /* MARRON */
    {130, 60, 160}    /* PURPURA */
};

static int clamp255(int v) { return v < 0 ? 0 : (v > 255 ? 255 : v); }

/* RGB -> palabra YUY2 (dos pixeles iguales) */
static u32 a_yuy2(int r, int g, int b) {
    int y  = clamp255(16  + (2568 * r + 5041 * g +  979 * b) / 10000);
    int cb = clamp255(128 + (-1482 * r - 2910 * g + 4392 * b) / 10000);
    int cr = clamp255(128 + (4392 * r - 3678 * g -  714 * b) / 10000);
    return ((u32)y << 24) | ((u32)cb << 16) | ((u32)y << 8) | (u32)cr;
}

static void fill_px(int x, int y, int w, int h, u32 c) {
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > W) w = W - x;
    if (y + h > H) h = H - y;
    if (w <= 0 || h <= 0) return;
    if (x & 1) { x--; w++; }
    if (w & 1) w++;
    u32 *fila = back + y * stride + x / 2;
    int n = w / 2;
    for (int j = 0; j < h; j++) {
        for (int i = 0; i < n; i++) fila[i] = c;
        fila += stride;
    }
}

void v_init(void) {
    VIDEO_Init();
    rmode = VIDEO_GetPreferredMode(NULL);
    W = rmode->fbWidth;
    H = rmode->xfbHeight;
    stride = W / 2;
    OX = ((W - 640) / 2) & ~1;
    OY = (H - 480) / 2;

    for (int i = 0; i < C_TOTAL; i++)
        paleta[i] = a_yuy2(rgb[i][0], rgb[i][1], rgb[i][2]);

    fb[0] = (u32 *)SYS_AllocateFramebuffer(rmode);
    fb[1] = (u32 *)SYS_AllocateFramebuffer(rmode);

    u32 bytes = VIDEO_GetFrameBufferSize(rmode);
    for (int j = 0; j < 2; j++) {
        for (u32 k = 0; k < bytes / 4; k++) fb[j][k] = paleta[C_NEGRO];
        DCFlushRange(fb[j], bytes);
    }

    VIDEO_Configure(rmode);
    VIDEO_SetNextFramebuffer(fb[0]);
    VIDEO_SetBlack(FALSE);
    VIDEO_Flush();
    VIDEO_WaitVSync();
    if (rmode->viTVMode & VI_NON_INTERLACE) VIDEO_WaitVSync();

    cur = 0;
    back = fb[1];
}

void v_begin(void) {
    back = fb[cur ^ 1];
}

void v_end(void) {
    DCFlushRange(back, VIDEO_GetFrameBufferSize(rmode));
    VIDEO_SetNextFramebuffer(back);
    VIDEO_Flush();
    VIDEO_WaitVSync();
    cur ^= 1;
}

int v_oy(void) { return OY; }

void v_clear(int c) {
    fill_px(0, 0, W, H, paleta[c]);
}

void v_rect(int x, int y, int w, int h, int c) {
    fill_px(OX + x * 4, OY + y * 4, w * 4, h * 4, paleta[c]);
}

/* ---------- Texto: fuente 3x5 ---------- */
typedef struct { char c; unsigned char f[5]; } Glifo;

static const Glifo glifos[] = {
    {'A', {0b010,0b101,0b111,0b101,0b101}},
    {'B', {0b110,0b101,0b110,0b101,0b110}},
    {'C', {0b011,0b100,0b100,0b100,0b011}},
    {'D', {0b110,0b101,0b101,0b101,0b110}},
    {'E', {0b111,0b100,0b110,0b100,0b111}},
    {'F', {0b111,0b100,0b110,0b100,0b100}},
    {'G', {0b011,0b100,0b101,0b101,0b011}},
    {'H', {0b101,0b101,0b111,0b101,0b101}},
    {'I', {0b111,0b010,0b010,0b010,0b111}},
    {'J', {0b001,0b001,0b001,0b101,0b010}},
    {'K', {0b101,0b101,0b110,0b101,0b101}},
    {'L', {0b100,0b100,0b100,0b100,0b111}},
    {'M', {0b101,0b111,0b111,0b101,0b101}},
    {'N', {0b110,0b101,0b101,0b101,0b101}},
    {'O', {0b010,0b101,0b101,0b101,0b010}},
    {'P', {0b110,0b101,0b110,0b100,0b100}},
    {'Q', {0b010,0b101,0b101,0b111,0b011}},
    {'R', {0b110,0b101,0b110,0b101,0b101}},
    {'S', {0b011,0b100,0b010,0b001,0b110}},
    {'T', {0b111,0b010,0b010,0b010,0b010}},
    {'U', {0b101,0b101,0b101,0b101,0b111}},
    {'V', {0b101,0b101,0b101,0b101,0b010}},
    {'W', {0b101,0b101,0b111,0b111,0b101}},
    {'X', {0b101,0b101,0b010,0b101,0b101}},
    {'Y', {0b101,0b101,0b010,0b010,0b010}},
    {'Z', {0b111,0b001,0b010,0b100,0b111}},
    {'0', {0b111,0b101,0b101,0b101,0b111}},
    {'1', {0b010,0b110,0b010,0b010,0b111}},
    {'2', {0b110,0b001,0b010,0b100,0b111}},
    {'3', {0b110,0b001,0b010,0b001,0b110}},
    {'4', {0b101,0b101,0b111,0b001,0b001}},
    {'5', {0b111,0b100,0b110,0b001,0b110}},
    {'6', {0b011,0b100,0b111,0b101,0b111}},
    {'7', {0b111,0b001,0b010,0b010,0b010}},
    {'8', {0b111,0b101,0b111,0b101,0b111}},
    {'9', {0b111,0b101,0b111,0b001,0b110}},
    {'!', {0b010,0b010,0b010,0b000,0b010}},
    {'.', {0b000,0b000,0b000,0b000,0b010}},
    {':', {0b000,0b010,0b000,0b010,0b000}},
    {'-', {0b000,0b000,0b111,0b000,0b000}},
    {'/', {0b001,0b001,0b010,0b100,0b100}},
    {'?', {0b110,0b001,0b010,0b000,0b010}},
    {',', {0b000,0b000,0b000,0b010,0b100}},
    {'+', {0b000,0b010,0b111,0b010,0b000}},
    {'%', {0b101,0b001,0b010,0b100,0b101}},
    {'(', {0b001,0b010,0b010,0b010,0b001}},
    {')', {0b100,0b010,0b010,0b010,0b100}},
    {'[', {0b011,0b010,0b010,0b010,0b011}},
    {']', {0b110,0b010,0b010,0b010,0b110}},
    {'=', {0b000,0b111,0b000,0b111,0b000}},
    {'<', {0b001,0b010,0b100,0b010,0b001}},
    {'>', {0b100,0b010,0b001,0b010,0b100}},
    {'|', {0b010,0b010,0b010,0b010,0b010}}
};
#define NUM_GLIFOS ((int)(sizeof(glifos) / sizeof(glifos[0])))

static void dibujar_glifo(int x, int y, char ch, u32 c, int esc) {
    if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 32);
    for (int i = 0; i < NUM_GLIFOS; i++) {
        if (glifos[i].c != ch) continue;
        for (int r = 0; r < 5; r++)
            for (int col = 0; col < 3; col++)
                if (glifos[i].f[r] & (4 >> col))
                    fill_px(x + col * esc, y + r * esc, esc, esc, c);
        return;
    }
}

void v_texto(int x, int y, const char *s, int c, int esc) {
    int x0 = x;
    /* sombra negra para que se lea sobre cualquier fondo */
    for (; *s; s++) {
        dibujar_glifo(x + esc, y + esc, *s, paleta[C_NEGRO], esc);
        dibujar_glifo(x, y, *s, paleta[c], esc);
        x += 4 * esc;
    }
    (void)x0;
}

void v_texto_c(int y, const char *s, int c, int esc) {
    int w = (int)strlen(s) * 4 * esc;
    int x = ((W - w) / 2) & ~1;
    v_texto(x, y, s, c, esc);
}

void v_texto_l(int x, int y, const char *s, int c, int esc) {
    v_texto(OX + x * 4, OY + y * 4, s, c, esc);
}
