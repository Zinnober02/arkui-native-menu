// 一次性汇总 native 实现要用的 ArkUI 头，供 Zig translate-c 翻译。
#ifndef ARKUI_FFI_H
#define ARKUI_FFI_H

// native_node.h 的 ArkUI_NodeEvent 用到 OH_PixelmapNative，先补上它的不透明声明所在头。
#include <multimedia/image_framework/image/pixelmap_native.h>

#include <arkui/native_interface.h>
#include <arkui/native_material.h>
#include <arkui/native_node.h>
#include <arkui/native_node_napi.h>
#include <arkui/native_dialog.h>
#include <arkui/native_key_event.h>
#include <arkui/native_interface_focus.h>
#include <arkui/ui_input_event.h>

#endif
