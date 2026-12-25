#!/bin/sh
# 统一测试入口：zig 纯逻辑与封装测试、C/C++ ABI 测试、Rust 测试。
set -e
cd "$(dirname "$0")/.."
: "${OHOS_NDK_HOME:?请设置 OHOS_NDK_HOME 指向鸿蒙 NDK}"

echo '== zig build（产出 libnative_menu.so）'
zig build -Dohos-ndk="$OHOS_NDK_HOME"

echo '== zig 纯逻辑与封装层测试'
zig build test -Dohos-ndk="$OHOS_NDK_HOME"

echo '== C ABI 测试（C11）'
zig cc -std=c11 -I include -o tests/.test_abi_c tests/abi_test.c
./tests/.test_abi_c

echo '== C++ ABI 与封装测试（链接真实 libnative_menu.so）'
zig c++ -std=c++17 -I include -o tests/.test_abi tests/abi_test.cpp \
    -L zig-out/lib -lnative_menu -L /system/lib64 -lace_ndk.z \
    -Wl,-rpath,'$ORIGIN/../zig-out/lib:/system/lib64'
./tests/.test_abi

echo '== Rust 测试（链接真实 libnative_menu.so）'
(cd rust && cargo test --lib)

rm -f tests/.test_abi tests/.test_abi_c
echo '全部测试通过'
