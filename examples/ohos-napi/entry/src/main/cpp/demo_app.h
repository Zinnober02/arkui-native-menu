#pragma once

#include <cstdint>
#include <string>

#include <arkui/native_node.h>

#include "menu_demo.h"
#include "native_page.h"
#include "selftest.h"
#include "timing_test.h"

namespace demo {

class DemoApp {
 public:
  int32_t StartPage(ArkUI_NodeContentHandle content);
  void SetPageSize(float width_vp, float height_vp);
  int32_t SetVpPerPx(double vp_per_px);
  std::string Probe() const;
  std::string RunSelfTest(int32_t step);
  std::string SelfTestSummary() const;
  std::string RunStress(int32_t mode);
  std::string RunTiming(int32_t mode, int32_t action, int32_t delay_ms);
  void SetTimingListener(void (*listener)(int32_t mode, void* context), void* context);
  int32_t ShowMenuAtVp(float x_vp, float y_vp);

 private:
  void OnTrigger(int32_t target);
  void UpdateDensity();

  NativePage page_;
  MenuDemo menu_;
  SelfTest selftest_;
  TimingTest timing_;
  float width_vp_ = 1360.0F;
  float height_vp_ = 860.0F;
  double vp_per_px_ = 1.0;
  void (*timing_listener_)(int32_t, void*) = nullptr;
  void* timing_context_ = nullptr;
};

}  // namespace demo
