# Shared build rules for fx-CG100 add-ins. In an add-in's CMakeLists.txt:
#
#   cmake_minimum_required(VERSION 3.15)
#   project(MyAddin VERSION 1.0 LANGUAGES C ASM)
#   include(${CMAKE_CURRENT_SOURCE_DIR}/../lib/cg100.cmake)
#   cg100_addin(TARGET myaddin FILE "MyAddin.g3a" NAME "MyAddin"
#     ICON_UNS assets/icon-uns.png ICON_SEL assets/icon-sel.png
#     SOURCES src/main.c
#     ASSETS assets/ship.png)          # optional, see assets/fxconv-metadata.txt

include(GenerateG3A)
include(Fxconv)
find_package(Gint 2.11 REQUIRED)

# Stock gint has no OS 02.20 table: require the CG100 fork.
file(STRINGS "${GINT_CONFIG_PATH}" CG_HAS_FORK REGEX "^#define GINT_CG100_OS_COMPAT 1$")
if(NOT CG_HAS_FORK)
  message(FATAL_ERROR "Needs the CG100 gint fork: build the toolchain from cgdoom-cg100 (see README.md)")
endif()

set(CG_LIB_DIR "${CMAKE_CURRENT_LIST_DIR}")

# Fonts: each is a folder of grid PNGs made by tools/mkfont.py.
set(CG_FONT_OBJECTS "")
function(cg_font name grid height)
  set(out "${CMAKE_CURRENT_BINARY_DIR}/${name}.o")
  file(GLOB blocks "${CG_LIB_DIR}/fonts/${name}/*.png")
  add_custom_command(OUTPUT "${out}"
    COMMAND fxconv -f "${CG_LIB_DIR}/fonts/${name}" -o "${out}" --cg --toolchain=sh-elf
            name:${name} charset:unicode grid.size:${grid} height:${height}
            proportional:true char-spacing:0
    DEPENDS ${blocks}
    COMMENT "Font ${name}")
  set(CG_FONT_OBJECTS ${CG_FONT_OBJECTS} "${out}" PARENT_SCOPE)
endfunction()
cg_font(font_s    11x13 13)
cg_font(font_m    14x17 17)
cg_font(font_l    25x23 23)
cg_font(font_mono 13x14 14)

function(cg100_addin)
  cmake_parse_arguments(A "" "TARGET;FILE;NAME;ICON_UNS;ICON_SEL" "SOURCES;ASSETS" ${ARGN})
  file(GLOB CG_LIB_SOURCES CONFIGURE_DEPENDS "${CG_LIB_DIR}/*.c" "${CG_LIB_DIR}/tlb/*.c" "${CG_LIB_DIR}/tlb/*.S")
  if(A_ASSETS)
    fxconv_declare_assets(${A_ASSETS} WITH_METADATA)
  endif()
  add_executable(${A_TARGET} ${A_SOURCES} ${A_ASSETS} ${CG_LIB_SOURCES} ${CG_FONT_OBJECTS})
  target_include_directories(${A_TARGET} PRIVATE "${CG_LIB_DIR}")
  target_compile_options(${A_TARGET} PRIVATE
    $<$<COMPILE_LANGUAGE:C>:-std=gnu11>
    -Os -Wall -Wextra -ffunction-sections -fdata-sections)
  target_link_options(${A_TARGET} PRIVATE -Wl,--gc-sections
    "-Wl,-Map=${CMAKE_CURRENT_BINARY_DIR}/${A_TARGET}.map")
  target_link_libraries(${A_TARGET} Gint::Gint)
  generate_g3a(TARGET ${A_TARGET} OUTPUT "${A_FILE}" NAME "${A_NAME}"
    ICONS ${A_ICON_UNS} ${A_ICON_SEL})
endfunction()
