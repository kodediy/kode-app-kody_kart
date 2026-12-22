/* SPDX-License-Identifier: GPL-3.0-or-later */
/**
 * @file kd_enlace_int.h
 * @brief kd_enlace_int: header of kody_kart.
 */
/* Interno de kd_enlace: la parte de radio (kd_enlace_radio.c) que usa el nucleo (kd_enlace.c). No es API. */
#ifndef KD_ENLACE_INT_H_
#define KD_ENLACE_INT_H_

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"
#include "lwip/sockets.h"

#ifdef __cplusplus
extern "C" {
#endif

#define KDE_CANAL        6              /* 2,4 GHz, canal fijo de la arena: el invitado busca solo en el */
#ifndef KDE_PUERTO
#define KDE_PUERTO       5555
#endif
#define KDE_PREFIJO      "KODE-"

/* Tiempos de las fases de la radio, en microsegundos de esp_timer (desde el arranque de la app); 0 = no ocurrio. Los pone
 * kd_enlace_radio.c (en la prueba de host, la radio simulada) y los lee kd_enlace.c para el registro de tiempos. */
typedef struct {
    int64_t link;     /* el enlace SDIO con el C5 arriba */
    int64_t settle;   /* fin de la espera de asentamiento del C5 (= link si no hizo falta esperar) */
    int64_t wifi;     /* pila WiFi remota arrancada y MAC leida */
    int64_t ap;       /* anfitrion: SoftAP en marcha */
    int64_t scan;     /* invitado: el escaneo oyo la red del anfitrion */
    int64_t assoc;    /* invitado: asociado (WIFI_EVENT_STA_CONNECTED) */
    int64_t ip;       /* invitado: con direccion (kdr_unir ha vuelto) */
} kdr_tiempos_t;
extern kdr_tiempos_t kdr_tr;

/**
 * @brief Sube el enlace con el C5 y deja la pila WiFi remota arrancada (STA sin netif). Bloquea hasta
 *     ~40 s. IDEMPOTENTE: con la radio ya preparada vuelve al instante. Sin espera fija: la primera RPC al
 *     C5 hace de sonda (ver kd_enlace_radio.c).
 * @return The result.
 */
esp_err_t kdr_preparar(void);
/**
 * @brief true si kdr_preparar ya dejo la radio lista (y nadie la ha cerrado).
 * @return The result.
 */
bool kdr_lista(void);
/**
 * @brief Aborta (true) las esperas largas de kdr_preparar para que una tarea que la espera pueda
 *     acabar; false lo rearma.
 * @param si The si.
 */
void kdr_abortar(bool si);
/**
 * @brief MAC de la radio (STA) para el nombre de la red.
 * @param mac The mac.
 */
void kdr_mac(uint8_t mac[6]);
/**
 * @brief Host: an open SoftAP on KDE_CANAL, for every Dot but the host (kd_enlace_max.h).
 * @param ssid The ssid.
 * @return The result.
 */
esp_err_t kdr_ap_abrir(const char *ssid);
/**
 * @brief Invitado: escaneo dirigido al canal de la arena; ssid_out recibe la red de mas senal que
 *     empiece por `prefijo`.
 * @param prefijo The prefijo.
 * @param ssid_out The ssid out.
 * @param bssid_out The bssid out.
 * @param rssi The rssi.
 * @return The result.
 */
esp_err_t kdr_buscar(const char *prefijo, char *ssid_out, uint8_t bssid_out[6], int8_t *rssi);
/**
 * @brief Invitado: entra en la red y espera direccion. gw recibe la pasarela (el anfitrion).
 * @param ssid The ssid.
 * @param bssid The bssid.
 * @param gw The gw.
 * @return The result.
 */
esp_err_t kdr_unir(const char *ssid, const uint8_t bssid[6], struct sockaddr_in *gw);
/**
 * @brief Sin ahorro de energia del Wi-Fi mientras dura la partida (guarda el modo anterior la primera
 *     vez) y su restauracion.
 */
void kdr_ahorro_apagar(void);
/**
 * @brief kdr ahorro restaurar.
 */
void kdr_ahorro_restaurar(void);
/**
 * @brief Invitado: pide al C5 que vuelva a asociar tras una caida (no bloquea mas que la RPC).
 */
void kdr_reasociar(void);
/**
 * @brief Banderas puestas por los eventos de WiFi, que la tarea de red lee y borra.
 * @return The result.
 */
bool kdr_sta_cayo(void);
/**
 * @brief kdr ap invitado se fue.
 * @return The result.
 */
bool kdr_ap_invitado_se_fue(void);
/**
 * @brief kdr ap invitado llego.
 * @return The result.
 */
bool kdr_ap_invitado_llego(void);
/**
 * @brief kdr rssi.
 * @return The result.
 */
int8_t kdr_rssi(void);
/**
 * @brief kdr cerrar.
 */
void kdr_cerrar(void);

#ifdef __cplusplus
}
#endif

#endif /* KD_ENLACE_INT_H_ */
