/* SPDX-License-Identifier: GPL-3.0-or-later */
/**
 * @file kd_enlace.h
 * @brief El enlace Dot a Dot: una partida entre dos Kode Dots, con dos canales y un reloj comun.
 *
 * Un Dot crea la partida (anfitrion: SoftAP propio `KODE-<juego>-<4 hex de la MAC>`) y los demas se unen (invitados:
 * buscan esa red y entran). Hasta KD_ENLACE_MAX_JUGADORES Dots (6), en estrella: el anfitrion es el jugador 0, los invitados
 * son el 1 al 5 por orden de llegada (el numero se mantiene si un invitado se reinicia y vuelve). Lo que un invitado manda a otro
 * pasa por el anfitrion, que lo reenvia. Por encima va UDP en el canal fijo de la arena. Dos canales:
 *   - rapido: sin garantia, el ultimo manda (lo viejo que llega tarde se tira). Para posiciones, pelotas, cursores.
 *   - seguro: llega siempre y EN ORDEN, o el enlace se da por perdido. Para turnos, jugadas, resultados.
 * Todo `tipo` de 0 a 255 es del juego (lo del enlace va aparte, en la cabecera).
 *
 * HILOS. Las llamadas de envio vuelven al instante (no esperan ACK) y se pueden hacer desde cualquier hilo. El
 * callback de recepcion se llama SIEMPRE en el hilo de la UI (el de LVGL, desde un lv_timer que corre en cada
 * pasada de kscreen_tick), nunca desde la tarea de red: dentro se puede tocar LVGL. Por eso `kd_enlace_al_recibir`,
 * `kd_enlace_crear` y `kd_enlace_unirse` se llaman desde el hilo de la UI. Con `kd_enlace_servir()` se puede
 * vaciar la cola a mano en el mismo hilo (por ejemplo al principio de cada fotograma de un juego).
 *
 * EL C5. El canal RPC del C5 es secuencial y bloqueante: el enlace solo habla con el al crear, buscar y unirse (y
 * al cerrar). En partida todo va por sockets (UDP en el P4). La app NO debe llamar a esp_wifi_* ni pedir wifi por
 * su cuenta mientras el enlace este abierto.
 */
#ifndef KD_ENLACE_H_
#define KD_ENLACE_H_

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"
#include "kd_enlace_max.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Destino "todos los demas" (el emisor no se incluye). */
#define KD_ENLACE_TODOS 0xFF

typedef enum {
    KD_ENLACE_LIBRE,       /**< cerrado */
    KD_ENLACE_ESPERANDO,   /**< anfitrion: red propia arriba, esperando al invitado */
    KD_ENLACE_BUSCANDO,    /**< invitado: buscando la red del anfitrion (reintenta solo hasta cerrar) */
    KD_ENLACE_UNIENDO,     /**< invitado: dentro de la red, presentandose y alineando relojes */
    KD_ENLACE_LISTO,       /**< hay partida (anfitrion: al menos un invitado dentro): se puede enviar, el reloj comun es valido */
    KD_ENLACE_PERDIDO,     /**< estuvo listo y el otro (anfitrion: el ultimo invitado) dejo de contestar; vuelve solo si regresa */
} kd_enlace_estado_t;

/**
 * Se llama en el hilo de la UI por cada mensaje de otro Dot.
 * @param tipo  el `tipo` con que se envio
 * @param de    numero del jugador que lo envio (0 = anfitrion)
 * @param datos el contenido (valido solo durante la llamada)
 */
typedef void (*kd_enlace_cb_t)(uint8_t tipo, uint8_t de, const void *datos, uint16_t len, void *ctx);

typedef enum {
    KD_ENLACE_EV_ENTRA,         /**< `jugador` ha entrado en la partida (tambien al reunirse tras reiniciarse) */
    KD_ENLACE_EV_SALE,          /**< `jugador` se ha ido (o ha dejado de contestar) */
    KD_ENLACE_EV_SALA_CERRADA,  /**< el anfitrion ha cerrado la sala: la partida empieza con los que hay (jugador = 0) */
} kd_enlace_evento_t;

