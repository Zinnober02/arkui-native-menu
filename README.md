# arkui-native-menu

ArkUI 沉浸式系统材质（ImmersiveMaterial）驱动的原生菜单组件，纯 C ABI，供 C++ / Zig / Rust 调用。仓库自带完整的鸿蒙示例工程、设备验证页面与离线测试。

菜单本体、材质、弹层、交互全部在 native 侧创建，视觉与 ArkUI 的 `Menu` 组件一致：系统磨砂材质、大圆角、系统阴影、选中勾选、禁用灰化、分组标题、分隔线、二级菜单、悬停高亮、键盘导航、无障碍节点。

## 特性

- 材质由系统绘制：`OH_ArkUI_NativeModule_CustomDialog_SetSystemMaterialInOptions` + `NODE_SYSTEM_MATERIAL`，档位、赋色、阴影、交互形变、光感反馈全部可配。
- 宽度按 ArkUI `Menu` 的规则计算：默认 2 栅格（190vp），内容更宽时撑开。
- 菜单项类型：普通项、分隔线、分组标题；普通项支持子菜单。
- 交互：点击触发回调并关闭、点击外部关闭、Esc 关闭、方向键移动、Enter 触发、悬停高亮。
- 无障碍：每一项都带 role、文本、快捷键描述与 click 动作，整卡带分组标记。

## 目录

| 路径 | 内容 |
| --- | --- |
| `include/native_menu.h` | 对外 C ABI 头文件：结构体、枚举、返回码、默认值、单位、回调与销毁约定 |
| `include/native_menu.hpp` | C++ header-only 封装：句柄 RAII、builder、`std::function` 回调 |
| `include/arkui_ffi.h` | ArkUI 头文件汇总，供 Zig `translate-c` 使用 |
| `src/native_menu.zig` | 组件实现（Zig），导入 ArkUI C API 与 `native_menu.h` 的 translate-c 模块 |
| `src/menu_state.zig` | 与 ArkUI 无关的纯逻辑：显示状态机、位置计算、错误码映射、`struct_size` 判定 |
| `src/native_menu_wrapper.zig` | Zig 侧安全封装：C 类型与常量、init/deinit、错误映射 |
| `rust/` | Rust crate：bindgen 从同一头文件生成绑定，Drop 里销毁 |
| `tests/` | C/C++ ABI 测试与统一测试入口 `run_all.sh` |
| `examples/ohos-napi/` | 完整鸿蒙示例工程：NAPI 模块、native 页面、XComponent 页面、自测、压力测试、时序测试 |

## 构建

### 组件库

```bash
zig build -Dohos-ndk=/path/to/openharmony/native
# 产物：zig-out/lib/libnative_menu.so
```

`-Dohos-ndk` 指向 SDK 里含 `sysroot/` 的那一层，也可以直接设置环境变量 `OHOS_NDK_HOME`。

`libnative_menu.so` 的 `NEEDED` 是 `libace_ndk.z.so` 与 `libc.so`，`SONAME` 是 `libnative_menu.so`。改动 Zig 代码后直接重新构建示例即可，`entry/.cxx` 不需要手工清理。

### Rust crate

```bash
cd rust && cargo build --target aarch64-unknown-linux-ohos --release
```

Rust 侧的依赖入口就是 `rust/Cargo.toml` 这个 crate，没有额外的模块导出；构建前仍需先用上面的命令产出 `zig-out/lib/libnative_menu.so`。

### 示例应用

```bash
cd examples/ohos-napi
devecocli build --modules entry
devecocli run --module entry --ability EntryAbility
```

示例的 CMake 以仓库根目录的 Zig 源码为依赖，会先执行一次 `zig build`。仓库不保存签名材料：`build-profile.json5` 里没有 `signingConfigs`，本机用 `devecocli signature generate` 生成，或由 DevEco Studio 的自动签名写入。

## 测试

离线（不需要设备）：

```bash
OHOS_NDK_HOME="$OHOS_NDK_HOME" sh tests/run_all.sh
```

依次执行：

