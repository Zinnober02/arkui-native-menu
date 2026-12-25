// abi_test.cpp —— C ABI 布局、C++ 封装与 Create 失败路径的离线测试。
// 链接真实的 libnative_menu.so，不需要 ArkUI 运行时。
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <string>
#include <utility>
#include <vector>

#include "native_menu.h"
#include "native_menu.hpp"

static int g_failures = 0;

#define CHECK(condition)                                              \
  do {                                                                \
    if (!(condition)) {                                               \
      std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #condition); \
      ++g_failures;                                                   \
    }                                                                 \
  } while (false)

// ---- 结构体布局：冻结的 C ABI，改动必须同步 ABI 版本 ----
static_assert(NATIVE_MENU_ABI_VERSION == 4, "ABI 版本");
static_assert(sizeof(NativeMenuMaterial) == 24, "材料结构体大小");
static_assert(alignof(NativeMenuMaterial) == 4, "材料结构体对齐");
static_assert(offsetof(NativeMenuMaterial, struct_size) == 0, "材料 struct_size");
static_assert(offsetof(NativeMenuMaterial, style) == 4, "材料 style");
static_assert(offsetof(NativeMenuMaterial, material_color) == 8, "材料 material_color");
static_assert(offsetof(NativeMenuMaterial, has_material_color) == 12, "材料 has_material_color");
static_assert(offsetof(NativeMenuMaterial, apply_shadow) == 13, "材料 apply_shadow");
static_assert(offsetof(NativeMenuMaterial, interactive) == 14, "材料 interactive");
static_assert(offsetof(NativeMenuMaterial, light_effect) == 16, "材料 light_effect");
static_assert(offsetof(NativeMenuMaterial, light_effect_color) == 20, "材料 light_effect_color");

static_assert(sizeof(NativeMenuItem) == 40, "条目大小");
static_assert(offsetof(NativeMenuItem, label) == 0, "条目 label");
static_assert(offsetof(NativeMenuItem, label_info) == 8, "条目 label_info");
static_assert(offsetof(NativeMenuItem, enabled) == 16, "条目 enabled");
static_assert(offsetof(NativeMenuItem, selected) == 17, "条目 selected");
static_assert(offsetof(NativeMenuItem, kind) == 20, "条目 kind");
static_assert(offsetof(NativeMenuItem, submenu_items) == 24, "条目 submenu_items");
static_assert(offsetof(NativeMenuItem, submenu_count) == 32, "条目 submenu_count");

static_assert(sizeof(NativeMenuDesc) == 56, "描述结构体大小");
static_assert(offsetof(NativeMenuDesc, items) == 8, "描述 items");
static_assert(offsetof(NativeMenuDesc, item_count) == 16, "描述 item_count");
static_assert(offsetof(NativeMenuDesc, corner_radius) == 20, "描述 corner_radius");
static_assert(offsetof(NativeMenuDesc, item_padding_horizontal) == 36, "描述 item_padding_horizontal");
static_assert(offsetof(NativeMenuDesc, label_info_font_size) == 44, "描述 label_info_font_size");
static_assert(offsetof(NativeMenuDesc, auto_cancel) == 48, "描述 auto_cancel");

static_assert(sizeof(NativeMenuShowOptions) == 36, "显示结构体大小");
static_assert(offsetof(NativeMenuShowOptions, anchor_x) == 4, "显示 anchor_x");
static_assert(offsetof(NativeMenuShowOptions, available_height) == 24, "显示 available_height");
static_assert(offsetof(NativeMenuShowOptions, placement) == 28, "显示 placement");
static_assert(offsetof(NativeMenuShowOptions, show_in_subwindow) == 32, "显示 show_in_subwindow");

static_assert(sizeof(NativeMenuCallbacks) == 32, "回调结构体大小");
static_assert(offsetof(NativeMenuCallbacks, item_click) == 8, "回调 item_click");
static_assert(offsetof(NativeMenuCallbacks, will_dismiss) == 16, "回调 will_dismiss");
static_assert(offsetof(NativeMenuCallbacks, did_disappear) == 24, "回调 did_disappear");

static_assert(sizeof(NativeMenuOptions) == 128, "选项结构体大小");
static_assert(offsetof(NativeMenuOptions, material) == 4, "选项 material");
static_assert(offsetof(NativeMenuOptions, desc) == 32, "选项 desc");
static_assert(offsetof(NativeMenuOptions, callbacks) == 88, "选项 callbacks");
static_assert(offsetof(NativeMenuOptions, user_data) == 120, "选项 user_data");

