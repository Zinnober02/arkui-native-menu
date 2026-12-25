// native_menu.hpp —— native 菜单的 C++ 封装（header-only）。
// C ABI 的结构、枚举与返回码全部来自 native_menu.h；
// 这一层只做句柄 RAII、std::function 回调承接、默认值、错误映射与 builder。
#ifndef NATIVE_MENU_HPP
#define NATIVE_MENU_HPP

#include <cstddef>
#include <cstdint>
#include <exception>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "native_menu.h"

namespace native_menu {

// 封装层自己的拒绝原因；库返回码始终是 native_menu.h 的 NativeMenuStatus。
enum class WrapperError : int32_t {
  None = 0,
  AbiMismatch,   // 头文件与运行时库的 ABI 版本不一致
  InvalidState,  // 在已移动或已销毁的菜单上调用
};

struct Status {
  NativeMenuStatus status = NATIVE_MENU_OK;
  WrapperError error = WrapperError::None;

  bool Ok() const { return error == WrapperError::None && status == NATIVE_MENU_OK; }
  explicit operator bool() const { return Ok(); }
};

// 库只返回头文件里的四个取值；其他码（含 ArkUI 原始码）统一算系统错误。
inline Status FromLibrary(int32_t rc) {
  Status out;
  switch (rc) {
    case NATIVE_MENU_OK:
      break;
    case NATIVE_MENU_ERR_INVALID_ARGUMENT:
    case NATIVE_MENU_ERR_NOT_SUPPORTED:
    case NATIVE_MENU_ERR_SYSTEM:
      out.status = static_cast<NativeMenuStatus>(rc);
      break;
    default:
      out.status = NATIVE_MENU_ERR_SYSTEM;
      break;
  }
  return out;
}

inline Status Rejected(WrapperError error) {
  Status out;
  out.error = error;
  return out;
}

inline uint32_t ApiVersion() { return NativeMenu_GetApiVersion(); }

// 创建菜单前必须为真，否则布局可能与运行时库不一致。
inline bool AbiCompatible() { return NativeMenu_GetApiVersion() == NATIVE_MENU_ABI_VERSION; }

// 创建时三种 mode 都有效：DEFAULT 不改写材质的 lightEffect，ENABLED 用 color 打开，
// DISABLED 显式关闭。创建之后 SetLightEffect 只有 ENABLED 与显式关闭两种结果，DEFAULT 等价于显式关闭。
struct Style {
  static constexpr NativeMenuStyle UltraThin = NATIVE_MENU_STYLE_ULTRA_THIN;
  static constexpr NativeMenuStyle Thin = NATIVE_MENU_STYLE_THIN;
  static constexpr NativeMenuStyle Regular = NATIVE_MENU_STYLE_REGULAR;
  static constexpr NativeMenuStyle Thick = NATIVE_MENU_STYLE_THICK;
  static constexpr NativeMenuStyle UltraThick = NATIVE_MENU_STYLE_ULTRA_THICK;
};

struct LightEffect {
  NativeMenuLightEffectMode mode = NATIVE_MENU_LIGHT_EFFECT_DEFAULT;
  uint32_t color = 0xFFFFFFFF;
};

struct Material {
  NativeMenuStyle style = NATIVE_MENU_STYLE_REGULAR;
  std::optional<uint32_t> color;
  bool apply_shadow = true;
  bool interactive = false;
  LightEffect light_effect;
};

// 聚合初始化：Item{"Copy Image", "Ctrl+C"}；分隔线与分组标题用 NATIVE_MENU_ITEM_* 指定 kind。
struct Item {
  std::string label;
  std::string label_info;
  bool enabled = true;
  bool selected = false;
  NativeMenuItemKind kind = NATIVE_MENU_ITEM_NORMAL;
  std::vector<Item> submenu;
};

// 0 表示沿用库内默认值
struct Layout {
  float corner_radius = 0.0F;
  float min_width = 0.0F;
  float padding = 0.0F;
  float item_height = 0.0F;
  float item_padding_horizontal = 0.0F;
  float label_font_size = 0.0F;
  float label_info_font_size = 0.0F;
  bool auto_cancel = true;
};

// 单位 vp；窗口指针的像素坐标先自行换算成 vp。
struct Anchor {
  float x = 0.0F;
  float y = 0.0F;
  float width = 0.0F;
  float height = 0.0F;
  float available_width = 0.0F;
  float available_height = 0.0F;
  NativeMenuPlacement placement = NATIVE_MENU_PLACEMENT_AUTO;
  bool subwindow = false;
};

struct Callbacks {
  std::function<void(int32_t)> on_item_click;
  // reason 取 NativeMenuDismissReason
  std::function<void(int32_t)> on_will_dismiss;
  std::function<void()> on_did_disappear;
  // 回调抛出的异常在这里交出，默认丢弃；异常不会越过 C ABI。
  std::function<void(std::exception_ptr)> on_exception;
};

struct DeviceInfo {
  bool supported = false;
  int32_t level = -1;
  Status status;
};

// 取值与 native_menu.h 的 NativeMenuPhase 同值。
enum class ShowPhase : int32_t {
  Hidden = NATIVE_MENU_PHASE_HIDDEN,
  Showing = NATIVE_MENU_PHASE_SHOWING,
  Closing = NATIVE_MENU_PHASE_CLOSING,
};

struct ShowState {
  uint32_t generation = 0;
  ShowPhase phase = ShowPhase::Hidden;
  Status status;
};

namespace detail {

// C ABI 回调的承接者。三个 thunk 是回收入口，回调抛出的异常在 Guard 里接住。
struct CallbackHost {
  Callbacks callbacks;

