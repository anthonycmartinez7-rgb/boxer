#ifndef INPUT_H
#define INPUT_H

#define NUM_MANOS       2
#define MANO_DERECHA    0   /* Wii Remote 1 */
#define MANO_IZQUIERDA  1   /* Wii Remote 2 */

#define NUM_GOLPES  3
#define G_RECTO     0
#define G_GANCHO    1
#define G_UPPERCUT  2

#define NUM_ESQ     3
#define E_IZQ       0
#define E_DER       1
#define E_AGACHAR   2

#define REPS_CALIB  2

enum { ST_REPOSO, ST_GOLPEANDO, ST_ENFRIANDO };

typedef struct {
    int canal;
    int conectado;
    int inicializado;

    float gr[3];     /* gravedad (filtro rapido, para golpes) */
    float gr2[3];    /* gravedad (filtro lento, para esquivas) */
    float lin[3];    float mag;
    float lin2[3];   float mag2;

    int estado;
    int frames, espera;
    float pico;
    float suma[3];

    /* calibracion de golpes */
    int cal_tipo, cal_rep;
    float acc[NUM_GOLPES][3];
    float ref[NUM_GOLPES][3];

    /* calibracion de esquivas (una referencia por control) */
    float esq_suma[3];
    float esq_acc[NUM_ESQ][3];
    float esq_ref[NUM_ESQ][3];

    /* evento de golpe de este frame */
    int golpe_nuevo;
    int golpe_tipo;      /* G_* o -1 si no se reconocio */
    float golpe_fuerza;

    int total;
    int vibracion;
} Mano;

extern Mano manos[NUM_MANOS];
extern float umbral_golpe;
extern float umbral_esquiva;
extern int   esq_cal_tipo, esq_cal_rep;
extern int   esq_modo_cal;       /* 1 = las esquivas detectadas sirven para calibrar */
extern int   esquiva_nueva;      /* E_* detectada este frame, o -1 */
extern float esq_prom;           /* movimiento medio actual (para depurar) */
extern float esq_ultimo_score;

extern const char *NOMBRES_GOLPE[NUM_GOLPES];
extern const char *AYUDA_GOLPE[NUM_GOLPES];
extern const char *NOMBRES_ESQ[NUM_ESQ];
extern const char *AYUDA_ESQ[NUM_ESQ];

void in_init(void);
void in_update(void);
int  in_golpes_calibrados(void);
void in_reiniciar_esquiva(void);
void in_vibrar(int mano, int frames);

#endif
