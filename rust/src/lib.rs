//! Safe Rust wrapper over native_menu.h.
//!
//! 绑定由 bindgen 从 native_menu.h 生成；这一层只做句柄生命周期、字符串转换、
//! 默认值、回调承接与错误映射。所有调用必须在 ArkUI UI 线程上。

use std::any::Any;
use std::ffi::{c_void, CString};
use std::fmt;
use std::panic::{catch_unwind, AssertUnwindSafe};
use std::ptr::NonNull;

pub mod ffi {
    #![allow(non_camel_case_types)]
    #![allow(non_snake_case)]
    #![allow(non_upper_case_globals)]
    #![allow(dead_code)]
    include!(concat!(env!("OUT_DIR"), "/bindings.rs"));
}

// 头文件的常量直接复用，错误码、style/placement/kind/phase/reason 的取值都不在这里重写。
pub use ffi::{
    NATIVE_MENU_ABI_VERSION, NATIVE_MENU_DISMISS_API, NATIVE_MENU_DISMISS_DESTROY,
    NATIVE_MENU_DISMISS_ESCAPE, NATIVE_MENU_DISMISS_ITEM_ACTIVATED, NATIVE_MENU_DISMISS_SHOW_SUPERSEDED,
    NATIVE_MENU_DISMISS_SYSTEM, NATIVE_MENU_ITEM_GROUP_HEADER, NATIVE_MENU_ITEM_NORMAL,
    NATIVE_MENU_ITEM_SEPARATOR, NATIVE_MENU_LIGHT_EFFECT_DEFAULT, NATIVE_MENU_LIGHT_EFFECT_DISABLED,
    NATIVE_MENU_LIGHT_EFFECT_ENABLED, NATIVE_MENU_PHASE_CLOSING, NATIVE_MENU_PHASE_HIDDEN,
    NATIVE_MENU_PHASE_SHOWING, NATIVE_MENU_PLACEMENT_ABOVE, NATIVE_MENU_PLACEMENT_AUTO,
    NATIVE_MENU_PLACEMENT_BELOW, NATIVE_MENU_PLACEMENT_LEFT_OF, NATIVE_MENU_PLACEMENT_RIGHT_OF,
    NATIVE_MENU_STYLE_REGULAR, NATIVE_MENU_STYLE_THICK, NATIVE_MENU_STYLE_THIN,
    NATIVE_MENU_STYLE_ULTRA_THICK, NATIVE_MENU_STYLE_ULTRA_THIN,
};

use ffi::{NativeMenuItemKind, NativeMenuPlacement, NativeMenuStyle};

#[derive(Debug, Clone, PartialEq, Eq)]
pub enum Error {
    InvalidArgument,
    NotSupported,
    SystemFailure,
    AbiMismatch,
    /// 字符串里有 NUL 字节，C 字符串无法原样表达
    NulByte { field: &'static str, index: usize },
    Failed(i32),
}

impl Error {
    fn from_status(status: i32) -> Result<(), Error> {
        if status == ffi::NATIVE_MENU_OK as i32 {
            return Ok(());
        }
        if status == ffi::NATIVE_MENU_ERR_INVALID_ARGUMENT as i32 {
            return Err(Error::InvalidArgument);
        }
        if status == ffi::NATIVE_MENU_ERR_NOT_SUPPORTED as i32 {
            return Err(Error::NotSupported);
        }
        if status == ffi::NATIVE_MENU_ERR_SYSTEM as i32 {
            return Err(Error::SystemFailure);
        }
        Err(Error::Failed(status))
    }
}

impl fmt::Display for Error {
    fn fmt(&self, formatter: &mut fmt::Formatter<'_>) -> fmt::Result {
        match self {
            Error::InvalidArgument => write!(formatter, "invalid argument"),
            Error::NotSupported => write!(formatter, "system material not supported"),
            Error::SystemFailure => write!(formatter, "native menu call failed"),
            Error::AbiMismatch => write!(formatter, "native menu ABI version mismatch"),
            Error::NulByte { field, index } => {
                write!(formatter, "{} at index {} contains a NUL byte", field, index)
            }
            Error::Failed(code) => write!(formatter, "native call failed: {}", code),
        }
    }
}

impl std::error::Error for Error {}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct DeviceInfo {
    pub supported: bool,
    pub level: i32,
}

pub fn api_version() -> u32 {
    unsafe { ffi::NativeMenu_GetApiVersion() }
}

/// 头文件的 ABI 版本与运行时库一致时才能创建菜单。
pub fn abi_compatible() -> bool {
    api_version() == NATIVE_MENU_ABI_VERSION
}

pub fn query_device() -> Result<DeviceInfo, Error> {
    let mut supported: u8 = 0;
    let mut level: i32 = 0;
    Error::from_status(unsafe { ffi::NativeMenu_QueryDevice(&mut supported, &mut level) })?;
    Ok(DeviceInfo {
        supported: supported != 0,
        level,
    })
}

/// NativeMenu_GetShowState 的 phase，取值与 native_menu.h 的 NativeMenuPhase 同值。
#[derive(Clone, Copy, Debug, PartialEq, Eq, Default)]
#[repr(i32)]
pub enum ShowPhase {
    #[default]
    Hidden = NATIVE_MENU_PHASE_HIDDEN as i32,
    Showing = NATIVE_MENU_PHASE_SHOWING as i32,
    Closing = NATIVE_MENU_PHASE_CLOSING as i32,
}

impl ShowPhase {
    fn from_raw(value: i32) -> ShowPhase {
        if value == NATIVE_MENU_PHASE_SHOWING as i32 {
            return ShowPhase::Showing;
        }
        if value == NATIVE_MENU_PHASE_CLOSING as i32 {
            return ShowPhase::Closing;
        }
        ShowPhase::Hidden
    }
}

#[derive(Clone, Debug)]
pub struct Item {
    pub label: String,
    pub label_info: String,
    pub enabled: bool,
    pub selected: bool,
    pub kind: NativeMenuItemKind,
    pub submenu: Vec<Item>,
}

impl Item {
    pub fn new(label: impl Into<String>) -> Item {
        Item {
            label: label.into(),
            label_info: String::new(),
            enabled: true,
            selected: false,
            kind: NATIVE_MENU_ITEM_NORMAL,
            submenu: Vec::new(),
        }
    }

