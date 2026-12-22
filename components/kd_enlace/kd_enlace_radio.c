/* SPDX-License-Identifier: GPL-3.0-or-later */
/**
 * @file kd_enlace_radio.c
 * @brief kd_enlace_radio: source of kody_kart.
 */
/*
 * La radio de kd_enlace: el UNICO fichero que sabe como se habla con el otro Dot (decision del transporte en
 * docs/planes/2026-11-11-enlace-sdk-0.1.0.md). Cambiar de transporte es reescribir este fichero con la misma interfaz kdr_*
 * (kd_enlace_int.h); el nucleo (kd_enlace.c) solo ve sockets UDP sobre una direccion y no sabe nada de Wi-Fi.
 *
 * Transporte actual: SoftAP en el anfitrion y estacion en el invitado, en la radio del C5, con UDP sobre el lwIP del P4. Va
 * por esp_wifi_* (esp_wifi_remote: cada llamada es una RPC al C5, SECUENCIAL y BLOQUEANTE) y NO por kdrv_wifi, porque el app se compila con
 * CONFIG_KODEOS_WIFI=n (ver el plan: con WIFI=y, AO_Radio adopta la estacion que kodeOS deja aparcada en el C5 y el P4 se cae en
 * wifi_sta_receive; v0.1.0, sin arreglo en develop). De ahi el orden de todo este fichero:
 *   - el enlace con el C5 lo sube AO_Radio (radio_up_request) y la pila remota la arrancamos nosotros (init, modo, start) y
 *     soltamos de inmediato la red que kodeOS tuviera aparcada en el C5;
 *   - un netif durante un escaneo bloqueante es la carrera que dio "0 redes": se escanea sin netif (STA recien arrancada)
 *     y solo despues se une (se crea el netif STA), o se crea el netif AP;
 *   - todo esto lo hace UNA tarea (la de red), nunca dos a la vez y nunca por fotograma.
 */
#include "kd_enlace_int.h"
#include "kd_enlace_max.h"

#include <string.h>

#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/task.h"

#include "kaos.h"
#include "kdrv_radio.h"

static const char *TAG = "kd_enlace_radio";

static volatile bool s_sta_cayo;
static volatile bool s_ap_fuera;
static volatile bool s_ap_dentro;
static volatile int8_t s_rssi;
static esp_netif_t *s_ap_netif;
static esp_netif_t *s_sta_netif;
static bool s_eventos;
static bool s_arrancada;           /* esp_wifi_init + modo STA + start hechos (la pila remota esta arriba) */
static EventGroupHandle_t s_bits;
#define BIT_IP    (1U << 0)
#define BIT_CAIDA (1U << 1)
static uint8_t s_mac[6];
static wifi_ps_type_t s_ps_previo = WIFI_PS_MIN_MODEM;
static bool s_ps_guardado;
static volatile bool s_lista;      /* kdr_preparar ya dejo la radio lista */
static wifi_band_mode_t s_band_before;   /* the band kodeOS left the C5 on, while the link holds it to both */
static volatile bool s_band_saved;
static bool s_diag_said;
static void kdr_band_open(void);
static void kdr_band_close(void);
static volatile bool s_abortar;
kdr_tiempos_t kdr_tr;

/* Cuanto esperar como maximo a que el C5 asiente tras subir el enlace, si la primera RPC resulta lenta (ver kdr_preparar).
 * Es el SETTLE de AO_Radio: ya no es una espera fija, es el tope del caso malo. */
#ifndef KDE_ASIENTO_TOPE_MS
#define KDE_ASIENTO_TOPE_MS 6000
#endif
/* Una primera RPC que tarda mas que esto es que se topo con el C5 asentandose (esp-hosted espera 5 s a cada RPC). */
#define KDE_RPC_LENTA_MS 4000

static inline int64_t ahora_us(void)
{
    return esp_timer_get_time();
}

