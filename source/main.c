/*
 * BOXEO WII - Etapa 1: prueba de golpes (version con calibracion)
 *
 * Wii Remote 1 (canal 0) = MANO DERECHA
 * Wii Remote 2 (canal 1) = MANO IZQUIERDA
 *
 * El control se puede sostener COMO QUIERAS. Al empezar, cada mano
 * pide 2 golpes de cada tipo (recto, gancho, uppercut) para aprender
 * hacia donde se mueve el control en cada uno. Despues clasifica
 * comparando la direccion de cada golpe con lo aprendido.
 *
 * Importante: una vez calibrado, mantene el mismo agarre.
 *
 * Botones:
 *   1 (de cada control): recalibrar esa mano
 *   D-pad Arriba/Abajo (control 1): menos / mas sensibilidad
 *   A (control 1): reiniciar contadores
 *   HOME (control 1): salir
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <gccore.h>
#include <wiiuse/wpad.h>

#define MANO_DERECHA    0
#define MANO_IZQUIERDA  1
#define NUM_MANOS       2

#define UMBRAL_INICIAL   1.4f
#define UMBRAL_MIN       0.6f
#define UMBRAL_MAX       2.8f
#define FRAMES_MAX_GOLPE 15
#define FRAMES_ESPERA    18
#define FRAMES_VIBRACION 6

#define NUM_TIPOS   3
#define REPS_CALIB  2
#define COS_MINIMO  0.25f   /* parecido minimo para aceptar una clasificacion */

typedef enum { REPOSO, GOLPEANDO, ENFRIANDO } Estado;

static const char *NOMBRES_TIPO[NUM_TIPOS] = { "RECTO", "GANCHO", "UPPERCUT" };
static const char *AYUDA_TIPO[NUM_TIPOS] = {
    "golpe al frente",
    "golpe de lado, en arco",
    "golpe de abajo hacia arriba"
};

typedef struct {
    const char *nombre;
    int canal;
    int conectado;
    int inicializado;

    float grx, gry, grz;     /* gravedad estimada */

    Estado estado;
    int frames;
    int espera;
    float pico;
    float sx, sy, sz;        /* aceleracion acumulada del golpe */

    /* calibracion */
    int calib_tipo;          /* 0..2 = calibrando, NUM_TIPOS = lista */
    int calib_rep;
    float acc[NUM_TIPOS][3]; /* suma de direcciones durante la calibracion */
    float ref[NUM_TIPOS][3]; /* direccion de referencia de cada golpe */

    /* ultimo golpe */
    int total;
    char tipo[12];
    char fuerza[8];
    float pico_ultimo;

    int vibracion;
} Mano;

static void *xfb = NULL;
static GXRModeObj *rmode = NULL;

static void iniciar_video(void) {
    VIDEO_Init();
    rmode = VIDEO_GetPreferredMode(NULL);
    xfb = MEM_K0_TO_K1(SYS_AllocateFramebuffer(rmode));
    console_init(xfb, 20, 20, rmode->fbWidth, rmode->xfbHeight,
                 rmode->fbWidth * VI_DISPLAY_PIX_SZ);
    VIDEO_Configure(rmode);
    VIDEO_SetNextFramebuffer(xfb);
    VIDEO_SetBlack(FALSE);
    VIDEO_Flush();
    VIDEO_WaitVSync();
    if (rmode->viTVMode & VI_NON_INTERLACE) VIDEO_WaitVSync();
}

static void reiniciar_calibracion(Mano *m) {
    m->calib_tipo = 0;
    m->calib_rep = 0;
    memset(m->acc, 0, sizeof(m->acc));
    memset(m->ref, 0, sizeof(m->ref));
    m->total = 0;
    snprintf(m->tipo, sizeof(m->tipo), "-");
    snprintf(m->fuerza, sizeof(m->fuerza), "-");
    m->pico_ultimo = 0;
}

static void fin_de_golpe(Mano *m) {
    float n = sqrtf(m->sx * m->sx + m->sy * m->sy + m->sz * m->sz);
    if (n < 0.01f) return;
    float d[3] = { m->sx / n, m->sy / n, m->sz / n };

    m->vibracion = FRAMES_VIBRACION;

    /* --- modo calibracion --- */
    if (m->calib_tipo < NUM_TIPOS) {
        int t = m->calib_tipo;
        for (int k = 0; k < 3; k++) m->acc[t][k] += d[k];
        m->calib_rep++;
        if (m->calib_rep >= REPS_CALIB) {
            float a = sqrtf(m->acc[t][0] * m->acc[t][0] +
                            m->acc[t][1] * m->acc[t][1] +
                            m->acc[t][2] * m->acc[t][2]);
            if (a < 0.01f) a = 1.0f;
            for (int k = 0; k < 3; k++) m->ref[t][k] = m->acc[t][k] / a;
            m->calib_tipo++;
            m->calib_rep = 0;
        }
        return;
    }

    /* --- modo normal: elegir el tipo mas parecido --- */
    int mejor = 0;
    float mejor_cos = -2.0f;
    for (int t = 0; t < NUM_TIPOS; t++) {
        float c = d[0] * m->ref[t][0] + d[1] * m->ref[t][1] + d[2] * m->ref[t][2];
        if (c > mejor_cos) { mejor_cos = c; mejor = t; }
    }
    if (mejor_cos >= COS_MINIMO)
        snprintf(m->tipo, sizeof(m->tipo), "%s", NOMBRES_TIPO[mejor]);
    else
        snprintf(m->tipo, sizeof(m->tipo), "GOLPE?");

    const char *f;
    if (m->pico < 2.0f)      f = "LEVE";
    else if (m->pico < 2.8f) f = "MEDIO";
    else                     f = "FUERTE";
    snprintf(m->fuerza, sizeof(m->fuerza), "%s", f);

    m->pico_ultimo = m->pico;
    m->total++;
}

