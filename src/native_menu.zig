// native_menu.zig —— 纯 C ABI 的 native 菜单组件实现。
// 导出符号只有 NativeMenu_*；节点树、dialog、材质全部封装在内部。
// 约束：必须在 ArkUI UI 线程调用。
//
// 生命周期要点：
//   * 每次显示都有一个 ShowContext（dialog options、dialog_id），
//     dialog 回调的 userData 是上下文的整数 id，不是对象指针，避免地址复用后误命中。
//   * 存活菜单表用自增 id 索引，回调里的 userData 同样是整数 id。
//   * 关闭只在系统 DidDisappear 回调里收尾，Dismiss 只做状态迁移。
//   * Destroy 在显示中只发起关闭，真正的释放挂在 DidDisappear。
const std = @import("std");
const arkui = @import("arkui");
const c = @import("native_menu_c");
const state = @import("menu_state.zig");

const allocator = std.heap.c_allocator;
const Status = state.status;

// 对外头文件的 C 结构：字段布局由 translate-c 从 native_menu.h 生成。
const MaterialDesc = c.NativeMenuMaterial;
const ItemDesc = c.NativeMenuItem;
const MenuDesc = c.NativeMenuDesc;
const ShowDesc = c.NativeMenuShowOptions;
const Callbacks = c.NativeMenuCallbacks;
const Options = c.NativeMenuOptions;

const COLOR_LABEL: u32 = 0xE5000000;
const COLOR_LABEL_DISABLED: u32 = 0x33000000;
const COLOR_INFO: u32 = 0x66000000;
const COLOR_INFO_DISABLED: u32 = 0x33000000;
const COLOR_HOVER: u32 = 0x1A000000;
const COLOR_SEPARATOR: u32 = 0x19000000;
const COLOR_GROUP_HEADER: u32 = 0x99000000;

const MARK_WIDTH: f32 = 18.0;
const SPACER_MIN_WIDTH: f32 = 24.0;
const SEPARATOR_HEIGHT: f32 = 1.0;
const SEPARATOR_MARGIN: f32 = 4.0;
const GROUP_HEADER_HEIGHT: f32 = 28.0;

// 按键码，直接取自 arkui/native_key_event.h 的 ArkUI_KeyCode
const KEY_DPAD_UP: i32 = @intCast(arkui.ARKUI_KEYCODE_DPAD_UP);
const KEY_DPAD_DOWN: i32 = @intCast(arkui.ARKUI_KEYCODE_DPAD_DOWN);
const KEY_ENTER: i32 = @intCast(arkui.ARKUI_KEYCODE_ENTER);
const KEY_NUMPAD_ENTER: i32 = @intCast(arkui.ARKUI_KEYCODE_NUMPAD_ENTER);
const KEY_ESCAPE: i32 = @intCast(arkui.ARKUI_KEYCODE_ESCAPE);

// 焦点重试次数：dialog 刚打开时内容节点可能还没进入渲染树。
const FOCUS_RETRY_LIMIT: u8 = 3;

var g_node_api: ?*arkui.ArkUI_NativeNodeAPI_1 = null;

// id 从 0x10000 开始，保证转成不透明指针后既非 NULL 也不会被当作有效地址解引用。
var g_next_id: u64 = 0x10000;

fn nextId() u64 {
    const id = g_next_id;
    g_next_id += 1;
    return id;
}

fn idToOpaque(id: u64) *anyopaque {
    return @ptrFromInt(@as(usize, @intCast(id)));
}

fn opaqueToId(raw: ?*anyopaque) ?u64 {
    const pointer = raw orelse return null;
    const value = @intFromPtr(pointer);
    if (value < 0x10000) return null;
    return @intCast(value);
}

// 存活菜单表：动态扩容，注册失败由调用方转成错误返回。
const LiveEntry = struct { id: u64, menu: *Menu };
var g_live_buf: []LiveEntry = &.{};
var g_live_len: usize = 0;

fn findLive(id: u64) ?*Menu {
    var index: usize = 0;
    while (index < g_live_len) : (index += 1) {
        const entry = g_live_buf[index];
        if (entry.id == id) return entry.menu;
    }
    return null;
}

fn registerLive(menu: *Menu) bool {
    if (g_live_len == g_live_buf.len) {
        const next_len = if (g_live_buf.len == 0) @as(usize, 8) else g_live_buf.len * 2;
        const next = allocator.alloc(LiveEntry, next_len) catch return false;
        @memcpy(next[0..g_live_len], g_live_buf[0..g_live_len]);
        if (g_live_buf.len > 0) allocator.free(g_live_buf);
        g_live_buf = next;
    }
    g_live_buf[g_live_len] = .{ .id = menu.id, .menu = menu };
    g_live_len += 1;
    return true;
}

fn unregisterLive(menu: *Menu) void {
    var index: usize = 0;
    while (index < g_live_len) : (index += 1) {
        if (g_live_buf[index].menu == menu) {
            g_live_len -= 1;
            g_live_buf[index] = g_live_buf[g_live_len];
            return;
        }
    }
}

// 每次显示的上下文：dialog 回调只带整数 id，靠这张表找回上下文。
const Context = struct {
    id: u64 = 0,
    menu_id: u64 = 0,
    options: ?*arkui.ArkUI_CustomDialogOptions = null,
    dialog_id: i32 = -1,
    // 是否已经完成出场：dialog 还在 APPEARING 时关闭会让系统收尾错乱
    appeared: bool = false,
    will_dismiss_fired: bool = false,
    finished: bool = false,
};

var g_ctx_buf: []Context = &.{};
var g_ctx_len: usize = 0;

fn findCtx(id: u64) ?*Context {
    var index: usize = 0;
    while (index < g_ctx_len) : (index += 1) {
        if (g_ctx_buf[index].id == id) return &g_ctx_buf[index];
    }
    return null;
}

fn registerCtx(ctx: Context) ?u64 {
    if (g_ctx_len == g_ctx_buf.len) {
        const next_len = if (g_ctx_buf.len == 0) @as(usize, 4) else g_ctx_buf.len * 2;
        const next = allocator.alloc(Context, next_len) catch return null;
        @memcpy(next[0..g_ctx_len], g_ctx_buf[0..g_ctx_len]);
        if (g_ctx_buf.len > 0) allocator.free(g_ctx_buf);
        g_ctx_buf = next;
    }
    var stored = ctx;
    stored.id = nextId();
    g_ctx_buf[g_ctx_len] = stored;
    g_ctx_len += 1;
    return stored.id;
}

fn dropCtx(id: u64) void {
    var index: usize = 0;
    while (index < g_ctx_len) : (index += 1) {
        if (g_ctx_buf[index].id == id) {
            if (g_ctx_buf[index].options) |options| {
                arkui.OH_ArkUI_CustomDialog_DisposeOptions(options);
            }
            g_ctx_len -= 1;
            g_ctx_buf[index] = g_ctx_buf[g_ctx_len];
            return;
        }
    }
}

const Layout = struct {
    corner_radius: f32 = 20.0,
    min_width: f32 = 190.0,
    padding: f32 = 4.0,
    item_height: f32 = 40.0,
    item_padding_h: f32 = 12.0,
    label_font_size: f32 = 16.0,
    label_info_font_size: f32 = 12.0,
    auto_cancel: bool = true,
};

const Item = struct {
    label: [:0]u8,
    label_info: [:0]u8,
    kind: i32,
    enabled: bool,
    selected: bool,
    submenu: []Item = &.{},
    offset_y: f32 = 0.0,
    row: arkui.ArkUI_NodeHandle = null,
    mark: arkui.ArkUI_NodeHandle = null,
    label_node: arkui.ArkUI_NodeHandle = null,
    info_node: arkui.ArkUI_NodeHandle = null,
};

// 按 struct_size 描述的区块读取字段，字段末端超出区块时返回 null。
const Reader = struct {
    base: [*]const u8,
    limit: usize,

    fn get(self: Reader, comptime T: type, offset: usize) ?T {
        if (!state.fieldPresent(@intCast(self.limit), offset + @sizeOf(T))) return null;
        const pointer: *const T = @ptrCast(@alignCast(self.base + offset));
        return pointer.*;
    }

    // 子区块：以父区块为上限，取两者中可读字节数更小的那个
    fn sub(self: Reader, offset: usize, declared: u32) ?Reader {
        if (!state.fieldPresent(@intCast(self.limit), offset + @sizeOf(u32))) return null;
        const end = @min(self.limit, offset + @as(usize, declared));
        return .{ .base = self.base + offset, .limit = end - offset };
    }
};

