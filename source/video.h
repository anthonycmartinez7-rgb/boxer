#ifndef VIDEO_H
#define VIDEO_H

/* Pantalla logica de 160x120 "pixeles gordos" (cada uno = 4x4 pixeles reales) */
#define V_LW 160
#define V_LH 120

enum {
    C_NEGRO, C_BLANCO, C_ROJO, C_ROJO_OSC, C_AZUL, C_AZUL_OSC, C_CELESTE,
    C_PIEL, C_PIEL_OSC, C_AMARILLO, C_VERDE, C_VERDE_OSC, C_GRIS, C_GRIS_OSC,
    C_NARANJA, C_FONDO, C_LONA, C_LONA_OSC, C_MARRON, C_PURPURA, C_TOTAL
};

void v_init(void);
void v_begin(void);
void v_end(void);
int  v_oy(void);                       /* desplazamiento vertical en pixeles reales */
void v_clear(int c);
void v_rect(int x, int y, int w, int h, int c);                 /* coordenadas logicas */
void v_texto(int x, int y, const char *s, int c, int esc);      /* pixeles reales */
void v_texto_c(int y, const char *s, int c, int esc);           /* centrado, y real */
void v_texto_l(int x, int y, const char *s, int c, int esc);    /* coordenadas logicas */

#endif
