#include "timing_test.h"

#include <unistd.h>

#include <hilog/log.h>

#include "demo_common.h"
#include "menu_demo.h"

namespace demo {

void TimingTest::SetDensity(float width_vp, float height_vp, double vp_per_px) {
  width_vp_ = width_vp;
  height_vp_ = height_vp;
  vp_per_px_ = vp_per_px;
}

native_menu::Anchor TimingTest::AnchorAt(float px, float py) const {
  native_menu::Anchor anchor;
  anchor.x = static_cast<float>(static_cast<double>(px) * vp_per_px_);
  anchor.y = static_cast<float>(static_cast<double>(py) * vp_per_px_);
  anchor.available_width = width_vp_;
  anchor.available_height = height_vp_;
  anchor.placement = NATIVE_MENU_PLACEMENT_BELOW;
  return anchor;
}

std::string TimingTest::Prefix() const {
  const int32_t pid = static_cast<int32_t>(getpid());
  const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
      std::chrono::steady_clock::now() - test_start_);
  const char* mode = mode_ == 0 ? "A(show)" : "B(destroy)";
  return FormatText("mode=%s delay=%d t=%lldms pid=%d", mode, delay_ms_,
                    static_cast<long long>(elapsed.count()), pid);
}

std::string TimingTest::SnapshotText() {
  const native_menu::ShowState state = menu_ ? menu_->GetShowState() : native_menu::ShowState{};
  last_generation_ = state.generation;
  last_phase_ = static_cast<int32_t>(state.phase);
  last_shown_ = (menu_ && menu_->IsShown()) ? 1 : 0;
  last_will_dismiss_ = will_dismiss_count_;
  last_did_disappear_ = did_disappear_count_;
  return FormatText("gen=%u phase=%d shown=%d will=%d did=%d", state.generation,
                    static_cast<int32_t>(state.phase), last_shown_, will_dismiss_count_,
                    did_disappear_count_);
}

native_menu::Status TimingTest::Create() {
  auto created = CreateTestMenu(
      [this](int32_t) { ++item_clicks_; },
      [this](int32_t reason) {
        ++will_dismiss_count_;
        OH_LOG_Print(LOG_APP, LOG_INFO, kDomain, kTag,
                     "[timing] callback will_dismiss reason=%{public}d count=%{public}d", reason,
                     will_dismiss_count_);
      },
      [this]() {
        ++did_disappear_count_;
        OH_LOG_Print(LOG_APP, LOG_INFO, kDomain, kTag, "[timing] callback did_disappear count=%{public}d",
                     did_disappear_count_);
      });
  if (!created) {
    return created.status;
  }
  menu_ = std::move(created.menu);
  return native_menu::Status{};
}

std::string TimingTest::Exec(int32_t mode, int32_t action, int32_t delay_ms) {
  if (action == kTimingActionBegin) {
    mode_ = mode;
    delay_ms_ = delay_ms;
    item_clicks_ = 0;
    will_dismiss_count_ = 0;
    did_disappear_count_ = 0;
    destroyed_ = false;
    expect_open_ = false;
    wait_polls_ = 0;
    last_generation_ = 0;
    last_phase_ = 0;
    last_shown_ = 0;
    last_will_dismiss_ = 0;
    last_did_disappear_ = 0;
    test_start_ = std::chrono::steady_clock::now();
    const native_menu::Status status = Create();
    if (!status.Ok()) {
      return Prefix() + FormatText(" step=begin create_status=%d", static_cast<int32_t>(status.status));
    }
    const native_menu::Status show_status = menu_->Show(AnchorAt(300.0F, 200.0F));
    expect_open_ = show_status.Ok();
    return Prefix() + FormatText(" step=begin show_rc=%d %s", static_cast<int32_t>(show_status.status),
                                 SnapshotText().c_str());
  }
  if (action == kTimingActionDismiss) {
    if (!menu_.has_value()) {
      return Prefix() + " step=dismiss menu=none";
    }
    const native_menu::Status status = menu_->Dismiss();
    dismiss_at_ = std::chrono::steady_clock::now();
    expect_open_ = false;
    wait_polls_ = 0;
    return Prefix() + FormatText(" step=dismiss rc=%d %s", static_cast<int32_t>(status.status),
                                 SnapshotText().c_str());
  }
  if (action == kTimingActionResult) {
    if (!menu_.has_value()) {
      return Prefix() + " step=result menu=none";
    }
    const auto measured = std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now() - dismiss_at_);
    wait_polls_ = 0;
    if (mode_ == 0) {
      const native_menu::Status status = menu_->Show(AnchorAt(300.0F, 200.0F));
      expect_open_ = status.Ok();
      return Prefix() +
             FormatText(" step=reshow req=%dms measured=%.3fms rc=%d %s", delay_ms_,
                        static_cast<double>(measured.count()) / 1000.0,
                        static_cast<int32_t>(status.status), SnapshotText().c_str());
    }
    const std::string before = SnapshotText();
    menu_.reset();
    destroyed_ = true;
    expect_open_ = false;
    return Prefix() + FormatText(" step=destroy req=%dms measured=%.3fms before[%s] after[menu=destroyed]",
                                 delay_ms_, static_cast<double>(measured.count()) / 1000.0,
                                 before.c_str());
  }
  if (action == kTimingActionSnapshot) {
    if (!menu_.has_value()) {
      return Prefix() + FormatText(" step=snapshot menu=destroyed last[gen=%u phase=%d shown=%d will=%d did=%d]",
                                   last_generation_, last_phase_, last_shown_, last_will_dismiss_,
                                   last_did_disappear_);
    }
    return Prefix() + " step=snapshot " + SnapshotText();
  }
  if (action == kTimingActionCleanup) {
    if (!menu_.has_value()) {
      return Prefix() + " step=cleanup menu=none";
    }
    const native_menu::Status status = menu_->Dismiss();
    expect_open_ = false;
    wait_polls_ = 0;
    return Prefix() + FormatText(" step=cleanup rc=%d %s", static_cast<int32_t>(status.status),
                                 SnapshotText().c_str());
  }
  if (action == kTimingActionFinal) {
    if (menu_.has_value()) {
      (void)SnapshotText();
      menu_.reset();
      destroyed_ = true;
    }
    return Prefix() + FormatText(" step=final destroyed=%d last[gen=%u phase=%d shown=%d will=%d did=%d]",
                                 destroyed_ ? 1 : 0, last_generation_, last_phase_, last_shown_,
                                 last_will_dismiss_, last_did_disappear_);
  }
  if (action == kTimingActionWait) {
    ++wait_polls_;
    int32_t phase = static_cast<int32_t>(native_menu::ShowPhase::Hidden);
    int32_t shown = 0;
    bool settled = false;
    if (menu_.has_value()) {
      const native_menu::ShowState state = menu_->GetShowState();
      phase = static_cast<int32_t>(state.phase);
      shown = menu_->IsShown() ? 1 : 0;
      settled = expect_open_ ? (state.phase == native_menu::ShowPhase::Showing && shown != 0)
                             : (state.phase == native_menu::ShowPhase::Hidden && shown == 0);
    } else {
      settled = !expect_open_;
    }
    return Prefix() + FormatText(" step=wait settled=%d polls=%d phase=%d shown=%d will=%d did=%d",
                                 settled ? 1 : 0, wait_polls_, phase, shown, will_dismiss_count_,
                                 did_disappear_count_);
  }
  return Prefix() + FormatText(" step=unknown action=%d", action);
}

}  // namespace demo