  void ItemClick(int32_t index) {
    Guard([this, index] {
      if (callbacks.on_item_click) {
        callbacks.on_item_click(index);
      }
    });
  }

  void WillDismiss(int32_t reason) {
    Guard([this, reason] {
      if (callbacks.on_will_dismiss) {
        callbacks.on_will_dismiss(reason);
      }
    });
  }

  void DidDisappear() {
    Guard([this] {
      if (callbacks.on_did_disappear) {
        callbacks.on_did_disappear();
      }
    });
  }

  static void ItemClickThunk(void* user_data, int32_t index) noexcept {
    if (user_data != nullptr) {
      static_cast<CallbackHost*>(user_data)->ItemClick(index);
    }
  }

  static void WillDismissThunk(void* user_data, int32_t reason) noexcept {
    if (user_data != nullptr) {
      static_cast<CallbackHost*>(user_data)->WillDismiss(reason);
    }
  }

  static void DidDisappearThunk(void* user_data) noexcept {
    if (user_data != nullptr) {
      static_cast<CallbackHost*>(user_data)->DidDisappear();
    }
  }

 private:
  template <typename Body>
  void Guard(Body&& body) {
    try {
      body();
    } catch (...) {
      const std::exception_ptr failure = std::current_exception();
      if (!callbacks.on_exception) {
        return;
      }
      try {
        callbacks.on_exception(failure);
      } catch (...) {
      }
    }
  }
};

// 条目树到 C ABI 布局的转换：每层一块 vector，子菜单指针在 Create 返回前保持有效。
class ItemTree {
 public:
  explicit ItemTree(std::vector<Item> items) : items_(std::move(items)) {}

  void Build() { root_ = Fill(items_); }

  const NativeMenuItem* Root() const { return root_; }
  int32_t Count() const { return static_cast<int32_t>(items_.size()); }

 private:
  // std::vector<NativeMenuItem> 在本层填完后不再改动，data() 指针保持稳定。
  const NativeMenuItem* Fill(const std::vector<Item>& items) {
    if (items.empty()) {
      return nullptr;
    }
    auto block = std::make_unique<std::vector<NativeMenuItem>>();
    block->resize(items.size());
    blocks_.push_back(std::move(block));
    std::vector<NativeMenuItem>& slot = *blocks_.back();
    for (size_t index = 0; index < items.size(); ++index) {
      NativeMenuItem& entry = slot[index];
      entry.label = items[index].label.c_str();
      entry.label_info = items[index].label_info.c_str();
      entry.enabled = items[index].enabled ? 1 : 0;
      entry.selected = items[index].selected ? 1 : 0;
      entry.kind = static_cast<int32_t>(items[index].kind);
      entry.submenu_items = nullptr;
      entry.submenu_count = 0;
      if (!items[index].submenu.empty()) {
        entry.submenu_items = Fill(items[index].submenu);
        entry.submenu_count = static_cast<int32_t>(items[index].submenu.size());
      }
    }
    return slot.data();
  }