// ---- 枚举取值 ----
static_assert(NATIVE_MENU_OK == 0, "状态 0");
static_assert(NATIVE_MENU_ERR_INVALID_ARGUMENT == 401, "状态 401");
static_assert(NATIVE_MENU_ERR_NOT_SUPPORTED == 802, "状态 802");
static_assert(NATIVE_MENU_ERR_SYSTEM == 803, "状态 803");
static_assert(NATIVE_MENU_ITEM_NORMAL == 0 && NATIVE_MENU_ITEM_SEPARATOR == 1 &&
                  NATIVE_MENU_ITEM_GROUP_HEADER == 2,
              "条目类型");
static_assert(NATIVE_MENU_PLACEMENT_LEFT_OF == 4, "放置方式");
static_assert(NATIVE_MENU_LIGHT_EFFECT_DISABLED == 2, "光照模式");
static_assert(NATIVE_MENU_PHASE_HIDDEN == 0 && NATIVE_MENU_PHASE_SHOWING == 1 && NATIVE_MENU_PHASE_CLOSING == 2,
              "显示阶段");
static_assert(NATIVE_MENU_DISMISS_SYSTEM == 0 && NATIVE_MENU_DISMISS_SHOW_SUPERSEDED == 1 &&
                  NATIVE_MENU_DISMISS_ITEM_ACTIVATED == 2 && NATIVE_MENU_DISMISS_ESCAPE == 3 &&
                  NATIVE_MENU_DISMISS_API == 4 && NATIVE_MENU_DISMISS_DESTROY == 5,
              "关闭原因");

static NativeMenuItem g_one_item[] = {
    {"Copy Image", "Ctrl+C", 1, 0, NATIVE_MENU_ITEM_NORMAL, nullptr, 0},
};

// 错误映射：库返回码原样保留，未知码统一算系统错误。
static void CheckStatusMapping() {
  CHECK(native_menu::FromLibrary(NATIVE_MENU_OK).Ok());
  CHECK(native_menu::FromLibrary(NATIVE_MENU_ERR_INVALID_ARGUMENT).status ==
        NATIVE_MENU_ERR_INVALID_ARGUMENT);
  CHECK(native_menu::FromLibrary(NATIVE_MENU_ERR_NOT_SUPPORTED).status ==
        NATIVE_MENU_ERR_NOT_SUPPORTED);
  CHECK(native_menu::FromLibrary(NATIVE_MENU_ERR_SYSTEM).status == NATIVE_MENU_ERR_SYSTEM);
  CHECK(native_menu::FromLibrary(106102).status == NATIVE_MENU_ERR_SYSTEM);
  CHECK(native_menu::FromLibrary(150002).status == NATIVE_MENU_ERR_SYSTEM);
  CHECK(native_menu::FromLibrary(NATIVE_MENU_ERR_SYSTEM).error == native_menu::WrapperError::None);

  const native_menu::Status rejected = native_menu::Rejected(native_menu::WrapperError::InvalidState);
  CHECK(!rejected.Ok());
  CHECK(rejected.error == native_menu::WrapperError::InvalidState);
  CHECK(!native_menu::Rejected(native_menu::WrapperError::AbiMismatch).Ok());
}

// 默认值：封装层与 C 头文件用同一套取值。
static void CheckDefaults() {
  const native_menu::Material material;
  CHECK(material.style == NATIVE_MENU_STYLE_REGULAR);
  CHECK(!material.color.has_value());
  CHECK(material.apply_shadow);
  CHECK(!material.interactive);
  CHECK(material.light_effect.mode == NATIVE_MENU_LIGHT_EFFECT_DEFAULT);
  CHECK(material.light_effect.color == 0xFFFFFFFFu);

  const native_menu::Layout layout;
  CHECK(layout.auto_cancel);
  CHECK(layout.corner_radius == 0.0F);
  CHECK(layout.min_width == 0.0F);
  CHECK(layout.item_height == 0.0F);

  const native_menu::Anchor anchor;
  CHECK(anchor.placement == NATIVE_MENU_PLACEMENT_AUTO);
  CHECK(!anchor.subwindow);
  CHECK(anchor.x == 0.0F);

  const native_menu::Item item;
  CHECK(item.enabled);
  CHECK(!item.selected);
  CHECK(item.kind == NATIVE_MENU_ITEM_NORMAL);
  CHECK(item.submenu.empty());

  const native_menu::Item copy{"Copy Image", "Ctrl+C"};
  CHECK(copy.label == "Copy Image");
  CHECK(copy.label_info == "Ctrl+C");
  CHECK(copy.kind == NATIVE_MENU_ITEM_NORMAL);

  const native_menu::Item separator{"", "", true, false, NATIVE_MENU_ITEM_SEPARATOR};
  CHECK(separator.kind == NATIVE_MENU_ITEM_SEPARATOR);
}