static void evento_wifi(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg;
    (void)data;
    if ( IP_EVENT == base )
    {
        if ( (IP_EVENT_STA_GOT_IP == id) && s_bits )
        {
            xEventGroupSetBits(s_bits, BIT_IP);
        }
        return;
    }
    if ( WIFI_EVENT != base )
    {
        return;
    }
    switch ( id )
    {
        case WIFI_EVENT_STA_CONNECTED:
            if ( 0 == kdr_tr.assoc )
            {
                kdr_tr.assoc = ahora_us();
            }
            break;
        case WIFI_EVENT_STA_DISCONNECTED:
            s_sta_cayo = true;
            if ( s_bits )
            {
                xEventGroupSetBits(s_bits, BIT_CAIDA);
            }
            break;
        case WIFI_EVENT_AP_STACONNECTED: s_ap_dentro = true; break;
        case WIFI_EVENT_AP_STADISCONNECTED: s_ap_fuera = true; break;
        default: break;
    }
}

bool kdr_sta_cayo(void)
{
    bool v = s_sta_cayo;
    s_sta_cayo = false;
    return v;
}
bool kdr_ap_invitado_se_fue(void)
{
    bool v = s_ap_fuera;
    s_ap_fuera = false;
    return v;
}
bool kdr_ap_invitado_llego(void)
{
    bool v = s_ap_dentro;
    s_ap_dentro = false;
    return v;
}
int8_t kdr_rssi(void)
{
    return s_rssi;
}
void kdr_mac(uint8_t mac[6])
{
    memcpy(mac, s_mac, 6);
}

/* El ahorro de energia del STA (WIFI_PS_MIN_MODEM por defecto) duerme la radio entre balizas y el anfitrion retiene los paquetes hasta
 * la siguiente (DTIM): hasta ~100 ms de espera en el invitado, en sacudidas. Durante la partida va sin ahorro, en los dos Dots (el
 * SoftAP no duerme, pero lo ponemos tambien por si el SDK lo hereda en el modo AP). Se restaura al cerrar: es de kodeOS. */
void kdr_ahorro_apagar(void)
{
    if ( !s_ps_guardado )
    {
        wifi_ps_type_t previo;
        if ( esp_wifi_get_ps(&previo) == ESP_OK )
        {
            s_ps_previo = previo;
            s_ps_guardado = true;
        }
    }
    esp_err_t e = esp_wifi_set_ps(WIFI_PS_NONE);
    wifi_ps_type_t ahora = WIFI_PS_MAX_MODEM;
    (void)esp_wifi_get_ps(&ahora);
    if ( (ESP_OK != e) || (WIFI_PS_NONE != ahora) )
    {
        ESP_LOGW(TAG, "ahorro de energia NO apagado: set_ps=%s, modo=%d", esp_err_to_name(e), (int)ahora);
    }
    else
    {
        ESP_LOGI(TAG, "ahorro de energia del Wi-Fi apagado (antes %d)", (int)s_ps_previo);
    }
}

void kdr_ahorro_restaurar(void)
{
    if ( !s_ps_guardado )
    {
        return;
    }
    (void)esp_wifi_set_ps(s_ps_previo);   /* con la radio ya parada devuelve error: da igual, kodeOS lo fija al arrancarla */
    s_ps_guardado = false;
}

bool kdr_lista(void)
{
    return s_lista;
}
void kdr_abortar(bool si)
{
    s_abortar = si;
}

/* Espera `ms` a trozos de 20 ms; false si se aborta. */
static bool espera_abortable(int ms)
{
    for ( int t = 0; t < ms; t += 20 )
    {
        if ( s_abortar )
        {
            return false;
        }
        vTaskDelay(pdMS_TO_TICKS(20));
    }
    return !s_abortar;
}

/* La pila Wi-Fi remota: bucle de eventos, netif, manejadores, esp_wifi_init (con reintentos: tras subir el enlace el C5 tarda en contestar y
 * esp-hosted espera 5 s a cada RPC), modo STA y start. Sin netif (para poder escanear). El C5 puede traer aun la red de casa que kodeOS
 * dejo aparcada: se suelta ya, antes de que exista un netif al que lleguen sus tramas. */
