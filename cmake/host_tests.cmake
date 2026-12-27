# Host tests check portable kernel logic only, never ARM behaviour.
add_library(unity STATIC third_party/unity/unity.c)
target_include_directories(unity PUBLIC third_party/unity)

foreach(name status assert kernel sched memory sync timer)
    add_executable(test_${name} tests/unit/test_${name}.c)
    target_compile_options(test_${name} PRIVATE -Wall -Wextra -Werror)
    target_link_libraries(test_${name} PRIVATE nexos_kernel unity)
    target_include_directories(test_${name} PRIVATE kernel/core)
    target_compile_definitions(test_${name} PRIVATE _POSIX_C_SOURCE=200809L)
    add_test(NAME unit.${name} COMMAND test_${name})
endforeach()