    /// 行右侧的快捷键文本
    pub fn shortcut(mut self, info: impl Into<String>) -> Item {
        self.label_info = info.into();
        self
    }

    pub fn enabled(mut self, enabled: bool) -> Item {
        self.enabled = enabled;
        self
    }

    pub fn selected(mut self, selected: bool) -> Item {
        self.selected = selected;
        self
    }

    pub fn kind(mut self, kind: NativeMenuItemKind) -> Item {
        self.kind = kind;
        self
    }

    pub fn submenu(mut self, items: Vec<Item>) -> Item {
        self.submenu = items;
        self
    }

    pub fn separator() -> Item {
        Item {
            kind: NATIVE_MENU_ITEM_SEPARATOR,
            ..Item::new("")
        }
    }

    pub fn group_header(label: impl Into<String>) -> Item {
        Item {
            kind: NATIVE_MENU_ITEM_GROUP_HEADER,
            ..Item::new(label)
        }
    }
}

/// 创建时三种取值都有效：Default 不改写材质的 lightEffect，Enabled 用颜色打开，Disabled 显式关闭。
/// 创建之后 set_light_effect 只有 Enabled 与 Disabled 两种结果，Default 等价于 Disabled。
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum LightEffect {
    Default,
    Enabled(u32),
    Disabled,
}

impl LightEffect {
    // 头文件里 light_effect 是 int32，mode 与 color 一起写进 C 结构。
    fn parts(self) -> (i32, u32) {
        match self {
            LightEffect::Default => (NATIVE_MENU_LIGHT_EFFECT_DEFAULT as i32, 0xFFFF_FFFF),
            LightEffect::Enabled(color) => (NATIVE_MENU_LIGHT_EFFECT_ENABLED as i32, color),
            LightEffect::Disabled => (NATIVE_MENU_LIGHT_EFFECT_DISABLED as i32, 0xFFFF_FFFF),
        }
    }

