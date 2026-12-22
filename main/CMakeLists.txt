# kode is the facade (kode_init, the buttons, the LED, the haptic, the audio
# stream, going home); kbsp + khal reset the C5 for the speaker (sound.c).
# The race itself is pure C and needs none of them.
idf_component_register(
    SRCS "app_main.c" "kart_ao.c" "track.c" "world_ground.c" "world_sky.c" "circuits.c" "copas.c" "palette.c" "render.c" "scene.c" "kart.c" "race.c" "ai.c" "items.c" "font.c" "hud.c" "sound.c" "sfx.c" "sfx_game.c" "game.c" "screens.c" "records.c" "records_save.c" "console.c" "ghost.c" "ghost_save.c" "bench.c"
    INCLUDE_DIRS "."
    REQUIRES kode
    PRIV_REQUIRES kbsp kdrv khal esp_hw_support esp_timer esp_driver_dma
)
# Multiplayer: the rules (net.c, pure C), the lobby, and the radio's adapter (kd_enlace).
target_sources(${COMPONENT_LIB} PRIVATE "net.c" "lobby.c" "mp_cups.c" "mp_screens.c" "kart_net.c")
target_link_libraries(${COMPONENT_LIB} PRIVATE idf::kd_enlace)

if(DEFINED KART_TITLE)   # with -DKART_APP: the try-out's name in the launcher
    target_compile_definitions(${COMPONENT_LIB} PRIVATE KART_TITLE="${KART_TITLE}")
endif()