// 材质接口返回 c_uint，按位转成有符号再统一映射，避免 @intCast 溢出
fn statusFromArk(rc: u32) i32 {
    return state.mapArkUICode(@bitCast(rc));
}

fn attr(v: c_int) arkui.ArkUI_NodeAttributeType {
    return @intCast(v);
}

fn eventType(v: c_int) arkui.ArkUI_NodeEventType {
    return @intCast(v);
}

fn nodeType(v: c_int) arkui.ArkUI_NodeType {
    return @intCast(v);
}

fn nodeApi() ?*arkui.ArkUI_NativeNodeAPI_1 {
    if (g_node_api) |api| return api;
    const raw = arkui.OH_ArkUI_QueryModuleInterfaceByName(@intCast(arkui.ARKUI_NATIVE_NODE), "ArkUI_NativeNodeAPI_1");
    const api: *arkui.ArkUI_NativeNodeAPI_1 = @ptrCast(@alignCast(raw orelse return null));
    g_node_api = api;
    return api;
}

fn setF32(node: arkui.ArkUI_NodeHandle, a: c_int, v: f32) void {
    const api = nodeApi() orelse return;
    var value = [_]arkui.ArkUI_NumberValue{.{ .f32 = v }};
    var item = arkui.ArkUI_AttributeItem{ .value = &value, .size = 1, .string = null, .object = null };
    _ = api.setAttribute.?(node, attr(a), &item);
}

fn setI32(node: arkui.ArkUI_NodeHandle, a: c_int, v: i32) void {
    const api = nodeApi() orelse return;
    var value = [_]arkui.ArkUI_NumberValue{.{ .i32 = v }};
    var item = arkui.ArkUI_AttributeItem{ .value = &value, .size = 1, .string = null, .object = null };
    _ = api.setAttribute.?(node, attr(a), &item);
}

fn setU32(node: arkui.ArkUI_NodeHandle, a: c_int, v: u32) void {
    const api = nodeApi() orelse return;
    var value = [_]arkui.ArkUI_NumberValue{.{ .u32 = v }};
    var item = arkui.ArkUI_AttributeItem{ .value = &value, .size = 1, .string = null, .object = null };
    _ = api.setAttribute.?(node, attr(a), &item);
}

fn setEdges(node: arkui.ArkUI_NodeHandle, a: c_int, top: f32, right: f32, bottom: f32, left: f32) void {
    const api = nodeApi() orelse return;
    var value = [_]arkui.ArkUI_NumberValue{ .{ .f32 = top }, .{ .f32 = right }, .{ .f32 = bottom }, .{ .f32 = left } };
    var item = arkui.ArkUI_AttributeItem{ .value = &value, .size = 4, .string = null, .object = null };
    _ = api.setAttribute.?(node, attr(a), &item);
}

fn resetAttr(node: arkui.ArkUI_NodeHandle, a: c_int) void {
    const api = nodeApi() orelse return;
    _ = api.resetAttribute.?(node, attr(a));
}

fn setStr(node: arkui.ArkUI_NodeHandle, a: c_int, s: [*:0]const u8) void {
    const api = nodeApi() orelse return;
    var item = arkui.ArkUI_AttributeItem{ .value = null, .size = 0, .string = s, .object = null };
    _ = api.setAttribute.?(node, attr(a), &item);
}

fn newNode(t: c_int) arkui.ArkUI_NodeHandle {
    const api = nodeApi() orelse return null;
    return api.createNode.?(nodeType(t));
}

fn addChild(parent: arkui.ArkUI_NodeHandle, child: arkui.ArkUI_NodeHandle) void {
    const api = nodeApi() orelse return;
    _ = api.addChild.?(parent, child);
}

fn newText(text: [*:0]const u8, font_size: f32, weight: c_int, color: u32) arkui.ArkUI_NodeHandle {
    const node = newNode(arkui.ARKUI_NODE_TEXT);
    if (node == null) return null;
    setStr(node, arkui.NODE_TEXT_CONTENT, text);
    setF32(node, arkui.NODE_FONT_SIZE, font_size);
    setI32(node, arkui.NODE_FONT_WEIGHT, @intCast(weight));
    setU32(node, arkui.NODE_FONT_COLOR, color);
    return node;
}

pub const Menu = struct {
    id: u64 = 0,
    material: arkui.ArkUI_ImmersiveMaterialHandle = null,
    root: arkui.ArkUI_NodeHandle = null,
    items: []Item = &.{},
    layout: Layout = .{},
    style: i32 = c.NATIVE_MENU_STYLE_REGULAR,
    material_color: u32 = 0,
    has_material_color: bool = false,
    apply_shadow: bool = true,
    interactive: bool = false,
    light_effect: i32 = c.NATIVE_MENU_LIGHT_EFFECT_DEFAULT,
    light_effect_color: u32 = 0xFFFFFFFF,
    selected_index: i32 = -1,
    hover_index: i32 = -1,
    user_data: ?*anyopaque = null,
    item_click: ?*const fn (?*anyopaque, i32) callconv(.c) void = null,
    will_dismiss: ?*const fn (?*anyopaque, i32) callconv(.c) void = null,
    did_disappear: ?*const fn (?*anyopaque) callconv(.c) void = null,
    child: ?*Menu = null,
    parent: ?*Menu = null,
    owns_items: bool = true,
    computed_width: f32 = 190.0,
    shown_x: f32 = 0.0,
    shown_y: f32 = 0.0,
    shown_width: f32 = 190.0,
    machine: state.Machine = .{},
    ctx_id: u64 = 0,
    // readOptions 阶段暂存调用方给的 items，Create 里拷贝之后再清空
    raw_items: [*c]const ItemDesc = null,
    raw_item_count: i32 = 0,
    // 正在 DidDisappear 收尾：这期间到达的 Destroy 由收尾流程执行
    finishing: bool = false,
};

fn estimateTextWidth(text: []const u8, font_size: f32) f32 {
    var width: f32 = 0.0;
    var view = std.unicode.Utf8View.init(text) catch {
        return @as(f32, @floatFromInt(text.len)) * font_size * 0.6;
    };
    var iterator = view.iterator();
    while (iterator.nextCodepoint()) |codepoint| {
        width += if (codepoint < 128) font_size * 0.6 else font_size;
    }
    return width;
}

// 对应 ArkUI Menu 的宽度规则：默认 2 栅格（min_width），内容更宽时撑开。
fn computeWidth(menu: *const Menu) f32 {
    const padding = menu.layout.padding;
    var content: f32 = menu.layout.min_width - 2.0 * padding;
    for (menu.items) |item| {
        if (item.kind != c.NATIVE_MENU_ITEM_NORMAL) continue;
        var row_width = MARK_WIDTH;
        row_width += estimateTextWidth(item.label, menu.layout.label_font_size);
        if (item.label_info.len > 0) {
            row_width += SPACER_MIN_WIDTH + estimateTextWidth(item.label_info, menu.layout.label_info_font_size);
        }
        if (item.submenu.len > 0) {
            row_width += estimateTextWidth("\xe2\x80\xba", menu.layout.label_info_font_size) + 8.0;
        }
        row_width += 2.0 * menu.layout.item_padding_h;
        if (row_width > content) content = row_width;
    }
    return content + 2.0 * padding;
}

fn menuHeight(menu: *const Menu) f32 {
    var height: f32 = 2.0 * menu.layout.padding;
    for (menu.items) |item| {
        height += switch (item.kind) {
            c.NATIVE_MENU_ITEM_SEPARATOR => SEPARATOR_HEIGHT + 2.0 * SEPARATOR_MARGIN,
            c.NATIVE_MENU_ITEM_GROUP_HEADER => GROUP_HEADER_HEIGHT,
            else => menu.layout.item_height,
        };
    }
    return height;
}

