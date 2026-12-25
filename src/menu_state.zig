// menu_state.zig —— 与 ArkUI 无关的纯逻辑：显示状态机、几何计算、错误码映射、struct_size 判定。
// 枚举取值全部取自 native_menu.h 的 translate-c 模块。
const std = @import("std");
const c = @import("native_menu_c");

pub const status = struct {
    pub const ok: i32 = c.NATIVE_MENU_OK;
    pub const invalid: i32 = c.NATIVE_MENU_ERR_INVALID_ARGUMENT;
    pub const unsupported: i32 = c.NATIVE_MENU_ERR_NOT_SUPPORTED;
    pub const system: i32 = c.NATIVE_MENU_ERR_SYSTEM;
};

// will_dismiss 的 reason，取值见 native_menu.h 的 NativeMenuDismissReason。
pub const dismiss = struct {
    pub const system: i32 = c.NATIVE_MENU_DISMISS_SYSTEM;
    pub const show_superseded: i32 = c.NATIVE_MENU_DISMISS_SHOW_SUPERSEDED;
    pub const item_activated: i32 = c.NATIVE_MENU_DISMISS_ITEM_ACTIVATED;
    pub const escape: i32 = c.NATIVE_MENU_DISMISS_ESCAPE;
    pub const api: i32 = c.NATIVE_MENU_DISMISS_API;
    pub const destroy: i32 = c.NATIVE_MENU_DISMISS_DESTROY;
};

pub const placement = struct {
    pub const auto: i32 = c.NATIVE_MENU_PLACEMENT_AUTO;
    pub const below: i32 = c.NATIVE_MENU_PLACEMENT_BELOW;
    pub const above: i32 = c.NATIVE_MENU_PLACEMENT_ABOVE;
    pub const right_of: i32 = c.NATIVE_MENU_PLACEMENT_RIGHT_OF;
    pub const left_of: i32 = c.NATIVE_MENU_PLACEMENT_LEFT_OF;
};

// ArkUI 原始错误码不是对外 ABI 的一部分，只在这里出现。
const ARKUI_PARAM_INVALID: i32 = 401;
const ARKUI_EVENT_UNSUPPORTED = [_]i32{ 106102, 106103 };

// ArkUI 错误码 -> NativeMenuStatus。只暴露头文件里定义的取值，不透传原始码。
pub fn mapArkUICode(rc: i32) i32 {
    if (rc == 0) return status.ok;
    if (rc == ARKUI_PARAM_INVALID) return status.invalid;
    for (ARKUI_EVENT_UNSUPPORTED) |code| {
        if (rc == code) return status.unsupported;
    }
    return status.system;
}

// struct_size 前向兼容判定：字段末端在此之前才算可读，比较对象是调用方给出的字节数。
pub fn fieldPresent(struct_size: u32, offset_end: usize) bool {
    return @as(usize, struct_size) >= offset_end;
}

pub const Anchor = struct {
    x: f32 = 0.0,
    y: f32 = 0.0,
    width: f32 = 0.0,
    height: f32 = 0.0,
    available_width: f32 = 0.0,
    available_height: f32 = 0.0,
    placement: i32 = placement.auto,
};

// 一次 Show 的完整请求；关闭动画期间排队保存的就是它。
pub const ShowRequest = struct {
    anchor: Anchor = .{},
    subwindow: bool = false,
};

pub const Position = struct { x: f32, y: f32 };

// 把菜单左上角放到锚点附近，并把结果限制在可用区域内。单位与输入一致（vp）。
pub fn computePosition(menu_width: f32, menu_height: f32, anchor: Anchor) Position {
    const anchor_bottom = anchor.y + anchor.height;
    var effective = anchor.placement;
    if (effective == placement.auto) {
        const overflows_bottom = anchor.available_height > 0.0 and
            anchor_bottom + menu_height > anchor.available_height;
        effective = if (overflows_bottom and anchor.y - menu_height >= 0.0)
            placement.above
        else
            placement.below;
    }
    var x = anchor.x;
    var y = anchor_bottom;
    switch (effective) {
        placement.above => y = anchor.y - menu_height,
        placement.right_of => {
            x = anchor.x + anchor.width;
            y = anchor.y;
        },
        placement.left_of => {
            x = anchor.x - menu_width;
            y = anchor.y;
        },
        else => {},
    }
    if (anchor.available_width > 0.0 and x + menu_width > anchor.available_width) {
        x = anchor.available_width - menu_width;
    }
    if (x < 0.0) x = 0.0;
    if (anchor.available_height > 0.0 and y + menu_height > anchor.available_height) {
        y = anchor.available_height - menu_height;
    }
    if (y < 0.0) y = 0.0;
    return .{ .x = x, .y = y };
}

