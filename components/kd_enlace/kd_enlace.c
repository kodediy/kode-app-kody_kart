/* SPDX-License-Identifier: GPL-3.0-or-later */
/**
 * @file kd_enlace.c
 * @brief kd_enlace: source of kody_kart.
 */
/*
 * kd_enlace: nucleo. Portado de duo_pong/kode_link (SoftAP + UDP, reloj por Cristian, 1,5 ms de ida y vuelta medidos
 * en dos placas) con estos cambios de contrato: hasta 6 Dots en estrella, canal seguro EN ORDEN (ventana con
 * reordenacion, un enlace por par), todos los tipos son del juego (lo del enlace va en una bandera de la cabecera) y
 * los callbacks se entregan en el hilo de la UI, no en la tarea de red.
 *
 * Topologia: el anfitrion es el jugador 0 y lleva un enlace (L[j]) por invitado j=1..5; un invitado lleva uno solo,
 * L[0], hacia el anfitrion. Lo que va de invitado a invitado lo reenvia el anfitrion. La lista de presentes viaja en
 * cada PONG y en el WELCOME (mascara de un bit por Dot + bit 7 = sala cerrada), asi que un aviso perdido se corrige solo.
 *
 * Tareas: orquestador (radio, la unica que habla RPC con el C5), rx (recvfrom) y mant (reintentos, relojes, vida).
 */
#include "kd_enlace.h"

#include <errno.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_log.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#ifndef KD_ENLACE_SIN_LVGL
#include "lvgl.h"
#endif

#include "kd_enlace_int.h"

static const char *TAG = "kd_enlace";

#define MAGIA        'K'
#define VERSION      3
#define F_SEGURO     0x01
#define F_ACK        0x02
#define F_CTL        0x04

enum { C_HELLO = 1, C_WELCOME = 2, C_PING = 3, C_PONG = 4, C_BYE = 5 };

#define NJ           KD_ENLACE_MAX_JUGADORES
#define VENTANA      8             /* seguros sin confirmar / reordenables por enlace */
#define RETX_MS      40
#define INTENTOS     20            /* 20 x 40 ms = 0,8 s de silencio antes de dar el enlace por perdido */
#define SILENCIO_MS  1500
#define KEEP_MS      250           /* maximo sin emitir con la partida lista: se manda un ping */
#define RTT_PING_MS  200           /* con la partida lista, un ping al menos cada tanto aunque haya trafico: mantiene fresco el RTT */
#define KDE_TOS      0xC0          /* IP_TOS: precedencia 6 = categoria de voz de WMM (la de menos espera de acceso al canal) */
#define SYNC_RAFAGA  8             /* pings de la rafaga de entrada (antes 16 a 20 ms = 320 ms; ahora 8 a 10 ms = 80 ms) */
#define SYNC_PING_MS 10
#define SYNC_REFRESCO 4
#define SYNC_PERIODO_MS 5000
#define SYNC_AFINAR_MS 500         /* nada mas entrar se afina el reloj con otra rafaga corta, ya en LISTO */
#define HELLO_MS     300
#define PRE_RETRASO_MS 150         /* el precalentado deja pintar la primera pantalla antes de tocar el bus SDIO */
#define BUSCA_PAUSA_MS 100         /* entre un escaneo que no oyo al anfitrion y el siguiente (el escaneo ya dura ~0,2 s) */
#define COLA_RX      64            /* to the UI: five guests bring ~300 fast messages/s, a 0.15 s stall of the UI fits */
#define COLA_SEGUROS 16            /* places a fast message leaves free: reliable ones and events always get in */
#define COLA_AVISOS  8             /* ...and those a reliable one leaves to events (it is retried; an event is not) */
#define M_SALA_CERRADA 0x80
#define M_DOTS       ((uint8_t)((1u << NJ) - 1u))
_Static_assert(NJ <= 7, "who is in is a byte, its bit 7 says the room is closed");

typedef struct __attribute__((packed))
{
    uint8_t  magia, ver, tipo, flags;
    uint8_t  de, dest;
    uint16_t seq, len;
} cab_t;
_Static_assert(sizeof(cab_t) == 10, "la cabecera mide 10");

typedef struct {
    bool     ocupado;
    uint16_t seq;
    uint8_t  tipo, de, dest;
    uint16_t len;
    uint8_t  datos[KD_ENLACE_MAX_DATOS];
    int64_t  prox_us;
    uint8_t  intentos;
} pend_t;

typedef struct {
    bool     valido;
    uint16_t seq;
    uint8_t  tipo, de, dest;
    uint16_t len;
    uint8_t  datos[KD_ENLACE_MAX_DATOS];
} ooo_t;

/* Un enlace con otro Dot. */
typedef struct {
    bool     presente;
    struct sockaddr_in addr;
    uint32_t nonce;
    uint16_t tx_rapido, tx_seguro, rx_rapido, rx_sig;
    pend_t   pend[VENTANA];
    ooo_t    ooo[VENTANA];
    int64_t  ult_rx_us, ult_tx_us;
} link_t;

typedef struct {
    uint8_t  clase;   /* 0 mensaje, 1 evento */
    uint8_t  tipo;    /* mensaje: tipo; evento: kd_enlace_evento_t */
    uint8_t  de;      /* mensaje: emisor; evento: jugador */
    uint16_t len;
    uint8_t  datos[KD_ENLACE_MAX_DATOS];
} item_t;

typedef struct { int64_t t1; } ping_t;
typedef struct { int64_t t1, t2; uint8_t mascara; } pong_t;
typedef struct { uint32_t nonce; uint8_t slot, mascara; } welcome_t;

static struct {
    SemaphoreHandle_t mu;   /* recursivo */
    volatile kd_enlace_estado_t estado;
    volatile bool anfitrion;
    volatile bool abierto;
    volatile bool cerrando;
    volatile esp_err_t error;
    char juego[24];
    char red[40];
    int sock;
    volatile uint8_t yo;            /* 0xFF = no se */
    volatile bool sala_cerrada;
    uint8_t mascara_vista;          /* invitado: la ultima mascara aplicada (para los avisos) */
    uint32_t mi_nonce;
    link_t L[NJ];

    volatile int64_t desfase_us;
    int64_t mejor_rtt, mejor_desfase;
    volatile int restantes;
    volatile bool sincronizado;
    int64_t ult_sync_us, ult_hello_us, perdido_desde_us;
    bool venia_de_perdido;

    kd_enlace_stats_t st;
    uint64_t rtt_suma;
    uint32_t rtt_ew_us[NJ];         /* RTT suavizado (1/4 de la muestra nueva) por enlace; 0 = sin muestra */
    uint32_t rtt_jit_us[NJ];        /* desviacion media del RTT (jitter), suavizada igual */
    int64_t  ult_rtt_ping_us[NJ];

    QueueHandle_t cola;
    kd_enlace_cb_t cb;           void *cb_ctx;
    kd_enlace_evento_cb_t ev_cb; void *ev_ctx;
#ifndef KD_ENLACE_SIN_LVGL
    lv_timer_t *timer;
#endif
    EventGroupHandle_t fin;

    /* precalentado de la radio (kd_enlace_precalentar) */
    volatile uint8_t pre;           /* pre_t */
    volatile bool pre_tarea;        /* la tarea del precalentado sigue viva */
    volatile uint8_t deseo;         /* DESEO_*: a lo que debe llegar la radio fuera de una partida */
    kd_enlace_fases_t fa;           /* tiempos de las fases (us de esp_timer; 0 = no ocurrio) */
    bool traza_hecha;               /* el registro de tiempos de esta apertura ya salio */
} S;

enum { PRE_NO, PRE_CURSO, PRE_LISTA, PRE_FALLO };
enum { DESEO_FRIO, DESEO_CALIENTE };

#define FIN_ORQ  1
#define FIN_RX   2
#define FIN_MANT 4
#define FIN_PRE  8

#define LOCK()   xSemaphoreTakeRecursive(S.mu, portMAX_DELAY)
#define UNLOCK() xSemaphoreGiveRecursive(S.mu)

