#include "native_page.h"

#include <chrono>

#include <hilog/log.h>
#include <arkui/native_interface_focus.h>
#include <arkui/native_key_event.h>
#include <arkui/ui_input_event.h>

#include "demo_common.h"
#include "native_menu.h"

namespace demo {

NativePage* NativePage::active_ = nullptr;

namespace {

constexpr int32_t kTriggerCount = 4;
const uint32_t kTriggerColors[kTriggerCount] = {0xFF1E88E5, 0xFF43A047, 0xFFF57C00, 0xFF8E24AA};
const char* kTriggerLabels[kTriggerCount] = {
    "Left click here", "Right click here", "Long press here (800ms)", "Press Menu key or F10"};

constexpr int32_t kTriggersPerRow = 2;

struct PageTrigger {
  int32_t target;
  uint32_t color;
  const char* title;
  const char* label;
};

const PageTrigger kPageTriggers[] = {
    {kTimingTriggerBase + 0, 0xFF6D4C41, "TIMING A", "Dismiss → Show @ 0/1/5/10/20/50ms"},
    {kTimingTriggerBase + 1, 0xFF00695C, "TIMING B", "Dismiss → Destroy @ 0/1/5/10/20/50ms"},
    {kTimingTriggerBase + 2, 0xFF4527A0, "REGRESSION", "self-test + stress"},
    {kPageMaterialTrigger, 0xFF37474F, "PAGE MATERIAL", "NODE_SYSTEM_MATERIAL on page"},
};
constexpr int32_t kPageTriggerCount = static_cast<int32_t>(sizeof(kPageTriggers) / sizeof(kPageTriggers[0]));

constexpr int32_t kTouchDown = 1;
constexpr int32_t kTouchUp = 3;
constexpr int32_t kKeyMenu = 2067;
constexpr int32_t kKeyF10 = 2099;

}  // namespace

void NativePage::Build() {
  ArkUI_NodeHandle backdrop = nodes_.api->createNode(ARKUI_NODE_COLUMN);
  nodes_.SetFloat(backdrop, NODE_WIDTH, 1200.0F);
  nodes_.SetFloat(backdrop, NODE_HEIGHT, 800.0F);
  nodes_.SetEdges(backdrop, NODE_PADDING, 40.0F, 0.0F, 0.0F, 48.0F);
  nodes_.SetU32(backdrop, NODE_BACKGROUND_COLOR, 0xFFF2F5FA);
  nodes_.SetInt(backdrop, NODE_COLUMN_ALIGN_ITEMS, ARKUI_HORIZONTAL_ALIGNMENT_START);

  ArkUI_NodeHandle title = nodes_.Text("native-drawn page", 26.0F, ARKUI_FONT_WEIGHT_W700, 0xFF17203A);
  nodes_.SetEdges(title, NODE_MARGIN, 8.0F, 0.0F, 20.0F, 0.0F);
  nodes_.api->addChild(backdrop, title);

  for (int32_t i = 0; i < kTriggerCount; ++i) {
    ArkUI_NodeHandle trigger = MakeTrigger(kTriggerLabels[i], nullptr, kTriggerColors[i], false);
    nodes_.api->addChild(backdrop, trigger);
    RegisterTrigger(trigger, i, NODE_ON_CLICK);
    RegisterTrigger(trigger, i, NODE_ON_MOUSE);
    RegisterTrigger(trigger, i, NODE_TOUCH_EVENT);
    (void)nodes_.api->addNodeEventReceiver(trigger, &NativePage::EventReceiver);
  }

  for (int32_t row_index = 0; row_index * kTriggersPerRow < kPageTriggerCount; ++row_index) {
    ArkUI_NodeHandle row = nodes_.api->createNode(ARKUI_NODE_ROW);
    nodes_.SetFloat(row, NODE_HEIGHT, 64.0F);
    nodes_.SetEdges(row, NODE_MARGIN, 4.0F, 0.0F, 0.0F, 0.0F);
    nodes_.SetInt(row, NODE_ROW_JUSTIFY_CONTENT, ARKUI_FLEX_ALIGNMENT_START);
    nodes_.SetInt(row, NODE_ROW_ALIGN_ITEMS, ARKUI_VERTICAL_ALIGNMENT_CENTER);
    for (int32_t column = 0; column < kTriggersPerRow; ++column) {
      const int32_t index = row_index * kTriggersPerRow + column;
      if (index >= kPageTriggerCount) {
        break;
      }
      const PageTrigger& spec = kPageTriggers[index];
      ArkUI_NodeHandle trigger = MakeTrigger(spec.title, spec.label, spec.color, true);
      nodes_.api->addChild(row, trigger);
      RegisterTrigger(trigger, spec.target, NODE_ON_CLICK);
      (void)nodes_.api->addNodeEventReceiver(trigger, &NativePage::EventReceiver);
    }
    nodes_.api->addChild(backdrop, row);
  }

  (void)nodes_.api->registerNodeEvent(backdrop, NODE_ON_KEY_EVENT, 0, nullptr);
  (void)nodes_.api->registerNodeEvent(backdrop, NODE_ON_KEY_PRE_IME, 0, nullptr);
  (void)nodes_.api->addNodeEventReceiver(backdrop, &NativePage::EventReceiver);
  root_ = backdrop;
  nodes_.SetInt(backdrop, NODE_FOCUSABLE, 1);
  nodes_.SetInt(backdrop, NODE_DEFAULT_FOCUS, 1);
}

ArkUI_NodeHandle NativePage::MakeTrigger(const char* title, const char* detail, uint32_t color,
                                         bool with_accessibility) const {
  ArkUI_NodeHandle trigger = nodes_.Block(color);
  nodes_.SetFloat(trigger, NODE_WIDTH, with_accessibility ? 244.0F : 380.0F);
  nodes_.SetFloat(trigger, NODE_HEIGHT, 56.0F);
  nodes_.SetFloat(trigger, NODE_BORDER_RADIUS, 12.0F);
  nodes_.SetEdges(trigger, NODE_MARGIN, with_accessibility ? 0.0F : 8.0F, with_accessibility ? 8.0F : 0.0F,
                   with_accessibility ? 0.0F : 8.0F, 0.0F);
  nodes_.SetInt(trigger, NODE_COLUMN_ALIGN_ITEMS, ARKUI_HORIZONTAL_ALIGNMENT_CENTER);
  nodes_.SetInt(trigger, NODE_COLUMN_JUSTIFY_CONTENT, ARKUI_FLEX_ALIGNMENT_CENTER);
  if (detail != nullptr) {
    nodes_.api->addChild(trigger, nodes_.Text(title, 14.0F, ARKUI_FONT_WEIGHT_W700, 0xFFFFFFFF));
    nodes_.api->addChild(trigger, nodes_.Text(detail, 11.0F, ARKUI_FONT_WEIGHT_W400, 0xFFF0F0F0));
  } else {
    nodes_.api->addChild(trigger, nodes_.Text(title, 16.0F, ARKUI_FONT_WEIGHT_W500, 0xFFFFFFFF));
  }
  nodes_.SetInt(trigger, NODE_HOVER_EFFECT, ARKUI_HOVER_EFFECT_AUTO);
  if (with_accessibility) {
    nodes_.SetU32(trigger, NODE_ACCESSIBILITY_ROLE, static_cast<uint32_t>(ARKUI_NODE_BUTTON));
    nodes_.SetString(trigger, NODE_ACCESSIBILITY_TEXT, title);
    nodes_.SetString(trigger, NODE_ACCESSIBILITY_DESCRIPTION, detail);
  }
  return trigger;
}

void NativePage::RegisterTrigger(ArkUI_NodeHandle trigger, int32_t target, ArkUI_NodeEventType type) {
  (void)nodes_.api->registerNodeEvent(trigger, type, target, nullptr);
}

void NativePage::Dispatch(ArkUI_NodeEvent* event) {
  if (event == nullptr) {
    return;
  }
  const ArkUI_NodeEventType type = OH_ArkUI_NodeEvent_GetEventType(event);
  ArkUI_UIInputEvent* input = OH_ArkUI_NodeEvent_GetInputEvent(event);
  const int32_t target = OH_ArkUI_NodeEvent_GetTargetId(event);
  OH_LOG_Print(LOG_APP, LOG_INFO, kDomain, kTag, "trigger event type=%{public}d target=%{public}d",
               static_cast<int32_t>(type), target);

  if (type == NODE_ON_CLICK && target == kPageMaterialTrigger) {
    OH_LOG_Print(LOG_APP, LOG_INFO, kDomain, kTag, "page material experiment rc=%{public}d", MountMaterialCard());
    return;
  }
  if (type == NODE_ON_CLICK && target >= kTimingTriggerBase &&
      target < kTimingTriggerBase + kTimingTriggerCount) {
    if (on_trigger_) {
      on_trigger_(target - kTimingTriggerBase);
    }
    return;
  }
  if (type == NODE_ON_CLICK) {
    if (suppress_click_) {
      suppress_click_ = false;
      return;
    }
    if (target != kTriggerLeftClick) {
      return;
    }
    if (input != nullptr) {
      pointer_x_ = OH_ArkUI_PointerEvent_GetWindowX(input);
      pointer_y_ = OH_ArkUI_PointerEvent_GetWindowY(input);
    }
    if (on_trigger_) {
      on_trigger_(kMenuTrigger);
    }
    return;
  }
  if (type == NODE_ON_MOUSE && input != nullptr) {
    const int32_t button = OH_ArkUI_MouseEvent_GetMouseButton(input);
    const int32_t action = OH_ArkUI_MouseEvent_GetMouseAction(input);
    pointer_x_ = OH_ArkUI_PointerEvent_GetWindowX(input);
    pointer_y_ = OH_ArkUI_PointerEvent_GetWindowY(input);
    OH_LOG_Print(LOG_APP, LOG_INFO, kDomain, kTag, "mouse button=%{public}d action=%{public}d", button, action);
    if (action == 1 && button == 2 && target == kTriggerRightClick && on_trigger_) {
      on_trigger_(kMenuTrigger);
    }
    return;
  }
  if (type == NODE_TOUCH_EVENT && input != nullptr) {
    const int32_t action = OH_ArkUI_UIInputEvent_GetAction(input);
    pointer_x_ = OH_ArkUI_PointerEvent_GetWindowX(input);
    pointer_y_ = OH_ArkUI_PointerEvent_GetWindowY(input);
    if (action == kTouchDown) {
      touch_down_ = std::chrono::steady_clock::now();
      touch_active_ = true;
      return;
    }
    if (action == kTouchUp && touch_active_) {
      touch_active_ = false;
      const auto held = std::chrono::duration_cast<std::chrono::milliseconds>(
          std::chrono::steady_clock::now() - touch_down_);
      OH_LOG_Print(LOG_APP, LOG_INFO, kDomain, kTag, "long press held=%{public}lldms",
                   static_cast<long long>(held.count()));
      if (held.count() >= kLongPressMs && target == kTriggerLongPress && on_trigger_) {
        suppress_click_ = true;
        on_trigger_(kMenuTrigger);
      }
    }
    return;
  }
  if ((type == NODE_ON_KEY_PRE_IME || type == NODE_ON_KEY_EVENT) && input != nullptr) {
    const int32_t key = OH_ArkUI_KeyEvent_GetKeyCode(input);
    const ArkUI_KeyEventType key_type = OH_ArkUI_KeyEvent_GetType(input);
    if ((key == kKeyMenu || key == kKeyF10) && key_type == ARKUI_KEY_EVENT_DOWN) {
      OH_ArkUI_KeyEvent_SetConsumed(input, true);
      if (type == NODE_ON_KEY_PRE_IME && on_trigger_) {
        on_trigger_(kMenuTrigger);
      }
    }
  }
}

void NativePage::EventReceiver(ArkUI_NodeEvent* event) {
  if (active_ != nullptr) {
    active_->Dispatch(event);
  }
}

int32_t NativePage::Start(ArkUI_NodeContentHandle content, TriggerCallback on_trigger) {
  nodes_.Init();
  content_ = content;
  Stop();
  active_ = this;
  on_trigger_ = std::move(on_trigger);
  Build();
  const int32_t rc = OH_ArkUI_NodeContent_AddNode(content_, root_);
  OH_LOG_Print(LOG_APP, LOG_INFO, kDomain, kTag, "self-drawn page addNode rc=%{public}d", rc);
  const ArkUI_ErrorCode focus_rc = OH_ArkUI_FocusRequest(root_);
  OH_LOG_Print(LOG_APP, LOG_INFO, kDomain, kTag, "focusRequest rc=%{public}d", static_cast<int32_t>(focus_rc));
  return rc;
}

void NativePage::Stop() {
  if (active_ == this) {
    active_ = nullptr;
  }
  if (content_ != nullptr && root_ != nullptr) {
    OH_ArkUI_NodeContent_RemoveNode(content_, root_);
  }
  if (root_ != nullptr) {
    nodes_.api->disposeNode(root_);
  }
  root_ = nullptr;
  material_card_ = nullptr;
  if (material_ != nullptr) {
    OH_ArkUI_NativeModule_ImmersiveMaterial_Destroy(material_);
    material_ = nullptr;
  }
}

void NativePage::SetSize(float width_vp, float height_vp) {
  if (root_ == nullptr) {
    return;
  }
  nodes_.SetFloat(root_, NODE_WIDTH, width_vp);
  nodes_.SetFloat(root_, NODE_HEIGHT, height_vp);
}

ArkUI_NodeHandle NativePage::CreateMaterialCard() const {
  ArkUI_NodeHandle card = nodes_.api->createNode(ARKUI_NODE_COLUMN);
  nodes_.SetFloat(card, NODE_WIDTH, 192.0F);
  nodes_.SetEdges(card, NODE_PADDING, 4.0F, 4.0F, 4.0F, 4.0F);
  nodes_.SetFloat(card, NODE_BORDER_RADIUS, 20.0F);
  nodes_.SetInt(card, NODE_COLUMN_ALIGN_ITEMS, ARKUI_HORIZONTAL_ALIGNMENT_CENTER);
  const char* labels[4] = {"Copy Image", "Save As...", "Open Settings", "Quit Sniplite"};
  const char* shortcuts[4] = {"Ctrl+C", "Ctrl+Shift+S", "Ctrl+,", "Alt+F4"};
  for (int32_t i = 0; i < 4; ++i) {
    ArkUI_NodeHandle row = nodes_.api->createNode(ARKUI_NODE_ROW);
    nodes_.SetFloat(row, NODE_WIDTH, 184.0F);
    nodes_.SetFloat(row, NODE_HEIGHT, 40.0F);
    nodes_.SetEdges(row, NODE_PADDING, 0.0F, 12.0F, 0.0F, 12.0F);
    nodes_.SetInt(row, NODE_ROW_JUSTIFY_CONTENT, ARKUI_FLEX_ALIGNMENT_SPACE_BETWEEN);
    nodes_.SetInt(row, NODE_ROW_ALIGN_ITEMS, ARKUI_VERTICAL_ALIGNMENT_CENTER);
    nodes_.api->addChild(row, nodes_.Text(labels[i], 16.0F, ARKUI_FONT_WEIGHT_W500, 0xE5000000));
    nodes_.api->addChild(row, nodes_.Text(shortcuts[i], 12.0F, ARKUI_FONT_WEIGHT_W400, 0x66000000));
    nodes_.api->addChild(card, row);
  }
  return card;
}

int32_t NativePage::MountMaterialCard() {
  if (root_ == nullptr) {
    return NATIVE_MENU_ERR_INVALID_ARGUMENT;
  }
  if (material_card_ != nullptr) {
    nodes_.api->removeChild(root_, material_card_);
    nodes_.api->disposeNode(material_card_);
    material_card_ = nullptr;
  }
  if (material_ != nullptr) {
    OH_ArkUI_NativeModule_ImmersiveMaterial_Destroy(material_);
    material_ = nullptr;
  }
  material_ = OH_ArkUI_NativeModule_ImmersiveMaterial_Create(ARKUI_IMMERSIVE_STYLE_REGULAR);
  if (material_ == nullptr) {
    return NATIVE_MENU_ERR_SYSTEM;
  }
  material_card_ = CreateMaterialCard();
  ArkUI_AttributeItem material_item = {nullptr, 0, nullptr, material_};
  const int32_t rc = nodes_.api->setAttribute(material_card_, NODE_SYSTEM_MATERIAL, &material_item);
  OH_LOG_Print(LOG_APP, LOG_INFO, kDomain, kTag, "page NODE_SYSTEM_MATERIAL rc=%{public}d", rc);
  nodes_.api->addChild(root_, material_card_);
  return rc == ARKUI_ERROR_CODE_NO_ERROR ? NATIVE_MENU_OK : NATIVE_MENU_ERR_SYSTEM;
}

}  // namespace demo