// 一次显示的生命周期：hidden -> showing -> closing -> hidden。
// 状态机只负责状态迁移，真正的 dialog 打开/关闭由调用方按返回的动作用 ArkUI 完成。
pub const Phase = enum(i32) {
    hidden = c.NATIVE_MENU_PHASE_HIDDEN,
    showing = c.NATIVE_MENU_PHASE_SHOWING,
    closing = c.NATIVE_MENU_PHASE_CLOSING,

    // 对外的阶段编码与 native_menu.h 的 NativeMenuPhase 同值。
    pub fn code(self: Phase) i32 {
        return @intFromEnum(self);
    }
};

pub const ShowPlan = union(enum) {
    // 立即打开这次显示
    open_now,
    // 先关闭当前 dialog，关闭完成后按排队再打开
    close_then_queue,
    // 正在关闭，直接排队
    queue_only,
};

pub const DestroyPlan = union(enum) {
    // 当前没有 dialog，可以立刻释放
    release_now,
    // 先关闭 dialog，关闭完成后再释放
    close_then_release,
    // 关闭已经发起，不再重复关闭，等关闭回调收尾
    already_closing,
};

pub const Machine = struct {
    phase: Phase = .hidden,
    // 每次 NativeMenu_Show 递增，回调里用它确认回应对应哪一次显示
    generation: u64 = 0,
    // 排队中的一次显示；同一时刻只有这一份
    pending: ?ShowRequest = null,
    destroy_requested: bool = false,
    // 已经向系统发过 CloseDialog，同一次关闭只发一次
    close_issued: bool = false,

    pub fn isShown(self: *const Machine) bool {
        return self.phase != .hidden;
    }

    // 只有显示中且没有请求销毁的菜单接受点击、悬停与按键。
    pub fn acceptsInput(self: *const Machine) bool {
        return !self.destroy_requested and self.phase == .showing;
    }

    pub fn requestShow(self: *Machine, request: ShowRequest) ShowPlan {
        self.generation += 1;
        switch (self.phase) {
            .hidden => {
                self.pending = null;
                self.phase = .showing;
                return .open_now;
            },
            .showing => {
                self.pending = request;
                return .close_then_queue;
            },
            .closing => {
                self.pending = request;
                return .queue_only;
            },
        }
    }

    // 返回 true 表示这次调用需要真正发起关闭；重复调用返回 false，避免重复关闭与重复回调。
    pub fn requestClose(self: *Machine) bool {
        switch (self.phase) {
            .hidden => return false,
            .showing => {
                self.phase = .closing;
                return true;
            },
            .closing => return false,
        }
    }

    pub fn requestDestroy(self: *Machine) DestroyPlan {
        self.destroy_requested = true;
        self.pending = null;
        switch (self.phase) {
            .hidden => return .release_now,
            .showing => {
                self.phase = .closing;
                return .close_then_release;
            },
            // 关闭已经发起，这次只置标志，由关闭回调收尾释放
            .closing => return .already_closing,
        }
    }

    // 第一次调用返回 true 表示这次可以发 CloseDialog，之后返回 false。
    pub fn markCloseIssued(self: *Machine) bool {
        if (self.close_issued) return false;
        self.close_issued = true;
        return true;
    }

    // 关闭完成后的状态迁移，不触发续开。
    pub fn onClosed(self: *Machine) void {
        self.phase = .hidden;
        self.close_issued = false;
        if (self.destroy_requested) self.pending = null;
    }

    // 取出排队的一次显示并切回显示中；没有排队或已请求销毁时返回 null。
    pub fn takePending(self: *Machine) ?ShowRequest {
        if (self.destroy_requested) {
            self.pending = null;
            return null;
        }
        const request = self.pending orelse return null;
        self.pending = null;
        self.phase = .showing;
        return request;
    }
};

