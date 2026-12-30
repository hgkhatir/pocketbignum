cmake_minimum_required(VERSION 3.20)

project(PocketBignumTests
    VERSION 0.2.2
    LANGUAGES C
)

include(CTest)
find_package(PkgConfig REQUIRED)

pkg_check_modules(GMP REQUIRED IMPORTED_TARGET gmp)
pkg_check_modules(MPFR REQUIRED IMPORTED_TARGET mpfr)

set(PBN_LIMB_BITS "64" CACHE STRING "PocketBignum limb width (32 or 64)")
set_property(CACHE PBN_LIMB_BITS PROPERTY STRINGS 32 64)

if(NOT PBN_LIMB_BITS STREQUAL "32" AND
   NOT PBN_LIMB_BITS STREQUAL "64")
    message(FATAL_ERROR "PBN_LIMB_BITS must be 32 or 64")
endif()

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)

file(GLOB PBN_TEST_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/*.c"
)

list(LENGTH PBN_TEST_SOURCES PBN_TEST_COUNT)
message(STATUS "PocketBignum test sources: ${PBN_TEST_COUNT}")
message(STATUS "PocketBignum limb width: ${PBN_LIMB_BITS}")

set(PBN_REGISTERED_TEST_COUNT 0)

foreach(source IN LISTS PBN_TEST_SOURCES)
    get_filename_component(test_name "${source}" NAME_WE)

    add_executable("${test_name}" "${source}")

    target_compile_definitions("${test_name}" PRIVATE
        PBN_LIMB_BITS=${PBN_LIMB_BITS}
    )

    target_link_libraries("${test_name}" PRIVATE
    PkgConfig::MPFR
    PkgConfig::GMP
    m
    )

    if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options("${test_name}" PRIVATE
            -Wall
            -Wextra
            -Wno-unused-function
        )
    endif()

    # This test uses the local PocketBignum MPFR compatibility facade.
    # All other tests must resolve <gmp.h> and <mpfr.h> to system headers.
    if(test_name STREQUAL "pbf_mpfr_facade_smoke_test")
        target_include_directories("${test_name}" BEFORE PRIVATE
            "${CMAKE_CURRENT_SOURCE_DIR}"
        )
    endif()

    # This test uses PocketBignum declarations but does not define
    # PBN_IMPLEMENTATION in its source file.
    if(test_name STREQUAL "pbz_tstbit_gmp_test")
        target_compile_definitions("${test_name}" PRIVATE
            PBN_IMPLEMENTATION
        )
    endif()

    # The diagnostic prints interval information but is not a pass/fail test.
    if(BUILD_TESTING AND
       NOT test_name STREQUAL "pbf_log_ln2_diagnostic" AND
       NOT test_name STREQUAL "pbf_exp_benchmark")
        add_test(
            NAME "${test_name}"
            COMMAND "${test_name}"
        )
	math(EXPR PBN_REGISTERED_TEST_COUNT
            "${PBN_REGISTERED_TEST_COUNT} + 1")
    endif()
endforeach()

message(STATUS "CTest tests registered: ${PBN_REGISTERED_TEST_COUNT}")