    fn from_raw(mode: i32, color: u32) -> LightEffect {
        if mode == NATIVE_MENU_LIGHT_EFFECT_ENABLED as i32 {
            return LightEffect::Enabled(color);
        }
        if mode == NATIVE_MENU_LIGHT_EFFECT_DISABLED as i32 {
            return LightEffect::Disabled;
        }
        LightEffect::Default
    }
}

#[derive(Clone, Copy, Debug)]
pub struct Material {
    pub style: NativeMenuStyle,
    pub color: Option<u32>,
    pub apply_shadow: bool,
    pub interactive: bool,
    pub light_effect: LightEffect,
}

impl Default for Material {
    fn default() -> Material {
        Material {
            style: NATIVE_MENU_STYLE_REGULAR,
            color: None,
            apply_shadow: true,
            interactive: false,
            light_effect: LightEffect::Default,
        }
    }
}

/// 0 表示沿用库内默认值
#[derive(Clone, Copy, Debug)]
pub struct Layout {
    pub corner_radius: f32,
    pub min_width: f32,
    pub padding: f32,
    pub item_height: f32,
    pub item_padding_horizontal: f32,
    pub label_font_size: f32,
    pub label_info_font_size: f32,
    pub auto_cancel: bool,
}

impl Default for Layout {
    fn default() -> Layout {
        Layout {
            corner_radius: 0.0,
            min_width: 0.0,
            padding: 0.0,
            item_height: 0.0,
            item_padding_horizontal: 0.0,
            label_font_size: 0.0,
            label_info_font_size: 0.0,
            auto_cancel: true,
        }
    }
}

/// 单位 vp；窗口指针的像素坐标先自行换算成 vp。
#[derive(Clone, Copy, Debug)]
pub struct Anchor {
    pub x: f32,
    pub y: f32,
    pub width: f32,
    pub height: f32,
    pub available_width: f32,
    pub available_height: f32,
    pub placement: NativeMenuPlacement,
    pub subwindow: bool,
}

impl Default for Anchor {
    fn default() -> Anchor {
        Anchor {
            x: 0.0,
            y: 0.0,
            width: 0.0,
            height: 0.0,
            available_width: 0.0,
            available_height: 0.0,
            placement: NATIVE_MENU_PLACEMENT_AUTO,
            subwindow: false,
        }
    }
}

// Destroy 之后库不再为这个句柄触发回调，上下文可以随 Menu 一起释放。
#[derive(Default)]
pub struct Callbacks {
    pub on_item_click: Option<Box<dyn FnMut(i32)>>,
    pub on_will_dismiss: Option<Box<dyn FnMut(i32)>>,
    pub on_did_disappear: Option<Box<dyn FnMut()>>,
    /// 回调 panic 在这里交出，默认丢弃；panic 不会越过 C ABI。
    pub on_panic: Option<Box<dyn FnMut(Box<dyn Any + Send>)>>,
}

// C ABI 边界：回调里的 panic 在这里接住，交给 on_panic 或丢弃。
fn with_callbacks(user_data: *mut c_void, body: impl FnOnce(&mut Callbacks)) {
    let Some(context) = (unsafe { (user_data as *mut Callbacks).as_mut() }) else {
        return;
    };
    let failure = catch_unwind(AssertUnwindSafe(|| body(context)));
    if let Err(payload) = failure {
        if let Some(handler) = context.on_panic.as_mut() {
            let _ = catch_unwind(AssertUnwindSafe(|| handler(payload)));
        }
    }
}

extern "C" fn item_click_trampoline(user_data: *mut c_void, index: i32) {
    with_callbacks(user_data, |context| {
        if let Some(callback) = context.on_item_click.as_mut() {
            callback(index);
        }
    });
}

extern "C" fn will_dismiss_trampoline(user_data: *mut c_void, reason: i32) {
    with_callbacks(user_data, |context| {
        if let Some(callback) = context.on_will_dismiss.as_mut() {
            callback(reason);
        }
    });
}

extern "C" fn did_disappear_trampoline(user_data: *mut c_void) {
    with_callbacks(user_data, |context| {
        if let Some(callback) = context.on_did_disappear.as_mut() {
            callback();
        }
    });
}

struct Layer {
    _labels: Vec<CString>,
    _infos: Vec<CString>,
    raw: Vec<ffi::NativeMenuItem>,
}

fn to_c_string(value: &str, field: &'static str, index: usize) -> Result<CString, Error> {
    CString::new(value).map_err(|_| {
        let offset = value
            .as_bytes()
            .iter()
            .position(|byte| *byte == 0)
            .unwrap_or(0);
        Error::NulByte {
            field,
            index: index + offset,
        }
    })
}

// 每层一个 Layer，Box 内的地址稳定，父层指针在子层建好之后回填。
fn build_level(
    items: &[Item],
    arena: &mut Vec<Box<Layer>>,
) -> Result<*const ffi::NativeMenuItem, Error> {
    if items.is_empty() {
        return Ok(std::ptr::null());
    }
    let labels = items
        .iter()
        .enumerate()
        .map(|(index, item)| to_c_string(&item.label, "label", index))
        .collect::<Result<Vec<CString>, Error>>()?;
    let infos = items
        .iter()
        .enumerate()
        .map(|(index, item)| to_c_string(&item.label_info, "label_info", index))
        .collect::<Result<Vec<CString>, Error>>()?;
    let mut raw: Vec<ffi::NativeMenuItem> = Vec::with_capacity(items.len());
    for (index, item) in items.iter().enumerate() {
        raw.push(ffi::NativeMenuItem {
            label: labels[index].as_ptr(),
            label_info: infos[index].as_ptr(),
            enabled: u8::from(item.enabled),
            selected: u8::from(item.selected),
            kind: item.kind as i32,
            submenu_items: std::ptr::null(),
            submenu_count: 0,
        });
    }
    let slot = arena.len();
    arena.push(Box::new(Layer {
        _labels: labels,
        _infos: infos,
        raw,
    }));
    let root = arena[slot].raw.as_ptr();
    for (index, item) in items.iter().enumerate() {
        if item.submenu.is_empty() {
            continue;
        }
        let child = build_level(&item.submenu, arena)?;
        let layer = &mut arena[slot];
        layer.raw[index].submenu_items = child;
        layer.raw[index].submenu_count = item.submenu.len() as i32;
    }
    Ok(root)
}

// 封装层结构到 NativeMenuOptions 的唯一转换点。
fn to_options(
    items: *const ffi::NativeMenuItem,
    count: usize,
    material: Material,
    layout: Layout,
    user_data: *mut c_void,
) -> ffi::NativeMenuOptions {
    let (light_effect, light_effect_color) = material.light_effect.parts();
    ffi::NativeMenuOptions {
        struct_size: std::mem::size_of::<ffi::NativeMenuOptions>() as u32,
        material: ffi::NativeMenuMaterial {
            struct_size: std::mem::size_of::<ffi::NativeMenuMaterial>() as u32,
            style: material.style as i32,
            material_color: material.color.unwrap_or(0),
            has_material_color: u8::from(material.color.is_some()),
            apply_shadow: u8::from(material.apply_shadow),
            interactive: u8::from(material.interactive),
            reserved: 0,
            light_effect,
            light_effect_color,
        },
        desc: ffi::NativeMenuDesc {
            struct_size: std::mem::size_of::<ffi::NativeMenuDesc>() as u32,
            items,
            item_count: count as i32,
            corner_radius: layout.corner_radius,
            min_width: layout.min_width,
            padding: layout.padding,
            item_height: layout.item_height,
            item_padding_horizontal: layout.item_padding_horizontal,
            label_font_size: layout.label_font_size,
            label_info_font_size: layout.label_info_font_size,
            auto_cancel: u8::from(layout.auto_cancel),
        },
        callbacks: ffi::NativeMenuCallbacks {
            struct_size: std::mem::size_of::<ffi::NativeMenuCallbacks>() as u32,
            item_click: Some(item_click_trampoline),
            will_dismiss: Some(will_dismiss_trampoline),
            did_disappear: Some(did_disappear_trampoline),
        },
        user_data,
    }
}

fn to_material(raw: &ffi::NativeMenuMaterial) -> Material {
    Material {
        style: raw.style as NativeMenuStyle,
        color: if raw.has_material_color != 0 {
            Some(raw.material_color)
        } else {
            None
        },
        apply_shadow: raw.apply_shadow != 0,
        interactive: raw.interactive != 0,
        light_effect: LightEffect::from_raw(raw.light_effect, raw.light_effect_color),
    }
}

pub struct Menu {
    handle: NonNull<ffi::NativeMenu>,
    // 库只通过回调的 user_data 指针访问这份上下文，句柄活着它就活着。
    #[allow(dead_code)]
    callbacks: Box<Callbacks>,
}

impl Menu {
    pub fn builder() -> MenuBuilder {
        MenuBuilder::default()
    }

