file(GLOB FONT_SRCS "${CMAKE_CURRENT_SOURCE_DIR}/fonts/*.c")
file(GLOB IMAGE_SRCS "${CMAKE_CURRENT_SOURCE_DIR}/images/*.c")

idf_component_register(
    SRCS
        "main.c"
        "ui.c"
        "characters.c"
        "sprite_player.c"
        ${FONT_SRCS}
        ${IMAGE_SRCS}
    INCLUDE_DIRS
        "."
        "fonts")