static void actualizar_mano(Mano *m, float umbral) {
    u32 tipo_ctrl;
    m->conectado = (WPAD_Probe(m->canal, &tipo_ctrl) == WPAD_ERR_NONE);
    if (!m->conectado) {
        m->inicializado = 0;
        m->estado = REPOSO;
        return;
    }

    if (WPAD_ButtonsDown(m->canal) & WPAD_BUTTON_1) reiniciar_calibracion(m);

    gforce_t g;
    WPAD_GForce(m->canal, &g);

    if (!m->inicializado) {
        m->grx = g.x; m->gry = g.y; m->grz = g.z;
        m->inicializado = 1;
    }

    if (m->estado == REPOSO) {
        m->grx += (g.x - m->grx) * 0.10f;
        m->gry += (g.y - m->gry) * 0.10f;
        m->grz += (g.z - m->grz) * 0.10f;
    }

    float lx = g.x - m->grx;
    float ly = g.y - m->gry;
    float lz = g.z - m->grz;
    float mag = sqrtf(lx * lx + ly * ly + lz * lz);

    switch (m->estado) {
    case REPOSO:
        if (mag > umbral) {
            m->estado = GOLPEANDO;
            m->frames = 0;
            m->pico = mag;
            m->sx = lx; m->sy = ly; m->sz = lz;
        }
        break;

    case GOLPEANDO:
        m->frames++;
        m->sx += lx; m->sy += ly; m->sz += lz;
        if (mag > m->pico) m->pico = mag;
        if (mag < umbral * 0.4f || m->frames >= FRAMES_MAX_GOLPE) {
            fin_de_golpe(m);
            m->estado = ENFRIANDO;
            m->espera = FRAMES_ESPERA;
        }
        break;

    case ENFRIANDO:
        if (--m->espera <= 0) m->estado = REPOSO;
        break;
    }

    WPAD_Rumble(m->canal, m->vibracion > 0 ? 1 : 0);
    if (m->vibracion > 0) m->vibracion--;
}

static void barra(char *dst, int ancho, float valor, float maximo) {
    int n = (int)((valor / maximo) * ancho);
    if (n < 0) n = 0;
    if (n > ancho) n = ancho;
    for (int i = 0; i < ancho; i++) dst[i] = (i < n) ? '#' : '.';
    dst[ancho] = '\0';
}

int main(int argc, char **argv) {
    iniciar_video();
    WPAD_Init();
    WPAD_SetDataFormat(WPAD_CHAN_ALL, WPAD_FMT_BTNS_ACC_IR);

    Mano manos[NUM_MANOS];
    memset(manos, 0, sizeof(manos));
    manos[MANO_DERECHA].nombre   = "DERECHA   (Wii Remote 1)";
    manos[MANO_DERECHA].canal    = 0;
    manos[MANO_IZQUIERDA].nombre = "IZQUIERDA (Wii Remote 2)";
    manos[MANO_IZQUIERDA].canal  = 1;
    for (int i = 0; i < NUM_MANOS; i++) reiniciar_calibracion(&manos[i]);

    float umbral = UMBRAL_INICIAL;

    printf("\x1b[2J");

    while (1) {
        WPAD_ScanPads();

        u32 botones = WPAD_ButtonsDown(0);
        if (botones & WPAD_BUTTON_HOME) exit(0);
        if (botones & WPAD_BUTTON_UP)   umbral += 0.1f;
        if (botones & WPAD_BUTTON_DOWN) umbral -= 0.1f;
        if (umbral < UMBRAL_MIN) umbral = UMBRAL_MIN;
        if (umbral > UMBRAL_MAX) umbral = UMBRAL_MAX;
        if (botones & WPAD_BUTTON_A) {
            for (int i = 0; i < NUM_MANOS; i++) manos[i].total = 0;
        }

        for (int i = 0; i < NUM_MANOS; i++) actualizar_mano(&manos[i], umbral);

        printf("\x1b[2;0H");
        printf("BOXEO WII - PRUEBA DE GOLPES                                  \n");
        printf("Umbral: %.1f g [Arriba=menos sensible, Abajo=mas]              \n", umbral);
        printf("1 = recalibrar esa mano | A = reiniciar cuenta | HOME = salir \n\n");

        for (int i = 0; i < NUM_MANOS; i++) {
            Mano *m = &manos[i];
            printf("MANO %-26s\n", m->nombre);

            if (!m->conectado) {
                printf("  (control no conectado)                                \n");
                printf("                                                        \n");
                printf("                                                        \n");
                printf("                                                        \n\n");
                continue;
            }

            if (m->calib_tipo < NUM_TIPOS) {
                int t = m->calib_tipo;
                printf("  CALIBRANDO: da un %s (%s)         \n", NOMBRES_TIPO[t], AYUDA_TIPO[t]);
                printf("  Progreso: golpe %d de %d  | tipo %d de %d             \n",
                       m->calib_rep + 1, REPS_CALIB, t + 1, NUM_TIPOS);
                printf("  Agarra el control como quieras y no lo cambies.      \n");
                printf("                                                        \n\n");
            } else {
                char b[21];
                barra(b, 20, m->pico_ultimo, 3.4f);
                printf("  Ultimo golpe : %-9s %-7s                 \n", m->tipo, m->fuerza);
                printf("  Potencia     : [%s] %.2f g      \n", b, m->pico_ultimo);
                printf("  Total golpes : %d                           \n", m->total);
                printf("                                                        \n\n");
            }
        }

        VIDEO_WaitVSync();
    }
    return 0;
}