static inline int64_t local_us(void)
{
    return esp_timer_get_time();
}
static inline bool mas_nuevo(uint16_t a, uint16_t b)
{
    return (int16_t)(a - b) > 0;
}

int64_t kd_enlace_ahora_us(void)
{
    return local_us() + S.desfase_us;
}
kd_enlace_estado_t kd_enlace_estado(void)
{
    return S.estado;
}
bool kd_enlace_soy_anfitrion(void)
{
    return S.anfitrion;
}
const char *kd_enlace_red(void)
{
    return S.red;
}
esp_err_t kd_enlace_ultimo_error(void)
{
    return S.error;
}
uint8_t kd_enlace_yo(void)
{
    if ( S.anfitrion )
    {
        return 0;
    }
    else
    {
        return S.yo;
    }
}
bool kd_enlace_sala_cerrada(void)
{
    return S.sala_cerrada;
}

static uint8_t mascara_actual(void)
{
    uint8_t m = 1;   /* el anfitrion siempre */
    for ( int j = 1; NJ > j; j++ )
    {
        if ( S.L[j].presente )
        {
            m |= (uint8_t)(1u << j);
        }
    }
    if ( S.sala_cerrada )
    {
        return m | M_SALA_CERRADA;
    }
    else
    {
        return m | 0;
    }
}

bool kd_enlace_presente(uint8_t j)
{
    if ( NJ <= j )
    {
        return false;
    }
    if ( S.anfitrion )
    {
        return 0 == j || S.L[j].presente;
    }
    if ( j == S.yo )
    {
        return KD_ENLACE_LISTO == S.estado;
    }
    return (S.mascara_vista >> j) & 1u;
}

uint8_t kd_enlace_jugadores(void)
{
    uint8_t n = 0;
    for ( uint8_t j = 0; NJ > j; j++ )
    {
        if ( kd_enlace_presente(j) )
        {
            n++;
        }
    }
    if ( 0 != n )
    {
        return n;
    }
    else
    {
        return 1;
    }
}

/* Los tiempos de las fases (kd_enlace_fases) en una linea por referencia: ms desde el arranque de la app y ms desde la pulsacion de
 * Crear/Unirse (negativo = la fase ya estaba hecha antes de pulsar, es decir, precalentada). "-" = la fase no ocurre en este rol. */
static void fase_txt(char *d, size_t n, int64_t t, int64_t ref)
{
    if ( 0 == t )
    {
        snprintf(d, n, "-");
    }
    else
    {
        snprintf(d, n, "%lld", (long long)((t - ref) / 1000));
    }
}

static void traza(void)
{
    kd_enlace_fases_t fx;
    kd_enlace_fases(&fx);
    const kd_enlace_fases_t *f = &fx;
    const int64_t refs[2] = { 0, f->pulsa_us };
    const char *nom[2] = { "arranque", "pulsacion" };
    for ( int r = 0; 2 > r; r++ )
    {
        char c[11][24];
        const int64_t v[11] = { f->pre_us, f->pulsa_us, f->radio_us, f->settle_us, f->wifi_us, f->ap_us, f->scan_us, f->assoc_us,
                                f->ip_us, f->hola_us, f->listo_us };
        for ( int i = 0; 11 > i; i++ )
        {
            fase_txt(c[i], sizeof c[i], v[i], refs[r]);
        }
        if ( S.anfitrion )
        {
            ESP_LOGI(TAG, "kd_enlace t[%s, ms] %s: pre=%s pulsa=%s radio=%s settle=%s wifi=%s ap=%s scan=%s assoc=%s ip=%s hola=%s listo=%s",
                     nom[r], "anfitrion", c[0], c[1], c[2], c[3], c[4], c[5], c[6], c[7], c[8], c[9], c[10]);
        }
        else
        {
            ESP_LOGI(TAG, "kd_enlace t[%s, ms] %s: pre=%s pulsa=%s radio=%s settle=%s wifi=%s ap=%s scan=%s assoc=%s ip=%s hola=%s listo=%s",
                     nom[r], "invitado", c[0], c[1], c[2], c[3], c[4], c[5], c[6], c[7], c[8], c[9], c[10]);
        }
    }
}

void kd_enlace_fases(kd_enlace_fases_t *out)
{
    kd_enlace_fases_t f = S.fa;
    f.radio_us = kdr_tr.link;
    f.settle_us = kdr_tr.settle;
    f.wifi_us = kdr_tr.wifi;
    f.ap_us = kdr_tr.ap;
    f.scan_us = kdr_tr.scan;
    f.assoc_us = kdr_tr.assoc;
    f.ip_us = kdr_tr.ip;
    *out = f;
}

static void poner_estado(kd_enlace_estado_t e)
{
    if ( S.estado == e )
    {
        return;
    }
    ESP_LOGI(TAG, "estado %d -> %d", (int)S.estado, (int)e);
    if ( KD_ENLACE_PERDIDO == e )
    {
        S.perdido_desde_us = local_us();
        S.venia_de_perdido = true;
    }
    if ( (KD_ENLACE_LISTO == e) && S.venia_de_perdido )
    {
        S.st.reconexiones++;
        S.venia_de_perdido = false;
    }
    S.estado = e;
    if ( (KD_ENLACE_LISTO == e) && !S.traza_hecha )
    {
        S.traza_hecha = true;
        S.fa.listo_us = local_us();
        traza();
    }
}

/* ---- cola hacia la UI ------------------------------------------------------------------------------------------ */

static bool encolar_msg(uint8_t tipo, uint8_t de, const uint8_t *d, uint16_t len, bool rapido)
{
    if ( (NULL == S.cola) || (NULL == S.cb) )
    {
        return true;
    }   /* sin receptor se tira (y se da por entregado) */
    if ( rapido && (COLA_SEGUROS >= uxQueueSpacesAvailable(S.cola)) )
    {
        return false;
    }   /* the UI is behind: a fast message is dropped, the next one brings it */
    item_t it = { .clase = 0, .tipo = tipo, .de = de, .len = len };
    if ( 0 != len )
    {
        memcpy(it.datos, d, len);
    }
    return xQueueSend(S.cola, &it, 0) == pdTRUE;
}

static void encolar_ev(kd_enlace_evento_t ev, uint8_t j)
{
    if ( NULL == S.cola )
    {
        return;
    }
    item_t it = { .clase = 1, .tipo = (uint8_t)ev, .de = j };
    (void)xQueueSend(S.cola, &it, 0);
}

void kd_enlace_servir(void)
{
    if ( NULL == S.cola )
    {
        return;
    }
    static item_t it;   /* solo el hilo de la UI lo usa */
    for ( int n = 0; COLA_RX > n && xQueueReceive(S.cola, &it, 0) == pdTRUE; n++ )
    {
        if ( 0 == it.clase )
        {
            kd_enlace_cb_t cb = S.cb;
            if ( NULL != cb )
            {
                cb(it.tipo, it.de, it.datos, it.len, S.cb_ctx);
            }
        }
        else
        {
            kd_enlace_evento_cb_t cb = S.ev_cb;
            if ( NULL != cb )
            {
                cb((kd_enlace_evento_t)it.tipo, it.de, S.ev_ctx);
            }
        }
    }
}

#ifndef KD_ENLACE_SIN_LVGL
static void timer_cb(lv_timer_t *t)
{
    (void)t;
    kd_enlace_servir();
}

static void asegurar_timer(void)
{
    if ( NULL == S.timer )
    {
        S.timer = lv_timer_create(timer_cb, 5, NULL);
    }
}
#else
/* Sin LVGL (Kody Kart pinta sin el): la app llama a kd_enlace_servir() al empezar cada fotograma. */
static void asegurar_timer(void) { }
#endif

void kd_enlace_al_recibir(kd_enlace_cb_t cb, void *ctx)
{
    S.cb_ctx = ctx;
    S.cb = cb;
    asegurar_timer();
}
void kd_enlace_al_evento(kd_enlace_evento_cb_t cb, void *ctx)
{
    S.ev_ctx = ctx;
    S.ev_cb = cb;
    asegurar_timer();
}