static kode_status_t wifi_arrancar(void)
{
    if ( s_arrancada )
    {
        return KODE_OK;
    }
    ESP_LOGI(TAG, "arranco la pila Wi-Fi remota");
    if ( NULL == s_bits )
    {
        s_bits = xEventGroupCreate();
        if ( NULL == s_bits )
        {
            return KODE_NO_RESOURCES;
        }
    }
    esp_err_t e = esp_event_loop_create_default();
    if ( (ESP_OK != e) && (ESP_ERR_INVALID_STATE != e) )
    {
        ESP_LOGE(TAG, "bucle de eventos: %s", esp_err_to_name(e));
        return KODE_ERROR;
    }
    e = esp_netif_init();
    if ( ESP_OK != e )
    {
        ESP_LOGE(TAG, "esp_netif_init: %s", esp_err_to_name(e));
        return KODE_ERROR;
    }
    if ( !s_eventos )
    {
        (void)esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID, evento_wifi, NULL, NULL);
        (void)esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP, evento_wifi, NULL, NULL);
        s_eventos = true;
    }
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    for ( int i = 0; 3 > i; i++ )
    {
        e = esp_wifi_init(&cfg);
        if ( ESP_OK == e )
        {
            break;
        }
        ESP_LOGW(TAG, "esp_wifi_init: %s (el C5 no contesta aun)", esp_err_to_name(e));
        if ( s_abortar )
        {
            return KODE_ERROR;
        }
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
    if ( ESP_OK != e )
    {
        return KODE_ERROR;
    }
    if ( (esp_wifi_set_mode(WIFI_MODE_STA) != ESP_OK) || (esp_wifi_start() != ESP_OK) )
    {
        ESP_LOGE(TAG, "la pila remota no arranca");
        (void)esp_wifi_deinit();
        return KODE_ERROR;
    }
    (void)esp_wifi_disconnect();   /* la red que kodeOS tuviera en el C5 */
    vTaskDelay(pdMS_TO_TICKS(300));
    kdr_band_open();
    s_arrancada = true;
    ESP_LOGI(TAG, "pila Wi-Fi remota arriba (STA, sin red)");
    return KODE_OK;
}

/*
 * The arena is on 2.4 GHz (channel KDE_CANAL). kodeOS holds the C5 to the band of the network it joins (kdrv_wifi's
 * band aim), and the C5 still holds it when the app starts: on a Kode whose network is on 5 GHz the SoftAP and the
 * scan of channel KDE_CANAL are refused (ESP_ERR_INVALID_ARG; seen on a Kode with kodeOS 0.1.6 and kode_c5 0.1.3).
 * Both bands while the link is up; the band kodeOS chose goes back when the link closes (kdr_cerrar) or the app leaves
 * (kd_enlace_banda_restaurar). A C5 on both bands or on 2.4 GHz, or one that cannot say its band, is left alone.
 */
static void kdr_band_open(void)
{
    wifi_band_mode_t b = WIFI_BAND_MODE_AUTO;
    if ( (ESP_OK != esp_wifi_get_band_mode(&b)) || (WIFI_BAND_MODE_5G_ONLY != b) )
    {
        return;   /* a C5 with one band, or one already on 2.4 GHz */
    }
    const esp_err_t e = esp_wifi_set_band_mode(WIFI_BAND_MODE_AUTO);
    if ( ESP_OK == e )
    {
        s_band_before = b;
        s_band_saved = true;
        ESP_LOGW(TAG, "the C5 was held to 5 GHz by kodeOS's network: both bands while the game's link is up");
    }
    else
    {
        ESP_LOGE(TAG, "the C5 is held to 5 GHz and will not let go (%s): no SoftAP or scan on channel %d",
                 esp_err_to_name(e), KDE_CANAL);
    }
}

static void kdr_band_close(void)
{
    if ( !s_band_saved )
    {
        return;
    }
    s_band_saved = false;
    const esp_err_t e = esp_wifi_set_band_mode(s_band_before);
    if ( ESP_OK != e )
    {
        ESP_LOGW(TAG, "the C5's band would not go back to 5 GHz only (%s): kodeOS sets it again when it joins",
                 esp_err_to_name(e));
    }
}

