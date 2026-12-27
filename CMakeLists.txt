cmake_minimum_required(VERSION 3.7)
project(Filters)

include(filters.cmake)

add_definitions(-fpic)

SET(LIBDE265_SRC
        ${CMAKE_CURRENT_SOURCE_DIR}/dec_hevc.c
        ${CMAKE_CURRENT_SOURCE_DIR}/yuv_reduce.c
        ${CMAKE_CURRENT_SOURCE_DIR}/de265_guard.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/de265_stubs.c
)

# The decoder, and the C++ runtime the module brings with it: the decoder may
# throw, and the solvers export nothing for exceptions. With WebAssembly
# exceptions and these archives, they stay inside the module.
#
# That C++ library must not mix with the solver's: -Bsymbolic keeps the module's
# data to itself, and the archives and include/__config_site name the library
# std::_BV instead of std::__2, so that no function of the solver's answers for
# one of them.
SET(LIBDE265_LIB
        ${CMAKE_CURRENT_SOURCE_DIR}/lib/libde265.a
        ${CMAKE_CURRENT_SOURCE_DIR}/lib/libc++-legacyexcept.a
        ${CMAKE_CURRENT_SOURCE_DIR}/lib/libc++abi-legacyexcept.a
        ${CMAKE_CURRENT_SOURCE_DIR}/lib/libunwind-legacyexcept.a
        ${CMAKE_CURRENT_SOURCE_DIR}/lib/libruntime.a
)

SET(LIBDE265_INC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

set_source_files_properties(${CMAKE_CURRENT_SOURCE_DIR}/de265_guard.cpp
        PROPERTIES COMPILE_FLAGS "-std=c++14 -O2 -fwasm-exceptions")
# no function is written in terms of itself
set_source_files_properties(${CMAKE_CURRENT_SOURCE_DIR}/de265_stubs.c PROPERTIES COMPILE_FLAGS "-fno-builtin")

add_filter(libde265
        "${LIBDE265_SRC}"
        "${LIBDE265_LIB}"
        []
        ""
        "${LIBDE265_INC}"
        "-fwasm-exceptions -s SUPPORT_LONGJMP=wasm -Wl,-Bsymbolic"
        "1")
