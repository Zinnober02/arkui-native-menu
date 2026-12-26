// native_menu_wrapper.zig —— Zig 安全封装：句柄、切片、默认值、回调与错误映射。
// C ABI 的类型与常量全部来自 translate-c 生成的 native_menu_c 模块。
const std = @import("std");
const c = @import("native_menu_c");

const allocator = std.heap.c_allocator;

// 头文件的 NativeMenuStatus 加上封装层自己的三种状态。
pub const Error = error{ InvalidArgument, NotSupported, SystemFailure, AbiMismatch, Destroyed, Failed };

fn check(status: c_int) Error!void {
    return switch (status) {
        c.NATIVE_MENU_OK => {},
        c.NATIVE_MENU_ERR_INVALID_ARGUMENT => error.InvalidArgument,
        c.NATIVE_MENU_ERR_NOT_SUPPORTED => error.NotSupported,
        c.NATIVE_MENU_ERR_SYSTEM => error.SystemFailure,
        else => error.Failed,
    };
}

// 头文件的 ABI 版本必须与运行时库一致，否则布局可能不同。
pub fn checkAbi() Error!void {
    if (c.NativeMenu_GetApiVersion() != c.NATIVE_MENU_ABI_VERSION) return error.AbiMismatch;
}

pub fn apiVersion() u32 {
    return c.NativeMenu_GetApiVersion();
}

// 结构体字面量直接写 label 与 label_info；kind 取头文件的 NativeMenuItemKind 常量。
pub const Item = struct {
    label: [:0]const u8 = "",
    label_info: [:0]const u8 = "",
    enabled: bool = true,
    selected: bool = false,
    kind: c_int = c.NATIVE_MENU_ITEM_NORMAL,
    submenu: []const Item = &.{},
};

// 创建时三种取值都有效：default 不改写材质的 lightEffect，enabled 用给定颜色打开，disabled 显式关闭。
// 创建后 setLightEffect 只有 enabled 与 disabled 两种结果，default 等价于 disabled。
pub const LightEffect = union(enum) {
    default,
    enabled: u32,
    disabled,
};

pub const Material = struct {
    style: c_int = c.NATIVE_MENU_STYLE_REGULAR,
    color: ?u32 = null,
    apply_shadow: bool = true,
    interactive: bool = false,
    light_effect: LightEffect = .default,
};

pub const Layout = struct {
    // 0 表示沿用库内默认值
    corner_radius: f32 = 0,
    min_width: f32 = 0,
    padding: f32 = 0,
    item_height: f32 = 0,
    item_padding_horizontal: f32 = 0,
    label_font_size: f32 = 0,
    label_info_font_size: f32 = 0,
    auto_cancel: bool = true,
};

// 单位 vp；窗口指针的像素坐标先自行换算成 vp。
pub const Anchor = struct {
    x: f32,
    y: f32,
    width: f32 = 0,
    height: f32 = 0,
    available_width: f32 = 0,
    available_height: f32 = 0,
    placement: c_int = c.NATIVE_MENU_PLACEMENT_AUTO,
    // true 时 dialog 为独立子窗，x/y 与 available_* 用屏幕 vp；false 用窗口 vp。
    subwindow: bool = false,
};

// user_data 的生命周期由调用方保证：Destroy 之后库不再回调。
pub const Callbacks = struct {
    context: ?*anyopaque = null,
    on_item_click: ?*const fn (?*anyopaque, i32) callconv(.c) void = null,
    on_will_dismiss: ?*const fn (?*anyopaque, i32) callconv(.c) void = null,
    on_did_disappear: ?*const fn (?*anyopaque) callconv(.c) void = null,
};

pub const Device = struct { supported: bool, level: i32 };

// NativeMenu_GetShowState 的 phase，取值与 native_menu.h 的 NativeMenuPhase 同值。
pub const Phase = enum(i32) {
    hidden = c.NATIVE_MENU_PHASE_HIDDEN,
    showing = c.NATIVE_MENU_PHASE_SHOWING,
    closing = c.NATIVE_MENU_PHASE_CLOSING,
};

pub const ShowState = struct { generation: u32, phase: Phase };

pub fn device() Error!Device {
    var supported: u8 = 0;
    var level: i32 = 0;
    try check(c.NativeMenu_QueryDevice(&supported, &level));
    return .{ .supported = supported != 0, .level = level };
}

fn countItems(items: []const Item) usize {
    var total: usize = items.len;
    for (items) |item| {
        if (item.submenu.len > 0) total += countItems(item.submenu);
    }
    return total;
}

