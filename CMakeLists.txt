cmake_minimum_required(VERSION 3.22)

#
# This file is generated only once,
# and is not re-generated if converter is called multiple times.
#
# User is free to modify the file as much as necessary
#

# Setup compiler settings
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)


# Define the build type
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE "Debug")
endif()

# Set the project name
set(CMAKE_PROJECT_NAME SmartSorter_F407)

# Enable compile command to ease indexing with e.g. clangd
set(CMAKE_EXPORT_COMPILE_COMMANDS TRUE)

# Core project settings
option(SORT2_BENCH "Accept the SORT2-BENCH peer with simulated motion" OFF)
if(SORT2_BENCH)
    add_compile_definitions(VISION_ALLOW_BENCH=1)
endif()

project(${CMAKE_PROJECT_NAME})
message("Build type: " ${CMAKE_BUILD_TYPE})

# Enable CMake support for ASM and C languages
enable_language(C ASM)

# Create an executable object type
add_executable(${CMAKE_PROJECT_NAME})

# Add STM32CubeMX generated sources
add_subdirectory(cmake/stm32cubemx)

# Link directories setup
target_link_directories(${CMAKE_PROJECT_NAME} PRIVATE
    # Add user defined library search paths
)

# Add sources to executable
target_sources(${CMAKE_PROJECT_NAME} PRIVATE
    # Add user sources here
    ${CMAKE_CURRENT_SOURCE_DIR}/App/Src/app_main.c
    ${CMAKE_CURRENT_SOURCE_DIR}/App/Src/state_machine.c
    ${CMAKE_CURRENT_SOURCE_DIR}/App/Src/box_map.c
    ${CMAKE_CURRENT_SOURCE_DIR}/App/Src/display_model.c
    ${CMAKE_CURRENT_SOURCE_DIR}/Comm/Src/protocol.c
    ${CMAKE_CURRENT_SOURCE_DIR}/Comm/Src/link.c
    ${CMAKE_CURRENT_SOURCE_DIR}/Comm/Src/vision_client.c
    ${CMAKE_CURRENT_SOURCE_DIR}/Comm/Src/tjc_protocol.c
    ${CMAKE_CURRENT_SOURCE_DIR}/Comm/Src/screen_client.c
    ${CMAKE_CURRENT_SOURCE_DIR}/Bsp/Src/bsp_time.c
    ${CMAKE_CURRENT_SOURCE_DIR}/Bsp/Src/bsp_uart.c
    ${CMAKE_CURRENT_SOURCE_DIR}/Bsp/Src/bsp_motor.c
    ${CMAKE_CURRENT_SOURCE_DIR}/Bsp/Src/bsp_stepper.c
    ${CMAKE_CURRENT_SOURCE_DIR}/Bsp/Src/bsp_servo.c
    ${CMAKE_CURRENT_SOURCE_DIR}/Bsp/Src/bsp_sensor.c
    ${CMAKE_CURRENT_SOURCE_DIR}/Bsp/Src/bsp_light.c
    ${CMAKE_CURRENT_SOURCE_DIR}/Bsp/Src/bsp_motion.c
)

# Add include paths
target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE
    # Add user defined include paths
    ${CMAKE_CURRENT_SOURCE_DIR}/App/Inc
    ${CMAKE_CURRENT_SOURCE_DIR}/Comm/Inc
    ${CMAKE_CURRENT_SOURCE_DIR}/Config
    ${CMAKE_CURRENT_SOURCE_DIR}/Bsp/Inc
)

# Add project symbols (macros)
target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE
    # Add user defined symbols
)

# Remove wrong libob.a library dependency when using cpp files
list(REMOVE_ITEM CMAKE_C_IMPLICIT_LINK_LIBRARIES ob)

# Add linked libraries
target_link_libraries(${CMAKE_PROJECT_NAME}
    stm32cubemx

    # Add user defined libraries
)
