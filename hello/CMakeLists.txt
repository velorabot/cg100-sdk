# The smallest add-in on the shared base. Copy with ../new-addin.sh.
cmake_minimum_required(VERSION 3.15)
project(Hello VERSION 1.0 LANGUAGES C ASM)
include(${CMAKE_CURRENT_SOURCE_DIR}/../lib/cg100.cmake)

cg100_addin(TARGET hello FILE "Hello.g3a" NAME "Hello"
  ICON_UNS assets/icon-uns.png ICON_SEL assets/icon-sel.png
  SOURCES src/main.c)
