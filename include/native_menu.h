// native_menu.h —— native 侧菜单组件对外的唯一接口（纯 C ABI）。
//
// 线程
//   所有函数必须在 ArkUI UI 线程调用。
//
// 返回码
//   所有导出函数只返回 NativeMenuStatus 的取值。底层 ArkUI 错误码统一映射为
//   NATIVE_MENU_ERR_INVALID_ARGUMENT / NATIVE_MENU_ERR_NOT_SUPPORTED / NATIVE_MENU_ERR_SYSTEM，
//   不把 ArkUI 原始码透传给调用方。
//
// struct_size
//   每个结构体首字段 struct_size 表示调用方实际提供的字节数。库只读取该范围内的字段，
//   范围内缺失的字段用内置默认值，不会越界读取。嵌套的 material / desc / callbacks
//   各自再按自己的 struct_size 判断字段是否可读。
//
// 默认值
//   NativeMenuDesc 的尺寸与字号字段传 0 表示沿用库内默认值：圆角 20vp、最小宽度 190vp、
//   内边距 4vp、行高 40vp、行内左右留白 12vp、正文 16fp、快捷键 12fp。
//   NativeMenuMaterial 的 style 默认 NATIVE_MENU_STYLE_REGULAR，apply_shadow 默认 1，
//   interactive 默认 0，has_material_color 为 0 时不写材质颜色。
//   NativeMenuLightEffectMode 的 DEFAULT 表示不改写材质的 lightEffect，ENABLED 用
//   light_effect_color 打开，DISABLED 显式关闭。
//   NativeMenuShowOptions 的 available_* 传 0 表示不做位置夹取。
//
// 单位
//   NativeMenuShowOptions 的 anchor_* 与 available_* 单位是 vp，库不做像素换算；
//   默认坐标相对调用窗口，show_in_subwindow=1 时相对屏幕；调用方负责把像素换算成 vp。
//   NativeMenu_GetLayoutSize 输出的是 px。
//
// 显示上下文
//   每次 NativeMenu_Show 都建立一次独立的显示上下文。显示中再次调用 NativeMenu_Show
//   会先关闭当前 dialog，等关闭完成后按新的锚点再打开；关闭动画进行中调用会排队，
//   排队只保留最后一次请求。dialog 还没完成出场时收到关闭请求，会等出场完成后再关。
//   NativeMenu_GetShowState 读出当前显示的 generation 与 NativeMenuPhase。
//   打开失败时库按关闭完成后的同一套流程收尾：阶段回到 HIDDEN，排队请求继续打开。
//   will_dismiss 在库发起关闭时触发，每个显示上下文最多一次；reason 取
//   NativeMenuDismissReason。点击 dialog 外部等系统发起的关闭先按 NATIVE_MENU_DISMISS_SYSTEM
//   迁移状态，随后触发同一次 will_dismiss。did_disappear 每次显示关闭完成时触发一次，
//   此时 dialog 已经不可见，节点树与 dialog options 已释放。
//
// 销毁
//   NativeMenu_Destroy 在菜单显示中调用时只发起关闭，节点树、items、材质、
//   dialog options 都在关闭完成后再释放；在回调里调用是安全的。
//   Destroy 之后句柄立即失效，不允许再传给任何函数。
//   Destroy 之后不会再为该菜单触发任何回调（包括 will_dismiss 与 did_disappear），
//   因此回调用的 user_data 可以在 NativeMenu_Destroy 返回后立即释放。
//   关闭动画期间的点击、悬停与按键事件都不再激活条目或打开子菜单。
//
// 子菜单
//   子菜单由 NativeMenu_ITEM_NORMAL 行的 submenu_items 描述，点击该行时由库打开。
//   子菜单共享父菜单的 user_data 与 item_click，index 是子菜单内的下标；
//   子菜单不继承 will_dismiss 与 did_disappear。
#ifndef NATIVE_MENU_H
#define NATIVE_MENU_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// ABI 版本：封装层在创建菜单前用 NativeMenu_GetApiVersion() 校验，不匹配则拒绝创建。
#define NATIVE_MENU_ABI_VERSION 4u

