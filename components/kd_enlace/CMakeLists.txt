# kd_enlace, a copy of the shared kd_enlace component in the catalog's style: the Dot-to-Dot link the
# two-Dot games use (SoftAP on the host + UDP over the C5, a fast and a reliable channel, a common clock). Kody
# Kart paints without LVGL, so it builds with KD_ENLACE_SIN_LVGL and calls kd_enlace_servir() at the top of every
# frame instead of the lv_timer.
idf_component_register(
    SRCS "kd_enlace.c" "kd_enlace_radio.c"
    INCLUDE_DIRS "include"
    PRIV_INCLUDE_DIRS "."
    REQUIRES esp_common
    PRIV_REQUIRES kode kdrv kaos kdefs klog esp_wifi esp_netif esp_event lwip esp_timer esp_hosted
)
target_compile_definitions(${COMPONENT_LIB} PRIVATE KD_ENLACE_SIN_LVGL=1)