/* ---- cable ----------------------------------------------------------------------------------------------------- */

static esp_err_t enviar_crudo(int j, uint8_t tipo, uint8_t flags, uint8_t de, uint8_t dest, uint16_t seq, const void *d,
                              size_t len)
{
    if ( KD_ENLACE_MAX_DATOS < len )
    {
        return ESP_ERR_INVALID_SIZE;
    }
    if ( (0 > S.sock) || (0 > j) || (NJ <= j) || (0 == S.L[j].addr.sin_family) )
    {
        return ESP_ERR_INVALID_STATE;
    }
    uint8_t buf[sizeof(cab_t) + KD_ENLACE_MAX_DATOS];
    cab_t *h = (cab_t *)buf;
    h->magia = MAGIA; h->ver = VERSION; h->tipo = tipo; h->flags = flags; h->de = de; h->dest = dest;
    h->seq = seq; h->len = (uint16_t)len;
    if ( (0 != len) && (NULL != d) )
    {
        memcpy(buf + sizeof(cab_t), d, len);
    }
    int n = sendto(S.sock, buf, sizeof(cab_t) + len, 0, (struct sockaddr *)&S.L[j].addr, sizeof(S.L[j].addr));
    if ( 0 > n )
    {
        return ESP_FAIL;
    }
    S.L[j].ult_tx_us = local_us();
    return ESP_OK;
}

static esp_err_t ctl(int j, uint8_t tipo, const void *d, size_t len)
{
    if ( kd_enlace_yo() == 0xFF )
    {
        return enviar_crudo(j, tipo, F_CTL, 0, 0, 0, d, len);
    }
    else
    {
        return enviar_crudo(j, tipo, F_CTL, (kd_enlace_yo()), 0, 0, d, len);
    }
}

static void limpiar_link(int j)   /* con LOCK */
{
    link_t *l = &S.L[j];
    memset(l->pend, 0, sizeof(l->pend));
    memset(l->ooo, 0, sizeof(l->ooo));
    l->tx_rapido = l->tx_seguro = l->rx_rapido = 0;
    l->rx_sig = 1;
}

/* Enlaces por los que sale un mensaje a `dest` (excluyendo `excl`). Devuelve cuantos y los rellena en js. */
static int destinos(uint8_t dest, int excl, int js[NJ])
{
    int n = 0;
    if ( !S.anfitrion )
    {                 /* el invitado solo habla con el anfitrion, que reparte */
        js[n++] = 0;
        return n;
    }
    for ( int j = 1; NJ > j; j++ )
    {
        if ( (j == excl) || !S.L[j].presente )
        {
            continue;
        }
        if ( (KD_ENLACE_TODOS == dest) || (dest == j) )
        {
            js[n++] = j;
        }
    }
    return n;
}

static esp_err_t poner_seguro(int j, uint8_t tipo, uint8_t de, uint8_t dest, const void *d, uint16_t len, uint16_t *seq_out)
{
    link_t *l = &S.L[j];
    pend_t *p = NULL;
    for ( int i = 0; VENTANA > i; i++ )
    {
        if ( !l->pend[i].ocupado )
        {
            p = &l->pend[i];
            break;
        }
    }
    if ( NULL == p )
    {
        return ESP_ERR_NO_MEM;
    }
    p->ocupado = true; p->seq = ++l->tx_seguro; p->tipo = tipo; p->de = de; p->dest = dest; p->len = len;
    if ( (0 != len) && (NULL != d) )
    {
        memcpy(p->datos, d, len);
    }
    p->intentos = 1;
    p->prox_us = local_us() + RETX_MS * 1000;
    S.st.seguros_tx++;
    *seq_out = p->seq;
    return ESP_OK;
}

static bool hay_hueco(int j)
{
    for ( int i = 0; VENTANA > i; i++ )
    {
        if ( !S.L[j].pend[i].ocupado )
        {
            return true;
        }
    }
    return false;
}

static esp_err_t enviar_a(uint8_t dest, uint8_t tipo, const void *d, uint16_t len, bool seguro)
{
    if ( KD_ENLACE_MAX_DATOS < len )
    {
        return ESP_ERR_INVALID_SIZE;
    }
    if ( KD_ENLACE_LISTO != S.estado )
    {
        return ESP_ERR_INVALID_STATE;
    }
    uint8_t yo = kd_enlace_yo();
    if ( (KD_ENLACE_TODOS != dest) && (NJ <= dest || dest == yo || !kd_enlace_presente(dest)) )
    {
        return ESP_ERR_INVALID_STATE;
    }
    int js[NJ];
    LOCK();
    int n = destinos(dest, -1, js);
    if ( 0 == n )
    {
        UNLOCK();
        return ESP_ERR_INVALID_STATE;
    }
    uint16_t seqs[NJ];
    if ( seguro )
    {
        for ( int i = 0; i < n; i++ )
        {
            if ( !hay_hueco(js[i]) )
            {
                UNLOCK();
                return ESP_ERR_NO_MEM;
            }
        }
        /* todos o ninguno */
        for ( int i = 0; i < n; i++ )
        {
            (void)poner_seguro(js[i], tipo, yo, dest, d, len, &seqs[i]);
        }
    }
    else
    {
        for ( int i = 0; i < n; i++ )
        {
            seqs[i] = ++S.L[js[i]].tx_rapido;
        }
        S.st.rapidos_tx += (uint32_t)n;
    }
    UNLOCK();
    esp_err_t r = ESP_OK;
    for ( int i = 0; i < n; i++ )
    {
        esp_err_t e;
        if ( seguro )
        {
            e = enviar_crudo(js[i], tipo, F_SEGURO, yo, dest, seqs[i], d, len);
        }
        else
        {
            e = enviar_crudo(js[i], tipo, 0, yo, dest, seqs[i], d, len);
        }
        if ( ESP_OK != e )
        {
            r = e;
        }   /* el seguro se reintenta solo; el rapido ya dio igual */
    }
    if ( seguro )
    {
        return ESP_OK;
    }
    else
    {
        return r;
    }
}

esp_err_t kd_enlace_rapido_a(uint8_t dest, uint8_t tipo, const void *d, uint16_t len)
{
    return enviar_a(dest, tipo, d, len, false);
}
esp_err_t kd_enlace_seguro_a(uint8_t dest, uint8_t tipo, const void *d, uint16_t len)
{
    return enviar_a(dest, tipo, d, len, true);
}
esp_err_t kd_enlace_rapido(uint8_t tipo, const void *d, uint16_t len)
{
    return enviar_a(KD_ENLACE_TODOS, tipo, d, len, false);
}
esp_err_t kd_enlace_seguro(uint8_t tipo, const void *d, uint16_t len)
{
    return enviar_a(KD_ENLACE_TODOS, tipo, d, len, true);
}

/* ---- reloj ----------------------------------------------------------------------------------------------------- */

static void iniciar_rafaga(int n)
{
    if ( S.anfitrion )
    {
        S.desfase_us = 0;
        S.sincronizado = true;
        return;
    }
    S.mejor_rtt = INT64_MAX;
    S.mejor_desfase = 0;
    S.restantes = n;
}

static void enviar_ping(int j)
{
    ping_t p = { .t1 = local_us() };
    if ( (0 <= j) && (NJ > j) )
    {
        S.ult_rtt_ping_us[j] = p.t1;
    }
    ctl(j, C_PING, &p, sizeof(p));
}

static void aplicar_mascara(uint8_t m);

