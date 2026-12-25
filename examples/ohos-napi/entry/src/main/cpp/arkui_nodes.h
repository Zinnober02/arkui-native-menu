#pragma once

#include <cstdint>

#include <arkui/native_node.h>

namespace demo {

struct Nodes {
  ArkUI_NativeNodeAPI_1* api = nullptr;

  void Init();
  ArkUI_NodeHandle Text(const char* text, float fontSize, int32_t weight, uint32_t color) const;
  ArkUI_NodeHandle Block(uint32_t color) const;
  void SetFloat(ArkUI_NodeHandle node, ArkUI_NodeAttributeType attr, float value) const;
  void SetInt(ArkUI_NodeHandle node, ArkUI_NodeAttributeType attr, int32_t value) const;
  void SetU32(ArkUI_NodeHandle node, ArkUI_NodeAttributeType attr, uint32_t value) const;
  void SetEdges(ArkUI_NodeHandle node, ArkUI_NodeAttributeType attr, float top, float right, float bottom,
                float left) const;
  void SetString(ArkUI_NodeHandle node, ArkUI_NodeAttributeType attr, const char* value) const;
};

}  // namespace demo