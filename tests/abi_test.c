// abi_test.c —— 用 C11 编译头文件，确认对外接口在纯 C 下可用且布局一致。
#include <stddef.h>
#include <stdint.h>

#include "native_menu.h"

static int32_t g_clicks = 0;
static int32_t g_dismisses = 0;
static int32_t g_disappears = 0;

static void on_item_click(void* user_data, int32_t index) {
  (void)user_data;
  g_clicks += index;
}

static void on_will_dismiss(void* user_data, int32_t reason) {
  (void)user_data;
  g_dismisses += reason;
}

static void on_did_disappear(void* user_data) {
  (void)user_data;
  g_disappears += 1;
}

int main(void) {
  int failures = 0;
#define CHECK(condition)          \
  do {                            \
    if (!(condition)) failures++; \
  } while (0)

  CHECK(NATIVE_MENU_ABI_VERSION == 4u);
  CHECK(sizeof(NativeMenuMaterial) == 24);
  CHECK(sizeof(NativeMenuItem) == 40);
  CHECK(sizeof(NativeMenuDesc) == 56);
  CHECK(sizeof(NativeMenuShowOptions) == 36);
  CHECK(sizeof(NativeMenuCallbacks) == 32);
  CHECK(sizeof(NativeMenuOptions) == 128);
  CHECK(offsetof(NativeMenuOptions, user_data) == 120);
  CHECK(NATIVE_MENU_PHASE_HIDDEN == 0 && NATIVE_MENU_PHASE_SHOWING == 1 && NATIVE_MENU_PHASE_CLOSING == 2);
  CHECK(NATIVE_MENU_DISMISS_SYSTEM == 0 && NATIVE_MENU_DISMISS_DESTROY == 5);

  NativeMenuItem item;
  item.label = "Copy Image";
  item.label_info = "Ctrl+C";
  item.enabled = 1;
  item.selected = 0;
  item.kind = NATIVE_MENU_ITEM_NORMAL;
  item.submenu_items = NULL;
  item.submenu_count = 0;

  NativeMenuDesc desc;
  desc.struct_size = (uint32_t)sizeof(NativeMenuDesc);
  desc.items = &item;
  desc.item_count = 1;
  desc.corner_radius = 20.0f;
  desc.min_width = 190.0f;
  desc.padding = 4.0f;
  desc.item_height = 40.0f;
  desc.item_padding_horizontal = 12.0f;
  desc.label_font_size = 16.0f;
  desc.label_info_font_size = 12.0f;
  desc.auto_cancel = 1;

  NativeMenuOptions options;
  options.struct_size = (uint32_t)sizeof(NativeMenuOptions);
  options.material.struct_size = (uint32_t)sizeof(NativeMenuMaterial);
  options.material.style = NATIVE_MENU_STYLE_REGULAR;
  options.material.material_color = 0;
  options.material.has_material_color = 0;
  options.material.apply_shadow = 1;
  options.material.interactive = 0;
  options.material.reserved = 0;
  options.material.light_effect = NATIVE_MENU_LIGHT_EFFECT_DEFAULT;
  options.material.light_effect_color = 0xFFFFFFFFu;
  options.desc = desc;
  options.callbacks.struct_size = (uint32_t)sizeof(NativeMenuCallbacks);
  options.callbacks.item_click = on_item_click;
  options.callbacks.will_dismiss = on_will_dismiss;
  options.callbacks.did_disappear = on_did_disappear;
  options.user_data = NULL;

  options.callbacks.item_click(options.user_data, 3);
  options.callbacks.will_dismiss(options.user_data, 2);
  options.callbacks.did_disappear(options.user_data);
  CHECK(g_clicks == 3);
  CHECK(g_dismisses == 2);
  CHECK(g_disappears == 1);

  NativeMenuShowOptions show;
  show.struct_size = (uint32_t)sizeof(NativeMenuShowOptions);
  show.anchor_x = 10.0f;
  show.anchor_y = 20.0f;
  show.anchor_width = 0.0f;
  show.anchor_height = 0.0f;
  show.available_width = 1360.0f;
  show.available_height = 860.0f;
  show.placement = NATIVE_MENU_PLACEMENT_BELOW;
  show.show_in_subwindow = 0;
  CHECK(show.anchor_y == 20.0f);

  if (failures == 0) {
    return 0;
  }
  return 1;
#undef CHECK
}