1. `zig build` 产出 `libnative_menu.so`；
2. `zig build test`：纯逻辑 19 个用例（状态机、排队与续开、关闭只发一次、Destroy 与关闭期间不接受输入、几何、错误码映射）与封装层 7 个用例（ABI、默认值、条目树、幂等 deinit），封装层链接真实库；
3. `zig cc -std=c11` 编译 `tests/abi_test.c`，确认头文件在纯 C 下可用；
4. `zig c++` 编译 `tests/abi_test.cpp`，链接真实 `libnative_menu.so`，覆盖结构体布局、枚举取值、错误映射、回调 trampoline、builder、Create 失败路径与只读接口的 NULL 检查；
5. `cargo test --lib`：11 个用例，其中 `calls_the_real_library` 通过 rpath 调用真实 `libnative_menu.so`。

设备侧（启动时不跑任何测试，全部由页面触发区启动）：

| 触发区 | 无障碍文本 | 内容 |
| --- | --- | --- |
| 左键 / 右键 / 长按 / 键盘 | `Left click here` 等 | 打开交互菜单，验证点击、子菜单、Esc |
| TIMING A | `TIMING A` | Show → Dismiss → 0/1/5/10/20/50ms 后再次 Show |
| TIMING B | `TIMING B` | Show → Dismiss → 0/1/5/10/20/50ms 后 Destroy |
| REGRESSION | `REGRESSION` | 自测 10 步 + 3 种压力模式 |
| PAGE MATERIAL | `PAGE MATERIAL` | 在页面容器上挂 `NODE_SYSTEM_MATERIAL` 的对照实验 |

触发区与菜单行都带无障碍文本，坐标从 `uitest dumpLayout` 取：

```bash
hdc shell "uitest dumpLayout -p /data/local/tmp/t.json"
hdc shell "uitest uiInput click <x> <y>"
hdc shell "uitest uiInput keyEvent 2013"   # 方向键下
hdc shell "uitest uiInput keyEvent 2054"   # Enter
hdc shell "uitest uiInput keyEvent 2070"   # Esc
hdc shell hilog | grep NativeMenuDemo
```

每个延迟产生 6 行 `[timing]` 日志：`begin` / `dismiss` / `reshow` 或 `destroy` / `snapshot` / `cleanup` / `final`。
`measured` 是 Dismiss 调用到下一次调用的实测间隔，`gen` 是显示代数，`phase` 取值见 `NativeMenuPhase`，
`will` / `did` 是 will_dismiss 与 did_disappear 的累计次数，`shown` 是 IsShown。
等待动画的步骤用 `step=wait settled=1` 表示阶段已经推进到位，页面按 16ms 轮询，超时上限 32 次。
自测与压力测试的输出带 `[PASS]` / `[FAIL]` 前缀，每步末尾有 `汇总 pass=… fail=…`，`selfTestSummary()` 可在跑完后单独读取累计结果。

### XComponent 窗口验证

`examples/ohos-napi` 的 `Index` 页面右上角有 `XComponent 菜单测试` 按钮，进入 `XComponentPage`。该页面用 `XComponent({ type: XComponentType.SURFACE, libraryname: 'entry' })` 创建 surface，native 侧的 `xcomponent_test.cpp` 用 EGL 绘制，菜单由 `showXComponentMenu` 弹出。

已在示例的 XComponent 页面上实测：

- `xcomponent surface 1500x930 drawn by EGL` 表明 surface 已由 EGL 绘制；
- `menu show status=0 anchor vp=400.0,260.0`，`uitest dumpLayout` 能在页面节点树中看到完整的菜单项；
- 点击 `Copy Image` 后日志为 `item click index=0`、`menu will dismiss reason=2`、`menu did disappear`。

## 用法

### C++

```cpp
#include "native_menu.hpp"

using namespace native_menu;

auto created = Menu::Builder()
                   .item({"Copy Image", "Ctrl+C"})
                   .item({"Save As...", "Ctrl+Shift+S"}).submenu({
                     {"PNG"}, {"JPEG"}, {"WebP"},
                   })
                   .separator()
                   .group_header("Window")
                   .item({"Quit", "Alt+F4", false})
                   .material(Material{.style = Style::Regular})
                   .layout(Layout{20.0F, 190.0F, 4.0F, 40.0F, 12.0F, 16.0F, 12.0F, true})
                   .on_click([](int32_t index) { /* ... */ })
                   .on_exception([](std::exception_ptr failure) { /* 回调抛出的异常 */ })
                   .build();
if (!created) {
  return static_cast<int32_t>(created.status.status);
}

Anchor anchor;  // 单位 vp
anchor.available_width = 1360.0F;
anchor.available_height = 860.0F;
anchor.placement = NATIVE_MENU_PLACEMENT_BELOW;
const Status shown = created->Show(anchor);
```

