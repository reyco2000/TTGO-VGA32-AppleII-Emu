# Build with ESP-IDF 6.1 or later. Options, kept in the build folder:
#   -DBUILD_TARGET=1   app for ESP32_Bootloader (src/BuildConfig.h)
#   -DPERF_TRACE=1     measurement build, with -DPERF_SPEED=0 for 1X
#   -DSUP_DEBUG_DEFAULT=1   start with the menu's serial trace and keys on
#   -DWIFI_PROBE=1     start WiFi after boot, scan, log what it costs in RAM
#   -DMEM_PSRAM=<mask> which Apple memory blocks live in PSRAM (src/AppleII/AppleMem.cpp)
# FabGL2 comes from the ESP component registry (main/idf_component.yml). Set
# FABGL2_DIR to build against a clone of its repository instead.
cmake_minimum_required(VERSION 3.22)

if(DEFINED ENV{FABGL2_DIR})
  set(EXTRA_COMPONENT_DIRS $ENV{FABGL2_DIR}/components/fabgl)
endif()

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
foreach(option BUILD_TARGET PERF_TRACE PERF_SPEED SUP_DEBUG_DEFAULT MEM_PSRAM WIFI_PROBE)
  if(DEFINED ${option})
    idf_build_set_property(COMPILE_DEFINITIONS "${option}=${${option}}" APPEND)
  endif()
endforeach()
project(apple2)