static void al_pong(int j, const pong_t *p)
{
    int64_t t3 = local_us();
    int64_t rtt = t3 - p->t1;
    if ( 0 > rtt )
    {
        return;
    }
    LOCK();
    uint32_t r = (uint32_t)rtt;
    if ( (0 <= j) && (NJ > j) )
    {
        uint32_t ew = S.rtt_ew_us[j];
        if ( 0 == ew )
        {
            if ( r )
            {
                S.rtt_ew_us[j] = r;
            }
            else
            {
                S.rtt_ew_us[j] = 1;
            }
            S.rtt_jit_us[j] = 0;
        }
        else
        {
            uint32_t d;
            if ( r > ew )
            {
                d = r - ew;
            }
            else
            {
                d = ew - r;
            }
            S.rtt_jit_us[j] = (3 * S.rtt_jit_us[j] + d) / 4;
            S.rtt_ew_us[j] = (3 * ew + r) / 4;
        }
    }
    S.st.rtt_ultimo_us = r;
    if ( (0 == S.st.rtt_muestras) || (r < S.st.rtt_mejor_us) )
    {
        S.st.rtt_mejor_us = r;
    }
    if ( r > S.st.rtt_peor_us )
    {
        S.st.rtt_peor_us = r;
    }
    S.rtt_suma += r;
    S.st.rtt_muestras++;
    S.st.rtt_medio_us = (uint32_t)(S.rtt_suma / S.st.rtt_muestras);
    UNLOCK();
    if ( !S.anfitrion )
    {
        int64_t desfase = p->t2 - (p->t1 + t3) / 2;
        if ( rtt < S.mejor_rtt )
        {
            S.mejor_rtt = rtt;
            S.mejor_desfase = desfase;
        }
        if ( (0 < S.restantes) && (--S.restantes == 0) )
        {
            S.desfase_us = S.mejor_desfase;   /* la muestra mas rapida es la menos contaminada por colas */
            S.sincronizado = true;
        }
        aplicar_mascara(p->mascara);
    }
}

/* Invitado: la mascara del anfitrion manda; de sus cambios salen los avisos. */
static void aplicar_mascara(uint8_t m)
{
    if ( KD_ENLACE_LISTO != S.estado )
    {
        return;
    }
    uint8_t viejo = S.mascara_vista, nuevo = m & M_DOTS;
    S.mascara_vista = nuevo;
    for ( uint8_t j = 0; NJ > j; j++ )
    {
        if ( j == S.yo )
        {
            continue;
        }
        bool antes = (viejo >> j) & 1u, ahora = (nuevo >> j) & 1u;
        if ( ahora && !antes )
        {
            encolar_ev(KD_ENLACE_EV_ENTRA, j);
        }
        if ( !ahora && antes )
        {
            encolar_ev(KD_ENLACE_EV_SALE, j);
        }
    }
    bool cerrada = (m & M_SALA_CERRADA) != 0;
    if ( cerrada && !S.sala_cerrada )
    {
        encolar_ev(KD_ENLACE_EV_SALA_CERRADA, 0);
    }
    S.sala_cerrada = cerrada;
}

esp_err_t kd_enlace_cerrar_sala(void)
{
    if ( !S.anfitrion || !S.abierto )
    {
        return ESP_ERR_INVALID_STATE;
    }
    if ( !S.sala_cerrada )
    {
        S.sala_cerrada = true;
        encolar_ev(KD_ENLACE_EV_SALA_CERRADA, 0);
    }
    return ESP_OK;
}

/* ---- recepcion ------------------------------------------------------------------------------------------------- */

static void confirmar_seguro(int j, uint16_t seq)
{
    LOCK();
    for ( int i = 0; VENTANA > i; i++ )
    {
        if ( S.L[j].pend[i].ocupado && (S.L[j].pend[i].seq == seq) )
        {
            S.L[j].pend[i].ocupado = false;
            break;
        }
    }
    UNLOCK();
}

/* Entrega un mensaje ya en orden: a mi si me toca, y si soy el anfitrion lo reenvia a quien corresponda. false = no
 * cabe ahora (ni cola, ni ventana del destino): no se confirma y el emisor reintenta, asi el orden no se rompe. */
static bool entregar(int j, uint8_t tipo, uint8_t de, uint8_t dest, const uint8_t *d, uint16_t len)
{
    uint8_t yo = kd_enlace_yo();
    bool para_mi = (KD_ENLACE_TODOS == dest) || (dest == yo);
    int js[NJ], n = 0;
    if ( S.anfitrion && (dest != yo) )
    {
        n = destinos(dest, j, js);
        for ( int i = 0; i < n; i++ )
        {
            if ( !hay_hueco(js[i]) )
            {
                return false;
            }
        }
    }
    if ( para_mi && (NULL != S.cola) && (NULL != S.cb) && (uxQueueSpacesAvailable(S.cola) <= COLA_AVISOS) )
    {
        return false;
    }
    if ( para_mi )
    {
        encolar_msg(tipo, de, d, len, false);
    }
    uint16_t seq;
    for ( int i = 0; i < n; i++ )
    {
        if ( poner_seguro(js[i], tipo, de, dest, d, len, &seq) == ESP_OK )
        {
            enviar_crudo(js[i], tipo, F_SEGURO, de, dest, seq, d, len);
        }
    }
    return true;
}

/* Entrega los adelantados que ya tocan. Tambien lo llama la tarea mant: si el destino estaba lleno cuando llegaron, ya
 * estan confirmados y el emisor no los reenviara, asi que alguien tiene que reintentar la entrega. */
static void drenar_ooo(int j)
{
    link_t *l = &S.L[j];
    LOCK();
    for ( ;; )
    {
        ooo_t *o = &l->ooo[l->rx_sig % VENTANA];
        if ( !o->valido || (o->seq != l->rx_sig) )
        {
            break;
        }
        if ( !entregar(j, o->tipo, o->de, o->dest, o->datos, o->len) )
        {
            break;
        }
        o->valido = false;
        l->rx_sig++;
        S.st.seguros_rx++;
    }
    UNLOCK();
}

static void recibir_seguro(int j, const cab_t *h, const uint8_t *pl)
{
    link_t *l = &S.L[j];
    uint16_t dif = (uint16_t)(h->seq - l->rx_sig);   /* 0 = el que toca; <VENTANA = adelantado; resto = viejo */
    if ( 0x8000 <= dif )
    {                             /* ya entregado: el ACK anterior se perdio */
        enviar_crudo(j, 0, F_ACK, 0, 0, h->seq, NULL, 0);
        S.st.seguros_repetidos++;
        return;
    }
    if ( VENTANA <= dif )
    {
        return;
    }                      /* fuera de ventana: sin ACK, que reintente */
    LOCK();
    bool ack = true;
    if ( 0 == dif )
    {
        if ( !entregar(j, h->tipo, h->de, h->dest, pl, h->len) )
        {
            ack = false;
        }
        else
        {
            l->rx_sig++;
            S.st.seguros_rx++;
            drenar_ooo(j);   /* los que esperaban a este, en orden */
        }
    }
    else
    {
        ooo_t *o = &l->ooo[h->seq % VENTANA];
        if ( o->valido && (o->seq == h->seq) )
        {
            S.st.seguros_repetidos++;
        }
        else
        {
            o->valido = true; o->seq = h->seq; o->tipo = h->tipo; o->de = h->de; o->dest = h->dest; o->len = h->len;
            memcpy(o->datos, pl, h->len);
            S.st.seguros_desordenados++;
        }
    }
    UNLOCK();
    if ( ack )
    {
        enviar_crudo(j, 0, F_ACK, 0, 0, h->seq, NULL, 0);
    }
}

static int slot_de(const struct sockaddr_in *de)
{
    for ( int j = 1; NJ > j; j++ )
    {
        if ( S.L[j].presente && (S.L[j].addr.sin_addr.s_addr == de->sin_addr.s_addr) &&
            (S.L[j].addr.sin_port == de->sin_port) )
        {
            return j;
        }
    }
    return -1;
}

static void jugador_se_va(int j)   /* anfitrion */
{
    LOCK();
    if ( !S.L[j].presente )
    {
        UNLOCK();
        return;
    }
    S.L[j].presente = false;
    memset(S.L[j].pend, 0, sizeof(S.L[j].pend));
    UNLOCK();
    ESP_LOGW(TAG, "jugador %d fuera", j);
    encolar_ev(KD_ENLACE_EV_SALE, (uint8_t)j);
    bool queda = false;
    for ( int k = 1; NJ > k; k++ )
    {
        queda |= S.L[k].presente;
    }
    if ( !queda && (KD_ENLACE_LISTO == S.estado) )
    {
        poner_estado(KD_ENLACE_PERDIDO);
    }
}