### Zig

```zig
const c = @import("native_menu_c");  // translate-c 出来的 native_menu.h
const wrapper = @import("native_menu_wrapper");

var menu = try wrapper.Menu.init(
    &.{
        .{ .label = "Copy Image", .label_info = "Ctrl+C", .selected = true },
        .{ .label = "Save As...", .submenu = &.{ .{ .label = "PNG" }, .{ .label = "JPEG" } } },
        .{ .kind = c.NATIVE_MENU_ITEM_SEPARATOR },
        .{ .label = "Quit", .enabled = false },
    },
    .{ .style = c.NATIVE_MENU_STYLE_THICK, .interactive = true },
    .{},
    .{ .on_item_click = onItemClick, .context = pointer },
);
defer menu.deinit();  // 幂等
try menu.show(.{ .x = 820, .y = 170, .available_width = 1360, .available_height = 860 });
```

其他 Zig 项目把本仓库作为依赖时，`build.zig.zon` 声明依赖后可以同时取得源码模块与共享库产物：

```zig
// build.zig.zon
.dependencies = .{ .native_menu = .{ .path = "../arkui-native-menu" } },

// build.zig
const native_menu = b.dependency("native_menu", .{
    .target = target,
    .optimize = optimize,
    .@"ohos-ndk" = ndk,
});
module.addImport("native_menu_wrapper", native_menu.module("native_menu_wrapper"));
module.addImport("native_menu_c", native_menu.module("native_menu_c"));
module.linkLibrary(native_menu.artifact("native_menu"));
```

`native_menu_wrapper` 是 Zig 封装模块，`native_menu_c` 是对外头文件的 translate-c 模块，`native_menu` 是 `libnative_menu.so` 的产物名。

### Rust

```rust
use native_menu::{Anchor, Item, Layout, Material, Menu, NATIVE_MENU_PLACEMENT_BELOW};

let menu = Menu::builder()
    .item(Item::new("Copy Image").shortcut("Ctrl+C").selected(true))
    .item(Item::new("Save As...").submenu(vec![Item::new("PNG"), Item::new("JPEG")]))
    .separator()
    .item(Item::new("Quit").enabled(false))
    .material(Material { interactive: true, ..Material::default() })
    .layout(Layout { corner_radius: 20.0, min_width: 190.0, ..Layout::default() })
    .on_click(|index| { /* ... */ })
    .build()?;
menu.show(Anchor { x: 820.0, y: 170.0, ..Anchor::default() })?;
```

纯 C 用法见 `tests/abi_test.c`。

## ABI 约定

结构体布局、枚举取值、返回码、默认值、`struct_size` 语义、单位、显示上下文、回调与销毁的约定全部写在
`include/native_menu.h` 的注释里，这里是它的入口，不重复内容。三套封装各自只补一点：

- **绑定来源**：C++ 直接 include 头文件，Zig 用 translate-c 模块 `native_menu_c`，Rust 用 bindgen 在 `build.rs` 里生成，
  核心实现也用同一个 translate-c 模块，取值只有头文件一处来源。
- **错误约定**：库的返回码原样保留为 `NATIVE_MENU_*`，封装层只把未知码归为系统错误；封装层自己的拒绝原因
  （ABI 不匹配、句柄已失效）单独用 `WrapperError` / `error.AbiMismatch` / `Error::AbiMismatch` 表达。
- **回调边界**：C++ 用 `catch (...)` 接住回调异常交给 `on_exception`，Rust 用 `catch_unwind` 接住 panic 交给 `on_panic`，
  Zig 侧回调就是 C 函数指针，不引入异常。Destroy 之后库不再回调，因此回调上下文可以随菜单对象一起释放。

## 在鸿蒙应用里接入

`libnative_menu.so` 需要放进 HAP 的 `libs/arm64-v8a/`，或者在 CMake 里链接后由构建系统收集。完整示例见 `examples/ohos-napi/`。

```cmake
set(MENU_DIR /path/to/arkui-native-menu)
include_directories(${MENU_DIR}/include)
target_link_libraries(entry PUBLIC libace_ndk.z.so ${MENU_DIR}/zig-out/lib/libnative_menu.so)
```

示例的 CMake 还会在源码变化时调用仓库根目录的 `zig build`，并把产物复制到 `libentry.so` 旁边。

