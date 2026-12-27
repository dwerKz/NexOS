cmake_minimum_required(VERSION 3.25)
project(nexos VERSION 1.0.0 LANGUAGES C ASM)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(NX_WARNINGS -Wall -Wextra -Wpedantic -Werror -Wshadow -Wconversion -Wsign-conversion
    -Wstrict-prototypes -Wmissing-prototypes -Wundef)

file(GLOB NX_SOURCES CONFIGURE_DEPENDS kernel/*/*.c)
add_library(nexos_kernel STATIC ${NX_SOURCES})
target_include_directories(nexos_kernel PUBLIC kernel/include config PRIVATE kernel/core)
target_compile_options(nexos_kernel PRIVATE $<$<COMPILE_LANGUAGE:C>:${NX_WARNINGS}>)

enable_testing()

if(CMAKE_CROSSCOMPILING)
    # SysTick input clock. The F446 resets to 16 MHz; the emulators differ.
    set(NX_CPU_HZ 16000000 CACHE STRING "SysTick clock in Hz")
    target_sources(nexos_kernel PRIVATE portable/arm/cortex_m4/port.c
        portable/arm/cortex_m4/irq.c portable/arm/cortex_m4/fault.c portable/arm/cortex_m4/context_switch.S)
    target_include_directories(nexos_kernel PUBLIC portable/arm/cortex_m4)
    target_compile_definitions(nexos_kernel PUBLIC NX_CONFIG_CPU_HZ=${NX_CPU_HZ}u)
    target_link_libraries(nexos_kernel PUBLIC c gcc)
    include(cmake/target_tests.cmake)
else()
    target_sources(nexos_kernel PRIVATE portable/host/test_backend/port_host.c)
    target_include_directories(nexos_kernel PUBLIC portable/host/test_backend)
    include(cmake/host_tests.cmake)
endif()
