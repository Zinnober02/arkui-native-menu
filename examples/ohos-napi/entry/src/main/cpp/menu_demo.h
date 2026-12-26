#pragma once

#include <cstdint>
#include <functional>
#include <optional>

#include "native_menu.hpp"

namespace demo {

// 自测、压力测试与时序测试共用的菜单构造，回调由调用方给出。
native_menu::CreateResult CreateTestMenu(std::function<void(int32_t)> on_click,
                                        std::function<void(int32_t)> on_will_dismiss,
                                        std::function<void()> on_did_disappear);

class MenuDemo {
 public:
  static native_menu::Layout DialogLayout();
  void SetDensity(float width_vp, float height_vp, double vp_per_px);
  int32_t ShowAtPixels(float anchor_x_px, float anchor_y_px);
  int32_t ShowAtVp(float anchor_x_vp, float anchor_y_vp);

 private:
  native_menu::Anchor AnchorAt(float anchor_x_px, float anchor_y_px) const;
  native_menu::CreateResult CreateInteractive();

  std::optional<native_menu::Menu> interactive_;
  float width_vp_ = 1360.0F;
  float height_vp_ = 860.0F;
  double vp_per_px_ = 1.0;
};

}  // namespace demo
