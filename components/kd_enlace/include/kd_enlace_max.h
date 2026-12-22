/* SPDX-License-Identifier: GPL-3.0-or-later */
/**
 * @file kd_enlace_max.h
 * @brief The link's limits, and the only place they are written: kd_enlace, the game's netcode (net.h) and the
 *        lobby all take them from here.
 *
 * How far the number of Dots can go: the C5's SoftAP takes 15 stations, less the keys ESP-NOW keeps for itself
 * (17 - CONFIG_ESP_WIFI_ESPNOW_MAX_ENCRYPT_NUM, 7 by default in its firmware: 10); lwIP's DHCP server hands out
 * CONFIG_LWIP_DHCPS_MAX_STATION_NUM addresses (8); the list of who is in is a byte whose bit 7 says the room is
 * closed (7 Dots). Kody Kart has six karts.
 */
#ifndef KD_ENLACE_MAX_H_
#define KD_ENLACE_MAX_H_

#ifdef __cplusplus
extern "C" {
#endif

/* ---- Limits ------------------------------------------------------------- */

#define KD_ENLACE_MAX_JUGADORES 6     /**< Dots in a game, the host included */
#define KD_ENLACE_MAX_DATOS     240   /**< bytes in one message, fast or reliable */

#ifdef __cplusplus
}
#endif

#endif /* KD_ENLACE_MAX_H_ */