/** Se llama en el hilo de la UI. En un invitado, los ENTRA de los demas llegan en cuanto esta LISTO (hasta ~250 ms). */
typedef void (*kd_enlace_evento_cb_t)(kd_enlace_evento_t ev, uint8_t jugador, void *ctx);

/** Estadisticas del enlace desde que se abrio (o desde kd_enlace_stats_reiniciar). Tiempos en microsegundos. */
typedef struct {
    uint32_t rtt_ultimo_us;
    uint32_t rtt_medio_us;
    uint32_t rtt_mejor_us;
    uint32_t rtt_peor_us;
    uint32_t rtt_muestras;
    uint32_t rapidos_tx, rapidos_rx;
    uint32_t rapidos_viejos;     /**< rapidos que llegaron fuera de turno y se tiraron */
    uint32_t seguros_tx;         /**< mensajes seguros enviados (una vez cada uno) */
    uint32_t seguros_rx;         /**< mensajes seguros entregados al callback, en orden */
    uint32_t seguros_reenvios;   /**< retransmisiones */
    uint32_t seguros_desordenados; /**< llegaron antes de tiempo: se guardaron y se entregaron en orden */
    uint32_t seguros_repetidos;  /**< duplicados descartados */
    uint32_t seguros_perdidos;   /**< abandonados tras agotar los reintentos (el enlace pasa a PERDIDO) */
    uint32_t reconexiones;       /**< veces que se volvio a LISTO tras un PERDIDO */
    int64_t  reloj_desfase_us;   /**< invitado: lo que se suma al reloj local para tener el comun */
    int8_t   rssi;               /**< invitado: senal de la ultima asociacion (0 si no se sabe) */
} kd_enlace_stats_t;

/**
 * @brief Precalienta la radio: sube el enlace con el C5 y arranca la pila WiFi remota EN SEGUNDO PLANO
 *     (una tarea propia; no bloquea la UI),
 * para que el kd_enlace_crear / kd_enlace_unirse de despues ya encuentren la radio lista y esperen
 *     solo lo que falte. Llamar en cuanto
 * el juego abre su portada o su sala (desde el hilo de la UI); kd_sala_abrir ya lo hace. IDEMPOTENTE:
 *     con el precalentado en curso, o
 * hecho, o con el enlace abierto, no hace nada. No levanta ninguna red: el SoftAP sale con
 *     kd_enlace_crear, para que un Dot que aun
 * esta en la portada no aparezca como partida de nadie. Un fallo se reintenta solo al crear o unirse.
 * @return The result.
 */
esp_err_t kd_enlace_precalentar(void);
/**
 * @brief Suelta un precalentado que no se va a usar (el jugador eligio "un Dot"): para la pila WiFi.
 *     Con el enlace abierto no hace nada.
 */
void kd_enlace_precalentar_soltar(void);
/**
 * @brief Esta la radio lista (precalentada, o con el enlace abierto y ya preparada)?
 * @return The result.
 */
bool kd_enlace_radio_lista(void);

/**
 * @brief Anfitrion: levanta la red propia. Vuelve al instante; el progreso se ve con
 *     kd_enlace_estado().
 * @param juego The juego.
 * @return The result.
 */
esp_err_t kd_enlace_crear(const char *juego);

/**
 * @brief Invitado: busca la red `KODE-<juego>-xxxx` y entra. Vuelve al instante.
 * @param juego The juego.
 * @return The result.
 */
esp_err_t kd_enlace_unirse(const char *juego);

/**
 * @brief Cierra el enlace y suelta la radio. Bloquea unos cientos de ms. Idempotente.
 */
void kd_enlace_cerrar(void);

/**
 * @brief kd enlace estado.
 * @return The result.
 */
kd_enlace_estado_t kd_enlace_estado(void);
/**
 * @brief kd enlace soy anfitrion.
 * @return The result.
 */
bool kd_enlace_soy_anfitrion(void);

/**
 * @brief Nombre de la red propia (anfitrion) o a la que se ha unido (invitado); "" si no hay.
 * @return The result.
 */
const char *kd_enlace_red(void);