fn applyItemStyle(menu: *Menu, index: usize) void {
    const item = &menu.items[index];
    if (item.kind != c.NATIVE_MENU_ITEM_NORMAL) return;
    setU32(item.label_node, arkui.NODE_FONT_COLOR, if (item.enabled) COLOR_LABEL else COLOR_LABEL_DISABLED);
    setU32(item.info_node, arkui.NODE_FONT_COLOR, if (item.enabled) COLOR_INFO else COLOR_INFO_DISABLED);
    setStr(item.mark, arkui.NODE_TEXT_CONTENT, if (item.selected) "\xe2\x9c\x93" else "");
    setU32(item.mark, arkui.NODE_FONT_COLOR, if (item.enabled) COLOR_LABEL else COLOR_LABEL_DISABLED);
    if (item.row != null) {
        if (item.enabled) {
            setI32(item.row, arkui.NODE_HOVER_EFFECT, @intCast(arkui.ARKUI_HOVER_EFFECT_AUTO));
        } else {
            resetAttr(item.row, arkui.NODE_HOVER_EFFECT);
        }
    }
}

fn applyHover(menu: *Menu, index: i32) void {
    if (menu.hover_index >= 0 and @as(usize, @intCast(menu.hover_index)) < menu.items.len) {
        const previous = &menu.items[@intCast(menu.hover_index)];
        if (previous.row != null) resetAttr(previous.row, arkui.NODE_BACKGROUND_COLOR);
    }
    menu.hover_index = index;
    if (index >= 0 and @as(usize, @intCast(index)) < menu.items.len) {
        const current = &menu.items[@intCast(index)];
        if (current.row != null and current.enabled) {
            setU32(current.row, arkui.NODE_BACKGROUND_COLOR, COLOR_HOVER);
        }
    }
}

fn buildNormalRow(menu: *Menu, item: *Item, width: f32) arkui.ArkUI_NodeHandle {
    const row = newNode(arkui.ARKUI_NODE_ROW);
    item.row = row;
    setF32(row, arkui.NODE_HEIGHT, menu.layout.item_height);
    if (width > 0.0) setF32(row, arkui.NODE_WIDTH, width);
    setEdges(row, arkui.NODE_PADDING, 0.0, menu.layout.item_padding_h, 0.0, menu.layout.item_padding_h);
    setF32(row, arkui.NODE_BORDER_RADIUS, 8.0);
    setI32(row, arkui.NODE_ROW_JUSTIFY_CONTENT, @intCast(arkui.ARKUI_FLEX_ALIGNMENT_START));
    setI32(row, arkui.NODE_ROW_ALIGN_ITEMS, @intCast(arkui.ARKUI_VERTICAL_ALIGNMENT_CENTER));

    const mark = newText("", menu.layout.label_font_size, arkui.ARKUI_FONT_WEIGHT_W500, COLOR_LABEL);
    item.mark = mark;
    setF32(mark, arkui.NODE_WIDTH, MARK_WIDTH);
    addChild(row, mark);

    const label = newText(item.label, menu.layout.label_font_size, arkui.ARKUI_FONT_WEIGHT_W500, COLOR_LABEL);
    item.label_node = label;
    addChild(row, label);

    const spacer = newNode(arkui.ARKUI_NODE_COLUMN);
    setI32(spacer, arkui.NODE_LAYOUT_WEIGHT, 1);
    var constraint = [_]arkui.ArkUI_NumberValue{ .{ .f32 = SPACER_MIN_WIDTH }, .{ .f32 = 0.0 }, .{ .f32 = 0.0 }, .{ .f32 = 0.0 } };
    var constraint_item = arkui.ArkUI_AttributeItem{ .value = &constraint, .size = 1, .string = null, .object = null };
    if (nodeApi()) |api| _ = api.setAttribute.?(spacer, attr(arkui.NODE_CONSTRAINT_SIZE), &constraint_item);
    addChild(row, spacer);

    const info = newText(item.label_info, menu.layout.label_info_font_size, arkui.ARKUI_FONT_WEIGHT_W400, COLOR_INFO);
    item.info_node = info;
    addChild(row, info);

    if (item.submenu.len > 0) {
        const arrow = newText("\xe2\x80\xba", menu.layout.label_info_font_size, arkui.ARKUI_FONT_WEIGHT_W400, COLOR_INFO);
        setEdges(arrow, arkui.NODE_MARGIN, 0.0, 0.0, 0.0, 8.0);
        addChild(row, arrow);
    }

    setU32(row, arkui.NODE_ACCESSIBILITY_ROLE, @intCast(arkui.ARKUI_NODE_BUTTON));
    setStr(row, arkui.NODE_ACCESSIBILITY_TEXT, item.label);
    setStr(row, arkui.NODE_ACCESSIBILITY_DESCRIPTION, item.label_info);
    setU32(row, arkui.NODE_ACCESSIBILITY_ACTIONS, @intCast(arkui.ARKUI_ACCESSIBILITY_ACTION_CLICK));
    return row;
}

fn buildSeparator(menu: *Menu, width: f32) arkui.ArkUI_NodeHandle {
    const line = newNode(arkui.ARKUI_NODE_COLUMN);
    setF32(line, arkui.NODE_HEIGHT, SEPARATOR_HEIGHT);
    if (width > 0.0) setF32(line, arkui.NODE_WIDTH, width - 2.0 * menu.layout.item_padding_h);
    setEdges(line, arkui.NODE_MARGIN, SEPARATOR_MARGIN, 0.0, SEPARATOR_MARGIN, 0.0);
    setU32(line, arkui.NODE_BACKGROUND_COLOR, COLOR_SEPARATOR);
    return line;
}

fn buildGroupHeader(menu: *Menu, item: *Item) arkui.ArkUI_NodeHandle {
    const text = newText(item.label, menu.layout.label_info_font_size, arkui.ARKUI_FONT_WEIGHT_W500, COLOR_GROUP_HEADER);
    setF32(text, arkui.NODE_HEIGHT, GROUP_HEADER_HEIGHT);
    setEdges(text, arkui.NODE_PADDING, 0.0, menu.layout.item_padding_h, 0.0, menu.layout.item_padding_h);
    return text;
}

fn buildTree(menu: *Menu) bool {
    const api = nodeApi() orelse return false;
    menu.computed_width = computeWidth(menu);
    menu.root = newNode(arkui.ARKUI_NODE_COLUMN);
    if (menu.root == null) return false;
    setF32(menu.root, arkui.NODE_WIDTH, menu.computed_width);
    setEdges(menu.root, arkui.NODE_PADDING, menu.layout.padding, menu.layout.padding, menu.layout.padding, menu.layout.padding);
    setF32(menu.root, arkui.NODE_BORDER_RADIUS, menu.layout.corner_radius);
    setI32(menu.root, arkui.NODE_CLIP, 1);
    setI32(menu.root, arkui.NODE_COLUMN_ALIGN_ITEMS, @intCast(arkui.ARKUI_HORIZONTAL_ALIGNMENT_CENTER));
    setI32(menu.root, arkui.NODE_FOCUSABLE, 1);
    setI32(menu.root, arkui.NODE_DEFAULT_FOCUS, 1);
    setI32(menu.root, arkui.NODE_ACCESSIBILITY_GROUP, 1);

    const row_width = menu.computed_width - 2.0 * menu.layout.padding;
    const user_data = idToOpaque(menu.id);

    var offset: f32 = 0.0;
    for (menu.items, 0..) |*item, index| {
        item.offset_y = offset;
        switch (item.kind) {
            c.NATIVE_MENU_ITEM_SEPARATOR => {
                addChild(menu.root, buildSeparator(menu, row_width));
                offset += SEPARATOR_HEIGHT + 2.0 * SEPARATOR_MARGIN;
            },
            c.NATIVE_MENU_ITEM_GROUP_HEADER => {
                addChild(menu.root, buildGroupHeader(menu, item));
                offset += GROUP_HEADER_HEIGHT;
            },
            else => {
                const row = buildNormalRow(menu, item, row_width);
                addChild(menu.root, row);
                offset += menu.layout.item_height;
                applyItemStyle(menu, index);
                // 所有 normal 行都注册事件，enabled 与否在 handler 里过滤，
                // 这样 SetItemEnabled 之后不需要重新注册。
                _ = api.registerNodeEvent.?(row, eventType(arkui.NODE_ON_CLICK), @intCast(index), user_data);
                _ = api.registerNodeEvent.?(row, eventType(arkui.NODE_ON_HOVER), @intCast(index), user_data);
                if (api.addNodeEventReceiver.?(row, onNodeEvent) != 0) return false;
            },
        }
    }
    _ = api.registerNodeEvent.?(menu.root, eventType(arkui.NODE_ON_KEY_EVENT), -1, user_data);
    // 没有输入连接时普通按键事件可能到不了，补一条 IME 前置事件
    _ = api.registerNodeEvent.?(menu.root, eventType(arkui.NODE_ON_KEY_PRE_IME), -1, user_data);
    // 组件级接收器：不占用进程唯一的 registerNodeEventReceiver
    if (api.addNodeEventReceiver.?(menu.root, onNodeEvent) != 0) return false;
    return true;
}

