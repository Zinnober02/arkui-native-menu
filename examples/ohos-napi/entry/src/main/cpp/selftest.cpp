#include "selftest.h"

#include <vector>

#include <hilog/log.h>

namespace demo {

namespace {

std::vector<native_menu::Item> SelfTestItems() {
  return {
      native_menu::Item{"Copy Image", "Ctrl+C", true, true},
      native_menu::Item{"Save As...", "", true, false, NATIVE_MENU_ITEM_NORMAL,
                        {native_menu::Item{"PNG"}, native_menu::Item{"JPEG"}}},
      native_menu::Item{"", "", true, false, NATIVE_MENU_ITEM_SEPARATOR},
      native_menu::Item{"Quit", "", false},
  };
}

}  // namespace

void SelfTest::SetDensity(float width_vp, float height_vp, double vp_per_px) {
  width_vp_ = width_vp;
  height_vp_ = height_vp;
  vp_per_px_ = vp_per_px;
}

native_menu::Anchor SelfTest::AnchorAt(float px, float py) const {
  native_menu::Anchor anchor;
  anchor.x = static_cast<float>(static_cast<double>(px) * vp_per_px_);
  anchor.y = static_cast<float>(static_cast<double>(py) * vp_per_px_);
  anchor.available_width = width_vp_;
  anchor.available_height = height_vp_;
  anchor.placement = NATIVE_MENU_PLACEMENT_BELOW;
  return anchor;
}

native_menu::Status SelfTest::CreateDefault() {
  auto created = CreateTestMenu(
      [this](int32_t index) {
        ++item_clicks_;
        OH_LOG_Print(LOG_APP, LOG_INFO, kDomain, kTag, "selftest item click index=%{public}d", index);
      },
      [this](int32_t reason) {
        ++will_dismiss_count_;
        last_dismiss_reason_ = reason;
        OH_LOG_Print(LOG_APP, LOG_INFO, kDomain, kTag, "selftest will_dismiss reason=%{public}d", reason);
      },
      [this]() {
        ++did_disappear_count_;
        OH_LOG_Print(LOG_APP, LOG_INFO, kDomain, kTag, "selftest did_disappear count=%{public}d",
                     did_disappear_count_);
      });
  if (!created) {
    return created.status;
  }
  menu_ = std::move(created.menu);
  return native_menu::Status{};
}

std::string SelfTest::Step(int32_t step) {
  std::string log = StepImpl(step);
  log += TallyText(tally_);
  log += "\n";
  OH_LOG_Print(LOG_APP, LOG_INFO, kDomain, kTag, "selftest step=%{public}d\n%{public}s", step, log.c_str());
  return log;
}

std::string SelfTest::Summary() const { return TallyText(tally_); }

std::string SelfTest::Stress(int32_t mode) {
  std::string log;
  Tally tally;
  constexpr int32_t kRounds = 20;
  switch (mode) {
    case 0: {
      for (int32_t round = 0; round < kRounds; ++round) {
        auto created = CreateTestMenu([](int32_t) {}, [](int32_t) {}, []() {});
        if (!created) {
          AppendCheck(log, tally, false,
                      FormatText("第 %d 轮创建失败 status=%d", round, static_cast<int32_t>(created.status.status)));
          return log + TallyText(tally) + "\n";
        }
        created.menu.reset();
      }
      AppendCheck(log, tally, true, FormatText("创建+销毁 %d 轮", kRounds));
      break;
    }
    case 1: {
      for (int32_t round = 0; round < kRounds; ++round) {
        auto created = CreateTestMenu([](int32_t) {}, [](int32_t) {}, []() {});
        if (!created) {
          AppendCheck(log, tally, false,
                      FormatText("第 %d 轮创建失败 status=%d", round, static_cast<int32_t>(created.status.status)));
          return log + TallyText(tally) + "\n";
        }
        const native_menu::Status show_status = created->Show(AnchorAt(300.0F, 200.0F));
        if (!show_status.Ok()) {
          AppendCheck(log, tally, false,
                      FormatText("第 %d 轮 Show 失败 status=%d", round, static_cast<int32_t>(show_status.status)));
          return log + TallyText(tally) + "\n";
        }
        created.menu.reset();
      }
      AppendCheck(log, tally, true, FormatText("创建+显示+立即销毁 %d 轮", kRounds));
      break;
    }
    case 2: {
      std::vector<native_menu::Menu> kept;
      for (int32_t round = 0; round < kRounds; ++round) {
        auto created = CreateTestMenu([](int32_t) {}, [](int32_t) {}, []() {});
        if (!created) {
          AppendCheck(log, tally, false,
                      FormatText("第 %d 轮创建失败 status=%d", round, static_cast<int32_t>(created.status.status)));
          return log + TallyText(tally) + "\n";
        }
        kept.push_back(std::move(*created.menu));
      }
      AppendCheck(log, tally, true, FormatText("连续创建 %d 个菜单（不销毁）", kRounds));
      break;
    }
    default:
      AppendCheck(log, tally, false, FormatText("未知模式 %d", mode));
      break;
  }
  log += TallyText(tally);
  log += "\n";
  OH_LOG_Print(LOG_APP, LOG_INFO, kDomain, kTag, "stress mode=%{public}d\n%{public}s", mode, log.c_str());
  return log;
}

std::string SelfTest::StepImpl(int32_t step) {
  std::string log;
  Tally& tally = tally_;
  switch (step) {
    case 0: {
      AppendCheck(log, tally, NATIVE_MENU_ABI_VERSION == 4u,
                  FormatText("header ABI 版本=%u", static_cast<unsigned>(NATIVE_MENU_ABI_VERSION)));
      AppendCheck(log, tally, native_menu::AbiCompatible(),
                  FormatText("header ABI 与库一致：lib=%u", static_cast<unsigned>(native_menu::ApiVersion())));
      const native_menu::DeviceInfo device = native_menu::QueryDevice();
      AppendCheck(log, tally, device.status.Ok(),
                  FormatText("QueryDevice status=%d supported=%d level=%d",
                             static_cast<int32_t>(device.status.status), device.supported ? 1 : 0, device.level));
      break;
    }
    case 1: {
      NativeMenu* handle = reinterpret_cast<NativeMenu*>(0x1);
      const int32_t null_status = NativeMenu_Create(nullptr, &handle);
      AppendCheck(log, tally, null_status == NATIVE_MENU_ERR_INVALID_ARGUMENT && handle == nullptr,
                  FormatText("Create(nullptr) status=%d handle=%p", null_status,
                             reinterpret_cast<void*>(handle)));

      NativeMenuOptions truncated{};
      truncated.struct_size = 4;
      handle = nullptr;
      const int32_t truncated_status = NativeMenu_Create(&truncated, &handle);
      AppendCheck(log, tally, truncated_status == NATIVE_MENU_ERR_INVALID_ARGUMENT,
                  FormatText("Create(struct_size=4) status=%d", truncated_status));

      NativeMenuOptions empty_options{};
      empty_options.struct_size = sizeof(NativeMenuOptions);
      empty_options.desc.struct_size = sizeof(NativeMenuDesc);
      handle = nullptr;
      const int32_t empty_status = NativeMenu_Create(&empty_options, &handle);
      AppendCheck(log, tally, empty_status == NATIVE_MENU_ERR_INVALID_ARGUMENT,
                  FormatText("Create(空 items) status=%d", empty_status));

      const native_menu::Status create_status = CreateDefault();
      AppendCheck(log, tally, create_status.Ok(),
                  FormatText("C++ Menu::Create status=%d", static_cast<int32_t>(create_status.status)));
      break;
    }
    case 2: {
      if (!menu_.has_value()) {
        AppendCheck(log, tally, false, "菜单未创建，跳过第一次 Show");
        break;
      }
      const native_menu::Status status = menu_->Show(AnchorAt(300.0F, 200.0F));
      AppendCheck(log, tally, status.Ok(),
                  FormatText("第一次 Show status=%d", static_cast<int32_t>(status.status)));
      float width = 0.0F;
      float height = 0.0F;
      const native_menu::Status sized = menu_->QueryLayoutSize(&width, &height);
      // 布局尺寸是 px；dialog 里的节点在这一步可能还没完成布局，只记录不作为断言
      log += FormatText("[INFO] QueryLayoutSize=%d size=%.1fx%.1f px\n", sized.Ok() ? 1 : 0, width, height);
      AppendCheck(log, tally, menu_->IsShown(),
                  FormatText("IsShown=%d", menu_->IsShown() ? 1 : 0));
      break;
    }
    case 3: {
      if (!menu_.has_value()) {
        AppendCheck(log, tally, false, "菜单未创建，跳过重复 Show");
        break;
      }
      // 显示中再次 Show：库关闭旧 dialog 后按新锚点续开，两次显示各自有独立上下文
      const native_menu::Status status = menu_->Show(AnchorAt(300.0F, 200.0F));
      AppendCheck(log, tally, status.Ok(),
                  FormatText("显示中再次 Show status=%d", static_cast<int32_t>(status.status)));
      AppendCheck(log, tally, menu_->IsShown(),
                  FormatText("IsShown=%d", menu_->IsShown() ? 1 : 0));
      AppendCheck(log, tally, will_dismiss_count_ == 1,
                  FormatText("旧显示 will_dismiss 次数=%d", will_dismiss_count_));
      break;
    }
    case 4: {
      if (!menu_.has_value()) {
        AppendCheck(log, tally, false, "菜单未创建，跳过 Dismiss");
        break;
      }
      const native_menu::Status status = menu_->Dismiss();
      AppendCheck(log, tally, status.Ok(),
                  FormatText("Dismiss status=%d", static_cast<int32_t>(status.status)));
      break;
    }
    case 5: {
      if (!menu_.has_value()) {
        AppendCheck(log, tally, false, "菜单未创建，跳过关闭后检查");
        break;
      }
      AppendCheck(log, tally, !menu_->IsShown(),
                  FormatText("关闭后 IsShown=%d", menu_->IsShown() ? 1 : 0));
      AppendCheck(log, tally, will_dismiss_count_ == 2,
                  FormatText("will_dismiss 总计=%d（两次显示各一次）", will_dismiss_count_));
      AppendCheck(log, tally, did_disappear_count_ == 2,
                  FormatText("did_disappear 总计=%d（两次显示各一次）", did_disappear_count_));
      const native_menu::Status status = menu_->Show(AnchorAt(300.0F, 200.0F));
      AppendCheck(log, tally, status.Ok(),
                  FormatText("Destroy 前再 Show status=%d", static_cast<int32_t>(status.status)));
      menu_.reset();
      AppendCheck(log, tally, !menu_.has_value(), "显示中 Destroy 已提交（延迟释放）");
      break;
    }
    case 6: {
      // Destroy 之后不再有回调：did_disappear 停在两次显示的总数
      AppendCheck(log, tally, did_disappear_count_ == 2,
                  FormatText("Destroy 后 did_disappear 未再触发，总计=%d", did_disappear_count_));
      const native_menu::Status create_status = CreateDefault();
      AppendCheck(log, tally, create_status.Ok(),
                  FormatText("Destroy 后重新 Create status=%d", static_cast<int32_t>(create_status.status)));
      if (menu_.has_value()) {
        const native_menu::Status show_status = menu_->Show(AnchorAt(300.0F, 200.0F));
        AppendCheck(log, tally, show_status.Ok(),
                    FormatText("重新 Show status=%d", static_cast<int32_t>(show_status.status)));
      }
      break;
    }
    case 7: {
      if (!menu_.has_value()) {
        AppendCheck(log, tally, false, "菜单未创建，跳过 SetItemEnabled");
        break;
      }
      // SetItemEnabled：索引 3 是创建时 disabled 的 "Quit"，索引 2 是分隔线
      const native_menu::Status enable_status = menu_->SetItemEnabled(3, true);
      AppendCheck(log, tally, enable_status.Ok(),
                  FormatText("SetItemEnabled(3,true) status=%d", static_cast<int32_t>(enable_status.status)));
      const native_menu::Status separator_status = menu_->SetItemEnabled(2, true);
      AppendCheck(log, tally, separator_status.status == NATIVE_MENU_ERR_INVALID_ARGUMENT,
                  FormatText("SetItemEnabled(分隔线) status=%d",
                             static_cast<int32_t>(separator_status.status)));
      const native_menu::Status range_status = menu_->SetItemEnabled(99, true);
      AppendCheck(log, tally, range_status.status == NATIVE_MENU_ERR_INVALID_ARGUMENT,
                  FormatText("SetItemEnabled(99) status=%d", static_cast<int32_t>(range_status.status)));
      const native_menu::Status disable_status = menu_->SetItemEnabled(3, false);
      AppendCheck(log, tally, disable_status.Ok(),
                  FormatText("SetItemEnabled(3,false) status=%d", static_cast<int32_t>(disable_status.status)));
      const native_menu::Status dismiss_status = menu_->Dismiss();
      AppendCheck(log, tally, dismiss_status.Ok(),
                  FormatText("SetItemEnabled 之后 Dismiss status=%d",
                             static_cast<int32_t>(dismiss_status.status)));
      break;
    }
    case 8: {
      // QueryMaterial 只写调用方能容纳的字段，并保留调用方填写的 struct_size
      static NativeMenuItem raw_items[2] = {
          {"Copy Image", "Ctrl+C", 1, 0, NATIVE_MENU_ITEM_NORMAL, nullptr, 0},
          {"Quit", "", 0, 0, NATIVE_MENU_ITEM_NORMAL, nullptr, 0},
      };
      NativeMenuOptions options{};
      options.struct_size = sizeof(NativeMenuOptions);
      options.material.struct_size = sizeof(NativeMenuMaterial);
      options.material.style = NATIVE_MENU_STYLE_THICK;
      options.desc.struct_size = sizeof(NativeMenuDesc);
      options.desc.items = raw_items;
      options.desc.item_count = 2;
      NativeMenu* handle = nullptr;
      const int32_t create_status = NativeMenu_Create(&options, &handle);
      AppendCheck(log, tally, create_status == NATIVE_MENU_OK && handle != nullptr,
                  FormatText("C ABI Create status=%d", create_status));
      if (handle != nullptr) {
        NativeMenuMaterial small{};
        small.struct_size = 8;
        const int32_t small_status = NativeMenu_QueryMaterial(handle, &small);
        AppendCheck(log, tally,
                    small_status == NATIVE_MENU_OK && small.struct_size == 8 &&
                        small.style == NATIVE_MENU_STYLE_THICK,
                    FormatText("QueryMaterial(struct_size=8) status=%d struct_size=%u style=%d", small_status,
                               static_cast<unsigned>(small.struct_size), small.style));
        NativeMenuMaterial tiny{};
        tiny.struct_size = 4;
        const int32_t tiny_status = NativeMenu_QueryMaterial(handle, &tiny);
        AppendCheck(log, tally, tiny_status == NATIVE_MENU_ERR_INVALID_ARGUMENT,
                    FormatText("QueryMaterial(struct_size=4) status=%d", tiny_status));
        // 先设一个颜色，再取消；QueryMaterial 不能读到过期颜色
        uint32_t color = 0x80112233;
        const int32_t set_status = NativeMenu_SetMaterialColor(handle, &color);
        const int32_t clear_status = NativeMenu_SetMaterialColor(handle, nullptr);
        NativeMenuMaterial cleared{};
        cleared.struct_size = sizeof(NativeMenuMaterial);
        const int32_t cleared_status = NativeMenu_QueryMaterial(handle, &cleared);
        AppendCheck(log, tally,
                    clear_status == NATIVE_MENU_OK && set_status == NATIVE_MENU_OK &&
                        cleared_status == NATIVE_MENU_OK && cleared.has_material_color == 0 &&
                        cleared.material_color == 0,
                    FormatText("SetMaterialColor(NULL) status=%d has_color=%u color=%u", clear_status,
                               static_cast<unsigned>(cleared.has_material_color),
                               static_cast<unsigned>(cleared.material_color)));
        NativeMenuMaterial full{};
        full.struct_size = sizeof(NativeMenuMaterial);
        const int32_t full_status = NativeMenu_QueryMaterial(handle, &full);
        AppendCheck(log, tally,
                    full_status == NATIVE_MENU_OK && full.style == NATIVE_MENU_STYLE_THICK &&
                        full.struct_size == sizeof(NativeMenuMaterial),
                    FormatText("QueryMaterial(完整) status=%d style=%d", full_status, full.style));
        NativeMenu_Destroy(handle);
      }
      break;
    }
    case 9: {
      const double px = 300.0;
      const double vp = px * vp_per_px_;
      AppendCheck(log, tally, vp_per_px_ > 0.0 && vp_per_px_ <= 1.0,
                  FormatText("密度换算 %.0f px -> %.1f vp（vp_per_px=%.4f）", px, vp, vp_per_px_));
      AppendCheck(log, tally, width_vp_ > 0.0F && height_vp_ > 0.0F,
                  FormatText("可用区域 %.1fx%.1f vp", width_vp_, height_vp_));
      break;
    }
    default:
      AppendCheck(log, tally, false, FormatText("未知步骤 %d", step));
      break;
  }
  return log;
}

}  // namespace demo