// 回调 trampoline：回调抛出的异常不能越过 C ABI。
static void CheckCallbackBoundary() {
  native_menu::detail::CallbackHost host;
  int32_t clicks = 0;
  int32_t dismisses = 0;
  int32_t disappeared = 0;
  int32_t exceptions = 0;
  host.callbacks.on_item_click = [&clicks](int32_t index) { clicks += index; };
  host.callbacks.on_will_dismiss = [&dismisses](int32_t reason) { dismisses += reason; };
  host.callbacks.on_did_disappear = [&disappeared] { ++disappeared; };
  host.callbacks.on_exception = [&exceptions](std::exception_ptr) { ++exceptions; };

  native_menu::detail::CallbackHost::ItemClickThunk(&host, 3);
  native_menu::detail::CallbackHost::WillDismissThunk(&host, 2);
  native_menu::detail::CallbackHost::DidDisappearThunk(&host);
  CHECK(clicks == 3);
  CHECK(dismisses == 2);
  CHECK(disappeared == 1);
  CHECK(exceptions == 0);

  // 三种回调抛出不同的异常类型，都要被接住
  host.callbacks.on_item_click = [](int32_t) { throw std::runtime_error("click"); };
  host.callbacks.on_will_dismiss = [](int32_t) { throw 42; };
  host.callbacks.on_did_disappear = [] { throw std::string("disappear"); };
  native_menu::detail::CallbackHost::ItemClickThunk(&host, 0);
  native_menu::detail::CallbackHost::WillDismissThunk(&host, 1);
  native_menu::detail::CallbackHost::DidDisappearThunk(&host);
  CHECK(exceptions == 3);

  // 没有 on_exception 时异常被丢弃，同样不外泄
  host.callbacks.on_exception = nullptr;
  native_menu::detail::CallbackHost::ItemClickThunk(&host, 0);
  CHECK(exceptions == 3);

  // on_exception 自己抛出也被接住
  host.callbacks.on_exception = [](std::exception_ptr) { throw 7; };
  native_menu::detail::CallbackHost::ItemClickThunk(&host, 0);
  CHECK(exceptions == 3);

  // user_data 为空时直接返回
  native_menu::detail::CallbackHost::ItemClickThunk(nullptr, 1);
  native_menu::detail::CallbackHost::WillDismissThunk(nullptr, 1);
  native_menu::detail::CallbackHost::DidDisappearThunk(nullptr);
}

// 条目树到 C ABI 布局：子菜单指针由这一层填充。
static void CheckItemTree() {
  std::vector<native_menu::Item> items;
  items.push_back(native_menu::Item{"Save As...", "Ctrl+Shift+S", true, false, NATIVE_MENU_ITEM_NORMAL,
                                    {native_menu::Item{"PNG"}, native_menu::Item{"JPEG"}}});
  items.push_back(native_menu::Item{"", "", true, false, NATIVE_MENU_ITEM_SEPARATOR});

  native_menu::detail::ItemTree tree(std::move(items));
  tree.Build();
  CHECK(tree.Root() != nullptr);
  CHECK(tree.Count() == 2);
  CHECK(std::string(tree.Root()[0].label) == "Save As...");
  CHECK(tree.Root()[0].kind == NATIVE_MENU_ITEM_NORMAL);
  CHECK(tree.Root()[0].submenu_count == 2);
  CHECK(tree.Root()[0].submenu_items != nullptr);
  CHECK(std::string(tree.Root()[0].submenu_items[1].label) == "JPEG");
  CHECK(tree.Root()[1].kind == NATIVE_MENU_ITEM_SEPARATOR);

  native_menu::detail::ItemTree empty(std::vector<native_menu::Item>{});
  empty.Build();
  CHECK(empty.Root() == nullptr);
  CHECK(empty.Count() == 0);
}