test "阶段编码与头文件一致" {
    try std.testing.expectEqual(c.NATIVE_MENU_PHASE_HIDDEN, Phase.hidden.code());
    try std.testing.expectEqual(c.NATIVE_MENU_PHASE_SHOWING, Phase.showing.code());
    try std.testing.expectEqual(c.NATIVE_MENU_PHASE_CLOSING, Phase.closing.code());
}

test "显示与关闭的基本顺序" {
    var machine = Machine{};
    try std.testing.expect(!machine.isShown());
    try std.testing.expectEqual(ShowPlan.open_now, machine.requestShow(.{}));
    try std.testing.expect(machine.isShown());
    try std.testing.expect(machine.requestClose());
    try std.testing.expect(!machine.requestClose());
    machine.onClosed();
    try std.testing.expect(!machine.isShown());
    try std.testing.expect(machine.takePending() == null);
}

test "显示中再次 Show 先关闭再排队续开" {
    var machine = Machine{};
    _ = machine.requestShow(.{});
    const second = machine.requestShow(.{ .anchor = .{ .x = 7.0 } });
    try std.testing.expectEqual(ShowPlan.close_then_queue, second);
    try std.testing.expect(machine.pending.?.anchor.x == 7.0);
    try std.testing.expect(machine.requestClose());
    machine.onClosed();
    try std.testing.expectEqual(@as(f32, 7.0), machine.takePending().?.anchor.x);
    try std.testing.expect(machine.isShown());
    // 续开之后 pending 被消费，再取一次是空的
    try std.testing.expect(machine.takePending() == null);
}

test "关闭动画中 Show 只排队" {
    var machine = Machine{};
    _ = machine.requestShow(.{});
    _ = machine.requestClose();
    const plan = machine.requestShow(.{});
    try std.testing.expectEqual(ShowPlan.queue_only, plan);
    try std.testing.expect(machine.takePending() != null);
}

test "排队只保留最后一次 Show" {
    var machine = Machine{};
    _ = machine.requestShow(.{});
    _ = machine.requestShow(.{ .anchor = .{ .x = 1.0 } });
    _ = machine.requestShow(.{ .anchor = .{ .x = 2.0 } });
    try std.testing.expectEqual(@as(f32, 2.0), machine.pending.?.anchor.x);
    _ = machine.requestClose();
    machine.onClosed();
    try std.testing.expect(machine.takePending() != null);
}

test "隐藏时 Show 清掉残留的排队" {
    var machine = Machine{};
    _ = machine.requestShow(.{});
    _ = machine.requestShow(.{});
    machine.phase = .hidden;
    try std.testing.expectEqual(ShowPlan.open_now, machine.requestShow(.{}));
    try std.testing.expect(machine.pending == null);
}

test "显示中 Destroy 先关闭再释放" {
    var machine = Machine{};
    _ = machine.requestShow(.{});
    try std.testing.expectEqual(DestroyPlan.close_then_release, machine.requestDestroy());
    machine.onClosed();
    try std.testing.expect(machine.takePending() == null);
}

test "隐藏时 Destroy 立即释放" {
    var machine = Machine{};
    try std.testing.expectEqual(DestroyPlan.release_now, machine.requestDestroy());
}

test "关闭中 Destroy 只置标志" {
    var machine = Machine{};
    _ = machine.requestShow(.{});
    _ = machine.requestClose();
    try std.testing.expectEqual(DestroyPlan.already_closing, machine.requestDestroy());
    try std.testing.expect(machine.destroy_requested);
    // 重复 Destroy 仍然只置标志
    try std.testing.expectEqual(DestroyPlan.already_closing, machine.requestDestroy());
}

test "Destroy 取消排队续开" {
    var machine = Machine{};
    _ = machine.requestShow(.{});
    _ = machine.requestShow(.{});
    _ = machine.requestDestroy();
    try std.testing.expect(machine.pending == null);
    machine.onClosed();
    try std.testing.expect(machine.takePending() == null);
}

test "关闭只发一次" {
    var machine = Machine{};
    _ = machine.requestShow(.{});
    try std.testing.expect(machine.markCloseIssued());
    try std.testing.expect(!machine.markCloseIssued());
    machine.onClosed();
    // 下一次显示可以重新发一次
    _ = machine.requestShow(.{});
    try std.testing.expect(machine.markCloseIssued());
}