    pub fn show(&self, anchor: Anchor) -> Result<(), Error> {
        let options = ffi::NativeMenuShowOptions {
            struct_size: std::mem::size_of::<ffi::NativeMenuShowOptions>() as u32,
            anchor_x: anchor.x,
            anchor_y: anchor.y,
            anchor_width: anchor.width,
            anchor_height: anchor.height,
            available_width: anchor.available_width,
            available_height: anchor.available_height,
            placement: anchor.placement as i32,
            show_in_subwindow: u8::from(anchor.subwindow),
        };
        Error::from_status(unsafe { ffi::NativeMenu_Show(self.handle.as_ptr(), &options) })
    }

    pub fn dismiss(&self) -> Result<(), Error> {
        Error::from_status(unsafe { ffi::NativeMenu_Dismiss(self.handle.as_ptr()) })
    }

    pub fn dismiss_submenu(&self) -> Result<(), Error> {
        Error::from_status(unsafe { ffi::NativeMenu_DismissSubmenu(self.handle.as_ptr()) })
    }

    pub fn is_shown(&self) -> bool {
        let mut shown: u8 = 0;
        let status = unsafe { ffi::NativeMenu_IsShown(self.handle.as_ptr(), &mut shown) };
        status == ffi::NATIVE_MENU_OK as i32 && shown != 0
    }

    pub fn set_style(&self, style: NativeMenuStyle) -> Result<(), Error> {
        Error::from_status(unsafe { ffi::NativeMenu_SetStyle(self.handle.as_ptr(), style as i32) })
    }