// 条目树到 C ABI 布局：所有层级放在同一块缓冲里，父层先占位，子层随后分配。
fn fillLevel(items: []const Item, buffer: []c.NativeMenuItem, cursor: *usize) [*c]const c.NativeMenuItem {
    const base = cursor.*;
    cursor.* += items.len;
    const slot = buffer[base .. base + items.len];
    for (items, 0..) |item, index| {
        slot[index] = .{
            .label = item.label.ptr,
            .label_info = item.label_info.ptr,
            .enabled = if (item.enabled) 1 else 0,
            .selected = if (item.selected) 1 else 0,
            .kind = item.kind,
            .submenu_items = null,
            .submenu_count = 0,
        };
        if (item.submenu.len > 0) {
            slot[index].submenu_items = fillLevel(item.submenu, buffer, cursor);
            slot[index].submenu_count = @intCast(item.submenu.len);
        }
    }
    return slot.ptr;
}

const Effect = struct { mode: c_int, color: u32 };

fn lightEffect(effect: LightEffect) Effect {
    return switch (effect) {
        .default => .{ .mode = c.NATIVE_MENU_LIGHT_EFFECT_DEFAULT, .color = 0xFFFFFFFF },
        .enabled => |color| .{ .mode = c.NATIVE_MENU_LIGHT_EFFECT_ENABLED, .color = color },
        .disabled => .{ .mode = c.NATIVE_MENU_LIGHT_EFFECT_DISABLED, .color = 0xFFFFFFFF },
    };
}

// 封装层结构到 NativeMenuOptions 的唯一转换点。
fn makeOptions(
    items: [*c]const c.NativeMenuItem,
    count: usize,
    material: Material,
    layout: Layout,
    callbacks: Callbacks,
) c.NativeMenuOptions {
    const effect = lightEffect(material.light_effect);
    return .{
        .struct_size = @sizeOf(c.NativeMenuOptions),
        .material = .{
            .struct_size = @sizeOf(c.NativeMenuMaterial),
            .style = material.style,
            .material_color = material.color orelse 0,
            .has_material_color = if (material.color != null) 1 else 0,
            .apply_shadow = if (material.apply_shadow) 1 else 0,
            .interactive = if (material.interactive) 1 else 0,
            .reserved = 0,
            .light_effect = effect.mode,
            .light_effect_color = effect.color,
        },
        .desc = .{
            .struct_size = @sizeOf(c.NativeMenuDesc),
            .items = items,
            .item_count = @intCast(count),
            .corner_radius = layout.corner_radius,
            .min_width = layout.min_width,
            .padding = layout.padding,
            .item_height = layout.item_height,
            .item_padding_horizontal = layout.item_padding_horizontal,
            .label_font_size = layout.label_font_size,
            .label_info_font_size = layout.label_info_font_size,
            .auto_cancel = if (layout.auto_cancel) 1 else 0,
        },
        .callbacks = .{
            .struct_size = @sizeOf(c.NativeMenuCallbacks),
            .item_click = callbacks.on_item_click,
            .will_dismiss = callbacks.on_will_dismiss,
            .did_disappear = callbacks.on_did_disappear,
        },
        .user_data = callbacks.context,
    };
}

fn makeMaterial(raw: c.NativeMenuMaterial) Material {
    return .{
        .style = raw.style,
        .color = if (raw.has_material_color != 0) raw.material_color else null,
        .apply_shadow = raw.apply_shadow != 0,
        .interactive = raw.interactive != 0,
        .light_effect = switch (raw.light_effect) {
            c.NATIVE_MENU_LIGHT_EFFECT_ENABLED => .{ .enabled = raw.light_effect_color },
            c.NATIVE_MENU_LIGHT_EFFECT_DISABLED => .disabled,
            else => .default,
        },
    };
}

