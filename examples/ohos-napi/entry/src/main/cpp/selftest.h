#pragma once

#include <cstdint>
#include <optional>
#include <string>

#include "demo_common.h"
#include "menu_demo.h"

namespace demo {

class SelfTest {
 public:
  std::string Step(int32_t step);
  std::string Summary() const;
  std::string Stress(int32_t mode);
  void SetDensity(float width_vp, float height_vp, double vp_per_px);

 private:
  native_menu::Anchor AnchorAt(float px, float py) const;
  native_menu::Status CreateDefault();
  std::string StepImpl(int32_t step);

  std::optional<native_menu::Menu> menu_;
  int32_t item_clicks_ = 0;
  int32_t will_dismiss_count_ = 0;
  int32_t did_disappear_count_ = 0;
  int32_t last_dismiss_reason_ = -1;
  Tally tally_;
  float width_vp_ = 1360.0F;
  float height_vp_ = 860.0F;
  double vp_per_px_ = 1.0;
};

}  // namespace demo