  std::vector<Item> items_;
  std::vector<std::unique_ptr<std::vector<NativeMenuItem>>> blocks_;
  const NativeMenuItem* root_ = nullptr;
};

// 封装层结构到 NativeMenuOptions 的唯一转换点。
inline NativeMenuOptions MakeOptions(CallbackHost& host, const ItemTree& tree, const Material& material,
                                     const Layout& layout) {
  NativeMenuOptions options{};
  options.struct_size = sizeof(NativeMenuOptions);

  options.material.struct_size = sizeof(NativeMenuMaterial);
  options.material.style = static_cast<int32_t>(material.style);
  options.material.material_color = material.color.value_or(0);
  options.material.has_material_color = material.color.has_value() ? 1 : 0;
  options.material.apply_shadow = material.apply_shadow ? 1 : 0;
  options.material.interactive = material.interactive ? 1 : 0;
  options.material.light_effect = static_cast<int32_t>(material.light_effect.mode);
  options.material.light_effect_color = material.light_effect.color;

  options.desc.struct_size = sizeof(NativeMenuDesc);
  options.desc.items = tree.Root();
  options.desc.item_count = tree.Count();
  options.desc.corner_radius = layout.corner_radius;
  options.desc.min_width = layout.min_width;
  options.desc.padding = layout.padding;
  options.desc.item_height = layout.item_height;
  options.desc.item_padding_horizontal = layout.item_padding_horizontal;
  options.desc.label_font_size = layout.label_font_size;
  options.desc.label_info_font_size = layout.label_info_font_size;
  options.desc.auto_cancel = layout.auto_cancel ? 1 : 0;

  options.callbacks.struct_size = sizeof(NativeMenuCallbacks);
  options.callbacks.item_click = &CallbackHost::ItemClickThunk;
  options.callbacks.will_dismiss = &CallbackHost::WillDismissThunk;
  options.callbacks.did_disappear = &CallbackHost::DidDisappearThunk;
  options.user_data = &host;
  return options;
}

inline NativeMenuShowOptions MakeShowOptions(const Anchor& anchor) {
  NativeMenuShowOptions options{};
  options.struct_size = sizeof(NativeMenuShowOptions);
  options.anchor_x = anchor.x;
  options.anchor_y = anchor.y;
  options.anchor_width = anchor.width;
  options.anchor_height = anchor.height;
  options.available_width = anchor.available_width;
  options.available_height = anchor.available_height;
  options.placement = static_cast<int32_t>(anchor.placement);
  options.show_in_subwindow = anchor.subwindow ? 1 : 0;
  return options;
}

inline Material MakeMaterial(const NativeMenuMaterial& raw) {
  Material material;
  material.style = static_cast<NativeMenuStyle>(raw.style);
  if (raw.has_material_color != 0) {
    material.color = raw.material_color;
  }
  material.apply_shadow = raw.apply_shadow != 0;
  material.interactive = raw.interactive != 0;
  switch (raw.light_effect) {
    case NATIVE_MENU_LIGHT_EFFECT_ENABLED:
      material.light_effect.mode = NATIVE_MENU_LIGHT_EFFECT_ENABLED;
      break;
    case NATIVE_MENU_LIGHT_EFFECT_DISABLED:
      material.light_effect.mode = NATIVE_MENU_LIGHT_EFFECT_DISABLED;
      break;
    default:
      material.light_effect.mode = NATIVE_MENU_LIGHT_EFFECT_DEFAULT;
      break;
  }
  material.light_effect.color = raw.light_effect_color;
  return material;
}

}  // namespace detail

inline DeviceInfo QueryDevice() {
  DeviceInfo info;
  if (!AbiCompatible()) {
    info.status = Rejected(WrapperError::AbiMismatch);
    return info;
  }
  uint8_t supported = 0;
  int32_t level = 0;
  info.status = FromLibrary(NativeMenu_QueryDevice(&supported, &level));
  info.supported = supported != 0;
  info.level = info.status.Ok() ? level : -1;
  return info;
}

struct CreateResult;

class Menu {
 public:
  class Builder {
   public:
    Builder() = default;

    Builder& item(Item value) {
      items_.push_back(std::move(value));
      return *this;
    }

