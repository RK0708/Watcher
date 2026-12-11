cmake_minimum_required(VERSION 3.5)

include($ENV{IDF_PATH}/tools/cmake/project.cmake)

add_compile_options(-fdiagnostics-color=always)

project(plakoro_hp)

# Portrait sprites are not linked into the app: every assets/sprites/bin/*.spr
# is packed into build/sprites.bin, which tools/copy_to_card.ps1 copies to the
# memory card as WATCHER\SPRITES.BIN (the firmware reads it from there;
# sd_assets.h). 0x8000000 is only a sanity limit (128 MB).
idf_build_get_property(python PYTHON)
file(GLOB SPRITE_FILES CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/assets/sprites/bin/*.spr")
add_custom_command(
    OUTPUT "${CMAKE_BINARY_DIR}/sprites.bin"
    COMMAND ${python} "${CMAKE_SOURCE_DIR}/tools/pack_sprites.py"
            "${CMAKE_BINARY_DIR}/sprites.bin" 0x8000000 ${SPRITE_FILES}
    DEPENDS ${SPRITE_FILES} "${CMAKE_SOURCE_DIR}/tools/pack_sprites.py"
    COMMENT "Packing portrait sprites"
    VERBATIM)
add_custom_target(sprite_pack ALL DEPENDS "${CMAKE_BINARY_DIR}/sprites.bin")