test "关闭中与 Destroy 之后不接受输入" {
    var machine = Machine{};
    try std.testing.expect(!machine.acceptsInput());
    _ = machine.requestShow(.{});
    try std.testing.expect(machine.acceptsInput());
    _ = machine.requestClose();
    try std.testing.expect(!machine.acceptsInput());
    machine.onClosed();
    _ = machine.requestShow(.{});
    _ = machine.requestDestroy();
    try std.testing.expect(!machine.acceptsInput());
}

test "关闭后再次 Show 用新的 generation" {
    var machine = Machine{};
    _ = machine.requestShow(.{});
    _ = machine.requestClose();
    machine.onClosed();
    try std.testing.expectEqual(ShowPlan.open_now, machine.requestShow(.{}));
    try std.testing.expectEqual(@as(u64, 2), machine.generation);
}

test "AUTO 放置空间不足时翻到上方" {
    const anchor = Anchor{
        .x = 100.0,
        .y = 700.0,
        .width = 0.0,
        .height = 20.0,
        .available_width = 1400.0,
        .available_height = 860.0,
        .placement = placement.auto,
    };
    // 下方放不下（720 + 200 > 860）且上方够放，翻到锚点上方
    const pos = computePosition(200.0, 200.0, anchor);
    try std.testing.expectEqual(@as(f32, 100.0), pos.x);
    try std.testing.expectEqual(@as(f32, 500.0), pos.y);
}

test "AUTO 放置空间足够时放在下方" {
    const anchor = Anchor{
        .x = 100.0,
        .y = 100.0,
        .width = 0.0,
        .height = 20.0,
        .available_width = 1400.0,
        .available_height = 860.0,
        .placement = placement.auto,
    };
    const pos = computePosition(200.0, 120.0, anchor);
    try std.testing.expectEqual(@as(f32, 120.0), pos.y);
}

test "右边缘与下边缘会被夹回可用区域" {
    const anchor = Anchor{
        .x = 1350.0,
        .y = 840.0,
        .width = 0.0,
        .height = 20.0,
        .available_width = 1400.0,
        .available_height = 860.0,
        .placement = placement.below,
    };
    const pos = computePosition(320.0, 200.0, anchor);
    try std.testing.expectEqual(@as(f32, 1080.0), pos.x);
    try std.testing.expectEqual(@as(f32, 660.0), pos.y);
}

test "RIGHT_OF 与 LEFT_OF" {
    const base_anchor = Anchor{
        .x = 400.0,
        .y = 300.0,
        .width = 50.0,
        .height = 20.0,
        .available_width = 1400.0,
        .available_height = 860.0,
    };
    var right = base_anchor;
    right.placement = placement.right_of;
    const right_pos = computePosition(200.0, 120.0, right);
    try std.testing.expectEqual(@as(f32, 450.0), right_pos.x);
    try std.testing.expectEqual(@as(f32, 300.0), right_pos.y);

    var left = base_anchor;
    left.placement = placement.left_of;
    const left_pos = computePosition(200.0, 120.0, left);
    try std.testing.expectEqual(@as(f32, 200.0), left_pos.x);
    try std.testing.expectEqual(@as(f32, 300.0), left_pos.y);
}

test "错误码映射" {
    try std.testing.expectEqual(c.NATIVE_MENU_OK, mapArkUICode(0));
    try std.testing.expectEqual(c.NATIVE_MENU_ERR_INVALID_ARGUMENT, mapArkUICode(401));
    try std.testing.expectEqual(c.NATIVE_MENU_ERR_NOT_SUPPORTED, mapArkUICode(106102));
    try std.testing.expectEqual(c.NATIVE_MENU_ERR_NOT_SUPPORTED, mapArkUICode(106103));
    try std.testing.expectEqual(c.NATIVE_MENU_ERR_SYSTEM, mapArkUICode(180001));
    try std.testing.expectEqual(c.NATIVE_MENU_ERR_SYSTEM, mapArkUICode(150002));
}

test "struct_size 字段判定" {
    try std.testing.expect(fieldPresent(8, 8));
    try std.testing.expect(!fieldPresent(7, 8));
    try std.testing.expect(!fieldPresent(0, 4));
}