    Builder& submenu(std::vector<Item> children) {
      if (!items_.empty()) {
        items_.back().submenu = std::move(children);
      }
      return *this;
    }

    Builder& items(std::vector<Item> values) {
      for (Item& value : values) {
        items_.push_back(std::move(value));
      }
      return *this;
    }

    Builder& separator() { return item(Item{"", "", true, false, NATIVE_MENU_ITEM_SEPARATOR}); }

    Builder& group_header(std::string label) {
      return item(Item{std::move(label), "", true, false, NATIVE_MENU_ITEM_GROUP_HEADER});
    }

    Builder& material(Material value) {
      material_ = value;
      return *this;
    }

    Builder& layout(Layout value) {
      layout_ = value;
      return *this;
    }

    Builder& on_click(std::function<void(int32_t)> callback) {
      callbacks_.on_item_click = std::move(callback);
      return *this;
    }

    Builder& on_will_dismiss(std::function<void(int32_t)> callback) {
      callbacks_.on_will_dismiss = std::move(callback);
      return *this;
    }

    Builder& on_did_disappear(std::function<void()> callback) {
      callbacks_.on_did_disappear = std::move(callback);
      return *this;
    }

    Builder& on_exception(std::function<void(std::exception_ptr)> callback) {
      callbacks_.on_exception = std::move(callback);
      return *this;
    }

    CreateResult build();

   private:
    std::vector<Item> items_;
    Material material_;
    Layout layout_;
    Callbacks callbacks_;
  };

  Menu() = default;
  Menu(Menu&& other) noexcept = default;
  Menu& operator=(Menu&& other) noexcept = default;
  Menu(const Menu&) = delete;
  Menu& operator=(const Menu&) = delete;

  bool Valid() const { return impl_ != nullptr && impl_->handle != nullptr; }

  Status Show(const Anchor& anchor = {}) {
    if (!Valid()) {
      return Rejected(WrapperError::InvalidState);
    }
    const NativeMenuShowOptions options = detail::MakeShowOptions(anchor);
    return FromLibrary(NativeMenu_Show(impl_->handle, &options));
  }

  Status Dismiss() {
    if (!Valid()) {
      return Rejected(WrapperError::InvalidState);
    }
    return FromLibrary(NativeMenu_Dismiss(impl_->handle));
  }

  bool IsShown() const {
    if (!Valid()) {
      return false;
    }
    uint8_t shown = 0;
    return NativeMenu_IsShown(impl_->handle, &shown) == NATIVE_MENU_OK && shown != 0;
  }

  Status SetStyle(NativeMenuStyle style) {
    if (!Valid()) {
      return Rejected(WrapperError::InvalidState);
    }
    return FromLibrary(NativeMenu_SetStyle(impl_->handle, static_cast<int32_t>(style)));
  }

  // 传 nullopt 取消材质颜色，QueryMaterial 之后 color 为空。
  Status SetMaterialColor(std::optional<uint32_t> color) {
    if (!Valid()) {
      return Rejected(WrapperError::InvalidState);
    }
    if (!color.has_value()) {
      return FromLibrary(NativeMenu_SetMaterialColor(impl_->handle, nullptr));
    }
    uint32_t value = color.value();
    return FromLibrary(NativeMenu_SetMaterialColor(impl_->handle, &value));
  }

  Status SetApplyShadow(bool apply_shadow) {
    if (!Valid()) {
      return Rejected(WrapperError::InvalidState);
    }
    return FromLibrary(NativeMenu_SetApplyShadow(impl_->handle, apply_shadow ? 1 : 0));
  }

  Status SetInteractive(bool interactive) {
    if (!Valid()) {
      return Rejected(WrapperError::InvalidState);
    }
    return FromLibrary(NativeMenu_SetInteractive(impl_->handle, interactive ? 1 : 0));
  }

  // 创建之后只有 ENABLED 与显式关闭两种结果，DEFAULT 按显式关闭处理。
  Status SetLightEffect(LightEffect light_effect) {
    if (!Valid()) {
      return Rejected(WrapperError::InvalidState);
    }
    if (light_effect.mode != NATIVE_MENU_LIGHT_EFFECT_ENABLED) {
      return FromLibrary(NativeMenu_SetLightEffect(impl_->handle, nullptr));
    }
    uint32_t color = light_effect.color;
    return FromLibrary(NativeMenu_SetLightEffect(impl_->handle, &color));
  }

