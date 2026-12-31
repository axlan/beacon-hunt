cmake_minimum_required(VERSION 3.16)
# A git submodule. If it is missing: git submodule update --init
set(PET ${CMAKE_CURRENT_LIST_DIR}/esp-pet-framework/components/esp_pet)
# The board: a file in boards/. After changing it, delete sdkconfig and build/.
set(BOARD esp32s3-n16r8)
set(SDKCONFIG_DEFAULTS "${PET}/sdkconfig.pet.defaults;${CMAKE_CURRENT_LIST_DIR}/sdkconfig.defaults;${CMAKE_CURRENT_LIST_DIR}/boards/${BOARD}.defaults")
set(PROJECT_VER "0.1.0")
# Not in git: the password of the setup network. See the README.
if(EXISTS ${CMAKE_CURRENT_LIST_DIR}/sdkconfig.local)
    list(APPEND SDKCONFIG_DEFAULTS "${CMAKE_CURRENT_LIST_DIR}/sdkconfig.local")
else()
    message(WARNING "No sdkconfig.local: anyone near the toy can open its setup network and change it")
endif()
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(beacon-hunt)

include(${PET}/app_last.cmake)
