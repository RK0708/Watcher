# PC simulator build, shared by watcher-launcher, plakoro-hp and
# watcher-dungeon (the same file in each: keep the copies in step). The
# project's sim/CMakeLists.txt sets, then includes this:
#   SIM_EXE           the program's name (sim_platform.c knows the three)
#   SIM_SLOT          SIM_SLOT_HOME / SIM_SLOT_PLAKORO / SIM_SLOT_ADVENTURE
#   SIM_HW_FILES      main/ files that talk to the hardware (left out)
#   SIM_EXTRA_SRCS    more stand-ins of its own (e.g. sim_music.c)
# Built with MinGW-w64 gcc by tools\sim.ps1.
get_filename_component(PROJ "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)
get_filename_component(ESP "${PROJ}/.." ABSOLUTE)
set(LVGL "${ESP}/SenseCAP-Watcher-Firmware/components/lvgl")

# LVGL's settings come from the same sdkconfig the Watcher build uses.
if(NOT EXISTS "${PROJ}/sdkconfig")
    message(FATAL_ERROR "no sdkconfig: run idf.py build in ${PROJ} once first")
endif()
file(READ "${PROJ}/sdkconfig" CFG)
string(REPLACE ";" "<SEMI>" CFG "${CFG}")
string(REPLACE "\n" ";" CFG "${CFG}")
set(HDR "/* Made from sdkconfig by sim/sim_common.cmake: LVGL settings only. */\n")
foreach(L IN LISTS CFG)
    if(L MATCHES "^(CONFIG_LV_[A-Z0-9_]+)=(.*)$")
        set(V "${CMAKE_MATCH_2}")
        if(V STREQUAL "y")
            set(V 1)
        endif()
        string(REPLACE "<SEMI>" ";" V "${V}")
        string(APPEND HDR "#define ${CMAKE_MATCH_1} ${V}\n")
    endif()
endforeach()
file(WRITE "${CMAKE_BINARY_DIR}/sim_sdkconfig.h.new" "${HDR}")
configure_file("${CMAKE_BINARY_DIR}/sim_sdkconfig.h.new" "${CMAKE_BINARY_DIR}/sim_sdkconfig.h" COPYONLY)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${PROJ}/sdkconfig")

file(GLOB_RECURSE LVGL_SRCS "${LVGL}/src/*.c")
add_library(lvgl STATIC ${LVGL_SRCS})
target_include_directories(lvgl PUBLIC "${LVGL}" "${LVGL}/src" "${CMAKE_BINARY_DIR}" PRIVATE include)
target_compile_definitions(lvgl PUBLIC "LV_CONF_KCONFIG_EXTERNAL_INCLUDE=\"sim_sdkconfig.h\"")
target_compile_options(lvgl PRIVATE -O2 -w)

# Every app file except the ones that talk to the Watcher's hardware.
file(GLOB APP_SRCS "${PROJ}/main/*.c" "${PROJ}/main/fonts/*.c")
foreach(F ${SIM_HW_FILES})
    list(FILTER APP_SRCS EXCLUDE REGEX "/main/${F}$")
endforeach()
add_executable(${SIM_EXE} sim_main.c sim_platform.c sim_app.c ${SIM_EXTRA_SRCS} ${APP_SRCS})
target_include_directories(${SIM_EXE} PRIVATE include "${PROJ}/main" "${PROJ}/main/fonts")
target_compile_definitions(${SIM_EXE} PRIVATE "SIM_PROJECT_DIR=\"${PROJ}\"" "SIM_ESP_DIR=\"${ESP}\""
    "SIM_RUNNING_SLOT=${SIM_SLOT}" UNICODE _UNICODE)
target_compile_options(${SIM_EXE} PRIVATE -O1 -g -Wall -Wno-format -Wno-unused-function -Wno-unused-variable
    -Wno-unused-but-set-variable -Wno-missing-braces -Wno-char-subscripts)
target_link_libraries(${SIM_EXE} lvgl winmm gdi32 m)
