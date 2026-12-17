# Build with ESP-IDF 6.1 or later. Options, kept in the build folder:
#   -DBUILD_TARGET=1   app for ESP32_Bootloader (src/BuildConfig.h)
#   -DPERF_TRACE=1     measurement build, with -DPERF_SPEED=0 for 1X
#   -DSUP_DEBUG_DEFAULT=1   start with the menu's serial trace and keys on
# FabGL2 is looked for next to this repository; FABGL2_DIR overrides that.
cmake_minimum_required(VERSION 3.22)

if(DEFINED ENV{FABGL2_DIR})
  set(FABGL2_DIR $ENV{FABGL2_DIR})
else()
  get_filename_component(FABGL2_DIR ${CMAKE_CURRENT_LIST_DIR}/../FabGL2 ABSOLUTE)
endif()
if(NOT EXISTS ${FABGL2_DIR}/components/fabgl/CMakeLists.txt)
  message(FATAL_ERROR "FabGL2 not found at ${FABGL2_DIR}: clone https://github.com/fdivitto/FabGL2 there or set FABGL2_DIR")
endif()
set(EXTRA_COMPONENT_DIRS ${FABGL2_DIR}/components/fabgl)

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
foreach(option BUILD_TARGET PERF_TRACE PERF_SPEED SUP_DEBUG_DEFAULT)
  if(DEFINED ${option})
    idf_build_set_property(COMPILE_DEFINITIONS "${option}=${${option}}" APPEND)
  endif()
endforeach()
project(apple2)