void kd_enlace_banda_restaurar(void)
{
    kdr_band_close();
}

esp_err_t kdr_preparar(void)
{
    if ( s_abortar )
    {
        return ESP_ERR_INVALID_STATE;
    }
    ESP_LOGI(TAG, "preparar: lista=%d enlace=%d", (int)s_lista, (int)kdrv_radio_link_up());
    if ( s_lista )
    {
        return ESP_OK;
    }   /* idempotente: ya precalentada (o preparada por el invitado que vuelve a buscar) */
    int64_t t_link = 0;
    bool recien = false;
    if ( !kdrv_radio_link_up() )
    {
        recien = true;
        radio_up_request();
        for ( int i = 0; 2000 > i && !kdrv_radio_link_up(); i++ )
        {   /* hasta 40 s: el C5 tarda unos segundos en subir */
            if ( s_abortar )
            {
                return ESP_ERR_INVALID_STATE;
            }
            vTaskDelay(pdMS_TO_TICKS(20));
        }
        if ( !kdrv_radio_link_up() )
        {
            ESP_LOGE(TAG, "el enlace con el C5 no sube");
            return ESP_ERR_TIMEOUT;
        }
        t_link = ahora_us();
        kdr_tr.link = t_link;
    }
    else if ( 0 == kdr_tr.link )
    {
        kdr_tr.link = ahora_us();   /* el enlace ya estaba (otra app anterior o AO_Radio): sin asentamiento que esperar */
    }
    /* SIN ESPERA FIJA. Antes aqui habia un SETTLE de 6 s a ciegas: el primer arranque de la radio del C5 tardaba ~5,2 s y
     * esp-hosted espera 5 s a cada RPC, asi que pedir WiFi antes daba un Req_WifiInit que caducaba y cuya respuesta tardia
     * desfasaba las lecturas (MAC a cero, "0 redes"). Ahora la primera RPC (wifi_arrancar: init, modo, start) hace de sonda:
     *   - si el C5 ya esta listo contesta en milisegundos y no se espera nada;
     *   - si se topa con el C5 asentandose (tarda >= KDE_RPC_LENTA_MS, o falla), se espera lo que falte del tope clasico para
     *     que cualquier respuesta tardia llegue y se tire ANTES de la lectura de la MAC, y se reintenta. Caso malo = como antes.
     * wifi_arrancar ya reintenta el init, asi que el caso malo es el de siempre, no peor. */
    int64_t t0 = ahora_us();
    kode_status_t rc = wifi_arrancar();
    int64_t dur_ms = (ahora_us() - t0) / 1000;
    if ( recien && (KODE_OK != rc || KDE_RPC_LENTA_MS <= dur_ms) )
    {
        int resto = KDE_ASIENTO_TOPE_MS - (int)((ahora_us() - t_link) / 1000);
        if ( 0 < resto )
        {
            ESP_LOGW(TAG, "la primera RPC tardo %lld ms (rc=%d): el C5 aun asentaba; espero %d ms mas", (long long)dur_ms, (int)rc, resto);
        }
        else
        {
            ESP_LOGW(TAG, "la primera RPC tardo %lld ms (rc=%d): el C5 aun asentaba; espero %d ms mas", (long long)dur_ms, (int)rc, 0);
        }
        if ( (0 < resto) && !espera_abortable(resto) )
        {
            return ESP_ERR_INVALID_STATE;
        }
        if ( KODE_OK != rc )
        {
            rc = wifi_arrancar();
        }
    }
    kdr_tr.settle = ahora_us();
    if ( KODE_OK != rc )
    {
        ESP_LOGE(TAG, "la pila WiFi remota no arranca");
        return ESP_FAIL;
    }
    esp_err_t e = ESP_FAIL;
    for ( int i = 0; 25 > i; i++ )
    {   /* hasta ~5 s: con una respuesta tardia en vuelo las primeras lecturas salen a cero */
        if ( s_abortar )
        {
            return ESP_ERR_INVALID_STATE;
        }
        e = esp_wifi_get_mac(WIFI_IF_STA, s_mac);
        if ( (ESP_OK == e) && ((s_mac[0] | s_mac[1] | s_mac[2] | s_mac[3] | s_mac[4] | s_mac[5]) != 0) )
        {
            break;
        }
        e = ESP_FAIL;
        vTaskDelay(pdMS_TO_TICKS(200));
    }
    if ( ESP_OK != e )
    {
        ESP_LOGE(TAG, "MAC: %s", esp_err_to_name(e));
        return e;
    }
    kdr_tr.wifi = ahora_us();
    s_lista = true;
    ESP_LOGI(TAG, "radio lista (enlace %lld ms, primera RPC %lld ms, wifi %lld ms), MAC %02x:%02x:%02x:%02x:%02x:%02x",
             (long long)(kdr_tr.link / 1000), (long long)dur_ms, (long long)(kdr_tr.wifi / 1000), s_mac[0], s_mac[1], s_mac[2],
             s_mac[3], s_mac[4], s_mac[5]);
    return ESP_OK;
}

