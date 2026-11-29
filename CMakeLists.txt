# The following five lines of boilerplate have to be in your project's
# CMakeLists in this exact order for cmake to work correctly
cmake_minimum_required(VERSION 3.22)

set(EXTRA_COMPONENT_DIRS $ENV{HUB75_LIB_PATH} $ENV{ADAFRUIT_GFX_PATH} $ENV{ADAFRUIT_BUSIO_PATH} $ENV{GFX_LITE_PATH} $ENV{ANIMATED_GIF_PATH})

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(MyPanel)