fn destroyTree(menu: *Menu) void {
    const api = nodeApi() orelse return;
    if (menu.root != null) {
        _ = api.removeNodeEventReceiver.?(menu.root, onNodeEvent);
        api.disposeNode.?(menu.root);
        menu.root = null;
    }
    for (menu.items) |*item| {
        item.row = null;
        item.mark = null;
        item.label_node = null;
        item.info_node = null;
    }
}

fn cstrSlice(p: [*c]const u8) []const u8 {
    if (p == null) return "";
    return std.mem.span(@as([*:0]const u8, @ptrCast(p)));
}

fn dupZ(s: []const u8) ?[:0]u8 {
    const out = allocator.allocSentinel(u8, s.len, 0) catch return null;
    @memcpy(out, s);
    return out;
}

// 只释放条目的内容：字符串与子菜单的条目块（子菜单块由 freeItems 自己释放数组本体）
fn freeItemContents(item: *Item) void {
    allocator.free(item.label);
    allocator.free(item.label_info);
    if (item.submenu.len > 0) freeItems(item.submenu);
}

fn freeItems(items: []Item) void {
    for (items) |*item| freeItemContents(item);
    if (items.len > 0) allocator.free(items);
}

fn copyItems(desc_items: [*c]const ItemDesc, count: i32) ?[]Item {
    if (count <= 0 or desc_items == null) return null;
    const total: usize = @intCast(count);
    const items = allocator.alloc(Item, total) catch return null;
    var filled: usize = 0;
    while (filled < total) : (filled += 1) {
        const source = desc_items[filled];
        const label = dupZ(cstrSlice(source.label)) orelse break;
        const info = dupZ(cstrSlice(source.label_info)) orelse {
            allocator.free(label);
            break;
        };
        var submenu: []Item = &.{};
        if (source.submenu_count > 0 and source.submenu_items != null) {
            submenu = copyItems(source.submenu_items, source.submenu_count) orelse {
                allocator.free(label);
                allocator.free(info);
                break;
            };
        }
        items[filled] = .{
            .label = label,
            .label_info = info,
            .kind = source.kind,
            .enabled = source.enabled != 0,
            .selected = source.selected != 0,
            .submenu = submenu,
        };
    }
    if (filled < total) {
        // 只清理已经填好的条目，数组本体由这里释放
        for (items[0..filled]) |*item| freeItemContents(item);
        allocator.free(items);
        return null;
    }
    return items;
}

// 读取调用方给的结构；超出 struct_size 的字段用默认值，不越界读取。
fn readOptions(options: *const Options) ?Menu {
    const raw: [*]const u8 = @ptrCast(options);
    if (!state.fieldPresent(options.struct_size, @sizeOf(u32))) return null;
    const base = Reader{ .base = raw, .limit = @as(usize, options.struct_size) };

    var menu = Menu{};

    if (base.sub(@offsetOf(Options, "material"), base.get(u32, @offsetOf(Options, "material")) orelse 0)) |material| {
        if (material.get(i32, @offsetOf(MaterialDesc, "style"))) |value| {
            if (value < 0 or value > 4) return null;
            menu.style = value;
        }
        if (material.get(u32, @offsetOf(MaterialDesc, "material_color"))) |value| menu.material_color = value;
        if (material.get(u8, @offsetOf(MaterialDesc, "has_material_color"))) |value| menu.has_material_color = value != 0;
        if (material.get(u8, @offsetOf(MaterialDesc, "apply_shadow"))) |value| menu.apply_shadow = value != 0;
        if (material.get(u8, @offsetOf(MaterialDesc, "interactive"))) |value| menu.interactive = value != 0;
        if (material.get(i32, @offsetOf(MaterialDesc, "light_effect"))) |value| menu.light_effect = value;
        if (material.get(u32, @offsetOf(MaterialDesc, "light_effect_color"))) |value| menu.light_effect_color = value;
    }

    const desc_offset = @offsetOf(Options, "desc");
    const desc_size = base.get(u32, desc_offset) orelse return null;
    const desc = base.sub(desc_offset, desc_size) orelse return null;
    const items = desc.get([*c]const ItemDesc, @offsetOf(MenuDesc, "items")) orelse return null;
    const item_count = desc.get(i32, @offsetOf(MenuDesc, "item_count")) orelse return null;
    if (items == null or item_count <= 0) return null;
    menu.raw_items = items;
    menu.raw_item_count = item_count;
    if (desc.get(f32, @offsetOf(MenuDesc, "corner_radius"))) |value| {
        if (value > 0.0) menu.layout.corner_radius = value;
    }
    if (desc.get(f32, @offsetOf(MenuDesc, "min_width"))) |value| {
        if (value > 0.0) menu.layout.min_width = value;
    }
    if (desc.get(f32, @offsetOf(MenuDesc, "padding"))) |value| {
        if (value > 0.0) menu.layout.padding = value;
    }
    if (desc.get(f32, @offsetOf(MenuDesc, "item_height"))) |value| {
        if (value > 0.0) menu.layout.item_height = value;
    }
    if (desc.get(f32, @offsetOf(MenuDesc, "item_padding_horizontal"))) |value| {
        if (value > 0.0) menu.layout.item_padding_h = value;
    }
    if (desc.get(f32, @offsetOf(MenuDesc, "label_font_size"))) |value| {
        if (value > 0.0) menu.layout.label_font_size = value;
    }
    if (desc.get(f32, @offsetOf(MenuDesc, "label_info_font_size"))) |value| {
        if (value > 0.0) menu.layout.label_info_font_size = value;
    }
    if (desc.get(u8, @offsetOf(MenuDesc, "auto_cancel"))) |value| menu.layout.auto_cancel = value != 0;

    const callbacks_offset = @offsetOf(Options, "callbacks");
    if (base.get(u32, callbacks_offset)) |callbacks_size| {
        if (base.sub(callbacks_offset, callbacks_size)) |callbacks| {
            if (callbacks.get(@TypeOf(menu.item_click), @offsetOf(Callbacks, "item_click"))) |value| menu.item_click = value;
            if (callbacks.get(@TypeOf(menu.will_dismiss), @offsetOf(Callbacks, "will_dismiss"))) |value| menu.will_dismiss = value;
            if (callbacks.get(@TypeOf(menu.did_disappear), @offsetOf(Callbacks, "did_disappear"))) |value| menu.did_disappear = value;
        }
    }
    if (base.get(?*anyopaque, @offsetOf(Options, "user_data"))) |value| menu.user_data = value;
    return menu;
}

// 读取 NativeMenuShowOptions，anchor 与可用区域单位是 vp。
fn readShowOptions(show: *const ShowDesc) ?state.ShowRequest {
    if (!state.fieldPresent(show.struct_size, @offsetOf(ShowDesc, "anchor_x") + @sizeOf(f32))) return null;
    const reader = Reader{ .base = @ptrCast(show), .limit = @as(usize, show.struct_size) };
    var request = state.ShowRequest{};
    if (reader.get(f32, @offsetOf(ShowDesc, "anchor_x"))) |value| request.anchor.x = value;
    if (reader.get(f32, @offsetOf(ShowDesc, "anchor_y"))) |value| request.anchor.y = value;
    if (reader.get(f32, @offsetOf(ShowDesc, "anchor_width"))) |value| request.anchor.width = value;
    if (reader.get(f32, @offsetOf(ShowDesc, "anchor_height"))) |value| request.anchor.height = value;
    if (reader.get(f32, @offsetOf(ShowDesc, "available_width"))) |value| request.anchor.available_width = value;
    if (reader.get(f32, @offsetOf(ShowDesc, "available_height"))) |value| request.anchor.available_height = value;
    if (reader.get(i32, @offsetOf(ShowDesc, "placement"))) |value| {
        if (value < state.placement.auto or value > state.placement.left_of) return null;
        request.anchor.placement = value;
    }
    if (reader.get(u8, @offsetOf(ShowDesc, "show_in_subwindow"))) |value| request.subwindow = value != 0;
    return request;
}