// builder：空条目的拒绝与链式调用后的参数接受。
static void CheckBuilder() {
  const native_menu::CreateResult empty = native_menu::Menu::Builder().build();
  CHECK(!empty);
  CHECK(empty.status.status == NATIVE_MENU_ERR_INVALID_ARGUMENT);
  CHECK(empty.status.error == native_menu::WrapperError::None);

  const native_menu::CreateResult none;
  CHECK(!none);
  CHECK(none.status.status == NATIVE_MENU_ERR_INVALID_ARGUMENT);

  // 有 ArkUI 时这一步会真的建出菜单；离线环境下参数必须被接受，失败只可能来自库内部
  native_menu::CreateResult created =
      native_menu::Menu::Builder()
          .item(native_menu::Item{"Copy Image", "Ctrl+C", true, true})
          .item(native_menu::Item{"Save As...", "Ctrl+Shift+S", true, false, NATIVE_MENU_ITEM_NORMAL,
                                  {native_menu::Item{"PNG"}, native_menu::Item{"JPEG"}}})
          .separator()
          .group_header("Window")
          .material(native_menu::Material{NATIVE_MENU_STYLE_THICK, 0xFFFFFF00u, true, true, {}})
          .layout(native_menu::Layout{20.0F, 190.0F, 4.0F, 40.0F, 12.0F, 16.0F, 12.0F, true})
          .on_click([](int32_t) {})
          .on_will_dismiss([](int32_t) {})
          .on_did_disappear([] {})
          .on_exception([](std::exception_ptr) {})
          .build();
  CHECK(created.status.error == native_menu::WrapperError::None);
  CHECK(created.status.status != NATIVE_MENU_ERR_INVALID_ARGUMENT);
  if (created) {
    CHECK(created->Valid());
  }
}

