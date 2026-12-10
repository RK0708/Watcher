file(GLOB FONT_SRCS "${CMAKE_CURRENT_SOURCE_DIR}/fonts/*.c")

idf_component_register(
    SRCS
        "main.c"
        "ui.c"
        "characters.c"
        "sprite_player.c"
        "sprite_store.c"
        "battle_data.c"
        "battle_rules.c"
        "battle_images.c"
        ${FONT_SRCS}
    INCLUDE_DIRS
        "."
        "fonts")