pub const Menu = struct {
    handle: ?*c.NativeMenu = null,
    destroyed: bool = false,

    fn native(self: *const Menu) Error!*c.NativeMenu {
        if (self.destroyed) return error.Destroyed;
        return self.handle orelse error.Destroyed;
    }

    pub fn init(items: []const Item, material: Material, layout: Layout, callbacks: Callbacks) Error!Menu {
        try checkAbi();
        if (items.len == 0) return error.InvalidArgument;
        const buffer = allocator.alloc(c.NativeMenuItem, countItems(items)) catch return error.Failed;
        defer allocator.free(buffer);
        var cursor: usize = 0;
        var options = makeOptions(fillLevel(items, buffer, &cursor), items.len, material, layout, callbacks);
        var handle: ?*c.NativeMenu = null;
        try check(c.NativeMenu_Create(&options, &handle));
        return .{ .handle = handle orelse return error.Failed };
    }

    // 幂等：重复调用直接返回，不会二次释放。
    pub fn deinit(self: *Menu) void {
        if (self.destroyed) return;
        if (self.handle) |handle| c.NativeMenu_Destroy(handle);
        self.handle = null;
        self.destroyed = true;
    }

    pub fn isDestroyed(self: *const Menu) bool {
        return self.destroyed;
    }

    pub fn show(self: *Menu, anchor: Anchor) Error!void {
        const options = c.NativeMenuShowOptions{
            .struct_size = @sizeOf(c.NativeMenuShowOptions),
            .anchor_x = anchor.x,
            .anchor_y = anchor.y,
            .anchor_width = anchor.width,
            .anchor_height = anchor.height,
            .available_width = anchor.available_width,
            .available_height = anchor.available_height,
            .placement = anchor.placement,
            .show_in_subwindow = if (anchor.subwindow) 1 else 0,
        };
        try check(c.NativeMenu_Show(try self.native(), &options));
    }

    pub fn dismiss(self: *Menu) Error!void {
        try check(c.NativeMenu_Dismiss(try self.native()));
    }

    pub fn dismissSubmenu(self: *Menu) Error!void {
        try check(c.NativeMenu_DismissSubmenu(try self.native()));
    }

    pub fn isShown(self: *const Menu) bool {
        if (self.destroyed) return false;
        const handle = self.handle orelse return false;
        var shown: u8 = 0;
        if (c.NativeMenu_IsShown(handle, &shown) != c.NATIVE_MENU_OK) return false;
        return shown != 0;
    }

    pub fn setStyle(self: *Menu, style: c_int) Error!void {
        try check(c.NativeMenu_SetStyle(try self.native(), style));
    }

    pub fn setMaterialColor(self: *Menu, color: ?u32) Error!void {
        const handle = try self.native();
        if (color) |value| {
            var raw = value;
            try check(c.NativeMenu_SetMaterialColor(handle, &raw));
            return;
        }
        try check(c.NativeMenu_SetMaterialColor(handle, null));
    }

    pub fn setApplyShadow(self: *Menu, apply_shadow: bool) Error!void {
        try check(c.NativeMenu_SetApplyShadow(try self.native(), if (apply_shadow) 1 else 0));
    }

    pub fn setInteractive(self: *Menu, interactive: bool) Error!void {
        try check(c.NativeMenu_SetInteractive(try self.native(), if (interactive) 1 else 0));
    }

    pub fn setLightEffect(self: *Menu, effect: LightEffect) Error!void {
        const handle = try self.native();
        // 创建之后只有 enabled 与 disabled 两种结果，default 按显式关闭处理
        switch (effect) {
            .enabled => |color| {
                var value = color;
                try check(c.NativeMenu_SetLightEffect(handle, &value));
            },
            .default, .disabled => try check(c.NativeMenu_SetLightEffect(handle, null)),
        }
    }

    pub fn setSelectedIndex(self: *Menu, index: i32) Error!void {
        try check(c.NativeMenu_SetSelectedIndex(try self.native(), index));
    }

    pub fn setItemEnabled(self: *Menu, index: i32, enabled: bool) Error!void {
        try check(c.NativeMenu_SetItemEnabled(try self.native(), index, if (enabled) 1 else 0));
    }

    pub fn queryMaterial(self: *const Menu) Error!Material {
        if (self.destroyed) return error.Destroyed;
        const handle = self.handle orelse return error.Destroyed;
        var raw = std.mem.zeroes(c.NativeMenuMaterial);
        raw.struct_size = @sizeOf(c.NativeMenuMaterial);
        try check(c.NativeMenu_QueryMaterial(handle, &raw));
        return makeMaterial(raw);
    }

    // generation 每次 Show 递增，phase 是当前阶段。
    pub fn showState(self: *const Menu) Error!ShowState {
        if (self.destroyed) return error.Destroyed;
        const handle = self.handle orelse return error.Destroyed;
        var generation: u32 = 0;
        var phase: i32 = 0;
        try check(c.NativeMenu_GetShowState(handle, &generation, &phase));
        return .{ .generation = generation, .phase = std.enums.fromInt(Phase, phase) orelse .hidden };
    }

    // 输出单位是 px
    pub fn queryLayoutSize(self: *const Menu, out_width: *f32, out_height: *f32) Error!void {
        if (self.destroyed) return error.Destroyed;
        const handle = self.handle orelse return error.Destroyed;
        try check(c.NativeMenu_GetLayoutSize(handle, out_width, out_height));
    }
};

