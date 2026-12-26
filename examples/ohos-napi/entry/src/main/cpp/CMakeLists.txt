cmake_minimum_required(VERSION 3.5.0)
project(NativeMenuDemo CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(NATIVERENDER_ROOT_PATH ${CMAKE_CURRENT_SOURCE_DIR})

# 组件库由仓库根目录的 zig build 产出；CMake 负责在源码变化时重新构建它。
set(ZIG_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../../../../../..)
set(ZIG_NATIVE_MENU_LIB ${ZIG_DIR}/zig-out/lib/libnative_menu.so)
set(ZIG_SOURCES
    ${ZIG_DIR}/build.zig
    ${ZIG_DIR}/include/native_menu.h
    ${ZIG_DIR}/include/arkui_ffi.h
    ${ZIG_DIR}/src/native_menu.zig
    ${ZIG_DIR}/src/menu_state.zig
)

find_program(ZIG_EXECUTABLE zig HINTS $ENV{HOME}/.harmonybrew/bin)
if(NOT ZIG_EXECUTABLE)
    message(FATAL_ERROR "找不到 zig，libnative_menu.so 无法构建")
endif()

# hvigor 把 NDK 根目录作为 OHOS_SDK_NATIVE 传进 CMake。
if(OHOS_SDK_NATIVE)
    set(ZIG_NDK_ARG -Dohos-ndk=${OHOS_SDK_NATIVE})
endif()

add_custom_command(
    OUTPUT ${ZIG_NATIVE_MENU_LIB}
    COMMAND ${ZIG_EXECUTABLE} build ${ZIG_NDK_ARG}
    WORKING_DIRECTORY ${ZIG_DIR}
    DEPENDS ${ZIG_SOURCES}
    COMMENT "构建 libnative_menu.so"
    VERBATIM)
add_custom_target(zig_native_menu ALL DEPENDS ${ZIG_NATIVE_MENU_LIB})

include_directories(${NATIVERENDER_ROOT_PATH})
include_directories(${ZIG_DIR}/include)

add_library(entry SHARED
    napi_init.cpp
    demo_app.cpp
    native_page.cpp
    menu_demo.cpp
    selftest.cpp
    timing_test.cpp
    arkui_nodes.cpp
    napi_helpers.cpp
    xcomponent_test.cpp)
target_compile_features(entry PUBLIC cxx_std_17)
add_dependencies(entry zig_native_menu)
target_link_libraries(entry PUBLIC libace_napi.z.so libhilog_ndk.z.so libace_ndk.z.so libnative_window.so libEGL.so libGLESv3.so ${ZIG_NATIVE_MENU_LIB})

# hvigor 从 CMake 产物目录收集要打包进 HAP 的 *.so，组件库要放到 libentry.so 旁边。
add_custom_command(
    TARGET entry POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${ZIG_NATIVE_MENU_LIB} $<TARGET_FILE_DIR:entry>/libnative_menu.so
    COMMENT "复制 libnative_menu.so 到 CMake 产物目录")