    pub fn set_material_color(&self, color: Option<u32>) -> Result<(), Error> {
        let pointer = match color {
            Some(value) => &value as *const u32,
            None => std::ptr::null(),
        };
        Error::from_status(unsafe { ffi::NativeMenu_SetMaterialColor(self.handle.as_ptr(), pointer) })
    }

    pub fn set_apply_shadow(&self, apply_shadow: bool) -> Result<(), Error> {
        Error::from_status(unsafe {
            ffi::NativeMenu_SetApplyShadow(self.handle.as_ptr(), u8::from(apply_shadow))
        })
    }

    pub fn set_interactive(&self, interactive: bool) -> Result<(), Error> {
        Error::from_status(unsafe {
            ffi::NativeMenu_SetInteractive(self.handle.as_ptr(), u8::from(interactive))
        })
    }

    pub fn set_light_effect(&self, light_effect: LightEffect) -> Result<(), Error> {
        let pointer = match light_effect {
            LightEffect::Enabled(color) => &color as *const u32,
            LightEffect::Default | LightEffect::Disabled => std::ptr::null(),
        };
        Error::from_status(unsafe { ffi::NativeMenu_SetLightEffect(self.handle.as_ptr(), pointer) })
    }

    pub fn set_selected_index(&self, index: i32) -> Result<(), Error> {
        Error::from_status(unsafe { ffi::NativeMenu_SetSelectedIndex(self.handle.as_ptr(), index) })
    }

    pub fn set_item_enabled(&self, index: i32, enabled: bool) -> Result<(), Error> {
        Error::from_status(unsafe {
            ffi::NativeMenu_SetItemEnabled(self.handle.as_ptr(), index, u8::from(enabled))
        })
    }

    pub fn material(&self) -> Result<Material, Error> {
        let mut raw: ffi::NativeMenuMaterial = unsafe { std::mem::zeroed() };
        raw.struct_size = std::mem::size_of::<ffi::NativeMenuMaterial>() as u32;
        Error::from_status(unsafe { ffi::NativeMenu_QueryMaterial(self.handle.as_ptr(), &mut raw) })?;
        Ok(to_material(&raw))
    }

    /// 当前显示的 generation 与阶段
    pub fn show_state(&self) -> Result<(u32, ShowPhase), Error> {
        let mut generation: u32 = 0;
        let mut phase: i32 = 0;
        Error::from_status(unsafe {
            ffi::NativeMenu_GetShowState(self.handle.as_ptr(), &mut generation, &mut phase)
        })?;
        Ok((generation, ShowPhase::from_raw(phase)))
    }

    /// 输出单位是 px
    pub fn layout_size(&self) -> Result<(f32, f32), Error> {
        let mut width: f32 = 0.0;
        let mut height: f32 = 0.0;
        Error::from_status(unsafe {
            ffi::NativeMenu_GetLayoutSize(self.handle.as_ptr(), &mut width, &mut height)
        })?;
        Ok((width, height))
    }
}

impl Drop for Menu {
    fn drop(&mut self) {
        unsafe { ffi::NativeMenu_Destroy(self.handle.as_ptr()) };
    }
}

#[derive(Default)]
pub struct MenuBuilder {
    items: Vec<Item>,
    material: Material,
    layout: Layout,
    callbacks: Callbacks,
}

impl MenuBuilder {
    pub fn item(mut self, item: Item) -> Self {
        self.items.push(item);
        self
    }

    pub fn items(mut self, items: impl IntoIterator<Item = Item>) -> Self {
        self.items.extend(items);
        self
    }

    pub fn separator(mut self) -> Self {
        self.items.push(Item::separator());
        self
    }

    pub fn group_header(mut self, label: impl Into<String>) -> Self {
        self.items.push(Item::group_header(label));
        self
    }

    pub fn material(mut self, material: Material) -> Self {
        self.material = material;
        self
    }

    pub fn layout(mut self, layout: Layout) -> Self {
        self.layout = layout;
        self
    }

    pub fn on_click(mut self, callback: impl FnMut(i32) + 'static) -> Self {
        self.callbacks.on_item_click = Some(Box::new(callback));
        self
    }

    pub fn on_will_dismiss(mut self, callback: impl FnMut(i32) + 'static) -> Self {
        self.callbacks.on_will_dismiss = Some(Box::new(callback));
        self
    }

    pub fn on_did_disappear(mut self, callback: impl FnMut() + 'static) -> Self {
        self.callbacks.on_did_disappear = Some(Box::new(callback));
        self
    }