## 运行条件

菜单依赖 ArkUI 引擎：材质层与弹层都由 ArkUI 的 dialog 承载，需要当前窗口里存在可用的 ArkUI UIContext。

对自绘应用：ArkTS 页面里只保留一个 `NodeContent` 挂载点（外面包一层 `Stack` 做尺寸约束，`ContentSlot` 不能直接做页面根节点），页面背景、色块、文字全部由 native 用 ArkUI C API 创建节点挂进这个 NodeContent，这种情况下菜单依然正常弹出并叠在自绘内容之上，材质采样的是 native 节点绘制出来的画面。这条已在设备上实测（HarmonyOS 7.0.0.136 / API 26 / 2in1）。

接入步骤：

```ts
@Entry
@Component
struct Index {
  private content: NodeContent = new NodeContent();

  aboutToAppear(): void {
    setTimeout(() => {
      runSelfDrawnDemo(this.content);  // native 侧：建节点树 + 弹菜单
    }, 800);
  }

  build() {
    Stack() {
      ContentSlot(this.content)
    }
    .width('100%')
    .height('100%')
  }
}
```

示例页面用 `onAreaChange` 把容器尺寸传给 native（`setPageSize`），native 根节点跟着改宽高，容器大小变化时内容不会超出窗口。

四个触发区按目标 id 分工：只有左键区响应 `click`，右键区只响应鼠标右键 `press`，长按区只响应按住满 800ms 后松开，键盘区不响应鼠标。事件注册与分发在 `examples/ohos-napi/entry/src/main/cpp/native_page.cpp` 的 `NativePage::Dispatch`。

`aboutToAppear` 里的延时是为了等 `ContentSlot` 挂载完成。菜单的 dialog 不依赖 NodeContent，可以在同一帧里接着弹出。

键盘呼出需要内容根节点获得焦点：在 `AddNode` 之后立刻调 `OH_ArkUI_FocusRequest` 会返回 `150002`（节点尚未进入渲染树），页面稳定后（首次交互时或延时后）调用返回 0，之后 `NODE_ON_KEY_PRE_IME` 与 `NODE_ON_KEY_EVENT` 都能收到按键。

```c
// 菜单与自绘内容都在这一个 native 调用里完成
OH_ArkUI_GetNodeContentFromNapiValue(env, value, &content);
OH_ArkUI_NodeContent_AddNode(content, backdropNode);   // 自绘内容
NativeMenu_Show(menu, &showOptions);                   // 菜单
```

### 支持的呼出方式

ArkUI 侧菜单的呼出方式（`ts-universal-attributes-menu` 与 `ts-basic-components-menu`）：

| ArkUI 侧 | 触发 | 本库对应 |
| --- | --- | --- |
| `bindMenu` | 点击组件 | 左键 press（`NODE_ON_MOUSE`，button=1，action=1） |
| `bindContextMenu(builder, ResponseType.RightClick)` | 右键点击 | 右键 press（button=2） |
| `bindContextMenu(builder, ResponseType.LongPress)` | 长按，ArkUI 的长按响应时长 800ms | 触摸按下满 800ms 后松开 |
| `bindContextMenuByResponseType` | 显式指定上述触发方式 | 同上两种 |
| 文本选择菜单 `bindSelectionMenu` | 长按 600ms | 需要宿主自行处理文本选择，本库不涉及 |
| 键盘 | 上下文菜单键 / 快捷键 | `KEYCODE_MENU`(2067) 与 `KEYCODE_F10`(2099)，绑在内容根节点的 `NODE_ON_KEY_PRE_IME`(22) 与 `NODE_ON_KEY_EVENT`(21)，只处理 `ARKUI_KEY_EVENT_DOWN` |

在“ArkTS 只有 NodeContent 挂载点”的自绘页面里，这些事件全部注册在 native 节点上：

```c
OH_ArkUI_MouseEvent_GetMouseButton(input);   // 1=左键 2=右键
OH_ArkUI_MouseEvent_GetMouseAction(input);   // 1=press 2=release
OH_ArkUI_PointerEvent_GetWindowX(input);     // 窗口坐标，单位 vp，直接当菜单锚点
OH_ArkUI_PointerEvent_GetWindowY(input);
```