fn createMaterial(menu: *Menu) bool {
    menu.material = arkui.OH_ArkUI_NativeModule_ImmersiveMaterial_Create(@intCast(menu.style));
    if (menu.material == null) return false;
    _ = arkui.OH_ArkUI_NativeModule_ImmersiveMaterial_SetApplyShadow(menu.material, menu.apply_shadow);
    _ = arkui.OH_ArkUI_NativeModule_ImmersiveMaterial_SetInteractive(menu.material, menu.interactive);
    if (menu.has_material_color) {
        _ = arkui.OH_ArkUI_NativeModule_ImmersiveMaterial_SetMaterialColor(menu.material, menu.material_color);
    }
    if (menu.light_effect == c.NATIVE_MENU_LIGHT_EFFECT_ENABLED) {
        const options = arkui.OH_ArkUI_NativeModule_LightEffectOptions_Create();
        _ = arkui.OH_ArkUI_NativeModule_LightEffectOptions_SetColor(options, menu.light_effect_color);
        _ = arkui.OH_ArkUI_NativeModule_ImmersiveMaterial_SetLightEffect(menu.material, options);
        arkui.OH_ArkUI_NativeModule_LightEffectOptions_Destroy(options);
    } else if (menu.light_effect == c.NATIVE_MENU_LIGHT_EFFECT_DISABLED) {
        _ = arkui.OH_ArkUI_NativeModule_ImmersiveMaterial_SetLightEffect(menu.material, null);
    }
    return true;
}

// 统一的菜单构造入口：分配、注册存活表、建材质、建节点树。
// 任何一步失败都释放已取得的资源并返回 null，调用方拿不到半成品。
fn spawnMenu(init: Menu) ?*Menu {
    const menu = allocator.create(Menu) catch return null;
    menu.* = init;
    menu.id = nextId();
    if (!registerLive(menu)) {
        allocator.destroy(menu);
        return null;
    }
    if (!createMaterial(menu)) {
        unregisterLive(menu);
        allocator.destroy(menu);
        return null;
    }
    if (!buildTree(menu)) {
        unregisterLive(menu);
        destroyTree(menu);
        arkui.OH_ArkUI_NativeModule_ImmersiveMaterial_Destroy(menu.material);
        allocator.destroy(menu);
        return null;
    }
    return menu;
}

fn releaseMenu(menu: *Menu) void {
    // 只释放一次：存活表里找不到说明已经释放
    if (findLive(menu.id) != menu) return;
    unregisterLive(menu);
    if (menu.child) |child| {
        menu.child = null;
        child.parent = null;
        releaseMenu(child);
    }
    if (menu.ctx_id != 0) {
        const ctx_id = menu.ctx_id;
        menu.ctx_id = 0;
        dropCtx(ctx_id);
    }
    destroyTree(menu);
    if (menu.material != null) {
        arkui.OH_ArkUI_NativeModule_ImmersiveMaterial_Destroy(menu.material);
        menu.material = null;
    }
    if (menu.owns_items) freeItems(menu.items);
    if (menu.parent) |parent| {
        if (parent.child == menu) parent.child = null;
    }
    allocator.destroy(menu);
}

fn fireWillDismiss(menu: *Menu, ctx_id: u64, reason: i32) void {
    // Destroy 之后不再回调调用方：调用方的 user_data 可以在 Destroy 返回后立即释放
    if (menu.machine.destroy_requested) return;
    const ctx = findCtx(ctx_id) orelse return;
    if (ctx.will_dismiss_fired) return;
    ctx.will_dismiss_fired = true;
    if (menu.will_dismiss) |callback| callback(menu.user_data, reason);
}

// 子菜单由库持有，随父菜单一起销毁；子菜单没有 will_dismiss，reason 不对外。
fn closeChild(menu: *Menu) void {
    const child = menu.child orelse return;
    menu.child = null;
    child.parent = null;
    switch (child.machine.requestDestroy()) {
        .release_now => releaseMenu(child),
        .close_then_release => _ = issueClose(child, state.dismiss.destroy),
        // 已经发起过关闭，由它的 DidDisappear 收尾释放
        .already_closing => {},
    }
}

// 发起关闭：只做状态之外的副作用（回调、子菜单、CloseDialog），状态迁移由调用方先完成。
// 同一次关闭只发一次 CloseDialog。
fn issueClose(menu: *Menu, reason: i32) i32 {
    const ctx_id = menu.ctx_id;
    if (findCtx(ctx_id) == null) return Status.ok;
    fireWillDismiss(menu, ctx_id, reason);
    closeChild(menu);
    // 回调里可能已经销毁或重新打开了菜单，ctx 表也可能被扩容搬走
    const ctx = findCtx(ctx_id) orelse return Status.ok;
    if (menu.ctx_id != ctx_id) return Status.ok;
    // dialog 还没出场：关闭会打断系统的出场流程，等 DidAppear 再关
    if (ctx.dialog_id < 0 or !ctx.appeared) return Status.ok;
    if (!menu.machine.markCloseIssued()) return Status.ok;
    return state.mapArkUICode(arkui.OH_ArkUI_CustomDialog_CloseDialog(ctx.dialog_id));
}

// 关闭完成后的续开：取排队的那次请求重新打开。
fn resumePending(menu: *Menu) void {
    const next = menu.machine.takePending() orelse return;
    _ = openDialog(menu, next);
}

// 没有 dialog 需要关闭时的统一收尾，打开失败也走这里。
fn settle(menu: *Menu) void {
    menu.machine.onClosed();
    if (menu.machine.destroy_requested) {
        releaseMenu(menu);
        return;
    }
    resumePending(menu);
}

// 出场完成前收到的关闭请求在这里补发，同一次关闭只发一次。
fn closeDialogOnce(menu: *Menu, dialog_id: i32) void {
    if (!menu.machine.markCloseIssued()) return;
    _ = arkui.OH_ArkUI_CustomDialog_CloseDialog(dialog_id);
}

fn requestClose(menu: *Menu, reason: i32) i32 {
    if (!menu.machine.requestClose()) return Status.ok;
    return issueClose(menu, reason);
}

// 关闭完成后的收尾：只在系统的 DidDisappear 里执行一次。
fn finishClose(menu: *Menu, ctx_id: u64) void {
    const ctx = findCtx(ctx_id) orelse return;
    if (ctx.finished) return;
    ctx.finished = true;
    menu.finishing = true;
    menu.ctx_id = 0;
    menu.machine.onClosed();
    if (ctx.options) |options| {
        arkui.OH_ArkUI_CustomDialog_DisposeOptions(options);
        ctx.options = null;
    }
    // Destroy 之后的收尾不再触碰调用方的 user_data
    if (!menu.machine.destroy_requested) {
        if (menu.did_disappear) |callback| callback(menu.user_data);
    }
    // 回调里可能又请求了销毁
    const destroying = menu.machine.destroy_requested;
    menu.finishing = false;
    dropCtx(ctx_id);
    if (destroying) {
        // 节点树留到下一帧释放：关闭回调触发时 dialog 的收尾还没走完
        scheduleRelease(menu);
        return;
    }
    resumePending(menu);
}

// 焦点：dialog 内容节点进入渲染树之前 FocusRequest 会失败，按帧重试有限次。
const FocusJob = struct {
    menu_id: u64 = 0,
    ctx_id: u64 = 0,
    generation: u64 = 0,
    remaining: u8 = 0,
};

// 释放任务：关闭回调到达时节点树可能还被 dialog 的收尾与渲染管线引用，
// 把节点树的释放推迟到下一帧，等系统彻底收完 dialog。
const ReleaseJob = struct { menu_id: u64 = 0 };

