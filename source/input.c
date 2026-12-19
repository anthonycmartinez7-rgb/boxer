#include <math.h>
#include <string.h>
#include <gccore.h>
#include <wiiuse/wpad.h>
#include "input.h"

#define FRAMES_MAX_GOLPE 15
#define FRAMES_ESPERA    18
#define FRAMES_VIBRACION 6
#define COS_MINIMO       0.25f
#define ESQ_COS_MINIMO   0.30f
#define ESQ_FRAMES_MAX   20
#define ESQ_ESPERA       40

Mano manos[NUM_MANOS];
float umbral_golpe = 1.4f;
float umbral_esquiva = 0.30f;
int esq_cal_tipo = 0, esq_cal_rep = 0, esq_modo_cal = 0, esquiva_nueva = -1;
float esq_prom = 0.0f, esq_ultimo_score = 0.0f;

const char *NOMBRES_GOLPE[NUM_GOLPES] = { "RECTO", "GANCHO", "UPPERCUT" };
const char *AYUDA_GOLPE[NUM_GOLPES] = {
    "GOLPE AL FRENTE", "GOLPE DE LADO EN ARCO", "GOLPE DE ABAJO HACIA ARRIBA"
};
const char *NOMBRES_ESQ[NUM_ESQ] = { "A LA IZQUIERDA", "A LA DERECHA", "AGACHARSE" };
const char *AYUDA_ESQ[NUM_ESQ] = {
    "MUEVE EL CUERPO A TU IZQUIERDA", "MUEVE EL CUERPO A TU DERECHA", "AGACHATE RAPIDO"
};

static int esq_estado = 0, esq_frames = 0, esq_espera = 0;

