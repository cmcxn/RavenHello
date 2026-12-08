# RavenHello

一个 Windows 原生桌面示例。Raven 绘制窗口，LuaJIT 执行业务逻辑。XML 和 Lua 都在程序目录，保存后重新启动即可生效，不用重新编译。

## 下载与使用

打开 [GitHub Releases](https://github.com/cmcxn/RavenHello/releases)，选择 32 位（x86）或 64 位（x64）。

- 普通版用系统 Vulkan，需要对应架构的可用驱动。
- 便携版优先用系统 Vulkan，初始化或首帧失败时自动切换到随包的 SwiftShader CPU 渲染。虚拟机可优先试便携版。

完整解压 ZIP 后双击 `RavenHello.exe`。不要只复制 EXE。

| 文件 | 用途 |
|---|---|
| `RavenHello.exe` | 启动器和渲染回退 |
| `lua51.dll` / `raven.dll` | LuaJIT 运行时和 Raven 界面库 |
| `app/ui.xml` | 界面，可用 Raven Designer 修改 |
| `app/hello.lua` | 按钮点击逻辑 |
| `app/app.lua` | 窗口事件与界面绑定 |
| `software/libvk_swiftshader.dll` | 仅便携版带有的 CPU Vulkan 驱动 |

用 UTF-8 编辑 Lua/XML，保留控件名 `message`、`hello` 和事件名 `hello.run`，或者同步修改 Lua 绑定。Lua 是本地应用代码，未开启沙箱。用 `--software` 强制 CPU 渲染，用 `--system` 禁止回退。

## 从源码构建

需要 Visual Studio 2022 C++ 工具、CMake 3.28+、Git 和 PowerShell 7。LuaJIT 版本由发布工作流固定。先构建对应架构的 LuaJIT DLL，再构建应用：

```powershell
./scripts/build-luajit.cmd x64 C:\src\LuaJIT
cmake -S . -B out/x64 -G "Visual Studio 17 2022" -A x64 -DLUAJIT_ROOT=C:/src/LuaJIT
cmake --build out/x64 --config Release
ctest --test-dir out/x64 -C Release --output-on-failure
cmake --install out/x64 --config Release --prefix dist
# 需要便携版时，使用仓库内已校验的预编译 SwiftShader：
./scripts/install-swiftshader.ps1 -Architecture x64 -Dist dist
```

构建 32 位时，LuaJIT 和 SwiftShader 选择 `x86`，CMake 选 `-A Win32`，并使用一个新的输出目录。

## 发布

同一个 Release 包含 Windows x86/x64 的普通版、便携版和 SHA-256 清单。CI 验证程序架构、窗口首帧、Lua 点击、模拟 Vulkan 回退与修改 Lua/XML 后无需重编。x86 目前在 WoW64 验证。

旧 Lua 5.4 版及 Linux、macOS、Windows MinGW 构建仍可从 [v0.1.3](https://github.com/cmcxn/RavenHello/releases/tag/v0.1.3) 获取。当前 LuaJIT 版只发布 Windows MSVC x86/x64。