// 用真实的 libnative_menu.so 验证 ABI 版本与 Create 的失败路径。
// 没有 ArkUI 时 Create 会在建节点阶段失败（803），因此区分"参数被接受"与"参数被拒绝"两类断言。
static void CheckCreatePaths() {
  CHECK(NativeMenu_GetApiVersion() == NATIVE_MENU_ABI_VERSION);
  CHECK(native_menu::AbiCompatible());
  CHECK(native_menu::ApiVersion() == NATIVE_MENU_ABI_VERSION);

  NativeMenu* handle = reinterpret_cast<NativeMenu*>(0x1);
  CHECK(NativeMenu_Create(nullptr, &handle) == NATIVE_MENU_ERR_INVALID_ARGUMENT);
  CHECK(handle == nullptr);

  NativeMenuOptions options{};
  options.struct_size = sizeof(NativeMenuOptions);
  options.desc.struct_size = sizeof(NativeMenuDesc);
  options.desc.items = g_one_item;
  options.desc.item_count = 1;
  CHECK(NativeMenu_Create(&options, nullptr) == NATIVE_MENU_ERR_INVALID_ARGUMENT);

  // struct_size 只覆盖到 struct_size 字段本身：没有 items，必须拒绝
  NativeMenuOptions truncated{};
  truncated.struct_size = 4;
  handle = nullptr;
  CHECK(NativeMenu_Create(&truncated, &handle) == NATIVE_MENU_ERR_INVALID_ARGUMENT);
  CHECK(handle == nullptr);

  // 选项只有 struct_size + desc：缺失字段用默认值，参数检查必须放行
  NativeMenuOptions desc_only{};
  desc_only.struct_size = static_cast<uint32_t>(offsetof(NativeMenuOptions, desc) + sizeof(NativeMenuDesc));
  desc_only.desc.struct_size = sizeof(NativeMenuDesc);
  desc_only.desc.items = g_one_item;
  desc_only.desc.item_count = 1;
  handle = nullptr;
  CHECK(NativeMenu_Create(&desc_only, &handle) != NATIVE_MENU_ERR_INVALID_ARGUMENT);
  if (handle != nullptr) {
    NativeMenu_Destroy(handle);
  }

  // desc 的 struct_size 只覆盖到 item_count：布局字段全部取默认值，也必须放行
  NativeMenuOptions short_desc{};
  short_desc.struct_size = sizeof(NativeMenuOptions);
  short_desc.desc.struct_size = static_cast<uint32_t>(offsetof(NativeMenuDesc, corner_radius));
  short_desc.desc.items = g_one_item;
  short_desc.desc.item_count = 1;
  handle = nullptr;
  CHECK(NativeMenu_Create(&short_desc, &handle) != NATIVE_MENU_ERR_INVALID_ARGUMENT);
  if (handle != nullptr) {
    NativeMenu_Destroy(handle);
  }

  // 空 items 与非法 style 必须拒绝
  NativeMenuOptions empty_items{};
  empty_items.struct_size = sizeof(NativeMenuOptions);
  empty_items.desc.struct_size = sizeof(NativeMenuDesc);
  empty_items.desc.items = nullptr;
  empty_items.desc.item_count = 0;
  handle = nullptr;
  CHECK(NativeMenu_Create(&empty_items, &handle) == NATIVE_MENU_ERR_INVALID_ARGUMENT);

  NativeMenuOptions bad_style{};
  bad_style.struct_size = sizeof(NativeMenuOptions);
  bad_style.material.struct_size = sizeof(NativeMenuMaterial);
  bad_style.material.style = 9;
  bad_style.desc.struct_size = sizeof(NativeMenuDesc);
  bad_style.desc.items = g_one_item;
  bad_style.desc.item_count = 1;
  handle = nullptr;
  CHECK(NativeMenu_Create(&bad_style, &handle) == NATIVE_MENU_ERR_INVALID_ARGUMENT);

  // 其余入口的 NULL 检查
  NativeMenuShowOptions show{};
  show.struct_size = sizeof(NativeMenuShowOptions);
  CHECK(NativeMenu_Show(nullptr, &show) == NATIVE_MENU_ERR_INVALID_ARGUMENT);
  CHECK(NativeMenu_Dismiss(nullptr) == NATIVE_MENU_ERR_INVALID_ARGUMENT);
  CHECK(NativeMenu_IsShown(nullptr, nullptr) == NATIVE_MENU_ERR_INVALID_ARGUMENT);
  CHECK(NativeMenu_QueryMaterial(nullptr, nullptr) == NATIVE_MENU_ERR_INVALID_ARGUMENT);
  uint32_t generation = 0;
  int32_t phase = -1;
  CHECK(NativeMenu_GetShowState(nullptr, &generation, &phase) == NATIVE_MENU_ERR_INVALID_ARGUMENT);
  CHECK(static_cast<int32_t>(native_menu::ShowPhase::Hidden) == NATIVE_MENU_PHASE_HIDDEN);
  CHECK(static_cast<int32_t>(native_menu::ShowPhase::Showing) == NATIVE_MENU_PHASE_SHOWING);
  CHECK(static_cast<int32_t>(native_menu::ShowPhase::Closing) == NATIVE_MENU_PHASE_CLOSING);
  CHECK(NativeMenu_SetStyle(nullptr, NATIVE_MENU_STYLE_REGULAR) == NATIVE_MENU_ERR_INVALID_ARGUMENT);
  NativeMenu_Destroy(nullptr);
  CHECK(handle == nullptr);
}

// 已移动/已销毁的菜单再调用由封装层拒绝。
static void CheckInvalidState() {
  native_menu::Menu menu;
  CHECK(!menu.Valid());
  CHECK(menu.Show().error == native_menu::WrapperError::InvalidState);
  CHECK(menu.Dismiss().error == native_menu::WrapperError::InvalidState);
  CHECK(menu.SetItemEnabled(0, true).error == native_menu::WrapperError::InvalidState);
  CHECK(!menu.IsShown());
  CHECK(!menu.QueryMaterial().has_value());
  CHECK(!menu.QueryLayoutSize(nullptr, nullptr).Ok());
  const native_menu::ShowState state = menu.GetShowState();
  CHECK(state.status.error == native_menu::WrapperError::InvalidState);
  CHECK(state.phase == native_menu::ShowPhase::Hidden);
}

int main() {
  CheckStatusMapping();
  CheckDefaults();
  CheckCallbackBoundary();
  CheckItemTree();
  CheckBuilder();
  CheckCreatePaths();
  CheckInvalidState();

  if (g_failures == 0) {
    std::printf("abi_test: all checks passed\n");
    return 0;
  }
  std::printf("abi_test: %d checks failed\n", g_failures);
  return 1;
}
