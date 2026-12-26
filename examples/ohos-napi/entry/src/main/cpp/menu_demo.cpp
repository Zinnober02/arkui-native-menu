#include "menu_demo.h"

#include <optional>

#include <hilog/log.h>

#include "demo_common.h"

namespace demo {

native_menu::Layout MenuDemo::DialogLayout() {
  return native_menu::Layout{20.0F, 190.0F, 4.0F, 40.0F, 12.0F, 16.0F, 12.0F, true};
}

void MenuDemo::SetDensity(float width_vp, float height_vp, double vp_per_px) {
  width_vp_ = width_vp;
  height_vp_ = height_vp;
  vp_per_px_ = vp_per_px;
}

native_menu::Anchor MenuDemo::AnchorAt(float anchor_x_px, float anchor_y_px) const {
  native_menu::Anchor anchor;
  anchor.x = static_cast<float>(static_cast<double>(anchor_x_px) * vp_per_px_);
  anchor.y = static_cast<float>(static_cast<double>(anchor_y_px) * vp_per_px_);
  anchor.available_width = width_vp_;
  anchor.available_height = height_vp_;
  anchor.placement = NATIVE_MENU_PLACEMENT_BELOW;
  return anchor;
}

native_menu::CreateResult CreateTestMenu(std::function<void(int32_t)> on_click,
                                        std::function<void(int32_t)> on_will_dismiss,
                                        std::function<void()> on_did_disappear) {
  return native_menu::Menu::Builder()
      .items({
          native_menu::Item{"Copy Image", "Ctrl+C", true, true},
          native_menu::Item{"Save As...", "", true, false, NATIVE_MENU_ITEM_NORMAL,
                            {native_menu::Item{"PNG"}, native_menu::Item{"JPEG"}}},
          native_menu::Item{"", "", true, false, NATIVE_MENU_ITEM_SEPARATOR},
          native_menu::Item{"Quit", "", false},
      })
      .layout(MenuDemo::DialogLayout())
      .on_click(std::move(on_click))
      .on_will_dismiss(std::move(on_will_dismiss))
      .on_did_disappear(std::move(on_did_disappear))
      .build();
}

native_menu::CreateResult MenuDemo::CreateInteractive() {
  return native_menu::Menu::Builder()
      .item(native_menu::Item{"Copy Image", "Ctrl+C", true, true})
      .item(native_menu::Item{"Save As...", "Ctrl+Shift+S", true, false, NATIVE_MENU_ITEM_NORMAL,
                              {native_menu::Item{"PNG"}, native_menu::Item{"JPEG"},
                               native_menu::Item{"WebP"}}})
      .separator()
      .group_header("Window")
      .item(native_menu::Item{"Open Settings", "Ctrl+,"})
      .item(native_menu::Item{"Quit Sniplite", "Alt+F4", false})
      .material(native_menu::Material{NATIVE_MENU_STYLE_REGULAR, std::nullopt, true, true,
                                      native_menu::LightEffect{}})
      .layout(DialogLayout())
      .on_click([](int32_t index) {
        OH_LOG_Print(LOG_APP, LOG_INFO, kDomain, kTag, "item click index=%{public}d", index);
      })
      .on_will_dismiss([](int32_t reason) {
        OH_LOG_Print(LOG_APP, LOG_INFO, kDomain, kTag, "menu will dismiss reason=%{public}d", reason);
      })
      .on_did_disappear([]() { OH_LOG_Print(LOG_APP, LOG_INFO, kDomain, kTag, "menu did disappear"); })
      .build();
}

int32_t MenuDemo::ShowAtPixels(float anchor_x_px, float anchor_y_px) {
  const native_menu::Anchor anchor = AnchorAt(anchor_x_px, anchor_y_px);
  return ShowAtVp(anchor.x, anchor.y);
}

int32_t MenuDemo::ShowAtVp(float anchor_x_vp, float anchor_y_vp) {
  if (!interactive_.has_value()) {
    auto created = CreateInteractive();
    if (!created) {
      OH_LOG_Print(LOG_APP, LOG_ERROR, kDomain, kTag, "menu create failed status=%{public}d",
                   static_cast<int32_t>(created.status.status));
      return static_cast<int32_t>(created.status.status);
    }
    interactive_ = std::move(created.menu);
  }
  native_menu::Anchor anchor;
  anchor.x = anchor_x_vp;
  anchor.y = anchor_y_vp;
  anchor.available_width = width_vp_;
  anchor.available_height = height_vp_;
  anchor.placement = NATIVE_MENU_PLACEMENT_BELOW;
  const native_menu::Status status = interactive_->Show(anchor);
  OH_LOG_Print(LOG_APP, LOG_INFO, kDomain, kTag, "menu show status=%{public}d anchor vp=%{public}.1f,%{public}.1f",
               static_cast<int32_t>(status.status), anchor.x, anchor.y);
  return static_cast<int32_t>(status.status);
}

}  // namespace demo
