#pragma once

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>

#include "native_menu.hpp"

namespace demo {

constexpr int32_t kTimingActionBegin = 0;
constexpr int32_t kTimingActionDismiss = 1;
constexpr int32_t kTimingActionResult = 2;
constexpr int32_t kTimingActionSnapshot = 3;
constexpr int32_t kTimingActionCleanup = 4;
constexpr int32_t kTimingActionFinal = 5;
constexpr int32_t kTimingActionWait = 6;

class TimingTest {
 public:
  void SetDensity(float width_vp, float height_vp, double vp_per_px);
  std::string Exec(int32_t mode, int32_t action, int32_t delay_ms);

 private:
  std::string Prefix() const;
  std::string SnapshotText();
  native_menu::Status Create();
  native_menu::Anchor AnchorAt(float px, float py) const;

  std::optional<native_menu::Menu> menu_;
  int32_t item_clicks_ = 0;
  int32_t will_dismiss_count_ = 0;
  int32_t did_disappear_count_ = 0;
  int32_t mode_ = 0;
  int32_t delay_ms_ = 0;
  bool expect_open_ = false;
  bool destroyed_ = false;
  int32_t wait_polls_ = 0;
  uint32_t last_generation_ = 0;
  int32_t last_phase_ = 0;
  int32_t last_shown_ = 0;
  int32_t last_will_dismiss_ = 0;
  int32_t last_did_disappear_ = 0;
  std::chrono::steady_clock::time_point test_start_;
  std::chrono::steady_clock::time_point dismiss_at_;
  float width_vp_ = 1360.0F;
  float height_vp_ = 860.0F;
  double vp_per_px_ = 1.0;
};

}  // namespace demo