fn onReleaseFrame(nano_timestamp: u64, frame_count: u32, user_data: ?*anyopaque) callconv(.c) void {
    _ = nano_timestamp;
    _ = frame_count;
    const raw = user_data orelse return;
    const job: *ReleaseJob = @ptrCast(@alignCast(raw));
    defer allocator.destroy(job);
    const menu = findLive(job.menu_id) orelse return;
    if (!menu.machine.destroy_requested) return;
    if (menu.machine.phase != .hidden) return;
    if (menu.finishing) return;
    releaseMenu(menu);
}

fn scheduleRelease(menu: *Menu) void {
    const node = menu.root orelse {
        releaseMenu(menu);
        return;
    };
    const ui_context = arkui.OH_ArkUI_GetContextByNode(node) orelse {
        releaseMenu(menu);
        return;
    };
    const job = allocator.create(ReleaseJob) catch {
        releaseMenu(menu);
        return;
    };
    job.* = .{ .menu_id = menu.id };
    if (arkui.OH_ArkUI_PostFrameCallback(ui_context, job, onReleaseFrame) != 0) {
        allocator.destroy(job);
        releaseMenu(menu);
    }
}

fn focusMenu(menu: *Menu) bool {
    if (menu.root == null) return false;
    return arkui.OH_ArkUI_FocusRequest(menu.root) == 0;
}

fn onFocusFrame(nano_timestamp: u64, frame_count: u32, user_data: ?*anyopaque) callconv(.c) void {
    _ = nano_timestamp;
    _ = frame_count;
    const raw = user_data orelse return;
    const job: *FocusJob = @ptrCast(@alignCast(raw));
    defer allocator.destroy(job);
    const menu = findLive(job.menu_id) orelse return;
    if (menu.ctx_id != job.ctx_id) return;
    if (menu.machine.generation != job.generation) return;
    if (focusMenu(menu)) return;
    if (job.remaining == 0) return;
    const remaining = job.remaining - 1;
    scheduleFocusRetry(menu, job.ctx_id, job.generation, remaining);
}

fn scheduleFocusRetry(menu: *Menu, ctx_id: u64, generation: u64, remaining: u8) void {
    const node = menu.root orelse return;
    const ui_context = arkui.OH_ArkUI_GetContextByNode(node) orelse return;
    const job = allocator.create(FocusJob) catch return;
    job.* = .{ .menu_id = menu.id, .ctx_id = ctx_id, .generation = generation, .remaining = remaining };
    if (arkui.OH_ArkUI_PostFrameCallback(ui_context, job, onFocusFrame) != 0) allocator.destroy(job);
}

fn requestFocusWithRetry(menu: *Menu) void {
    if (menu.ctx_id == 0) return;
    if (focusMenu(menu)) return;
    scheduleFocusRetry(menu, menu.ctx_id, menu.machine.generation, FOCUS_RETRY_LIMIT);
}

fn openDialog(menu: *Menu, request: state.ShowRequest) i32 {
    const position = state.computePosition(menu.computed_width, menuHeight(menu), request.anchor);
    const dialog_options = arkui.OH_ArkUI_CustomDialog_CreateOptions(menu.root) orelse {
        settle(menu);
        return Status.system;
    };
    const ctx_id = registerCtx(.{
        .menu_id = menu.id,
        .options = dialog_options,
    }) orelse {
        arkui.OH_ArkUI_CustomDialog_DisposeOptions(dialog_options);
        settle(menu);
        return Status.system;
    };
    menu.ctx_id = ctx_id;
    menu.shown_x = position.x;
    menu.shown_y = position.y;
    menu.shown_width = menu.computed_width;

    // options 必须活到关闭动画结束，由 ShowContext 持有，DidDisappear 时释放。
    _ = arkui.OH_ArkUI_NativeModule_CustomDialog_SetSystemMaterialInOptions(dialog_options, menu.material);
    _ = arkui.OH_ArkUI_CustomDialog_SetWidth(dialog_options, menu.computed_width, @intCast(arkui.ARKUI_LENGTH_METRIC_UNIT_VP));
    _ = arkui.OH_ArkUI_CustomDialog_SetCornerRadius(dialog_options, menu.layout.corner_radius, menu.layout.corner_radius, menu.layout.corner_radius, menu.layout.corner_radius);
    _ = arkui.OH_ArkUI_CustomDialog_SetAlignment(dialog_options, @intCast(arkui.ARKUI_ALIGNMENT_TOP_START), position.x, position.y);
    _ = arkui.OH_ArkUI_CustomDialog_SetAutoCancel(dialog_options, menu.layout.auto_cancel);
    _ = arkui.OH_ArkUI_CustomDialog_SetMask(dialog_options, 0x00000000, null);
    _ = arkui.OH_ArkUI_CustomDialog_SetSubwindowMode(dialog_options, request.subwindow);
    const user_data = idToOpaque(ctx_id);
    _ = arkui.OH_ArkUI_CustomDialog_RegisterOnWillAppearCallback(dialog_options, user_data, onDialogWillAppear);
    _ = arkui.OH_ArkUI_CustomDialog_RegisterOnDidAppearCallback(dialog_options, user_data, onDialogDidAppear);
    _ = arkui.OH_ArkUI_CustomDialog_RegisterOnWillDismissCallback(dialog_options, user_data, onDialogWillDismiss);
    _ = arkui.OH_ArkUI_CustomDialog_RegisterOnDidDisappearCallback(dialog_options, user_data, onDialogDidDisappear);

    arkui.OH_ArkUI_CustomDialog_OpenDialogWithCallback(dialog_options, user_data, onDialogOpened);
    return Status.ok;
}

fn onDialogOpened(error_code: i32, dialog_id: i32, user_data: ?*anyopaque) callconv(.c) void {
    const ctx_id = opaqueToId(user_data) orelse return;
    const ctx = findCtx(ctx_id) orelse return;
    const menu = findLive(ctx.menu_id) orelse {
        dropCtx(ctx_id);
        return;
    };
    if (menu.ctx_id != ctx_id) return;
    if (error_code != 0 or dialog_id < 0) {
        // 打开失败：按关闭完成后的同一段逻辑收尾，不停在 showing
        menu.ctx_id = 0;
        dropCtx(ctx_id);
        settle(menu);
        return;
    }
    ctx.dialog_id = dialog_id;
    if (menu.machine.phase == .closing) {
        closeDialogOnce(menu, dialog_id);
        return;
    }
    requestFocusWithRetry(menu);
}

fn onDialogWillAppear(user_data: ?*anyopaque) callconv(.c) void {
    const ctx_id = opaqueToId(user_data) orelse return;
    const ctx = findCtx(ctx_id) orelse return;
    const menu = findLive(ctx.menu_id) orelse return;
    if (menu.ctx_id != ctx_id) return;
    requestFocusWithRetry(menu);
}

fn onDialogDidAppear(user_data: ?*anyopaque) callconv(.c) void {
    const ctx_id = opaqueToId(user_data) orelse return;
    const ctx = findCtx(ctx_id) orelse return;
    ctx.appeared = true;
    const menu = findLive(ctx.menu_id) orelse return;
    if (menu.ctx_id != ctx_id) return;
    // 出场完成前收到的关闭请求在这里补发
    if (menu.machine.phase == .closing and ctx.dialog_id >= 0) closeDialogOnce(menu, ctx.dialog_id);
}

fn onDialogWillDismiss(event: ?*arkui.ArkUI_DialogDismissEvent) callconv(.c) void {
    const raw_event = event orelse return;
    const ctx_id = opaqueToId(arkui.OH_ArkUI_DialogDismissEvent_GetUserData(raw_event)) orelse return;
    const ctx = findCtx(ctx_id) orelse return;
    const menu = findLive(ctx.menu_id) orelse return;
    if (menu.ctx_id != ctx_id) return;
    // 系统发起的关闭（点击外部、返回键等）也要走同一条状态迁移
    _ = menu.machine.requestClose();
    fireWillDismiss(menu, ctx_id, state.dismiss.system);
    closeChild(menu);
}

fn onDialogDidDisappear(user_data: ?*anyopaque) callconv(.c) void {
    const ctx_id = opaqueToId(user_data) orelse return;
    const ctx = findCtx(ctx_id) orelse return;
    const menu = findLive(ctx.menu_id) orelse {
        dropCtx(ctx_id);
        return;
    };
    if (menu.ctx_id != ctx_id) {
        dropCtx(ctx_id);
        return;
    }
    finishClose(menu, ctx_id);
}