默认（`show_in_subwindow=0`）菜单锚点用窗口坐标即可，越界时会自动翻到上方或回收到可用区域内。贴图窗这类小窗口可以把 `show_in_subwindow` 设为 1：此时菜单是独立子窗，`anchor_*` 用屏幕 vp，`available_*` 传整块屏幕的可用区。

## 实测结论

设备：HUAWEI MateBook Pro S（MOR-M1 / MOR-W52），HarmonyOS 7.0.0.136(SP7C00E101R10P2)，API 26，2in1，
1 vp = 1.9 px（`px2vp(1)` = 0.526316）。`OH_ArkUI_NativeModule_GetSystemMaterialSupported()` 返回 true，
`GetGlobalMaterialLevel()` 返回 0。

- 菜单打开：日志 `menu show status=0`，dialog 与页面坐标系一致（指针在窗口像素 (208,171) 时按 vp (109.4,91.1) 摆放）。
- 点击菜单项：回调收到行下标，随后 `menu will dismiss reason=2`（`NATIVE_MENU_DISMISS_ITEM_ACTIVATED`）与 `menu did disappear`。
- 子菜单：点击带子菜单的行打开第二个 dialog，位置在父菜单右侧，与该行同高；点击子菜单项回调的 index 是子菜单内下标，父菜单与子菜单一起关闭。
- Esc：由系统关闭 dialog 时 `will dismiss reason=0`（`NATIVE_MENU_DISMISS_SYSTEM`）；菜单拿到按键时 reason 是 `NATIVE_MENU_DISMISS_ESCAPE`。
- 键盘：菜单在页面创建后直接打开时，`uitest uiInput keyEvent` 注入的方向键与 Enter 能送达菜单，方向键移动高亮、Enter 激活高亮行（reason=2）。
- TIMING A：6 个延迟全部跑通，`dismiss` 后 `phase=2`，重新 Show 的时刻与请求延迟一致（0.92 / 4.79 / 5.94 / 10.44 / 21.07 / 51.37 ms），
  每次显示各一次 `will_dismiss` 与 `did_disappear`（`final` 行 `will=2 did=2`）。
- TIMING B：Dismiss 后 0/1/5/10/20/50ms 销毁，销毁时刻与请求一致（1.38 / 6.24 / 11.11 / 20.99 / 50.64 ms），
  销毁后不再触发 `did_disappear`（`final` 行 `did=0`），没有崩溃。
- REGRESSION：自测 33 项全通过（`汇总 pass=33 fail=0`），3 种压力模式各 20 轮通过。
- 页面材质对照：`PAGE MATERIAL` 触发区挂载 `NODE_SYSTEM_MATERIAL` 返回 0，卡片没有磨砂效果；
  同样的材质放在 custom dialog 上（`OH_ArkUI_NativeModule_CustomDialog_SetSystemMaterialInOptions`）由系统绘制磨砂、圆角与阴影。
- 布局尺寸：行高 40vp、最小宽度 190vp、圆角 20vp，宽度在最小宽度基础上按内容估算撑开。

## 已知限制

- 宽度用字符宽度估算（ASCII 0.6 倍字号、其他字符 1 倍字号），字体非等宽时与真实排版会有几点差异。
- 二级菜单点击父项展开，没有实现悬停延时展开。
- 深色自绘内容上菜单材质的对比度依靠 item 字体颜色，浅色内容上观感更好。
- 高亮只在菜单内部维护，不使用系统焦点框；方向键到边界后停住，不绕回另一端。
- 用鼠标交互过页面之后打开的新菜单拿不到节点焦点（`OH_ArkUI_FocusRequest` 返回 150002 祖先不可获焦），
  此时方向键与 Enter 不生效，Esc 由系统关闭 dialog；`OH_ArkUI_FocusActivate` 与 `OH_ArkUI_FocusClear` 未改变这一行为。
- 菜单不做滚动，内容超出可用区域时只做位置夹取。
- 没有图标；勾选标记是文本 `✓`。
- 出入场动画由系统 dialog 决定，`ArkUI_CustomDialogOptions` 没有动画参数。
- `Material.colorInvert`（自动反色）没有对应的 native C API。
- 显示中 Destroy 依赖系统回调 `DidDisappear` 才会真正释放节点树与 options；系统不回调时这部分内存不释放。
- PC 系统没有屏幕朗读入口，当前高亮行的无障碍朗读未验证；`uitest dumpLayout` 只能看节点树，不能验证朗读。