typedef struct NativeMenu NativeMenu;

typedef enum {
    NATIVE_MENU_OK = 0,
    NATIVE_MENU_ERR_INVALID_ARGUMENT = 401,
    NATIVE_MENU_ERR_NOT_SUPPORTED = 802,
    NATIVE_MENU_ERR_SYSTEM = 803,
} NativeMenuStatus;

typedef enum {
    NATIVE_MENU_STYLE_ULTRA_THIN = 0,
    NATIVE_MENU_STYLE_THIN = 1,
    NATIVE_MENU_STYLE_REGULAR = 2,
    NATIVE_MENU_STYLE_THICK = 3,
    NATIVE_MENU_STYLE_ULTRA_THICK = 4,
} NativeMenuStyle;

// 创建时对应 uiMaterial.ImmersiveOptions.lightEffect 的 undefined / 启用 / 显式禁用
typedef enum {
    NATIVE_MENU_LIGHT_EFFECT_DEFAULT = 0,
    NATIVE_MENU_LIGHT_EFFECT_ENABLED = 1,
    NATIVE_MENU_LIGHT_EFFECT_DISABLED = 2,
} NativeMenuLightEffectMode;

typedef enum {
    NATIVE_MENU_PLACEMENT_AUTO = 0,
    NATIVE_MENU_PLACEMENT_BELOW = 1,
    NATIVE_MENU_PLACEMENT_ABOVE = 2,
    NATIVE_MENU_PLACEMENT_RIGHT_OF = 3,
    NATIVE_MENU_PLACEMENT_LEFT_OF = 4,
} NativeMenuPlacement;

// 对应 Menu 组件的子组件类型
typedef enum {
    NATIVE_MENU_ITEM_NORMAL = 0,
    NATIVE_MENU_ITEM_SEPARATOR = 1,
    NATIVE_MENU_ITEM_GROUP_HEADER = 2,
} NativeMenuItemKind;

// 一次显示的生命周期阶段，由 NativeMenu_GetShowState 输出
typedef enum {
    NATIVE_MENU_PHASE_HIDDEN = 0,
    NATIVE_MENU_PHASE_SHOWING = 1,
    NATIVE_MENU_PHASE_CLOSING = 2,
} NativeMenuPhase;

// will_dismiss 的 reason
typedef enum {
    NATIVE_MENU_DISMISS_SYSTEM = 0,
    NATIVE_MENU_DISMISS_SHOW_SUPERSEDED = 1,
    NATIVE_MENU_DISMISS_ITEM_ACTIVATED = 2,
    NATIVE_MENU_DISMISS_ESCAPE = 3,
    NATIVE_MENU_DISMISS_API = 4,
    NATIVE_MENU_DISMISS_DESTROY = 5,
} NativeMenuDismissReason;

// 与 uiMaterial.ImmersiveOptions 同名字段一一对应
typedef struct {
    uint32_t struct_size;
    int32_t style;
    uint32_t material_color;
    uint8_t has_material_color;
    uint8_t apply_shadow;
    uint8_t interactive;
    uint8_t reserved;
    int32_t light_effect;
    uint32_t light_effect_color;
} NativeMenuMaterial;

typedef struct NativeMenuItem {
    const char* label;
    const char* label_info;
    uint8_t enabled;
    uint8_t selected;
    int32_t kind;
    const struct NativeMenuItem* submenu_items;
    int32_t submenu_count;
} NativeMenuItem;

typedef struct {
    uint32_t struct_size;
    const NativeMenuItem* items;
    int32_t item_count;
    float corner_radius;
    float min_width;
    float padding;
    float item_height;
    float item_padding_horizontal;
    float label_font_size;
    float label_info_font_size;
    uint8_t auto_cancel;
} NativeMenuDesc;