  Status SetSelectedIndex(int32_t index) {
    if (!Valid()) {
      return Rejected(WrapperError::InvalidState);
    }
    return FromLibrary(NativeMenu_SetSelectedIndex(impl_->handle, index));
  }

  Status SetItemEnabled(int32_t index, bool enabled) {
    if (!Valid()) {
      return Rejected(WrapperError::InvalidState);
    }
    return FromLibrary(NativeMenu_SetItemEnabled(impl_->handle, index, enabled ? 1 : 0));
  }

  std::optional<Material> QueryMaterial() const {
    if (!Valid()) {
      return std::nullopt;
    }
    NativeMenuMaterial raw{};
    raw.struct_size = sizeof(NativeMenuMaterial);
    if (NativeMenu_QueryMaterial(impl_->handle, &raw) != NATIVE_MENU_OK) {
      return std::nullopt;
    }
    return detail::MakeMaterial(raw);
  }

  ShowState GetShowState() const {
    ShowState state;
    if (!Valid()) {
      state.status = Rejected(WrapperError::InvalidState);
      return state;
    }
    int32_t phase = 0;
    state.status = FromLibrary(NativeMenu_GetShowState(impl_->handle, &state.generation, &phase));
    switch (phase) {
      case NATIVE_MENU_PHASE_SHOWING:
        state.phase = ShowPhase::Showing;
        break;
      case NATIVE_MENU_PHASE_CLOSING:
        state.phase = ShowPhase::Closing;
        break;
      default:
        state.phase = ShowPhase::Hidden;
        break;
    }
    return state;
  }

  Status DismissSubmenu() {
    if (!Valid()) {
      return Rejected(WrapperError::InvalidState);
    }
    return FromLibrary(NativeMenu_DismissSubmenu(impl_->handle));
  }

  // 输出单位是 px
  Status QueryLayoutSize(float* out_width, float* out_height) const {
    if (!Valid()) {
      return Rejected(WrapperError::InvalidState);
    }
    return FromLibrary(NativeMenu_GetLayoutSize(impl_->handle, out_width, out_height));
  }

 private:
  // Destroy 之后库不再为这个句柄触发回调，host 可以随 Impl 一起释放。
  struct Impl {
    NativeMenu* handle = nullptr;
    detail::CallbackHost host;

    ~Impl() {
      if (handle != nullptr) {
        NativeMenu_Destroy(handle);
      }
    }
  };

  std::unique_ptr<Impl> impl_;
};

struct CreateResult {
  std::optional<Menu> menu;
  Status status = FromLibrary(NATIVE_MENU_ERR_INVALID_ARGUMENT);

  explicit operator bool() const { return menu.has_value() && status.Ok(); }
  Menu& operator*() { return *menu; }
  Menu* operator->() { return &*menu; }
};

inline CreateResult Menu::Builder::build() {
  CreateResult result;
  if (!AbiCompatible()) {
    result.status = Rejected(WrapperError::AbiMismatch);
    return result;
  }
  if (items_.empty()) {
    result.status = FromLibrary(NATIVE_MENU_ERR_INVALID_ARGUMENT);
    return result;
  }
  detail::ItemTree tree(std::move(items_));
  tree.Build();
  if (tree.Root() == nullptr) {
    result.status = FromLibrary(NATIVE_MENU_ERR_INVALID_ARGUMENT);
    return result;
  }

  auto impl = std::make_unique<Impl>();
  impl->host.callbacks = std::move(callbacks_);
  const NativeMenuOptions options = detail::MakeOptions(impl->host, tree, material_, layout_);
  NativeMenu* handle = nullptr;
  const Status status = FromLibrary(NativeMenu_Create(&options, &handle));
  if (!status.Ok() || handle == nullptr) {
    result.status = status.Ok() ? FromLibrary(NATIVE_MENU_ERR_SYSTEM) : status;
    return result;
  }
  impl->handle = handle;

  Menu menu;
  menu.impl_ = std::move(impl);
  result.menu = std::move(menu);
  result.status = status;
  return result;
}

}  // namespace native_menu

#endif  // NATIVE_MENU_HPP