fn menuStillCurrent(menu: *Menu, generation: u64) bool {
    if (findLive(menu.id) != menu) return false;
    if (menu.machine.generation != generation) return false;
    if (menu.machine.destroy_requested) return false;
    return true;
}

fn activateItem(menu: *Menu, index: i32) void {
    // 关闭动画期间与 Destroy 之后到达的点击都不再激活条目
    if (!menu.machine.acceptsInput()) return;
    if (index < 0 or @as(usize, @intCast(index)) >= menu.items.len) return;
    const item = &menu.items[@intCast(index)];
    if (item.kind != c.NATIVE_MENU_ITEM_NORMAL or !item.enabled) return;
    if (item.submenu.len > 0) {
        openSubmenu(menu, @intCast(index));
        return;
    }
    const generation = menu.machine.generation;
    if (menu.item_click) |callback| callback(menu.user_data, index);
    // 回调里可能 Destroy 或重新 Show，只有状态没变才继续关闭
    if (!menuStillCurrent(menu, generation)) return;
    _ = requestClose(menu, state.dismiss.item_activated);
    // 子菜单里的条目被激活时，父菜单一起关闭
    if (menu.parent) |parent| {
        if (parent.machine.acceptsInput()) _ = requestClose(parent, state.dismiss.item_activated);
    }
}

fn handleKey(menu: *Menu, event: *arkui.ArkUI_NodeEvent) void {
    const input = arkui.OH_ArkUI_NodeEvent_GetInputEvent(event) orelse return;
    // 只处理按下，避免 DOWN/UP 双触发
    if (arkui.OH_ArkUI_KeyEvent_GetType(input) != arkui.ARKUI_KEY_EVENT_DOWN) return;
    const key_code = arkui.OH_ArkUI_KeyEvent_GetKeyCode(input);
    if (key_code == KEY_ESCAPE) {
        arkui.OH_ArkUI_KeyEvent_SetConsumed(input, true);
        _ = requestClose(menu, state.dismiss.escape);
        return;
    }
    if (key_code == KEY_ENTER or key_code == KEY_NUMPAD_ENTER) {
        if (menu.hover_index < 0) return;
        arkui.OH_ArkUI_KeyEvent_SetConsumed(input, true);
        activateItem(menu, menu.hover_index);
        return;
    }
    if (key_code == KEY_DPAD_UP or key_code == KEY_DPAD_DOWN) {
        arkui.OH_ArkUI_KeyEvent_SetConsumed(input, true);
        const step: i32 = if (key_code == KEY_DPAD_UP) -1 else 1;
        const count: i32 = @intCast(menu.items.len);
        var next = menu.hover_index + step;
        if (menu.hover_index < 0) next = if (step > 0) 0 else count - 1;
        while (next >= 0 and next < count) : (next += step) {
            const candidate = &menu.items[@intCast(next)];
            if (candidate.kind == c.NATIVE_MENU_ITEM_NORMAL and candidate.enabled) break;
        }
        if (next >= 0 and next < count) applyHover(menu, next);
    }
}

fn onNodeEvent(event: ?*arkui.ArkUI_NodeEvent) callconv(.c) void {
    const node_event = event orelse return;
    const raw = arkui.OH_ArkUI_NodeEvent_GetUserData(node_event) orelse return;
    const menu_id = opaqueToId(raw) orelse return;
    const menu = findLive(menu_id) orelse return;
    // 关闭动画期间节点还在，Destroy 之后的节点事件一律丢弃
    if (!menu.machine.acceptsInput()) return;
    const kind = arkui.OH_ArkUI_NodeEvent_GetEventType(node_event);
    const index = arkui.OH_ArkUI_NodeEvent_GetTargetId(node_event);
    if (kind == eventType(arkui.NODE_ON_CLICK)) {
        activateItem(menu, index);
        return;
    }
    if (kind == eventType(arkui.NODE_ON_HOVER)) {
        const component_event = arkui.OH_ArkUI_NodeEvent_GetNodeComponentEvent(node_event) orelse return;
        const hovered = component_event[0].data[0].i32 == 1;
        applyHover(menu, if (hovered) index else -1);
        return;
    }
    if (kind == eventType(arkui.NODE_ON_KEY_EVENT) or kind == eventType(arkui.NODE_ON_KEY_PRE_IME)) {
        handleKey(menu, node_event);
    }
}

fn openSubmenu(menu: *Menu, index: usize) void {
    // 关闭动画期间与 Destroy 之后不再打开子菜单
    if (!menu.machine.acceptsInput()) return;
    const item = &menu.items[index];
    if (item.submenu.len == 0) return;
    closeChild(menu);
    // 子菜单不继承 will_dismiss 与 did_disappear：它的关闭不触发父菜单的回调
    const child = spawnMenu(.{
        .layout = menu.layout,
        .style = menu.style,
        .material_color = menu.material_color,
        .has_material_color = menu.has_material_color,
        .apply_shadow = menu.apply_shadow,
        .interactive = menu.interactive,
        .light_effect = menu.light_effect,
        .light_effect_color = menu.light_effect_color,
        .user_data = menu.user_data,
        .item_click = menu.item_click,
        .will_dismiss = null,
        .did_disappear = null,
        .items = item.submenu,
        .parent = menu,
        .owns_items = false,
    }) orelse return;
    menu.child = child;
    const title_bottom = menu.shown_y + menu.layout.padding + item.offset_y;
    const request = state.ShowRequest{
        .anchor = .{
            .x = menu.shown_x + menu.shown_width,
            .y = title_bottom,
            .width = 0.0,
            .height = 0.0,
            .available_width = 0.0,
            .available_height = 0.0,
            .placement = state.placement.right_of,
        },
        .subwindow = false,
    };
    const rc = showMenu(child, request);
    if (rc != Status.ok) {
        // 打开失败时撤销子菜单，避免父菜单挂着一棵没显示的子树
        menu.child = null;
        child.parent = null;
        releaseMenu(child);
    }
}

fn showMenu(menu: *Menu, request: state.ShowRequest) i32 {
    if (menu.machine.destroy_requested) return Status.invalid;
    switch (menu.machine.requestShow(request)) {
        .open_now => return openDialog(menu, request),
        .close_then_queue => return requestClose(menu, state.dismiss.show_superseded),
        .queue_only => return Status.ok,
    }
}

fn withMenu(menu: ?*Menu) ?*Menu {
    const target = menu orelse return null;
    if (findLive(target.id) != target) return null;
    if (target.machine.destroy_requested) return null;
    return target;
}

export fn NativeMenu_GetApiVersion() u32 {
    return c.NATIVE_MENU_ABI_VERSION;
}

export fn NativeMenu_QueryDevice(out_supported: ?*u8, out_level: ?*i32) i32 {
    if (out_supported) |pointer| pointer.* = if (arkui.OH_ArkUI_NativeModule_GetSystemMaterialSupported()) 1 else 0;
    if (out_level) |pointer| pointer.* = @intCast(arkui.OH_ArkUI_NativeModule_GetGlobalMaterialLevel());
    return Status.ok;
}

export fn NativeMenu_Create(options: ?*const Options, out_menu: ?*?*Menu) i32 {
    const out = out_menu orelse return Status.invalid;
    out.* = null;
    const opts = options orelse return Status.invalid;
    var parsed = readOptions(opts) orelse return Status.invalid;
    const items = copyItems(parsed.raw_items, parsed.raw_item_count) orelse return Status.invalid;
    parsed.raw_items = null;
    parsed.raw_item_count = 0;
    parsed.items = items;
    parsed.owns_items = true;
    for (parsed.items, 0..) |item, index| {
        if (item.selected) parsed.selected_index = @intCast(index);
    }
    const menu = spawnMenu(parsed) orelse {
        freeItems(items);
        return Status.system;
    };
    out.* = menu;
    return Status.ok;
}