/**
 * @brief Canal rapido: sin garantia, el ultimo manda. No bloquea.
 * @return ESP_ERR_INVALID_STATE si no hay partida (estado distinto de LISTO) o el destino no esta,
 *     ESP_ERR_INVALID_SIZE si pasa de 240.
 * @param tipo The tipo.
 * @param d The d.
 * @param len The len.
 */
esp_err_t kd_enlace_rapido(uint8_t tipo, const void *d, uint16_t len);
/**
 * @brief kd enlace rapido a.
 * @param dest The dest.
 * @param tipo The tipo.
 * @param d The d.
 * @param len The len.
 * @return The result.
 */
esp_err_t kd_enlace_rapido_a(uint8_t dest, uint8_t tipo, const void *d, uint16_t len);

/**
 * @brief Canal seguro: llega y en orden, o el enlace pasa a PERDIDO. No bloquea (encola y las
 *     retransmisiones las lleva la
 * tarea del enlace).
 * @return ESP_ERR_NO_MEM si hay 8 mensajes sin confirmar (reintentar en el siguiente fotograma),
 * ESP_ERR_INVALID_STATE si no hay partida, ESP_ERR_INVALID_SIZE si pasa de 240.
 * @param tipo The tipo.
 * @param d The d.
 * @param len The len.
 */
esp_err_t kd_enlace_seguro(uint8_t tipo, const void *d, uint16_t len);
/**
 * @brief Seguro a un jugador o a KD_ENLACE_TODOS. Con varios destinos, o caben en todos o no sale a
 *     ninguno. El orden es por
 * emisor: lo que A manda a B llega en el orden en que A lo mando.
 * @param dest The dest.
 * @param tipo The tipo.
 * @param d The d.
 * @param len The len.
 * @return The result.
 */
esp_err_t kd_enlace_seguro_a(uint8_t dest, uint8_t tipo, const void *d, uint16_t len);
/**
 * @brief Registra el receptor (uno solo; NULL lo quita). Llamar desde el hilo de la UI.
 * @param cb The cb.
 * @param ctx The ctx.
 */
void kd_enlace_al_recibir(kd_enlace_cb_t cb, void *ctx);
/**
 * @brief Registra el aviso de jugadores que entran, salen o de sala cerrada (uno solo). Hilo de la UI.
 * @param cb The cb.
 * @param ctx The ctx.
 */
void kd_enlace_al_evento(kd_enlace_evento_cb_t cb, void *ctx);

/**
 * @brief Cuantos Dots hay en la partida ahora, yo incluido (anfitrion solo = 1).
 * @return The result.
 */
uint8_t kd_enlace_jugadores(void);
/**
 * @brief Mi numero de jugador: 0 = anfitrion, 1..5 = invitados. 0xFF si aun no lo se (invitado antes
 *     de LISTO).
 * @return The result.
 */
uint8_t kd_enlace_yo(void);
/**
 * @brief Esta el jugador `j` en la partida?
 * @param j The j.
 * @return The result.
 */
bool kd_enlace_presente(uint8_t j);
/**
 * @brief Anfitrion: cierra la sala (no entra nadie mas) y avisa a los invitados. "Start" con los que
 *     haya.
 * @return The result.
 */
esp_err_t kd_enlace_cerrar_sala(void);
/**
 * @brief kd enlace sala cerrada.
 * @return The result.
 */
bool kd_enlace_sala_cerrada(void);
/**
 * @brief Ultimo fallo al levantar la radio (ESP_OK si no lo hubo); si hay uno, el estado vuelve a
 *     LIBRE.
 * @return The result.
 */
esp_err_t kd_enlace_ultimo_error(void);
/**
 * @brief Gives the C5 back the band kodeOS left it on, if the link moved it to both bands (a Kode whose network is on
 *     5 GHz). kd_enlace_cerrar already does; call it before kode_sys_exit_to_os(), which leaves without closing the
 *     link. Idempotent; any thread.
 */
void kd_enlace_banda_restaurar(void);

/**
 * @brief Entrega ahora los mensajes y avisos pendientes al callback. Solo desde el hilo de la UI.
 */