/* What the C5 holds that decides which channels are legal: its country and its band. One line, once a link. */
static void kdr_diag(const char *donde)
{
    if ( s_diag_said )
    {
        return;
    }
    s_diag_said = true;
    wifi_country_t c = { 0 };
    wifi_band_mode_t b = (wifi_band_mode_t)0;
    wifi_mode_t m = WIFI_MODE_NULL;
    const esp_err_t ec = esp_wifi_get_country(&c);
    const esp_err_t eb = esp_wifi_get_band_mode(&b);
    const esp_err_t em = esp_wifi_get_mode(&m);
    char cc[3] = { 0 };
    (void)memcpy(cc, c.cc, 2);
    ESP_LOGW(TAG, "diag %s: country '%s' schan %u nchan %u policy %d (%s); band mode %d (%s); mode %d (%s)", donde, cc,
             (unsigned)c.schan, (unsigned)c.nchan, (int)c.policy, esp_err_to_name(ec), (int)b, esp_err_to_name(eb),
             (int)m, esp_err_to_name(em));
}

esp_err_t kdr_ap_abrir(const char *ssid)
{
    (void)esp_wifi_stop();
    if ( NULL != s_ap_netif )
    {
        esp_netif_destroy_default_wifi(s_ap_netif);
        s_ap_netif = NULL;
    }
    if ( NULL != s_sta_netif )
    {
        esp_netif_destroy_default_wifi(s_sta_netif);
        s_sta_netif = NULL;
    }
    s_ap_netif = esp_netif_create_default_wifi_ap();
    if ( NULL == s_ap_netif )
    {
        return ESP_FAIL;
    }
    wifi_config_t wc = { 0 };
    snprintf((char *)wc.ap.ssid, sizeof(wc.ap.ssid), "%s", ssid);
    wc.ap.ssid_len = (uint8_t)strlen(ssid);
    wc.ap.channel = KDE_CANAL;
    wc.ap.max_connection = KD_ENLACE_MAX_JUGADORES - 1;   /* every Dot but the host */
    wc.ap.authmode = WIFI_AUTH_OPEN;
    esp_err_t e = esp_wifi_set_mode(WIFI_MODE_AP);
    if ( ESP_OK == e )
    {
        e = esp_wifi_set_config(WIFI_IF_AP, &wc);
    }
    if ( ESP_OK == e )
    {
        e = esp_wifi_start();
    }
    if ( ESP_OK != e )
    {
        ESP_LOGE(TAG, "SoftAP: %s", esp_err_to_name(e));
        kdr_diag("SoftAP");
        return e;
    }
    esp_netif_ip_info_t ip;
    if ( esp_netif_get_ip_info(s_ap_netif, &ip) == ESP_OK )
    {
        ESP_LOGI(TAG, "SoftAP '%s' en el canal %d, " IPSTR, ssid, KDE_CANAL, IP2STR(&ip.ip));
    }
    kdr_ahorro_apagar();
    kdr_tr.ap = ahora_us();
    return ESP_OK;
}