test "ABI 版本与运行时库一致" {
    try std.testing.expectEqual(c.NATIVE_MENU_ABI_VERSION, apiVersion());
    try checkAbi();
}

test "阶段取值与头文件一致" {
    try std.testing.expectEqual(@as(i32, c.NATIVE_MENU_PHASE_HIDDEN), @intFromEnum(Phase.hidden));
    try std.testing.expectEqual(@as(i32, c.NATIVE_MENU_PHASE_SHOWING), @intFromEnum(Phase.showing));
    try std.testing.expectEqual(@as(i32, c.NATIVE_MENU_PHASE_CLOSING), @intFromEnum(Phase.closing));
}

test "错误映射只暴露头文件定义的取值" {
    try check(c.NATIVE_MENU_OK);
    try std.testing.expectError(error.InvalidArgument, check(c.NATIVE_MENU_ERR_INVALID_ARGUMENT));
    try std.testing.expectError(error.NotSupported, check(c.NATIVE_MENU_ERR_NOT_SUPPORTED));
    try std.testing.expectError(error.SystemFailure, check(c.NATIVE_MENU_ERR_SYSTEM));
    try std.testing.expectError(error.Failed, check(106102));
}

test "默认值与 C 头文件一致" {
    const material = Material{};
    try std.testing.expectEqual(c.NATIVE_MENU_STYLE_REGULAR, material.style);
    try std.testing.expectEqual(@as(?u32, null), material.color);
    try std.testing.expect(material.apply_shadow);
    try std.testing.expect(!material.interactive);
    try std.testing.expectEqual(LightEffect.default, material.light_effect);

    const layout = Layout{};
    try std.testing.expect(layout.auto_cancel);
    try std.testing.expectEqual(@as(f32, 0), layout.corner_radius);
    try std.testing.expectEqual(@as(f32, 0), layout.min_width);

    const anchor = Anchor{ .x = 0, .y = 0 };
    try std.testing.expectEqual(c.NATIVE_MENU_PLACEMENT_AUTO, anchor.placement);
    try std.testing.expect(!anchor.subwindow);

    const item = Item{};
    try std.testing.expect(item.enabled);
    try std.testing.expect(!item.selected);
    try std.testing.expectEqual(c.NATIVE_MENU_ITEM_NORMAL, item.kind);
    try std.testing.expectEqual(@as(usize, 0), item.submenu.len);
}

test "条目树填好子菜单指针" {
    const items = [_]Item{
        .{ .label = "Save As...", .submenu = &.{ .{ .label = "PNG" }, .{ .label = "JPEG" } } },
        .{ .kind = c.NATIVE_MENU_ITEM_SEPARATOR },
    };
    try std.testing.expectEqual(@as(usize, 4), countItems(&items));
    var buffer: [4]c.NativeMenuItem = undefined;
    var cursor: usize = 0;
    const raw = fillLevel(&items, &buffer, &cursor);
    try std.testing.expectEqual(@as(i32, 2), raw[0].submenu_count);
    try std.testing.expect(raw[0].submenu_items != null);
    try std.testing.expectEqualStrings("JPEG", std.mem.span(raw[0].submenu_items[1].label));
    try std.testing.expectEqual(c.NATIVE_MENU_ITEM_SEPARATOR, raw[1].kind);
    try std.testing.expectEqual(@as(usize, 4), cursor);
}

test "空条目被拒绝" {
    try std.testing.expectError(error.InvalidArgument, Menu.init(&.{}, .{}, .{}, .{}));
}

test "deinit 幂等且销毁后不再调用库" {
    var menu = Menu{};
    menu.deinit();
    menu.deinit();
    try std.testing.expect(menu.isDestroyed());
    try std.testing.expect(!menu.isShown());
    try std.testing.expectError(error.Destroyed, menu.show(.{ .x = 0, .y = 0 }));
    try std.testing.expectError(error.Destroyed, menu.dismiss());
    try std.testing.expectError(error.Destroyed, menu.queryMaterial());
    try std.testing.expectError(error.Destroyed, menu.showState());
}
