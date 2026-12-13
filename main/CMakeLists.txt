file(GLOB FONT_SRCS "${CMAKE_CURRENT_SOURCE_DIR}/fonts/*.c")

idf_component_register(
    SRCS
        "main.c"
        "ui.c"
        "characters.c"
        "sprite_player.c"
        "sprite_store.c"
        "sd_assets.c"
        "screen_stream.c"
        "battle_gfx.c"
        ${FONT_SRCS}
    INCLUDE_DIRS
        "."
        "fonts")
