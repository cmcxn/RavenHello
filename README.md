# Raven Hello

最小的 Raven + XML + Lua 验证工程。启动显示 `Hello, Raven!`，点击 **Run Lua** 后显示 `Hello from Lua! #1`，再点一次显示 `#2`。这个版本不包含任务管理或下载功能。

界面在 `assets/ui.xml`，点击行为在 `assets/hello.lua`。XML 的 `OnClicked` 由 Raven 分发到 C 回调，回调执行 Lua 并用返回值更新标签。构建时把两份资源嵌入程序，运行不读取外部脚本或 XML。Raven 和标准 Lua 5.4.8 静态链接，此处没有使用上游 LuaJIT/FFI 绑定。没有启用 Web 后端，也不依赖 Chrome、CEF 或 WTL。

上游为 [oscar-soirey/Raven](https://github.com/oscar-soirey/Raven/tree/21e6f04d455ce5bcd9bf65248558831984e8f383)（0.3.1，固定提交 `21e6f04d455ce5bcd9bf65248558831984e8f383`）。Lua 源码来自 [lua.org](https://www.lua.org/ftp/lua-5.4.8.tar.gz)，CMake 会校验 SHA-256。

## 直接试用

在 Windows 10/11 x64 上解压发布包，双击 `RavenHello.exe`，点两次 **Run Lua**。无需应用安装器或随程序分发的 DLL，随包的 `licenses/` 仅为第三方许可文件。该 EXE 没有签名，未在 Windows 上运行验证。它仍依赖 Windows 系统 DLL、系统 UCRT，以及可用的 Vulkan loader（`vulkan-1.dll`，由 Raven 动态加载）和支持 Vulkan 的显卡驱动。仅检查 PE 导入表不会显示这一动态依赖。

## 从源码构建

需要 CMake 3.28+、Git 和 C 编译器。除 Visual Studio 预设外，还需 Ninja。首次配置要能访问 GitHub 与 lua.org。Windows/Linux GUI 构建需要 Vulkan 头文件，Raven 在没有 SDK 时会下载；运行时不需要 Vulkan SDK。以下命令从工程目录执行。

| 目标 | 配置预设 | 附加条件 |
|---|---|---|
| 无显示测试 | `headless` | 无需 X11 或 GPU |
| Linux x64 GUI | `linux-gui` | X11 开发包与 Vulkan；打开窗口需要 X11 会话 |
| Windows x64 交叉编译 | `win-mingw` | PATH 上有 `x86_64-w64-mingw32-gcc` 或 `x86_64-w64-mingw32-clang` |
| Windows x64 原生 | `win-msvc` | VS 2022 的「使用 C++ 的桌面开发」和 Windows SDK，Release 预设使用 `/MT` |
| macOS Universal | `mac-universal` | macOS 上的 Xcode 工具链；配置 arm64+x86_64、Cocoa/Metal、部署目标为 macOS 13.0（尚未实测） |

```sh
cmake --preset headless
cmake --build --preset headless
ctest --preset headless
```

把示例中的 `headless` 换成上表所需的预设。仅 `headless`、`win-msvc` 和 `mac-universal` 定义了 CTest 预设。启用窗口的 Linux 构建用 `./out/linux-gui/RavenHello` 启动，也可以用 `--render-test preview.png` 执行离屏 Vulkan 渲染、模拟两次点击并输出 PNG。Windows 交叉编译后可用 `cmake --install out/win-mingw --prefix dist` 收集 EXE 和许可证。VS 2022 对应命令为 `cmake --install out/win-msvc --config Release --prefix dist`。

## GitHub Actions 与发布

推送到 `main` 会执行四项构建。推送版本标签（例如 `v0.1.0`），或在 Actions 中从 `main` 手动运行并填写 `release_tag`，四项全部通过才会发布 Release。下载项包含 Linux x64、Windows x64 MSVC、Windows x64 MinGW、macOS Universal 和 SHA-256 校验文件。Linux 会做无显示测试和 Vulkan 离屏渲染，MSVC 和 macOS 会做无显示测试，macOS 还会检查两个架构切片。

## 验证记录

| 环节 | 结果 |
|---|---|
| Linux x64 无显示测试 | CTest 通过。验证初始标签、Raven 两次点击分发、Lua 回调以及两次标签更新 |
| Linux x64 Vulkan | Mesa Lavapipe 离屏实际渲染，生成 500×300 PNG。此处未打开原生桌面窗口 |
| Linux → Windows x64 | llvm-mingw UCRT 20261202 交叉编译成功，产物为 PE32+ GUI EXE，约 3.8 MiB。导入表无 Raven、Lua 或编译器再发行库 DLL |
| 尚未验证 | Windows 启动/交互、MSVC 编译、GCC MinGW 交叉编译、macOS Universal 编译和启动、GitHub Actions 实际运行 |
