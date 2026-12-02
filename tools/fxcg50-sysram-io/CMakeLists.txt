cmake_minimum_required(VERSION 3.15)
project(FxCG50SysramIo C)

include(GenerateG3A)
find_package(Gint 2.11 REQUIRED)

get_filename_component(TMC_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)

add_executable(sysramio src/main.c)
target_compile_options(sysramio PRIVATE
    -Wall -Wextra -Werror -Os -std=gnu11 -fstrict-volatile-bitfields)
target_link_libraries(sysramio PRIVATE Gint::Gint)

generate_g3a(TARGET sysramio OUTPUT "SYSRAM-IO-PROBE.g3a" NAME "SYSRAM IO"
    ICONS
        "${TMC_ROOT}/port/fxcg/assets/icon-uns.png"
        "${TMC_ROOT}/port/fxcg/assets/icon-sel.png")