// anchor_* 与 available_* 单位是 vp。show_in_subwindow=0 时用调用窗口坐标；
// show_in_subwindow=1 时 dialog 是独立子窗，anchor_* 用屏幕坐标，available_* 传整块屏幕的可用区。
typedef struct {
    uint32_t struct_size;
    float anchor_x;
    float anchor_y;
    float anchor_width;
    float anchor_height;
    float available_width;
    float available_height;
    int32_t placement;
    uint8_t show_in_subwindow;
} NativeMenuShowOptions;

typedef struct {
    uint32_t struct_size;
    void (*item_click)(void* user_data, int32_t index);
    void (*will_dismiss)(void* user_data, int32_t reason);
    void (*did_disappear)(void* user_data);
} NativeMenuCallbacks;

typedef struct {
    uint32_t struct_size;
    NativeMenuMaterial material;
    NativeMenuDesc desc;
    NativeMenuCallbacks callbacks;
    void* user_data;
} NativeMenuOptions;

// 当前库的 ABI 版本，等于 NATIVE_MENU_ABI_VERSION。
uint32_t NativeMenu_GetApiVersion(void);

// out_supported / out_level 允许为 NULL。
int32_t NativeMenu_QueryDevice(uint8_t* out_supported, int32_t* out_level);

// 失败时 *out_menu 置为 NULL。item_count 必须大于 0。
int32_t NativeMenu_Create(const NativeMenuOptions* options, NativeMenu** out_menu);
// 显示中调用会延迟到关闭完成再释放，回调里调用安全。
void NativeMenu_Destroy(NativeMenu* menu);

int32_t NativeMenu_Show(NativeMenu* menu, const NativeMenuShowOptions* show);
int32_t NativeMenu_Dismiss(NativeMenu* menu);
int32_t NativeMenu_DismissSubmenu(NativeMenu* menu);

// 读接口：menu 为 NULL 时返回 NATIVE_MENU_ERR_INVALID_ARGUMENT。
// 正在显示或正在关闭（含排队待开）时 NativeMenu_IsShown 输出 1。
int32_t NativeMenu_IsShown(const NativeMenu* menu, uint8_t* out_shown);
int32_t NativeMenu_GetLayoutSize(const NativeMenu* menu, float* out_width, float* out_height);
// out_generation 与 out_phase 允许为 NULL，out_phase 取 NativeMenuPhase。
int32_t NativeMenu_GetShowState(const NativeMenu* menu, uint32_t* out_generation, int32_t* out_phase);
// out_material->struct_size 必须由调用方填写；库只写调用方能容纳的字段，
// 不修改调用方填写的 struct_size。
int32_t NativeMenu_QueryMaterial(const NativeMenu* menu, NativeMenuMaterial* out_material);

int32_t NativeMenu_SetStyle(NativeMenu* menu, int32_t style);
// color 为 NULL 时取消材质颜色：has_material_color 置 0，material_color 置 0。
int32_t NativeMenu_SetMaterialColor(NativeMenu* menu, const uint32_t* color);
int32_t NativeMenu_SetApplyShadow(NativeMenu* menu, uint8_t apply_shadow);
int32_t NativeMenu_SetInteractive(NativeMenu* menu, uint8_t interactive);
// color 为 NULL 表示显式禁用光照效果；颜色只在创建时才能取 DEFAULT（不改写）。
int32_t NativeMenu_SetLightEffect(NativeMenu* menu, const uint32_t* color);
int32_t NativeMenu_SetSelectedIndex(NativeMenu* menu, int32_t index);
// 对 NATIVE_MENU_ITEM_NORMAL 行生效，索引只覆盖顶层 items。
int32_t NativeMenu_SetItemEnabled(NativeMenu* menu, int32_t index, uint8_t enabled);

#ifdef __cplusplus
}
#endif
#endif // NATIVE_MENU_H
