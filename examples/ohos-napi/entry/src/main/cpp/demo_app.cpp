#include "demo_app.h"

#include <hilog/log.h>

#include "demo_common.h"

namespace demo {

void DemoApp::UpdateDensity() {
  menu_.SetDensity(width_vp_, height_vp_, vp_per_px_);
  selftest_.SetDensity(width_vp_, height_vp_, vp_per_px_);
  timing_.SetDensity(width_vp_, height_vp_, vp_per_px_);
}

int32_t DemoApp::StartPage(ArkUI_NodeContentHandle content) {
  UpdateDensity();
  const int32_t rc = page_.Start(content, [this](int32_t target) { OnTrigger(target); });
  if (rc != ARKUI_ERROR_CODE_NO_ERROR) {
    return rc;
  }
  const int32_t status = menu_.ShowAtPixels(980.0F, 420.0F);
  OH_LOG_Print(LOG_APP, LOG_INFO, kDomain, kTag, "menu on self-drawn page status=%{public}d", status);
  return status;
}

void DemoApp::SetPageSize(float width_vp, float height_vp) {
  if (width_vp <= 0.0F || height_vp <= 0.0F) {
    return;
  }
  width_vp_ = width_vp;
  height_vp_ = height_vp;
  page_.SetSize(width_vp, height_vp);
  UpdateDensity();
}

int32_t DemoApp::SetVpPerPx(double vp_per_px) {
  if (vp_per_px <= 0.0) {
    return NATIVE_MENU_ERR_INVALID_ARGUMENT;
  }
  vp_per_px_ = vp_per_px;
  UpdateDensity();
  OH_LOG_Print(LOG_APP, LOG_INFO, kDomain, kTag, "vp per px=%{public}f", vp_per_px);
  return NATIVE_MENU_OK;
}

std::string DemoApp::Probe() const {
  const native_menu::DeviceInfo device = native_menu::QueryDevice();
  const std::string text = FormatText(
      "header_abi=%u lib_abi=%u compatible=%d supported=%d level=%d vp_per_px=%.4f window=%.1fx%.1f vp",
      static_cast<unsigned>(NATIVE_MENU_ABI_VERSION), static_cast<unsigned>(native_menu::ApiVersion()),
      native_menu::AbiCompatible() ? 1 : 0, device.supported ? 1 : 0, device.level, vp_per_px_, width_vp_,
      height_vp_);
  OH_LOG_Print(LOG_APP, LOG_INFO, kDomain, kTag, "probe %{public}s", text.c_str());
  return text;
}

void DemoApp::OnTrigger(int32_t target) {
  if (target == kMenuTrigger) {
    const int32_t status = menu_.ShowAtPixels(static_cast<float>(page_.PointerX()),
                                             static_cast<float>(page_.PointerY()) + 2.0F);
    OH_LOG_Print(LOG_APP, LOG_INFO, kDomain, kTag, "menu opened status=%{public}d at %{public}.0f,%{public}.0f",
                 status, page_.PointerX(), page_.PointerY());
    return;
  }
  if (timing_listener_ != nullptr) {
    timing_listener_(target, timing_context_);
  }
}

std::string DemoApp::RunSelfTest(int32_t step) { return selftest_.Step(step); }

std::string DemoApp::SelfTestSummary() const { return selftest_.Summary(); }

std::string DemoApp::RunStress(int32_t mode) { return selftest_.Stress(mode); }

std::string DemoApp::RunTiming(int32_t mode, int32_t action, int32_t delay_ms) {
  const std::string line = timing_.Exec(mode, action, delay_ms);
  OH_LOG_Print(LOG_APP, LOG_INFO, kDomain, kTag, "[timing] %{public}s", line.c_str());
  return line;
}

void DemoApp::SetTimingListener(void (*listener)(int32_t, void*), void* context) {
  timing_listener_ = listener;
  timing_context_ = context;
}

int32_t DemoApp::ShowMenuAtVp(float x_vp, float y_vp) { return menu_.ShowAtVp(x_vp, y_vp); }

}  // namespace demo
