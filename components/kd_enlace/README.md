# kd_enlace

The Dot-to-Dot link of the multiplayer games: up to **6 Dots** in a star (the host is player 0, the guests 1 to 5; `kd_enlace_max.h` holds the number), with a **fast** channel (no guarantee, the latest wins), a **reliable** channel (arrives, in order) and a **common clock**. Its names are Spanish, as in the games it came from (`enlace` is link, `anfitrion` host, `invitado` guest, `rapido` fast, `seguro` reliable).

## How it works

- **Inside the app, with no SDK patch.** `AO_Radio` (`CONFIG_KODEOS_RADIO=y`) brings up the SDIO link to the C5. The remote Wi-Fi stack, the host's SoftAP and the guest's scan and join are this component's, with `esp_wifi_*` from one task, all in `kd_enlace_radio.c` (the `kdr_*` calls of `kd_enlace_int.h`). The core, `kd_enlace.c`, only sees UDP sockets: in a race there is no RPC to the C5.
- **The game's network:** the host raises an open `KODE-<game>-<4 hex of the MAC>` on channel 6 (2.4 GHz), up to 5 clients. A guest scans channel 6 (a full sweep now and then) and joins with the channel and BSSID fixed. A guest that restarts gets its number back.
- **The C5's first answer** is the probe: when it answers in milliseconds nothing waits; when it is slow or fails, the link waits for the rest of a 6 s ceiling and tries again.
- **Warm-up.** `kd_enlace_precalentar()` brings the SDIO link and the Wi-Fi stack up in the background, 150 ms after the call so the first screen is painted; it is idempotent. `kd_enlace_crear()` and `kd_enlace_unirse()` wait only for what is missing. `kd_enlace_precalentar_soltar()` stops it.
- **DHCP** skips the ARP probe of the offered address (`CONFIG_LWIP_DHCP_DOES_NOT_CHECK_OFFERED_IP=y`): the network is the game's own and only the host hands addresses out.
- **Timing log.** On reaching READY, one line with the phases in ms (warm-up, press, radio, Wi-Fi, AP, scan, association, IP, hello, ready); the same instants with `kd_enlace_fases()`.

## The app's settings (`sdkconfig.defaults`)

```
CONFIG_KODEOS_RADIO=y
CONFIG_KODEOS_WIFI=n     # on purpose: with y, AO_Radio adopts the network kodeOS left on the C5
CONFIG_KODEOS_NET=n
CONFIG_KODEOS_BLE=n
CONFIG_ESP_WIFI_SOFTAP_SUPPORT=y
CONFIG_LWIP_DHCP_DOES_NOT_CHECK_OFFERED_IP=y
CONFIG_LWIP_UDP_RECVMBOX_SIZE=32   # five guests' packets can land together
```

## The calls (`kd_enlace.h`)

- Open and close: `kd_enlace_precalentar()`, `kd_enlace_crear()` (host), `kd_enlace_unirse()` (guest), `kd_enlace_cerrar_sala()`, `kd_enlace_cerrar()`.
- State: `kd_enlace_estado()`, `kd_enlace_yo()`, `kd_enlace_soy_anfitrion()`, `kd_enlace_presente()`, `kd_enlace_jugadores()`, `kd_enlace_red()`, `kd_enlace_ultimo_error()`.
- Sending: `kd_enlace_rapido()` and `kd_enlace_rapido_a()` (fast), `kd_enlace_seguro()` and `kd_enlace_seguro_a()` (reliable).
- Receiving: `kd_enlace_al_recibir()` and `kd_enlace_al_evento()` register the callbacks; `kd_enlace_servir()` delivers them on the caller's thread.
- Clock and quality: `kd_enlace_ahora_us()` (the common clock), `kd_enlace_rtt_ms()`, `kd_enlace_rtt_us()`, `kd_enlace_jitter_us()`, `kd_enlace_stats()`.

The header documents each call.