static float vnorm(const float *v) { return sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); }
static float vdot(const float *a, const float *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

static void reiniciar_cal_golpes(Mano *m) {
    m->cal_tipo = 0;
    m->cal_rep = 0;
    memset(m->acc, 0, sizeof(m->acc));
    memset(m->ref, 0, sizeof(m->ref));
    m->total = 0;
    m->golpe_tipo = -1;
}

void in_reiniciar_esquiva(void) {
    esq_cal_tipo = 0;
    esq_cal_rep = 0;
    for (int i = 0; i < NUM_MANOS; i++) {
        memset(manos[i].esq_acc, 0, sizeof(manos[i].esq_acc));
        memset(manos[i].esq_ref, 0, sizeof(manos[i].esq_ref));
    }
    esq_estado = 2;
    esq_espera = 30;
}

void in_init(void) {
    WPAD_Init();
    WPAD_SetDataFormat(WPAD_CHAN_ALL, WPAD_FMT_BTNS_ACC_IR);
    memset(manos, 0, sizeof(manos));
    for (int i = 0; i < NUM_MANOS; i++) {
        manos[i].canal = i;       /* canal 0 = derecha, canal 1 = izquierda */
        reiniciar_cal_golpes(&manos[i]);
    }
    in_reiniciar_esquiva();
}

void in_vibrar(int mano, int frames) {
    if (mano < 0 || mano >= NUM_MANOS) return;
    if (manos[mano].vibracion < frames) manos[mano].vibracion = frames;
}

int in_golpes_calibrados(void) {
    int conectados = 0;
    for (int i = 0; i < NUM_MANOS; i++) {
        if (!manos[i].conectado) continue;
        conectados++;
        if (manos[i].cal_tipo < NUM_GOLPES) return 0;
    }
    return conectados > 0;
}

/* ---------------- golpes ---------------- */
static void fin_de_golpe(Mano *m) {
    float n = vnorm(m->suma);
    if (n < 0.01f) return;
    float d[3] = { m->suma[0] / n, m->suma[1] / n, m->suma[2] / n };

    m->vibracion = FRAMES_VIBRACION;

    if (m->cal_tipo < NUM_GOLPES) {
        int t = m->cal_tipo;
        for (int k = 0; k < 3; k++) m->acc[t][k] += d[k];
        m->cal_rep++;
        if (m->cal_rep >= REPS_CALIB) {
            float a = vnorm(m->acc[t]);
            if (a < 0.01f) a = 1.0f;
            for (int k = 0; k < 3; k++) m->ref[t][k] = m->acc[t][k] / a;
            m->cal_tipo++;
            m->cal_rep = 0;
        }
        return;
    }

    int mejor = 0;
    float mejor_cos = -2.0f;
    for (int t = 0; t < NUM_GOLPES; t++) {
        float c = vdot(d, m->ref[t]);
        if (c > mejor_cos) { mejor_cos = c; mejor = t; }
    }
    m->golpe_nuevo = 1;
    m->golpe_tipo = (mejor_cos >= COS_MINIMO) ? mejor : -1;
    m->golpe_fuerza = m->pico;
    m->total++;
}

static void leer_mano(Mano *m) {
    u32 tipo_ctrl;
    m->golpe_nuevo = 0;
    m->conectado = (WPAD_Probe(m->canal, &tipo_ctrl) == WPAD_ERR_NONE);
    if (!m->conectado) {
        m->inicializado = 0;
        m->estado = ST_REPOSO;
        m->mag = m->mag2 = 0.0f;
        return;
    }

    if (WPAD_ButtonsDown(m->canal) & WPAD_BUTTON_1) reiniciar_cal_golpes(m);

    gforce_t g;
    WPAD_GForce(m->canal, &g);
    float gv[3] = { g.x, g.y, g.z };

    if (!m->inicializado) {
        for (int k = 0; k < 3; k++) { m->gr[k] = gv[k]; m->gr2[k] = gv[k]; }
        m->inicializado = 1;
    }

    if (m->estado == ST_REPOSO) {
        for (int k = 0; k < 3; k++) m->gr[k] += (gv[k] - m->gr[k]) * 0.10f;
        if (esq_estado != 1)
            for (int k = 0; k < 3; k++) m->gr2[k] += (gv[k] - m->gr2[k]) * 0.04f;
    }

    for (int k = 0; k < 3; k++) {
        m->lin[k]  = gv[k] - m->gr[k];
        m->lin2[k] = gv[k] - m->gr2[k];
    }
    m->mag  = vnorm(m->lin);
    m->mag2 = vnorm(m->lin2);

    switch (m->estado) {
    case ST_REPOSO:
        if (m->mag > umbral_golpe) {
            m->estado = ST_GOLPEANDO;
            m->frames = 0;
            m->pico = m->mag;
            for (int k = 0; k < 3; k++) m->suma[k] = m->lin[k];
        }
        break;
    case ST_GOLPEANDO:
        m->frames++;
        for (int k = 0; k < 3; k++) m->suma[k] += m->lin[k];
        if (m->mag > m->pico) m->pico = m->mag;
        if (m->mag < umbral_golpe * 0.4f || m->frames >= FRAMES_MAX_GOLPE) {
            fin_de_golpe(m);
            m->estado = ST_ENFRIANDO;
            m->espera = FRAMES_ESPERA;
        }
        break;
    case ST_ENFRIANDO:
        if (--m->espera <= 0) m->estado = ST_REPOSO;
        break;
    }

    WPAD_Rumble(m->canal, m->vibracion > 0 ? 1 : 0);
    if (m->vibracion > 0) m->vibracion--;
}

/* ---------------- esquivas ---------------- */
static void clasificar_esquiva(void) {
    float d[NUM_MANOS][3];
    int usada[NUM_MANOS];
    int cnt = 0;

    for (int i = 0; i < NUM_MANOS; i++) {
        usada[i] = 0;
        if (!manos[i].conectado) continue;
        float n = vnorm(manos[i].esq_suma);
        if (n < 0.01f) continue;
        for (int k = 0; k < 3; k++) d[i][k] = manos[i].esq_suma[k] / n;
        usada[i] = 1;
        cnt++;
    }
    if (cnt == 0) return;

    if (esq_cal_tipo < NUM_ESQ) {
        if (!esq_modo_cal) return;
        int t = esq_cal_tipo;
        for (int i = 0; i < NUM_MANOS; i++) {
            if (!usada[i]) continue;
            for (int k = 0; k < 3; k++) manos[i].esq_acc[t][k] += d[i][k];
        }
        esq_cal_rep++;
        if (esq_cal_rep >= REPS_CALIB) {
            for (int i = 0; i < NUM_MANOS; i++) {
                float a = vnorm(manos[i].esq_acc[t]);
                if (a < 0.01f) a = 1.0f;
                for (int k = 0; k < 3; k++) manos[i].esq_ref[t][k] = manos[i].esq_acc[t][k] / a;
            }
            esq_cal_tipo++;
            esq_cal_rep = 0;
        }
        in_vibrar(0, 5);
        in_vibrar(1, 5);
        return;
    }

    float mejor = -2.0f;
    int idx = -1;
    for (int t = 0; t < NUM_ESQ; t++) {
        float s = 0.0f;
        for (int i = 0; i < NUM_MANOS; i++)
            if (usada[i]) s += vdot(d[i], manos[i].esq_ref[t]);
        s /= (float)cnt;
        if (s > mejor) { mejor = s; idx = t; }
    }
    esq_ultimo_score = mejor;
    if (mejor >= ESQ_COS_MINIMO) esquiva_nueva = idx;
}

static void detectar_esquiva(void) {
    int n = 0, usable = 1;
    float suma = 0.0f, minimo = 99.0f;

    esquiva_nueva = -1;
    for (int i = 0; i < NUM_MANOS; i++) {
        Mano *m = &manos[i];
        if (!m->conectado || !m->inicializado) continue;
        n++;
        suma += m->mag2;
        if (m->mag2 < minimo) minimo = m->mag2;
        if (m->estado != ST_REPOSO) usable = 0;
    }
    if (n == 0) { esq_estado = 0; esq_prom = 0.0f; return; }
    float prom = suma / (float)n;
    esq_prom = prom;

    switch (esq_estado) {
    case 0:
        if (usable && prom > umbral_esquiva && minimo > umbral_esquiva * 0.4f) {
            esq_estado = 1;
            esq_frames = 0;
            for (int i = 0; i < NUM_MANOS; i++)
                for (int k = 0; k < 3; k++)
                    manos[i].esq_suma[k] = manos[i].conectado ? manos[i].lin2[k] : 0.0f;
        }
        break;
    case 1:
        esq_frames++;
        if (!usable) { esq_estado = 2; esq_espera = 20; break; }
        for (int i = 0; i < NUM_MANOS; i++)
            if (manos[i].conectado)
                for (int k = 0; k < 3; k++) manos[i].esq_suma[k] += manos[i].lin2[k];
        if (prom < umbral_esquiva * 0.5f || esq_frames >= ESQ_FRAMES_MAX) {
            clasificar_esquiva();
            esq_estado = 2;
            esq_espera = ESQ_ESPERA;
        }
        break;
    case 2:
        if (--esq_espera <= 0) esq_estado = 0;
        break;
    }
}

void in_update(void) {
    WPAD_ScanPads();
    for (int i = 0; i < NUM_MANOS; i++) leer_mano(&manos[i]);
    detectar_esquiva();
}
