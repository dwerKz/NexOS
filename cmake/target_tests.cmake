# Firmware images and the emulator tests that run them.
find_package(Python3 REQUIRED COMPONENTS Interpreter)
find_program(QEMU_BIN qemu-system-arm)
find_program(RENODE_BIN renode HINTS /opt/renode)

function(nx_firmware name)
    add_executable(${name}.elf ${ARGN}
        bsp/stm32f446re/uart.c portable/arm/cortex_m4/startup/startup.c)
    target_include_directories(${name}.elf PRIVATE bsp/stm32f446re)
    target_compile_options(${name}.elf PRIVATE -Wall -Wextra -Werror)
    target_link_options(${name}.elf PRIVATE -nostdlib -Wl,--gc-sections
        -T${CMAKE_SOURCE_DIR}/linker/stm32f446re.ld)
    set_target_properties(${name}.elf PROPERTIES
        LINK_DEPENDS ${CMAKE_SOURCE_DIR}/linker/stm32f446re.ld)
    # memcpy/memset may be emitted by the compiler, so keep libc and libgcc.
    target_link_libraries(${name}.elf PRIVATE ${ARGN_LIBS} c gcc)
endfunction()

function(nx_kernel_firmware name)
    nx_firmware(${name} ${ARGN})
    target_link_libraries(${name}.elf PRIVATE nexos_kernel)
    target_include_directories(${name}.elf PRIVATE tests/architecture)
endfunction()

# Registers an emulator test for QEMU and Renode.
# A missing emulator shows up as "Not Run (Disabled)", never as a silent pass.
function(nx_emulator_test group name)
    foreach(emu qemu renode)
        string(TOUPPER ${emu} EMU)
        set(test ${group}.${name}.${emu})
        add_test(NAME ${test} COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_SOURCE_DIR}/tools/scripts/run_emulator.py ${emu} $<TARGET_FILE:${name}.elf>)
        set_tests_properties(${test} PROPERTIES TIMEOUT 180
            PASS_REGULAR_EXPRESSION "NEXOS: PASS"
            FAIL_REGULAR_EXPRESSION "NEXOS: FAIL;NEXOS: FAULT;FAIL ")
        set_property(TEST ${test} PROPERTY ENVIRONMENT
            "QEMU_SYSTEM_ARM=${QEMU_BIN}" "RENODE=${RENODE_BIN}")
        if(NOT ${EMU}_BIN)
            message(WARNING "${emu} not found: ${test} is disabled")
            set_tests_properties(${test} PROPERTIES DISABLED TRUE)
        endif()
    endforeach()
endfunction()

nx_kernel_firmware(smoke tests/architecture/smoke.c)
nx_emulator_test(arch smoke)
nx_kernel_firmware(context tests/architecture/context.c tests/architecture/regs.S)
nx_emulator_test(arch context)
nx_kernel_firmware(services tests/architecture/services.c)
nx_emulator_test(integration services)
nx_kernel_firmware(fault_udf tests/architecture/fault.c)
nx_emulator_test(integration fault_udf)
nx_kernel_firmware(fault_stack tests/architecture/fault.c)
target_compile_definitions(fault_stack.elf PRIVATE FAULT_STACK_OVERFLOW)
nx_emulator_test(integration fault_stack)
foreach(app automotive_demo industrial_demo priority_inversion data_pipeline)
    nx_kernel_firmware(${app} applications/${app}/main.c)
    target_include_directories(${app}.elf PRIVATE applications/common)
    nx_emulator_test(app ${app})
endforeach()
nx_kernel_firmware(stress tests/stress/stress.c)
target_include_directories(stress.elf PRIVATE applications/common)
nx_emulator_test(stress stress)
# Benchmarks: NexOS as configured, NexOS with optional checks off, and FreeRTOS.
get_target_property(NX_KERNEL_SOURCES nexos_kernel SOURCES)
add_library(nexos_kernel_minimal STATIC ${NX_KERNEL_SOURCES})
target_include_directories(nexos_kernel_minimal
    PUBLIC kernel/include config portable/arm/cortex_m4 PRIVATE kernel/core)
target_compile_definitions(nexos_kernel_minimal PUBLIC NX_CONFIG_CPU_HZ=${NX_CPU_HZ}u
    NX_CONFIG_STACK_CHECK=0 NX_CONFIG_MPU_GUARD=0 NX_CONFIG_RUNTIME_STATS=0 NX_CONFIG_TRACE=0)
target_link_libraries(nexos_kernel_minimal PUBLIC c gcc)

nx_firmware(bench_nexos tests/benchmarks/bench.c)
target_link_libraries(bench_nexos.elf PRIVATE nexos_kernel)
nx_firmware(bench_nexos_minimal tests/benchmarks/bench.c)
target_link_libraries(bench_nexos_minimal.elf PRIVATE nexos_kernel_minimal)

set(FREERTOS_DIR ${CMAKE_SOURCE_DIR}/build/_deps/freertos)
if(EXISTS ${FREERTOS_DIR}/tasks.c)
    add_library(freertos_ref STATIC ${FREERTOS_DIR}/tasks.c ${FREERTOS_DIR}/queue.c
        ${FREERTOS_DIR}/list.c ${FREERTOS_DIR}/portable/GCC/ARM_CM4F/port.c
        ${FREERTOS_DIR}/portable/MemMang/heap_4.c)
    target_include_directories(freertos_ref PUBLIC ${FREERTOS_DIR}/include
        ${FREERTOS_DIR}/portable/GCC/ARM_CM4F tests/benchmarks/freertos config)
    target_compile_definitions(freertos_ref PUBLIC NX_CONFIG_CPU_HZ=${NX_CPU_HZ}u)
    target_link_libraries(freertos_ref PUBLIC c gcc)
    nx_firmware(bench_freertos tests/benchmarks/bench.c)
    target_compile_definitions(bench_freertos.elf PRIVATE BENCH_FREERTOS)
    # Whole objects, so the port's handlers replace the weak startup ones.
    target_link_libraries(bench_freertos.elf PRIVATE
        -Wl,--whole-archive freertos_ref -Wl,--no-whole-archive c gcc)
else()
    message(STATUS "FreeRTOS not fetched: comparison benchmark skipped")
endif()

nx_firmware(probe tools/emulator_probe/probe.c)
