#include "arkui_nodes.h"

#include <arkui/native_interface.h>
#include <arkui/native_node.h>

namespace demo {

void Nodes::Init() {
  if (api == nullptr) {
    OH_ArkUI_GetModuleInterface(ARKUI_NATIVE_NODE, ArkUI_NativeNodeAPI_1, api);
  }
}

void Nodes::SetFloat(ArkUI_NodeHandle node, ArkUI_NodeAttributeType attr, float value) const {
  ArkUI_NumberValue values[1];
  values[0].f32 = value;
  ArkUI_AttributeItem item = {values, 1, nullptr, nullptr};
  api->setAttribute(node, attr, &item);
}

void Nodes::SetInt(ArkUI_NodeHandle node, ArkUI_NodeAttributeType attr, int32_t value) const {
  ArkUI_NumberValue values[1];
  values[0].i32 = value;
  ArkUI_AttributeItem item = {values, 1, nullptr, nullptr};
  api->setAttribute(node, attr, &item);
}

void Nodes::SetU32(ArkUI_NodeHandle node, ArkUI_NodeAttributeType attr, uint32_t value) const {
  ArkUI_NumberValue values[1];
  values[0].u32 = value;
  ArkUI_AttributeItem item = {values, 1, nullptr, nullptr};
  api->setAttribute(node, attr, &item);
}

void Nodes::SetEdges(ArkUI_NodeHandle node, ArkUI_NodeAttributeType attr, float top, float right, float bottom,
                      float left) const {
  ArkUI_NumberValue values[4];
  values[0].f32 = top;
  values[1].f32 = right;
  values[2].f32 = bottom;
  values[3].f32 = left;
  ArkUI_AttributeItem item = {values, 4, nullptr, nullptr};
  api->setAttribute(node, attr, &item);
}

void Nodes::SetString(ArkUI_NodeHandle node, ArkUI_NodeAttributeType attr, const char* value) const {
  ArkUI_AttributeItem item = {nullptr, 0, value, nullptr};
  api->setAttribute(node, attr, &item);
}

ArkUI_NodeHandle Nodes::Text(const char* text, float fontSize, int32_t weight, uint32_t color) const {
  ArkUI_NodeHandle node = api->createNode(ARKUI_NODE_TEXT);
  SetString(node, NODE_TEXT_CONTENT, text);
  SetFloat(node, NODE_FONT_SIZE, fontSize);
  SetInt(node, NODE_FONT_WEIGHT, weight);
  SetU32(node, NODE_FONT_COLOR, color);
  return node;
}

ArkUI_NodeHandle Nodes::Block(uint32_t color) const {
  ArkUI_NodeHandle node = api->createNode(ARKUI_NODE_COLUMN);
  SetFloat(node, NODE_WIDTH, 170.0F);
  SetFloat(node, NODE_HEIGHT, 130.0F);
  SetFloat(node, NODE_BORDER_RADIUS, 18.0F);
  SetU32(node, NODE_BACKGROUND_COLOR, color);
  return node;
}

}  // namespace demo
