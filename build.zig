const std = @import("std");

// 鸿蒙 NDK 目录：-Dohos-ndk，或读 OHOS_NDK_HOME / COMMAND_LINE_TOOL_PATH。
fn ohosNdkDir(b: *std.Build) ?[]const u8 {
    var roots: [3][]const u8 = undefined;
    var count: usize = 0;
    if (b.option([]const u8, "ohos-ndk", "HarmonyOS NDK or SDK root")) |path| {
        roots[count] = path;
        count += 1;
    }
    const environ = b.graph.environ_map;
    if (environ.get("OHOS_NDK_HOME")) |path| {
        roots[count] = path;
        count += 1;
    }
    if (environ.get("COMMAND_LINE_TOOL_PATH")) |toolkit| {
        roots[count] = b.fmt("{s}/sdk/default/openharmony/native", .{toolkit});
        count += 1;
    }
    const io = b.graph.io;
    for (roots[0..count]) |root| {
        if (std.Io.Dir.cwd().access(io, b.fmt("{s}/sysroot/usr/lib/aarch64-linux-ohos", .{root}), .{})) |_| {
            return root;
        } else |_| {}
        const nested = b.fmt("{s}/native", .{root});
        if (std.Io.Dir.cwd().access(io, b.fmt("{s}/sysroot/usr/lib/aarch64-linux-ohos", .{nested}), .{})) |_| {
            return nested;
        } else |_| {}
    }
    return null;
}

// 默认产出 ReleaseSmall：库体积最小、strip 生效。
// --release=fast / --release=safe / -Doptimize=debug 可以覆盖；strip 只在 debug 下关闭。
fn selectedOptimize(b: *std.Build) std.builtin.Optimize {
    if (b.option(std.builtin.Optimize, "optimize", "debug | safe | fast | small")) |mode| return mode;
    return switch (b.graph.release_mode) {
        .fast => .fast,
        .safe => .safe,
        .off, .any, .small => .small,
    };
}

pub fn build(b: *std.Build) void {
    const target = b.standardTargetOptions(.{ .default_target = .{ .cpu_arch = .aarch64, .os_tag = .linux, .abi = .ohos } });
    const optimize = selectedOptimize(b);
    const ndk = ohosNdkDir(b) orelse @panic("-Dohos-ndk 或 OHOS_NDK_HOME 必须指向鸿蒙 NDK");

    // ArkUI C API 的翻译模块，只在实现里用。
    const arkui_tc = b.addTranslateC(.{
        .root_source_file = b.path("include/arkui_ffi.h"),
        .target = target,
        .optimize = optimize,
        .link_libc = true,
    });
    arkui_tc.addIncludePath(.{ .cwd_relative = b.fmt("{s}/sysroot/usr/include", .{ndk}) });
    const arkui_module = arkui_tc.createModule();

    // 对外头文件的翻译模块，封装层与调用方都用它。
    const api_tc = b.addTranslateC(.{
        .root_source_file = b.path("include/native_menu.h"),
        .target = target,
        .optimize = optimize,
        .link_libc = true,
    });
    api_tc.addIncludePath(b.path("include"));
    // 对外暴露的翻译模块：封装层与调用方都通过它拿到头文件的常量与布局。
    const api_module = api_tc.addModule("native_menu_c");

    const core_module = b.createModule(.{
        .root_source_file = b.path("src/native_menu.zig"),
        .target = target,
        .optimize = optimize,
        .link_libc = true,
    });
    // 对外头文件的 translate-c 模块：核心实现、封装层与纯逻辑测试共用同一份常量与结构体。
    core_module.addImport("native_menu_c", api_module);
    core_module.addImport("arkui", arkui_module);
    core_module.addLibraryPath(.{ .cwd_relative = b.fmt("{s}/sysroot/usr/lib/aarch64-linux-ohos", .{ndk}) });
    core_module.linkSystemLibrary("ace_ndk.z", .{ .use_pkg_config = .no, .search_strategy = .paths_first });
    const lib = b.addLibrary(.{ .name = "native_menu", .linkage = .dynamic, .root_module = core_module });
    lib.root_module.strip = optimize != .debug;
    b.installArtifact(lib);

    // 对外暴露的 Zig 封装模块；依赖方解析 wrapper 里的 native_menu_c 导入后即可使用。
    const wrapper_export = b.addModule("native_menu_wrapper", .{
        .root_source_file = b.path("src/native_menu_wrapper.zig"),
        .link_libc = true,
    });
    wrapper_export.addImport("native_menu_c", api_module);

    // 纯逻辑测试（状态机、几何、错误码映射），不依赖 ArkUI 运行时，直接在宿主机跑。
    const state_test_module = b.createModule(.{
        .root_source_file = b.path("src/menu_state.zig"),
        .target = target,
        .optimize = optimize,
    });
    state_test_module.addImport("native_menu_c", api_module);
    const state_tests = b.addTest(.{ .root_module = state_test_module });
    const run_state_tests = b.addRunArtifact(state_tests);
    // 测试输出直接打印，--listen 协议在宿主机上会挂起
    run_state_tests.stdio = .inherit;

    // 封装层测试：错误映射、默认值、条目树、幂等销毁；链接真实的 libnative_menu.so。
    const wrapper_test_module = b.createModule(.{
        .root_source_file = b.path("src/native_menu_wrapper.zig"),
        .target = target,
        .optimize = optimize,
        .link_libc = true,
    });
    wrapper_test_module.addImport("native_menu_c", api_module);
    const wrapper_tests = b.addTest(.{ .root_module = wrapper_test_module });
    wrapper_test_module.linkLibrary(lib);
    const run_wrapper_tests = b.addRunArtifact(wrapper_tests);
    run_wrapper_tests.stdio = .inherit;

    const test_step = b.step("test", "运行纯逻辑测试与封装层测试");
    test_step.dependOn(&run_state_tests.step);
    test_step.dependOn(&run_wrapper_tests.step);
}