static void al_hello(const struct sockaddr_in *de, const uint8_t *pl, uint16_t len)
{
    if ( !S.anfitrion || (4 > len) )
    {
        return;
    }
    uint32_t nonce;
    memcpy(&nonce, pl, 4);
    LOCK();
    int j = slot_de(de);
    bool nuevo = false, reinicio = false;
    if ( 0 > j )
    {
        if ( S.sala_cerrada )
        {
            /* Sala cerrada: no entra nadie nuevo, pero un invitado que se reinicia vuelve a su puesto. */
            for ( int k = 1; NJ > k; k++ )
            {
                if ( (0 != S.L[k].addr.sin_family) && (S.L[k].addr.sin_addr.s_addr == de->sin_addr.s_addr) &&
                    (S.L[k].addr.sin_port == de->sin_port) )
                {
                    j = k;
                    break;
                }
            }
            if ( 0 > j )
            {
                UNLOCK();
                return;
            }
        }
        else
        {
            for ( int k = 1; NJ > k; k++ )
            {
                if ( !S.L[k].presente )
                {
                    j = k;
                    break;
                }
            }
            if ( 0 > j )
            {
                UNLOCK();
                return;
            }
        }
        nuevo = true;
    }
    else if ( S.L[j].nonce != nonce )
    {
        reinicio = true;   /* el mismo Dot, reiniciado: conserva el numero */
    }
    if ( nuevo || reinicio )
    {
        limpiar_link(j);
        S.L[j].nonce = nonce;
        S.L[j].addr = *de;
        S.L[j].presente = true;
        S.st.rtt_muestras = 0; S.st.rtt_peor_us = 0; S.rtt_suma = 0;
        S.rtt_ew_us[j] = S.rtt_jit_us[j] = 0;
        S.ult_rtt_ping_us[j] = 0;
    }
    S.L[j].ult_rx_us = local_us();
    welcome_t w = { .nonce = nonce, .slot = (uint8_t)j, .mascara = mascara_actual() };
    UNLOCK();
    ctl(j, C_WELCOME, &w, sizeof(w));
    if ( reinicio )
    {
        encolar_ev(KD_ENLACE_EV_SALE, (uint8_t)j);
    }
    if ( nuevo || reinicio )
    {
        if ( 0 == S.fa.hola_us )
        {
            S.fa.hola_us = local_us();
        }
        ESP_LOGI(TAG, "invitado %d en %s (nonce %08x)", j, inet_ntoa(de->sin_addr), (unsigned)nonce);
        encolar_ev(KD_ENLACE_EV_ENTRA, (uint8_t)j);
    }
    if ( KD_ENLACE_LISTO != S.estado )
    {
        poner_estado(KD_ENLACE_LISTO);
    }
}

static void paquete(const uint8_t *buf, int n, const struct sockaddr_in *de)
{
    if ( (int)sizeof(cab_t) > n )
    {
        return;
    }
    const cab_t *h = (const cab_t *)buf;
    if ( (MAGIA != h->magia) || (VERSION != h->ver) )
    {
        return;
    }
    if ( (int)(sizeof(cab_t) + h->len) > n )
    {
        return;
    }
    const uint8_t *pl = buf + sizeof(cab_t);
    const kd_enlace_estado_t est = S.estado;
    int64_t ahora = local_us();

    /* De que enlace es? El anfitrion por la direccion; el invitado solo tiene el del anfitrion. */
    int j;
    if ( S.anfitrion )
    {
        j = slot_de(de);
    }
    else
    {
        j = 0;
    }
    if ( !S.anfitrion && (0 != S.L[0].addr.sin_family) &&
        (S.L[0].addr.sin_addr.s_addr != de->sin_addr.s_addr || S.L[0].addr.sin_port != de->sin_port) )
    {
        return;
    }

    if ( h->flags & F_CTL )
    {
        if ( C_HELLO == h->tipo )
        {
            al_hello(de, pl, h->len);
            return;
        }
        if ( 0 > j )
        {
            ESP_LOGW(TAG, "ctl %d de un desconocido", h->tipo);
            return;
        }
        S.L[j].ult_rx_us = ahora;
        switch ( h->tipo )
        {
            case C_WELCOME: {
                if ( S.anfitrion || (sizeof(welcome_t) > h->len) )
                {
                    return;
                }
                welcome_t w;
                memcpy(&w, pl, sizeof(w));
                if ( w.nonce != S.mi_nonce )
                {
                    return;
                }
                S.yo = w.slot;
                if ( 0 == S.fa.hola_us )
                {
                    S.fa.hola_us = ahora;
                }
                if ( (KD_ENLACE_UNIENDO == est && !S.sincronizado && 0 == S.restantes) || (KD_ENLACE_PERDIDO == est) )
                {
                    S.sincronizado = false;
                    iniciar_rafaga(SYNC_RAFAGA);
                    if ( KD_ENLACE_PERDIDO == est )
                    {
                        poner_estado(KD_ENLACE_UNIENDO);
                    }
                }
                return;
            }
            case C_PING:
                if ( sizeof(ping_t) <= h->len )
                {
                    pong_t r = { .t1 = ((const ping_t *)pl)->t1, .t2 = ahora, .mascara = 0 };
                    if ( S.anfitrion )
                    {
                        r.mascara = mascara_actual();
                    }
                    ctl(j, C_PONG, &r, sizeof(r));
                }
                return;
            case C_PONG:
                if ( sizeof(pong_t) <= h->len )
                {
                    al_pong(j, (const pong_t *)pl);
                }
                return;
            case C_BYE:
                if ( S.anfitrion )
                {
                    jugador_se_va(j);
                }
                else if ( KD_ENLACE_LISTO == est )
                {
                    poner_estado(KD_ENLACE_PERDIDO);
                }
                return;
            default: return;
        }
    }
    if ( (0 > j) || (KD_ENLACE_LISTO != est) )
    {
        ESP_LOGW(TAG, "dato ignorado (enlace %d, estado %d)", j, (int)est);
        return;
    }
    /* los datos solo cuentan con partida */
    S.L[j].ult_rx_us = ahora;
    if ( h->flags & F_ACK )
    {
        confirmar_seguro(j, h->seq);
        return;
    }
    if ( h->flags & F_SEGURO )
    {
        recibir_seguro(j, h, pl);
        return;
    }
    if ( !mas_nuevo(h->seq, S.L[j].rx_rapido) )
    {
        S.st.rapidos_viejos++;
        return;
    }
    /* el ultimo manda */
    S.L[j].rx_rapido = h->seq;
    S.st.rapidos_rx++;
    /* Un rapido que pasa por el anfitrion: entrega y reenvio igual que un seguro, pero sin confirmar ni esperar. */
    uint8_t yo = kd_enlace_yo();
    if ( (KD_ENLACE_TODOS == h->dest) || (h->dest == yo) )
    {
        encolar_msg(h->tipo, h->de, pl, h->len, true);
    }
    if ( S.anfitrion && (h->dest != yo) )
    {
        int js[NJ];
        LOCK();
        int k = destinos(h->dest, j, js);
        uint16_t seqs[NJ];
        for ( int i = 0; i < k; i++ )
        {
            seqs[i] = ++S.L[js[i]].tx_rapido;
        }
        UNLOCK();
        for ( int i = 0; i < k; i++ )
        {
            enviar_crudo(js[i], h->tipo, 0, h->de, h->dest, seqs[i], pl, h->len);
        }
    }
}

/* ---- tareas ---------------------------------------------------------------------------------------------------- */

