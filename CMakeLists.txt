# Copyright (C) 2023 Spacemit Co., Ltd.

cmake_minimum_required (VERSION 3.0)
project (k1x-v2d)

aux_source_directory(dmabufheap DMABUFHEAP)
add_library(dmabufheap SHARED ${DMABUFHEAP})
target_include_directories(dmabufheap PUBLIC dmabufheap)
target_link_libraries(dmabufheap)

aux_source_directory(lib V2D_LIB)
add_library(v2d SHARED ${V2D_LIB})
target_include_directories(v2d PUBLIC inc)
target_link_libraries(v2d)

add_executable(v2d_test v2d_test.c)
target_include_directories(v2d_test PUBLIC inc)
target_link_libraries(v2d_test v2d dmabufheap)

install(TARGETS v2d_test RUNTIME DESTINATION "${CMAKE_INSTALL_PREFIX}/bin")
install(TARGETS v2d dmabufheap LIBRARY DESTINATION "${CMAKE_INSTALL_PREFIX}/lib")
install(DIRECTORY res/
        DESTINATION share/v2d
        FILES_MATCHING
        PATTERN "*.yuv"
        PATTERN "*.fbc"
        PATTERN "*.rgb"
        PATTERN "*.raw") 