esp_err_t kdr_buscar(const char *prefijo, char *ssid_out, uint8_t bssid_out[6], int8_t *rssi)
{
    static int intento;
    intento++;
    /* Dirigido al canal de la arena (~0,2 s: el SoftAP contesta al sondeo en milisegundos, no hace falta una espera larga). El barrido
     * completo (13 canales, ~2 s bloqueando el canal RPC) solo cada 16.o intento y nunca en los primeros 8: el anfitrion siempre esta en
     * el canal de la arena, asi que el barrido solo es la red de seguridad. */
    wifi_scan_config_t sc = { .show_hidden = false, .scan_type = WIFI_SCAN_TYPE_ACTIVE,
                              .channel = KDE_CANAL };
    if ( (8 < intento) && (0 == intento % 16) )
    {
        sc.channel = 0;   /* now and then, every channel */
    }
    sc.scan_time.active.min = 60;
    sc.scan_time.active.max = 160;
    esp_err_t e = esp_wifi_scan_start(&sc, true);   /* bloquea ~0,2 s y ocupa el canal RPC */
    if ( ESP_OK != e )
    {
        ESP_LOGW(TAG, "scan_start: %s", esp_err_to_name(e));
        kdr_diag("scan");
        return e;
    }
    uint16_t num = 0;
    (void)esp_wifi_scan_get_ap_num(&num);
    if ( (0 != num) || (intento % 10 == 1) )
    {
        ESP_LOGI(TAG, "escaneo %d del canal %d: %u redes", intento, sc.channel, (unsigned)num);
    }
    if ( 0 == num )
    {
        return ESP_ERR_NOT_FOUND;
    }
    if ( 16 < num )
    {
        num = 16;
    }
    wifi_ap_record_t recs[16];
    uint16_t got = num;
    e = esp_wifi_scan_get_ap_records(&got, recs);
    if ( ESP_OK != e )
    {
        return e;
    }
    for ( int i = 0; i < got && 6 > i; i++ )
    {
        ESP_LOGI(TAG, "  red '%s' ch%d %d dBm", (const char *)recs[i].ssid, recs[i].primary, recs[i].rssi);
    }
    int mejor = -1;
    size_t pl = strlen(prefijo);
    for ( int i = 0; i < got; i++ )
    {
        if ( strncmp((const char *)recs[i].ssid, prefijo, pl) != 0 )
        {
            continue;
        }
        if ( (0 > mejor) || (recs[i].rssi > recs[mejor].rssi) )
        {
            mejor = i;
        }
    }
    if ( 0 > mejor )
    {
        return ESP_ERR_NOT_FOUND;
    }
    /* Tal cual se oyo: nunca se reconstruye el SSID con un formato. */
    memcpy(ssid_out, recs[mejor].ssid, 33);
    ssid_out[32] = 0;
    memcpy(bssid_out, recs[mejor].bssid, 6);
    *rssi = recs[mejor].rssi;
    kdr_tr.scan = ahora_us();
    return ESP_OK;
}