static void tarea_rx(void *arg)
{
    (void)arg;
    static uint8_t buf[sizeof(cab_t) + KD_ENLACE_MAX_DATOS];
    while ( !S.cerrando )
    {
        struct sockaddr_in de;
        socklen_t dl = sizeof(de);
        int n;
        if ( 0 <= S.sock )
        {
            n = recvfrom(S.sock, buf, sizeof(buf), 0, (struct sockaddr *)&de, &dl);
        }
        else
        {
            n = -1;
        }
        if ( 0 < n )
        {
            paquete(buf, n, &de);
        }
        else if ( (0 > n) && (0 <= S.sock) && (EAGAIN != errno) && (EWOULDBLOCK != errno) )
        {
            vTaskDelay(pdMS_TO_TICKS(10));
        }
        else if ( 0 > S.sock )
        {
            vTaskDelay(pdMS_TO_TICKS(20));
        }
    }
    xEventGroupSetBits(S.fin, FIN_RX);
    vTaskDelete(NULL);
}

static void tick_seguro(int j, int64_t ahora)
{
    for ( int i = 0; VENTANA > i; i++ )
    {
        LOCK();
        pend_t *p = &S.L[j].pend[i];
        if ( !p->ocupado || (ahora < p->prox_us) )
        {
            UNLOCK();
            continue;
        }
        if ( (INTENTOS <= p->intentos) && (ahora - S.L[j].ult_rx_us < (SILENCIO_MS / 2) * 1000) )
        {
            p->intentos = INTENTOS / 2;   /* el otro contesta a lo demas: va lento (o aplica contrapresion), no se ha ido */
        }
        if ( INTENTOS <= p->intentos )
        {
            ESP_LOGW(TAG, "seguro %u a %d abandonado tras %u intentos", p->seq, j, p->intentos);
            S.st.seguros_perdidos++;
            UNLOCK();
            if ( S.anfitrion )
            {
                jugador_se_va(j);
            }
            else if ( KD_ENLACE_LISTO == S.estado )
            {
                poner_estado(KD_ENLACE_PERDIDO);
            }
            return;
        }
        static uint8_t tmp[KD_ENLACE_MAX_DATOS];   /* solo la tarea mant */
        uint8_t tipo = p->tipo, de = p->de, dest = p->dest;
        uint16_t seq = p->seq, len = p->len;
        memcpy(tmp, p->datos, len);
        p->intentos++;
        p->prox_us = ahora + RETX_MS * 1000;
        S.st.seguros_reenvios++;
        UNLOCK();
        enviar_crudo(j, tipo, F_SEGURO, de, dest, seq, tmp, len);
    }
}

static void tarea_mant(void *arg)
{
    (void)arg;
    int64_t ult_ping = 0;
    while ( !S.cerrando )
    {
        vTaskDelay(pdMS_TO_TICKS(10));
        int64_t ahora = local_us();
        kd_enlace_estado_t est = S.estado;

        if ( S.anfitrion )
        {
            for ( int j = 1; NJ > j; j++ )
            {
                if ( !S.L[j].presente )
                {
                    continue;
                }
                tick_seguro(j, ahora);
                if ( !S.L[j].presente )
                {
                    continue;
                }
                drenar_ooo(j);
                if ( (ahora - S.L[j].ult_tx_us > KEEP_MS * 1000) || (ahora - S.ult_rtt_ping_us[j] > RTT_PING_MS * 1000) )
                {
                    enviar_ping(j);
                }
                if ( ahora - S.L[j].ult_rx_us > SILENCIO_MS * 1000 )
                {
                    ESP_LOGW(TAG, "el jugador %d lleva 1,5 s callado", j);
                    jugador_se_va(j);
                }
            }
            continue;
        }
        /* invitado */
        link_t *l = &S.L[0];
        if ( KD_ENLACE_LISTO == est )
        {
            tick_seguro(0, ahora);
            drenar_ooo(0);
            /* Y de paso trae la lista de presentes. Con trafico de juego no habria ping: el RTT se refresca cada RTT_PING_MS. */
            if ( (ahora - l->ult_tx_us > KEEP_MS * 1000) || (ahora - S.ult_rtt_ping_us[0] > RTT_PING_MS * 1000) )
            {
                enviar_ping(0);
            }
            if ( S.sincronizado && (0 == S.restantes) && (ahora - S.ult_sync_us > SYNC_PERIODO_MS * 1000) )
            {
                S.ult_sync_us = ahora;
                iniciar_rafaga(SYNC_REFRESCO);
            }
            if ( (0 < S.restantes) && (ahora - ult_ping > SYNC_PING_MS * 1000) )
            {
                ult_ping = ahora;
                enviar_ping(0);
            }
            if ( (0 != l->ult_rx_us) && (ahora - l->ult_rx_us > SILENCIO_MS * 1000) )
            {
                ESP_LOGW(TAG, "el anfitrion lleva 1,5 s callado");
                poner_estado(KD_ENLACE_PERDIDO);
            }
        }
        else if ( (KD_ENLACE_UNIENDO == est || KD_ENLACE_PERDIDO == est) && (0 != l->addr.sin_family) )
        {
            if ( 0 < S.restantes )
            {
                if ( ahora - ult_ping > SYNC_PING_MS * 1000 )
                {
                    ult_ping = ahora;
                    enviar_ping(0);
                }
            }
            else if ( S.sincronizado && (KD_ENLACE_UNIENDO == est) )
            {
                S.ult_sync_us = ahora - (SYNC_PERIODO_MS - SYNC_AFINAR_MS) * 1000;   /* la rafaga de entrada es corta: se afina enseguida */
                l->ult_rx_us = ahora;
                S.mascara_vista = (uint8_t)(1u << S.yo);   /* los demas entraran como avisos con la primera mascara */
                poner_estado(KD_ENLACE_LISTO);
            }
            else if ( ahora - S.ult_hello_us > HELLO_MS * 1000 )
            {
                S.ult_hello_us = ahora;
                ctl(0, C_HELLO, &S.mi_nonce, 4);
            }
        }
    }
    xEventGroupSetBits(S.fin, FIN_MANT);
    vTaskDelete(NULL);
}

