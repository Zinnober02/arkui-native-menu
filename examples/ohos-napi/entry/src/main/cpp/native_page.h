#pragma once

#include <chrono>
#include <cstdint>
#include <functional>

#include <arkui/native_material.h>
#include <arkui/native_node.h>

#include "arkui_nodes.h"

namespace demo {

constexpr int32_t kTriggerLeftClick = 0;
constexpr int32_t kTriggerRightClick = 1;
constexpr int32_t kTriggerLongPress = 2;
constexpr long long kLongPressMs = 800;
constexpr int32_t kTimingTriggerBase = 100;
constexpr int32_t kTimingTriggerCount = 3;
constexpr int32_t kPageMaterialTrigger = kTimingTriggerBase + kTimingTriggerCount;

// 菜单手势的目标：左键、右键、长按、键盘共用同一个入口。
constexpr int32_t kMenuTrigger = -1;

class NativePage {
 public:
  using TriggerCallback = std::function<void(int32_t target)>;

  int32_t Start(ArkUI_NodeContentHandle content, TriggerCallback on_trigger);
  void Stop();
  void SetSize(float width_vp, float height_vp);
  int32_t MountMaterialCard();
  double PointerX() const { return pointer_x_; }
  double PointerY() const { return pointer_y_; }

 private:
  void Build();
  ArkUI_NodeHandle MakeTrigger(const char* title, const char* detail, uint32_t color,
                               bool with_accessibility) const;
  ArkUI_NodeHandle CreateMaterialCard() const;
  void RegisterTrigger(ArkUI_NodeHandle trigger, int32_t target, ArkUI_NodeEventType type);
  void Dispatch(ArkUI_NodeEvent* event);
  static void EventReceiver(ArkUI_NodeEvent* event);

  Nodes nodes_;
  ArkUI_NodeContentHandle content_ = nullptr;
  ArkUI_NodeHandle root_ = nullptr;
  ArkUI_NodeHandle material_card_ = nullptr;
  ArkUI_ImmersiveMaterialHandle material_ = nullptr;
  TriggerCallback on_trigger_;
  double pointer_x_ = 240.0;
  double pointer_y_ = 240.0;
  std::chrono::steady_clock::time_point touch_down_;
  bool touch_active_ = false;
  bool suppress_click_ = false;
  static NativePage* active_;
};

}  // namespace demo