export fn NativeMenu_Destroy(menu: ?*Menu) void {
    const target = menu orelse return;
    if (findLive(target.id) != target) return;
    switch (target.machine.requestDestroy()) {
        // 收尾流程里的 Destroy 交给收尾流程执行，避免重复释放
        .release_now => if (!target.finishing) releaseMenu(target),
        .close_then_release => {
            if (findCtx(target.ctx_id) == null) {
                settle(target);
            } else {
                _ = issueClose(target, state.dismiss.destroy);
            }
        },
        // 关闭已经发起：只等 DidDisappear 收尾释放
        .already_closing => {},
    }
}

export fn NativeMenu_Show(menu: ?*Menu, show: ?*const ShowDesc) i32 {
    const target = withMenu(menu) orelse return Status.invalid;
    const raw_show = show orelse return Status.invalid;
    const request = readShowOptions(raw_show) orelse return Status.invalid;
    return showMenu(target, request);
}

export fn NativeMenu_Dismiss(menu: ?*Menu) i32 {
    const target = withMenu(menu) orelse return Status.invalid;
    return requestClose(target, state.dismiss.api);
}

export fn NativeMenu_DismissSubmenu(menu: ?*Menu) i32 {
    const target = withMenu(menu) orelse return Status.invalid;
    closeChild(target);
    return Status.ok;
}

export fn NativeMenu_IsShown(menu: ?*const Menu, out_shown: ?*u8) i32 {
    const target = menu orelse return Status.invalid;
    if (findLive(target.id) != target) return Status.invalid;
    const out = out_shown orelse return Status.invalid;
    out.* = if (target.machine.isShown()) 1 else 0;
    return Status.ok;
}

export fn NativeMenu_GetLayoutSize(menu: ?*const Menu, out_width: ?*f32, out_height: ?*f32) i32 {
    const target = menu orelse return Status.invalid;
    if (findLive(target.id) != target) return Status.invalid;
    if (target.root == null) return Status.invalid;
    var size = arkui.ArkUI_IntSize{ .width = 0, .height = 0 };
    const rc = arkui.OH_ArkUI_NodeUtils_GetLayoutSize(target.root, &size);
    if (rc != 0) return state.mapArkUICode(rc);
    if (out_width) |pointer| pointer.* = @floatFromInt(size.width);
    if (out_height) |pointer| pointer.* = @floatFromInt(size.height);
    return Status.ok;
}

export fn NativeMenu_SetStyle(menu: ?*Menu, style: i32) i32 {
    const target = withMenu(menu) orelse return Status.invalid;
    if (style < 0 or style > 4) return Status.invalid;
    const rc = arkui.OH_ArkUI_NativeModule_ImmersiveMaterial_SetStyle(target.material, @intCast(style));
    if (rc == 0) target.style = style;
    return statusFromArk(rc);
}

export fn NativeMenu_SetMaterialColor(menu: ?*Menu, color: ?*const u32) i32 {
    const target = withMenu(menu) orelse return Status.invalid;
    if (color) |value| {
        const rc = arkui.OH_ArkUI_NativeModule_ImmersiveMaterial_SetMaterialColor(target.material, value.*);
        if (rc == 0) {
            target.material_color = value.*;
            target.has_material_color = true;
        }
        return statusFromArk(rc);
    }
    // 取消材质颜色：材质与对外状态一起清空，QueryMaterial 不会读到过期颜色
    const rc = arkui.OH_ArkUI_NativeModule_ImmersiveMaterial_SetMaterialColor(target.material, 0);
    if (rc == 0) {
        target.material_color = 0;
        target.has_material_color = false;
    }
    return statusFromArk(rc);
}

export fn NativeMenu_SetApplyShadow(menu: ?*Menu, apply_shadow: u8) i32 {
    const target = withMenu(menu) orelse return Status.invalid;
    const rc = arkui.OH_ArkUI_NativeModule_ImmersiveMaterial_SetApplyShadow(target.material, apply_shadow != 0);
    if (rc == 0) target.apply_shadow = apply_shadow != 0;
    return statusFromArk(rc);
}

export fn NativeMenu_SetInteractive(menu: ?*Menu, interactive: u8) i32 {
    const target = withMenu(menu) orelse return Status.invalid;
    const rc = arkui.OH_ArkUI_NativeModule_ImmersiveMaterial_SetInteractive(target.material, interactive != 0);
    if (rc == 0) target.interactive = interactive != 0;
    return statusFromArk(rc);
}

export fn NativeMenu_SetLightEffect(menu: ?*Menu, color: ?*const u32) i32 {
    const target = withMenu(menu) orelse return Status.invalid;
    if (color) |value| {
        const options = arkui.OH_ArkUI_NativeModule_LightEffectOptions_Create();
        _ = arkui.OH_ArkUI_NativeModule_LightEffectOptions_SetColor(options, value.*);
        const rc = arkui.OH_ArkUI_NativeModule_ImmersiveMaterial_SetLightEffect(target.material, options);
        arkui.OH_ArkUI_NativeModule_LightEffectOptions_Destroy(options);
        if (rc == 0) {
            target.light_effect = c.NATIVE_MENU_LIGHT_EFFECT_ENABLED;
            target.light_effect_color = value.*;
        }
        return statusFromArk(rc);
    }
    const rc = arkui.OH_ArkUI_NativeModule_ImmersiveMaterial_SetLightEffect(target.material, null);
    if (rc == 0) target.light_effect = c.NATIVE_MENU_LIGHT_EFFECT_DISABLED;
    return statusFromArk(rc);
}

export fn NativeMenu_SetSelectedIndex(menu: ?*Menu, index: i32) i32 {
    const target = withMenu(menu) orelse return Status.invalid;
    if (index < -1) return Status.invalid;
    if (index >= 0 and @as(usize, @intCast(index)) >= target.items.len) return Status.invalid;
    const previous = target.selected_index;
    if (previous >= 0 and @as(usize, @intCast(previous)) < target.items.len) {
        target.items[@intCast(previous)].selected = false;
        applyItemStyle(target, @intCast(previous));
    }
    target.selected_index = index;
    if (index >= 0) {
        target.items[@intCast(index)].selected = true;
        applyItemStyle(target, @intCast(index));
    }
    return Status.ok;
}

export fn NativeMenu_SetItemEnabled(menu: ?*Menu, index: i32, enabled: u8) i32 {
    const target = withMenu(menu) orelse return Status.invalid;
    if (index < 0 or @as(usize, @intCast(index)) >= target.items.len) return Status.invalid;
    const item = &target.items[@intCast(index)];
    if (item.kind != c.NATIVE_MENU_ITEM_NORMAL) return Status.invalid;
    item.enabled = enabled != 0;
    applyItemStyle(target, @intCast(index));
    if (!item.enabled and target.hover_index == index) applyHover(target, -1);
    return Status.ok;
}

export fn NativeMenu_GetShowState(menu: ?*const Menu, out_generation: ?*u32, out_phase: ?*i32) i32 {
    const target = menu orelse return Status.invalid;
    if (findLive(target.id) != target) return Status.invalid;
    if (out_generation) |pointer| pointer.* = @intCast(target.machine.generation);
    if (out_phase) |pointer| pointer.* = target.machine.phase.code();
    return Status.ok;
}

export fn NativeMenu_QueryMaterial(menu: ?*const Menu, out_material: ?*MaterialDesc) i32 {
    const target = menu orelse return Status.invalid;
    if (findLive(target.id) != target) return Status.invalid;
    const out = out_material orelse return Status.invalid;
    if (!state.fieldPresent(out.struct_size, @offsetOf(MaterialDesc, "style") + @sizeOf(i32))) {
        return Status.invalid;
    }
    // 只写调用方能容纳的字段，并保留调用方填写的 struct_size
    var local = MaterialDesc{
        .struct_size = out.struct_size,
        .style = target.style,
        .material_color = target.material_color,
        .has_material_color = if (target.has_material_color) 1 else 0,
        .apply_shadow = if (target.apply_shadow) 1 else 0,
        .interactive = if (target.interactive) 1 else 0,
        .reserved = 0,
        .light_effect = target.light_effect,
        .light_effect_color = target.light_effect_color,
    };
    const bytes = @min(@as(usize, out.struct_size), @sizeOf(MaterialDesc));
    const destination: [*]u8 = @ptrCast(out);
    const source: [*]const u8 = @ptrCast(&local);
    @memcpy(destination[0..bytes], source[0..bytes]);
    return Status.ok;
}