static esp_err_t abrir_socket(void)
{
    S.sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if ( 0 > S.sock )
    {
        return ESP_FAIL;
    }
    struct sockaddr_in yo = { .sin_family = AF_INET, .sin_port = htons(KDE_PUERTO), .sin_addr.s_addr = htonl(INADDR_ANY) };
    if ( bind(S.sock, (struct sockaddr *)&yo, sizeof(yo)) < 0 )
    {
        close(S.sock);
        S.sock = -1;
        return ESP_FAIL;
    }
    struct timeval tv = { .tv_sec = 0, .tv_usec = 100 * 1000 };
    setsockopt(S.sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    /* UDP directo (sendto desde quien envia, sin colas propias; recvfrom en su tarea). Prioridad WMM alta: en un canal con otras
     * redes (el 6 es el mas cargado) la voz espera menos para transmitir y no se agrega en A-MPDU. Mejor esfuerzo. */
    int tos = KDE_TOS;
    (void)setsockopt(S.sock, IPPROTO_IP, IP_TOS, &tos, sizeof(tos));
    return ESP_OK;
}

/* ---- precalentado de la radio ----------------------------------------------------------------------------------- */

static void asegurar_basicos(void)
{
    if ( NULL == S.mu )
    {
        S.mu = xSemaphoreCreateRecursiveMutex();
    }
    if ( NULL == S.fin )
    {
        S.fin = xEventGroupCreate();
    }
}

/* Un solo trabajador (kde_pre) lleva la radio al ultimo deseo: caliente (kdr_preparar) o frio (kdr_cerrar). Si el deseo cambia mientras
 * hace un paso, repite hasta que coincida; asi precalentar y soltar nunca bloquean la UI y el ultimo pedido manda. */
static void tarea_pre(void *arg)
{
    (void)arg;
    bool primera = true;
    for ( ;; )
    {
        const uint8_t d = S.deseo;
        if ( DESEO_CALIENTE == d )
        {
            if ( primera && !S.abierto )
            {
                vTaskDelay(pdMS_TO_TICKS(PRE_RETRASO_MS));
            }   /* deja pintar antes de tocar el bus SDIO */
            if ( S.deseo != d )
            {
                continue;
            }
            kdr_abortar(false);
            esp_err_t e = kdr_preparar();
            if ( S.deseo == d )
            {
                if ( ESP_OK == e )
                {
                    S.pre = PRE_LISTA;
                }
                else
                {
                    S.pre = PRE_FALLO;
                }
                if ( ESP_OK == e )
                {
                    ESP_LOGI(TAG, "precalentado %s a los %lld ms del arranque", "listo", (long long)(local_us() / 1000));
                }
                else
                {
                    ESP_LOGI(TAG, "precalentado %s a los %lld ms del arranque", "FALLO", (long long)(local_us() / 1000));
                }
            }
        }
        else
        {
            kdr_cerrar();
            S.pre = PRE_NO;
            S.fa = (kd_enlace_fases_t)
            {
                0
            }
            ;
        }
        primera = false;
        LOCK();
        if ( S.deseo == d )
        {
            S.pre_tarea = false;
            UNLOCK();
            break;
        }
        UNLOCK();
    }
    xEventGroupSetBits(S.fin, FIN_PRE);
    vTaskDelete(NULL);
}

static esp_err_t lanzar_pre(void)   /* con LOCK, y sin trabajador vivo */
{
    xEventGroupClearBits(S.fin, FIN_PRE);
    S.pre_tarea = true;
    if ( xTaskCreate(tarea_pre, "kde_pre", 6144, NULL, 4, NULL) != pdTRUE )
    {
        S.pre_tarea = false;
        S.pre = PRE_FALLO;
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

esp_err_t kd_enlace_precalentar(void)
{
    if ( S.abierto )
    {
        return ESP_OK;
    }   /* ya hay enlace: su tarea prepara la radio */
    asegurar_basicos();
    if ( (NULL == S.mu) || (NULL == S.fin) )
    {
        return ESP_ERR_NO_MEM;
    }
    esp_err_t r = ESP_OK;
    LOCK();
    S.deseo = DESEO_CALIENTE;
    if ( !S.pre_tarea && (PRE_LISTA != S.pre) && (PRE_CURSO != S.pre) )
    {
        kdr_abortar(false);
        S.fa.pre_us = local_us();
        S.pre = PRE_CURSO;
        r = lanzar_pre();
    }
    else if ( S.pre_tarea && (PRE_NO == S.pre) )
    {
        S.pre = PRE_CURSO;   /* un soltar en vuelo: el trabajador lo vera y volvera a subir */
        S.fa.pre_us = local_us();
    }
    UNLOCK();
    return r;
}

bool kd_enlace_radio_lista(void)
{
    return PRE_LISTA == S.pre || (S.abierto && kdr_lista());
}

/* Espera a que acabe la tarea del precalentado; el que abre espera solo lo que falte. */
static void esperar_pre(int max_ms)
{
    for ( int t = 0; S.pre_tarea && t < max_ms; t += 20 )
    {
        if ( S.cerrando )
        {
            kdr_abortar(true);
        }
        vTaskDelay(pdMS_TO_TICKS(20));
    }
}

static esp_err_t radio_lista(void)
{
    esperar_pre(60000);
    if ( S.cerrando )
    {
        return ESP_ERR_INVALID_STATE;
    }
    return kdr_preparar();   /* con el precalentado listo vuelve al instante; si no lo habia (o fallo) lo hace ahora */
}

void kd_enlace_precalentar_soltar(void)
{
    if ( S.abierto || (NULL == S.mu) )
    {
        return;
    }
    LOCK();
    if ( (PRE_NO == S.pre) && !S.pre_tarea )
    {
        UNLOCK();
        return;
    }
    S.deseo = DESEO_FRIO;
    if ( S.pre_tarea )
    {
        kdr_abortar(true);
    }   /* un paso en vuelo se apresura a acabar; el trabajador cierra despues */
    else
    {
        (void)lanzar_pre();
    }
    UNLOCK();
}

static void tarea_orq(void *arg)
{
    (void)arg;
    esp_err_t e = radio_lista();
    if ( ESP_OK != e )
    {
        if ( !S.cerrando )
        {
            S.error = e;
        }
        S.cerrando = true;
        goto fin;
    }
    uint8_t mac[6];
    kdr_mac(mac);
    if ( S.anfitrion )
    {
        snprintf(S.red, sizeof(S.red), KDE_PREFIJO "%s-%02X%02X", S.juego, mac[4], mac[5]);
        e = kdr_ap_abrir(S.red);
        if ( ESP_OK == e )
        {
            e = abrir_socket();
        }
        if ( ESP_OK != e )
        {
            S.error = e;
            S.cerrando = true;
            goto fin;
        }
        while ( !S.cerrando ) vTaskDelay(pdMS_TO_TICKS(100));
        goto fin;
    }

    /* Invitado: buscar, unirse, y si se cae la red, volver a empezar. */
    char prefijo[40];
    snprintf(prefijo, sizeof(prefijo), KDE_PREFIJO "%s-", S.juego);
    bool dentro = false;
    int64_t t_unido = 0;
    if ( abrir_socket() != ESP_OK )
    {
        S.error = ESP_FAIL;
        S.cerrando = true;
        goto fin;
    }
    while ( !S.cerrando )
    {
        if ( !dentro )
        {
            poner_estado(KD_ENLACE_BUSCANDO);
            char ssid[33];
            uint8_t bssid[6];
            int8_t rssi;
            if ( kdr_buscar(prefijo, ssid, bssid, &rssi) != ESP_OK )
            {
                for ( int i = 0; BUSCA_PAUSA_MS / 20 > i && !S.cerrando; i++ )
                {
                    vTaskDelay(pdMS_TO_TICKS(20));
                }
                continue;
            }
            poner_estado(KD_ENLACE_UNIENDO);
            snprintf(S.red, sizeof(S.red), "%s", ssid);
            struct sockaddr_in gw;
            if ( kdr_unir(ssid, bssid, &gw) != ESP_OK )
            {
                for ( int i = 0; 10 > i && !S.cerrando; i++ )
                {
                    vTaskDelay(pdMS_TO_TICKS(100));
                }
                continue;
            }
            LOCK();
            limpiar_link(0);
            S.L[0].addr = gw;
            S.L[0].ult_tx_us = S.L[0].ult_rx_us = 0;
            S.mi_nonce = esp_random() | 1u;
            S.sincronizado = false;
            S.restantes = 0;
            S.yo = 0xFF;
            S.mascara_vista = 0;
            S.sala_cerrada = false;
            S.st.rtt_muestras = 0; S.st.rtt_peor_us = 0; S.rtt_suma = 0;
            S.rtt_ew_us[0] = S.rtt_jit_us[0] = 0;
            S.ult_rtt_ping_us[0] = 0;
            S.ult_hello_us = 0;
            UNLOCK();
            dentro = true;
            t_unido = local_us();
        }
        else
        {
            vTaskDelay(pdMS_TO_TICKS(100));
            kd_enlace_estado_t est = S.estado;
            if ( kdr_sta_cayo() )
            {
                ESP_LOGW(TAG, "el STA perdio la red");
                if ( KD_ENLACE_LISTO == est )
                {
                    poner_estado(KD_ENLACE_PERDIDO);
                }
                kdr_reasociar();   /* primero lo barato; si no vuelve, el temporizador de PERDIDO manda buscar de nuevo */
            }
            if ( (KD_ENLACE_UNIENDO == est && local_us() - t_unido > 8 * 1000000) ||
                (KD_ENLACE_PERDIDO == est && local_us() - S.perdido_desde_us > 10 * 1000000) )
            {
                ESP_LOGW(TAG, "sin partida: vuelvo a buscar");
                bool v = KD_ENLACE_PERDIDO == est;
                dentro = false;
                kdr_cerrar();
                if ( kdr_preparar() != ESP_OK )
                {
                    S.error = ESP_FAIL;
                    break;
                }
                S.venia_de_perdido = v;
            }
        }
    }
fin:
    xEventGroupSetBits(S.fin, FIN_ORQ);
    vTaskDelete(NULL);
}

/* ---- abrir y cerrar -------------------------------------------------------------------------------------------- */

static esp_err_t abrir(const char *juego, bool anfitrion)
{
    if ( S.abierto )
    {
        return ESP_ERR_INVALID_STATE;
    }
    if ( (NULL == juego) || (0 == *juego) )
    {
        return ESP_ERR_INVALID_ARG;
    }
    asegurar_basicos();
    if ( NULL == S.cola )
    {
        S.cola = xQueueCreate(COLA_RX, sizeof(item_t));
    }
    if ( (NULL == S.mu) || (NULL == S.fin) || (NULL == S.cola) )
    {
        return ESP_ERR_NO_MEM;
    }
    xQueueReset(S.cola);
    memset(&S.st, 0, sizeof(S.st));
    S.rtt_suma = 0;
    memset(S.rtt_ew_us, 0, sizeof(S.rtt_ew_us));
    memset(S.rtt_jit_us, 0, sizeof(S.rtt_jit_us));
    memset(S.ult_rtt_ping_us, 0, sizeof(S.ult_rtt_ping_us));
    S.error = ESP_OK;
    LOCK();
    S.deseo = DESEO_CALIENTE;   /* quien abre necesita la radio: un soltar en vuelo se da la vuelta */
    kdr_abortar(false);
    UNLOCK();
    {   /* los tiempos de esta apertura: la pulsacion ahora; la radio (precalentada o no) y el resto, segun avancen */
        kd_enlace_fases_t f = { .pre_us = S.fa.pre_us, .pulsa_us = local_us() };
        S.fa = f;
        S.traza_hecha = false;
        memset(&kdr_tr.ap, 0, sizeof(kdr_tr) - offsetof(kdr_tiempos_t, ap));
    }
    snprintf(S.juego, sizeof(S.juego), "%s", juego);
    S.red[0] = 0;
    S.anfitrion = anfitrion;
    S.cerrando = false;
    S.sock = -1;
    S.desfase_us = 0;
    S.sincronizado = anfitrion;
    S.restantes = 0;
    if ( anfitrion )
    {
        S.yo = 0;
    }
    else
    {
        S.yo = 0xFF;
    }
    S.sala_cerrada = false;
    S.mascara_vista = 0;
    S.ult_hello_us = 0;
    S.venia_de_perdido = false;
    memset(S.L, 0, sizeof(S.L));
    for ( int j = 0; NJ > j; j++ )
    {
        limpiar_link(j);
    }
    asegurar_timer();
    xEventGroupClearBits(S.fin, FIN_ORQ | FIN_RX | FIN_MANT);
    S.abierto = true;
    if ( anfitrion )
    {
        S.estado = KD_ENLACE_ESPERANDO;
    }
    else
    {
        S.estado = KD_ENLACE_BUSCANDO;
    }
    xTaskCreate(tarea_orq, "kde_orq", 6144, NULL, 4, NULL);
    xTaskCreate(tarea_rx, "kde_rx", 4096, NULL, 10, NULL);   /* alta: contesta pongs y recoge paquetes aunque la UI este pintando */
    xTaskCreate(tarea_mant, "kde_mant", 4096, NULL, 8, NULL);
    return ESP_OK;
}

esp_err_t kd_enlace_crear(const char *juego)
{
    return abrir(juego, true);
}
esp_err_t kd_enlace_unirse(const char *juego)
{
    return abrir(juego, false);
}

void kd_enlace_cerrar(void)
{
    if ( !S.abierto )
    {
        kd_enlace_precalentar_soltar();
        return;
    }
    if ( 0 <= S.sock )
    {
        for ( int j = 0; NJ > j; j++ )
        {
            /* The host says goodbye to every guest present; a guest only to the host (link 0). */
            bool a_quien = (0 == j);
            if ( S.anfitrion )
            {
                a_quien = S.L[j].presente;
            }
            if ( (0 != S.L[j].addr.sin_family) && a_quien )
            {
                ctl(j, C_BYE, NULL, 0);
            }
        }
    }
    S.cerrando = true;
    xEventGroupWaitBits(S.fin, FIN_ORQ | FIN_RX | FIN_MANT, pdFALSE, pdTRUE, pdMS_TO_TICKS(20000));
    if ( 0 <= S.sock )
    {
        close(S.sock);
        S.sock = -1;
    }
    kdr_cerrar();
    kdr_abortar(false);
    S.deseo = DESEO_FRIO;
    S.pre = PRE_NO;   /* kdr_cerrar paro la pila: otro kd_enlace_precalentar la vuelve a subir */
    S.fa = (kd_enlace_fases_t)
    {
        0
    }
    ;
    S.abierto = false;
    S.estado = KD_ENLACE_LIBRE;
    S.red[0] = 0;
    if ( NULL != S.cola )
    {
        xQueueReset(S.cola);
    }
}

void kd_enlace_stats(kd_enlace_stats_t *out)
{
    if ( NULL == S.mu )
    {
        memset(out, 0, sizeof(*out));
        return;
    }
    LOCK();
    *out = S.st;
    UNLOCK();
    out->reloj_desfase_us = S.desfase_us;
    out->rssi = kdr_rssi();
}

uint32_t kd_enlace_rtt_us_de(uint8_t j)
{
    if ( NJ <= j )
    {
        return 0;
    }
    return S.rtt_ew_us[j];
}

uint32_t kd_enlace_rtt_us(void)
{
    if ( !S.anfitrion )
    {
        return S.rtt_ew_us[0];
    }
    uint32_t peor = 0;   /* anfitrion: el del invitado mas lento (el que manda en la compensacion) */
    for ( int j = 1; NJ > j; j++ )
    {
        if ( S.L[j].presente && (S.rtt_ew_us[j] > peor) )
        {
            peor = S.rtt_ew_us[j];
        }
    }
    return peor;
}

uint32_t kd_enlace_rtt_ms(void)
{
    uint32_t us = kd_enlace_rtt_us();
    if ( 0 == us )
    {
        return 0;
    }
    else
    {
        return (us + 999) / 1000;
    }
}

uint32_t kd_enlace_jitter_us(void)
{
    if ( !S.anfitrion )
    {
        return S.rtt_jit_us[0];
    }
    uint32_t peor = 0;
    for ( int j = 1; NJ > j; j++ )
    {
        if ( S.L[j].presente && (S.rtt_jit_us[j] > peor) )
        {
            peor = S.rtt_jit_us[j];
        }
    }
    return peor;
}

void kd_enlace_stats_reiniciar(void)
{
    if ( NULL == S.mu )
    {
        return;
    }
    LOCK();
    uint32_t rec = S.st.reconexiones;
    memset(&S.st, 0, sizeof(S.st));
    S.st.reconexiones = rec;
    S.rtt_suma = 0;
    UNLOCK();
}

/* Volcado de depuracion (lo usa la prueba de host). */
void kd_enlace_volcar(const char *quien)
{
    int64_t ahora = local_us();
    LOCK();
    printf("[%s] estado=%d yo=%u rx_ult_us=", quien, (int)S.estado, (unsigned)S.yo);
    for ( int j = 0; NJ > j; j++ )
    {
        if ( S.L[j].ult_rx_us )
        {
            printf("%lld ", (long long)(((ahora - S.L[j].ult_rx_us) / 1000)));
        }
        else
        {
            printf("%lld ", (long long)(-1));
        }
    }
    printf("ms\n");
    for ( int j = 0; NJ > j; j++ )
    {
        printf("  L%d presente=%d tx=%u rx_sig=%u pend:", j, S.L[j].presente, S.L[j].tx_seguro, S.L[j].rx_sig);
        for ( int i = 0; VENTANA > i; i++ )
        {
            if ( S.L[j].pend[i].ocupado )
            {
                printf(" %u(i%u,+%lldms)", S.L[j].pend[i].seq, S.L[j].pend[i].intentos, (long long)((S.L[j].pend[i].prox_us - ahora) / 1000));
            }
        }
        printf(" ooo:");
        for ( int i = 0; VENTANA > i; i++ )
        {
            if ( S.L[j].ooo[i].valido )
            {
                printf(" %u", S.L[j].ooo[i].seq);
            }
        }
        printf("\n");
    }
    UNLOCK();
}