esp_err_t kdr_unir(const char *ssid, const uint8_t bssid[6], struct sockaddr_in *gw)
{
    kdr_tr.assoc = 0;
    /* Se une por partes para poder fijar canal y BSSID (kdrv_wifi_connect() de v0.1.0 no deja): pila parada, netif STA, pila arrancada
     * (el netif tiene que existir antes del START para oir el STA_START), la red de la arena con su canal y su BSSID (sin escanear
     * otra vez), connect, y se espera la direccion del DHCP del anfitrion o la caida. */
    kode_status_t rc = KODE_OK;
    (void)esp_wifi_disconnect();
    (void)esp_wifi_stop();
    if ( NULL != s_ap_netif )
    {
        esp_netif_destroy_default_wifi(s_ap_netif);
        s_ap_netif = NULL;
    }
    if ( NULL == s_sta_netif )
    {
        s_sta_netif = esp_netif_create_default_wifi_sta();
    }
    if ( NULL == s_sta_netif )
    {
        rc = KODE_ERROR;
    }
    if ( (KODE_OK == rc) && (esp_wifi_set_mode(WIFI_MODE_STA) != ESP_OK || esp_wifi_start() != ESP_OK) )
    {
        rc = KODE_ERROR;
    }
    if ( KODE_OK == rc )
    {
        wifi_config_t wc = { 0 };
        size_t n = strnlen(ssid, sizeof(wc.sta.ssid));
        memcpy(wc.sta.ssid, ssid, n);
        wc.sta.channel = KDE_CANAL;
        wc.sta.bssid_set = true;
        memcpy(wc.sta.bssid, bssid, 6);
        wc.sta.threshold.authmode = WIFI_AUTH_OPEN;
        xEventGroupClearBits(s_bits, BIT_IP | BIT_CAIDA);
        if ( (esp_wifi_set_config(WIFI_IF_STA, &wc) != ESP_OK) || (esp_wifi_connect() != ESP_OK) )
        {
            rc = KODE_ERROR;
        }
        else
        {
            EventBits_t b = xEventGroupWaitBits(s_bits, BIT_IP | BIT_CAIDA, pdFALSE, pdFALSE, pdMS_TO_TICKS(15000));
            if ( !(b & BIT_IP) )
            {
                (void)esp_wifi_disconnect();
                if ( b & BIT_CAIDA )
                {
                    rc = KODE_DENIED;
                }
                else
                {
                    rc = KODE_TIMEOUT;
                }
            }
        }
    }
    if ( KODE_OK != rc )
    {
        ESP_LOGW(TAG, "unir '%s': %d", ssid, (int)rc);
        return ESP_FAIL;
    }
    s_sta_cayo = false;
    kdr_ahorro_apagar();   /* sin ahorro: el ahorro de energia del STA anade hasta 100 ms de espera */
    wifi_ap_record_t ap;
    if ( esp_wifi_sta_get_ap_info(&ap) == ESP_OK )
    {
        s_rssi = ap.rssi;
    }
    else
    {
        s_rssi = 0;
    }
    esp_netif_t *n = s_sta_netif;
    esp_netif_ip_info_t ip;
    if ( (NULL == n) || (esp_netif_get_ip_info(n, &ip) != ESP_OK) || (0 == ip.gw.addr) )
    {
        return ESP_FAIL;
    }
    memset(gw, 0, sizeof(*gw));
    gw->sin_family = AF_INET;
    gw->sin_addr.s_addr = ip.gw.addr;   /* el anfitrion es la pasarela: nunca se escribe a mano */
    gw->sin_port = htons(KDE_PUERTO);
    kdr_tr.ip = ahora_us();
    return ESP_OK;
}

void kdr_reasociar(void)
{
    (void)esp_wifi_connect();
}

void kdr_cerrar(void)
{
    kdr_ahorro_restaurar();
    if ( s_arrancada )
    {
        kdr_band_close();
        (void)esp_wifi_disconnect();
        vTaskDelay(pdMS_TO_TICKS(200));   /* que la caida llegue al netif antes de quitar el driver */
        (void)esp_wifi_stop();
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    if ( NULL != s_ap_netif )
    {
        esp_netif_destroy_default_wifi(s_ap_netif);
        s_ap_netif = NULL;
    }
    if ( NULL != s_sta_netif )
    {
        esp_netif_destroy_default_wifi(s_sta_netif);
        s_sta_netif = NULL;
    }
    if ( s_arrancada )
    {
        (void)esp_wifi_deinit();
        s_arrancada = false;
    }
    s_sta_cayo = s_ap_fuera = s_ap_dentro = false;
    s_diag_said = false;
    s_lista = false;   /* la pila se ha parado: la proxima kdr_preparar la arranca otra vez (el enlace SDIO sigue arriba) */
    memset(&kdr_tr, 0, sizeof(kdr_tr));
}