void kd_enlace_servir(void);

/**
 * @brief Reloj comun en microsegundos: igual en los dos Dots con el error de la ultima sincronizacion.
 *     Valido en LISTO.
 * @return The result.
 */
int64_t kd_enlace_ahora_us(void);

/**
 * @brief kd enlace stats.
 * @param out The out.
 */
void kd_enlace_stats(kd_enlace_stats_t *out);

/**
 * @brief Latencia de ida y vuelta del enlace, suavizada (media movil de 1/4 sobre los pings, uno cada
 *     200 ms como mucho aunque haya
 * trafico de juego). Invitado: la del anfitrion. Anfitrion: la del invitado mas lento. Mide red + la
 *     tarea de recepcion del otro
 * Dot, NO el retardo de entrega a tu callback (hasta ~5 ms del temporizador de kd_enlace_servir) ni el
 *     de pintado. La ida sola
 * es aproximadamente la mitad. 0 = aun sin muestra (primeros ~200 ms tras LISTO).
 * @return The result.
 */
uint32_t kd_enlace_rtt_us(void);
/**
 * @brief kd_enlace_rtt_us() en milisegundos, redondeado hacia arriba (0 = sin muestra). Para
 *     compensar: lo que ves del otro Dot tiene
 * rtt_ms/2 de antiguedad mas lo que tarde en pintarse.
 * @return The result.
 */
uint32_t kd_enlace_rtt_ms(void);
/**
 * @brief RTT suavizado con el jugador `j` (anfitrion: cada invitado; invitado: solo el 0).
 * @param j The j.
 * @return The result.
 */
uint32_t kd_enlace_rtt_us_de(uint8_t j);
/**
 * @brief Desviacion media del RTT (jitter), suavizada, en microsegundos; mismo criterio que
 *     kd_enlace_rtt_us().
 * @return The result.
 */
uint32_t kd_enlace_jitter_us(void);
/**
 * @brief kd enlace stats reiniciar.
 */
void kd_enlace_stats_reiniciar(void);
/**
 * Instantes (microsegundos de esp_timer, desde el arranque de la app; 0 = no ocurrio) de cada fase de la ultima apertura, para medir en
 * placa. Al llegar a LISTO el enlace los escribe tambien en el registro: `kd_enlace t[arranque, ms] ...` y `kd_enlace t[pulsacion, ms] ...`
 * (este ultimo relativo a Crear/Unirse: negativo = la fase ya estaba hecha, o sea, precalentada). Orden: pre <= radio <= settle <= wifi
 * <= ap (anfitrion) | scan <= assoc <= ip (invitado) <= hola <= listo; `pulsa` cae donde sea respecto a las de la radio.
 */
typedef struct {
    int64_t pre_us;      /**< kd_enlace_precalentar */
    int64_t pulsa_us;    /**< kd_enlace_crear / kd_enlace_unirse */
    int64_t radio_us;    /**< enlace SDIO con el C5 arriba */
    int64_t settle_us;   /**< fin de la espera de asentamiento del C5 (== radio si la primera RPC contesto sin esperas) */
    int64_t wifi_us;     /**< pila WiFi remota arrancada y MAC leida */
    int64_t ap_us;       /**< anfitrion: SoftAP en marcha */
    int64_t scan_us;     /**< invitado: el escaneo oyo la red */
    int64_t assoc_us;    /**< invitado: asociado */
    int64_t ip_us;       /**< invitado: con direccion */
    int64_t hola_us;     /**< anfitrion: llego el primer HELLO; invitado: llego el WELCOME */
    int64_t listo_us;    /**< estado LISTO */
} kd_enlace_fases_t;
/**
 * @brief kd enlace fases.
 * @param out The out.
 */
void kd_enlace_fases(kd_enlace_fases_t *out);
/**
 * @brief Volcado de depuracion por la salida estandar (para la prueba de host).
 * @param quien The quien.
 */
void kd_enlace_volcar(const char *quien);

#ifdef __cplusplus
}
#endif
#endif /* KD_ENLACE_H_ */
