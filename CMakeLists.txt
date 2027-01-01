cmake_minimum_required(VERSION 3.16)
project(ctr_i18n VERSION 1.0.0 LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

option(CTR_I18N_ENABLE_3DS "Build optional Nintendo 3DS system language helper (libctru)" OFF)
option(CTR_I18N_ENABLE_C2D "Build optional citro2d smart font loader" OFF)
option(CTR_I18N_BUILD_TESTS "Build host PC unit tests" ON)

# Layer 1: Pure C11 Core (zero 3DS / UI dependencies)
add_library(ctr_i18n_core STATIC
    src/core/ctr_i18n.c
)
target_include_directories(ctr_i18n_core PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(ctr_i18n_core PRIVATE -Wall -Wextra -Werror)
endif()

# Umbrella interface target
add_library(ctr_i18n INTERFACE)
target_link_libraries(ctr_i18n INTERFACE ctr_i18n_core)

# Layer 2: Optional 3DS system language layer (libctru)
if(CTR_I18N_ENABLE_3DS)
    add_library(ctr_i18n_3ds STATIC
        src/3ds/ctr_i18n_3ds.c
    )
    target_link_libraries(ctr_i18n_3ds PUBLIC ctr_i18n_core)
    if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(ctr_i18n_3ds PRIVATE -Wall -Wextra -Werror)
    endif()
    target_link_libraries(ctr_i18n INTERFACE ctr_i18n_3ds)
endif()

# Layer 3: Optional citro2d smart font layer
if(CTR_I18N_ENABLE_C2D)
    add_library(ctr_i18n_c2d STATIC
        src/c2d/ctr_i18n_c2d.c
    )
    target_link_libraries(ctr_i18n_c2d PUBLIC ctr_i18n_core)
    if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(ctr_i18n_c2d PRIVATE -Wall -Wextra -Werror)
    endif()
    target_link_libraries(ctr_i18n INTERFACE ctr_i18n_c2d)
endif()

# Host PC unit tests
if(CTR_I18N_BUILD_TESTS AND NOT CMAKE_CROSSCOMPILING)
    enable_testing()
    find_package(Python3 REQUIRED COMPONENTS Interpreter)

    set(TEST_GEN_DIR "${CMAKE_CURRENT_BINARY_DIR}/test_gen")
    set(TEST_IDS_H "${TEST_GEN_DIR}/test_i18n_ids.h")
    set(TEST_DATA_C "${TEST_GEN_DIR}/test_i18n_data.c")

    add_custom_command(
        OUTPUT "${TEST_IDS_H}" "${TEST_DATA_C}"
        COMMAND ${CMAKE_COMMAND} -E make_directory "${TEST_GEN_DIR}"
        COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/tools/gen_i18n.py"
            --locales-dir "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/locales"
            --out-ids "${TEST_IDS_H}"
            --out-data "${TEST_DATA_C}"
            --prefix TEST_STR_
            --langs en,zh-CN,ja
            --symbol g_test_i18n_table
        DEPENDS
            "${CMAKE_CURRENT_SOURCE_DIR}/tools/gen_i18n.py"
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/locales/en.json"
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/locales/zh-CN.json"
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/locales/ja.json"
        COMMENT "Generating test i18n tables"
    )

    add_executable(test_ctr_i18n
        tests/test_core.c
        src/3ds/ctr_i18n_3ds.c
        "${TEST_DATA_C}"
    )
    target_include_directories(test_ctr_i18n PRIVATE "${TEST_GEN_DIR}")
    target_link_libraries(test_ctr_i18n PRIVATE ctr_i18n_core)
    if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(test_ctr_i18n PRIVATE -Wall -Wextra -Werror)
    endif()

    add_test(NAME ctr_i18n_core_unit_tests COMMAND test_ctr_i18n)
    add_test(
        NAME ctr_i18n_codegen_tests
        COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_codegen.py"
    )
endif()