    pub fn on_panic(mut self, handler: impl FnMut(Box<dyn Any + Send>) + 'static) -> Self {
        self.callbacks.on_panic = Some(Box::new(handler));
        self
    }

    pub fn build(self) -> Result<Menu, Error> {
        if !abi_compatible() {
            return Err(Error::AbiMismatch);
        }
        if self.items.is_empty() {
            return Err(Error::InvalidArgument);
        }
        // arena 里的指针要活到 NativeMenu_Create 返回
        let mut arena: Vec<Box<Layer>> = Vec::new();
        let raw = build_level(&self.items, &mut arena)?;
        if raw.is_null() {
            return Err(Error::InvalidArgument);
        }

        let mut callbacks = Box::new(self.callbacks);
        let user_data = (&mut *callbacks as *mut Callbacks).cast::<c_void>();
        let options = to_options(raw, self.items.len(), self.material, self.layout, user_data);

        let mut handle: *mut ffi::NativeMenu = std::ptr::null_mut();
        Error::from_status(unsafe { ffi::NativeMenu_Create(&options, &mut handle) })?;
        let handle = NonNull::new(handle).ok_or(Error::InvalidArgument)?;
        Ok(Menu { handle, callbacks })
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::mem::{align_of, offset_of, size_of};

    // 冻结的 C ABI 布局；与 tests/abi_test.cpp 里的断言是同一组取值。
    #[test]
    fn generated_bindings_match_the_frozen_layout() {
        assert_eq!(NATIVE_MENU_ABI_VERSION, 4);
        assert_eq!(size_of::<ffi::NativeMenuMaterial>(), 24);
        assert_eq!(align_of::<ffi::NativeMenuMaterial>(), 4);
        assert_eq!(offset_of!(ffi::NativeMenuMaterial, struct_size), 0);
        assert_eq!(offset_of!(ffi::NativeMenuMaterial, style), 4);
        assert_eq!(offset_of!(ffi::NativeMenuMaterial, material_color), 8);
        assert_eq!(offset_of!(ffi::NativeMenuMaterial, has_material_color), 12);
        assert_eq!(offset_of!(ffi::NativeMenuMaterial, apply_shadow), 13);
        assert_eq!(offset_of!(ffi::NativeMenuMaterial, interactive), 14);
        assert_eq!(offset_of!(ffi::NativeMenuMaterial, light_effect), 16);
        assert_eq!(offset_of!(ffi::NativeMenuMaterial, light_effect_color), 20);

        assert_eq!(size_of::<ffi::NativeMenuItem>(), 40);
        assert_eq!(offset_of!(ffi::NativeMenuItem, label), 0);
        assert_eq!(offset_of!(ffi::NativeMenuItem, label_info), 8);
        assert_eq!(offset_of!(ffi::NativeMenuItem, enabled), 16);
        assert_eq!(offset_of!(ffi::NativeMenuItem, selected), 17);
        assert_eq!(offset_of!(ffi::NativeMenuItem, kind), 20);
        assert_eq!(offset_of!(ffi::NativeMenuItem, submenu_items), 24);
        assert_eq!(offset_of!(ffi::NativeMenuItem, submenu_count), 32);

        assert_eq!(size_of::<ffi::NativeMenuDesc>(), 56);
        assert_eq!(offset_of!(ffi::NativeMenuDesc, items), 8);
        assert_eq!(offset_of!(ffi::NativeMenuDesc, item_count), 16);
        assert_eq!(offset_of!(ffi::NativeMenuDesc, corner_radius), 20);
        assert_eq!(offset_of!(ffi::NativeMenuDesc, auto_cancel), 48);

        assert_eq!(size_of::<ffi::NativeMenuShowOptions>(), 36);
        assert_eq!(offset_of!(ffi::NativeMenuShowOptions, anchor_x), 4);
        assert_eq!(offset_of!(ffi::NativeMenuShowOptions, placement), 28);
        assert_eq!(offset_of!(ffi::NativeMenuShowOptions, show_in_subwindow), 32);

        assert_eq!(size_of::<ffi::NativeMenuCallbacks>(), 32);
        assert_eq!(offset_of!(ffi::NativeMenuCallbacks, item_click), 8);
        assert_eq!(offset_of!(ffi::NativeMenuCallbacks, will_dismiss), 16);
        assert_eq!(offset_of!(ffi::NativeMenuCallbacks, did_disappear), 24);

        assert_eq!(size_of::<ffi::NativeMenuOptions>(), 128);
        assert_eq!(offset_of!(ffi::NativeMenuOptions, material), 4);
        assert_eq!(offset_of!(ffi::NativeMenuOptions, desc), 32);
        assert_eq!(offset_of!(ffi::NativeMenuOptions, callbacks), 88);
        assert_eq!(offset_of!(ffi::NativeMenuOptions, user_data), 120);
    }

    // 生成的绑定必须覆盖头文件导出的全部函数。
    #[test]
    fn generated_bindings_cover_every_exported_function() {
        let bindings = include_str!(concat!(env!("OUT_DIR"), "/bindings.rs"));
        for name in [
            "NativeMenu_GetApiVersion",
            "NativeMenu_QueryDevice",
            "NativeMenu_Create",
            "NativeMenu_Destroy",
            "NativeMenu_Show",
            "NativeMenu_Dismiss",
            "NativeMenu_DismissSubmenu",
            "NativeMenu_IsShown",
            "NativeMenu_GetLayoutSize",
            "NativeMenu_SetStyle",
            "NativeMenu_SetMaterialColor",
            "NativeMenu_SetApplyShadow",
            "NativeMenu_SetInteractive",
            "NativeMenu_SetLightEffect",
            "NativeMenu_SetSelectedIndex",
            "NativeMenu_SetItemEnabled",
            "NativeMenu_QueryMaterial",
            "NativeMenu_GetShowState",
        ] {
            let declaration = format!("pub fn {}(", name);
            assert!(bindings.contains(&declaration), "生成的绑定缺少 {}", name);
        }
    }

    #[test]
    fn defaults_match_the_header() {
        let material = Material::default();
        assert_eq!(material.style, NATIVE_MENU_STYLE_REGULAR);
        assert_eq!(material.color, None);
        assert!(material.apply_shadow);
        assert!(!material.interactive);
        assert_eq!(material.light_effect, LightEffect::Default);

        let layout = Layout::default();
        assert!(layout.auto_cancel);
        assert_eq!(layout.corner_radius, 0.0);
        assert_eq!(layout.item_height, 0.0);

        let anchor = Anchor::default();
        assert_eq!(anchor.placement, NATIVE_MENU_PLACEMENT_AUTO);
        assert!(!anchor.subwindow);

        let item = Item::new("Copy Image");
        assert_eq!(item.label, "Copy Image");
        assert_eq!(item.label_info, "");
        assert!(item.enabled);
        assert!(!item.selected);
        assert_eq!(item.kind, NATIVE_MENU_ITEM_NORMAL);
        assert!(item.submenu.is_empty());

        let copy = Item::new("Copy Image").shortcut("Ctrl+C").selected(true);
        assert_eq!(copy.label_info, "Ctrl+C");
        assert!(copy.selected);

        assert_eq!(Item::separator().kind, NATIVE_MENU_ITEM_SEPARATOR);
        assert_eq!(Item::group_header("Window").kind, NATIVE_MENU_ITEM_GROUP_HEADER);
        assert_eq!(Item::group_header("Window").label, "Window");
    }

    #[test]
    fn light_effect_parts_roundtrip() {
        assert_eq!(LightEffect::Default.parts(), (0, 0xFFFF_FFFF));
        assert_eq!(LightEffect::Enabled(0x80112233).parts(), (1, 0x80112233));
        assert_eq!(LightEffect::Disabled.parts(), (2, 0xFFFF_FFFF));
        assert_eq!(LightEffect::from_raw(1, 0x80112233), LightEffect::Enabled(0x80112233));
        assert_eq!(LightEffect::from_raw(2, 0), LightEffect::Disabled);
        assert_eq!(LightEffect::from_raw(9, 0), LightEffect::Default);
    }

    // 真实调用 libnative_menu.so：ABI 版本一致，参数检查先于 ArkUI 交互。
    #[test]
    fn calls_the_real_library() {
        assert_eq!(api_version(), NATIVE_MENU_ABI_VERSION);

        let mut handle: *mut ffi::NativeMenu = std::ptr::null_mut();
        let status = unsafe { ffi::NativeMenu_Create(std::ptr::null(), &mut handle) };
        assert_eq!(status, ffi::NATIVE_MENU_ERR_INVALID_ARGUMENT as i32);
        assert!(handle.is_null());

        let mut generation = 0u32;
        let mut phase = -1i32;
        let status = unsafe { ffi::NativeMenu_GetShowState(std::ptr::null(), &mut generation, &mut phase) };
        assert_eq!(status, ffi::NATIVE_MENU_ERR_INVALID_ARGUMENT as i32);
        assert_eq!(phase, -1);
    }

    #[test]
    fn status_maps_to_error() {
        assert!(Error::from_status(0).is_ok());
        assert_eq!(Error::from_status(401), Err(Error::InvalidArgument));
        assert_eq!(Error::from_status(802), Err(Error::NotSupported));
        assert_eq!(Error::from_status(803), Err(Error::SystemFailure));
        assert_eq!(Error::from_status(106102), Err(Error::Failed(106102)));
        assert_eq!(Error::AbiMismatch.to_string(), "native menu ABI version mismatch");
        assert_eq!(Error::SystemFailure.to_string(), "native menu call failed");
        assert_eq!(Error::NotSupported.to_string(), "system material not supported");
        assert_eq!(Error::Failed(9001).to_string(), "native call failed: 9001");
    }

    #[test]
    fn nul_in_label_is_an_error() {
        let label = to_c_string("ok", "label", 0).expect("普通字符串可以转换");
        assert_eq!(label.to_str().unwrap(), "ok");

        let error = to_c_string("bad\0label", "label", 4).expect_err("含 NUL 必须报错");
        match error {
            Error::NulByte { field, index } => {
                assert_eq!(field, "label");
                // 4 是条目下标，3 是 NUL 在字符串里的位置
                assert_eq!(index, 7);
            }
            other => panic!("错误类型不对: {:?}", other),
        }
    }

    #[test]
    fn build_level_rejects_nul_in_items() {
        let mut arena: Vec<Box<Layer>> = Vec::new();
        let items = vec![Item::new("fine"), Item::new("with\0nul")];
        let error = build_level(&items, &mut arena).expect_err("含 NUL 的条目必须整体失败");
        assert!(matches!(error, Error::NulByte { field: "label", .. }));
        assert!(arena.is_empty());
    }

    #[test]
    fn build_level_fills_submenu_pointers() {
        let mut arena: Vec<Box<Layer>> = Vec::new();
        let parent = Item::new("Save As...").submenu(vec![Item::new("PNG"), Item::new("JPEG")]);
        let items = vec![parent, Item::separator()];
        let raw = build_level(&items, &mut arena).expect("正常条目");
        assert!(!raw.is_null());
        assert_eq!(arena.len(), 2);
        let first = unsafe { &*raw };
        assert_eq!(first.submenu_count, 2);
        assert!(!first.submenu_items.is_null());
        assert_eq!(first.kind, NATIVE_MENU_ITEM_NORMAL as i32);
        let second = unsafe { &*raw.add(1) };
        assert_eq!(second.kind, NATIVE_MENU_ITEM_SEPARATOR as i32);
    }

    // C 入口上抛出的 panic 不能越过 ABI 边界。
    #[test]
    fn callback_panic_stays_inside_the_c_abi() {
        let mut context = Callbacks::default();
        context.on_item_click = Some(Box::new(|_| panic!("click")));
        let observed = std::rc::Rc::new(std::cell::Cell::new(0));
        let counter = observed.clone();
        context.on_panic = Some(Box::new(move |_| counter.set(counter.get() + 1)));
        let user_data = (&mut context as *mut Callbacks).cast::<c_void>();

        let outer = catch_unwind(AssertUnwindSafe(|| item_click_trampoline(user_data, 1)));
        assert!(outer.is_ok(), "panic 越过了 C ABI 边界");
        assert_eq!(observed.get(), 1);

        // on_panic 自己 panic 也不再外泄
        context.on_panic = Some(Box::new(|_| panic!("handler")));
        let outer = catch_unwind(AssertUnwindSafe(|| item_click_trampoline(user_data, 1)));
        assert!(outer.is_ok());

        // user_data 为空时直接返回
        item_click_trampoline(std::ptr::null_mut(), 1);
        will_dismiss_trampoline(std::ptr::null_mut(), 1);
        did_disappear_trampoline(std::ptr::null_mut());
    }

    #[test]
    fn callbacks_receive_arguments() {
        let clicks = std::rc::Rc::new(std::cell::Cell::new(0));
        let dismisses = std::rc::Rc::new(std::cell::Cell::new(0));
        let disappears = std::rc::Rc::new(std::cell::Cell::new(0));
        let mut context = Callbacks::default();
        let click_counter = clicks.clone();
        context.on_item_click = Some(Box::new(move |index| click_counter.set(click_counter.get() + index)));
        let dismiss_counter = dismisses.clone();
        context.on_will_dismiss =
            Some(Box::new(move |reason| dismiss_counter.set(dismiss_counter.get() + reason)));
        let disappear_counter = disappears.clone();
        context.on_did_disappear = Some(Box::new(move || disappear_counter.set(disappear_counter.get() + 1)));
        let user_data = (&mut context as *mut Callbacks).cast::<c_void>();

        item_click_trampoline(user_data, 3);
        will_dismiss_trampoline(user_data, 2);
        did_disappear_trampoline(user_data);
        assert_eq!(clicks.get(), 3);
        assert_eq!(dismisses.get(), 2);
        assert_eq!(disappears.get(), 1);
    }
}
