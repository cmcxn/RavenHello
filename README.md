# Raven Hello

最小的 Raven + XML + Lua 验证工程。启动显示 `Hello, Raven!`，点击 **Run Lua** 后显示 `Hello from Lua! #1`，再点一次显示 `#2`。这个版本不包含任务管理或下载功能。

界面在 `assets/ui.xml`，点击行为在 `assets/hello.lua`。XML 的 `OnClicked` 由 Raven 分发到 C 回调，回调执行 Lua 并用返回值更新标签。构建时把两份资源嵌入程序，运行不读取外部脚本或 XML。Raven 和标准 Lua 5.4.8 静态链接，此处没有使用上游 LuaJIT/FFI 绑定。没有启用 Web 后端，也不依赖 Chrome、CEF 或 WTL。

上游为 [oscar-soirey/Raven](https://github.com/oscar-soirey/Raven/tree/21e6f04d455ce5bcd9bf65248558831984e8f383)（0.3.1，固定提交 `21e6f04d455ce5bcd9bf65248558831984e8f383`）。Lua 源码来自 [lua.org](https://www.lua.org/ftp/lua-5.4.8.tar.gz)，CMake 会校验 SHA-256。

## 直接试用

在 Windows 10/11 x64 上解压发布包，双击 `RavenHello.exe`，点两次 **Run Lua**。普通 Windows 包无需应用安装器，也不随包分发渲染 DLL。随包的 `licenses/` 是第三方许可文件。该 EXE 没有签名，未在 Windows 上运行验证。它仍依赖 Windows 系统 DLL、系统 UCRT，以及可用的 Vulkan loader（`vulkan-1.dll`，由 Raven 动态加载）和支持 Vulkan 的显卡驱动。仅检查 PE 导入表不会显示这一动态依赖。

### Windows 虚拟机或无 Vulkan 驱动

下载与系统架构匹配的绿色包（32 位用 `RavenHello-windows-x86-portable.zip`，64 位用 `RavenHello-windows-x64-portable.zip`），完整解压后双击 RavenHello.exe。
它先尝试系统 Vulkan。初始化或首帧失败时，自动以软件模式启动同一个 EXE，加载
software/libvk_swiftshader.dll。软件模式使用随包提供、从 SwiftShader 上游源码构建的
对应架构的 CPU 渲染器，不需要 Chrome、Vulkan SDK、管理员权限或设置环境变量。
窗口标题会标出 System Vulkan 或 SwiftShader (CPU)，一次启动最多自动重试一次。

普通 MSVC/MinGW 包不带软件渲染器。用于诊断时，可以给 EXE 加
--system（仅系统 Vulkan）、--software（仅软件渲染）、--self-test（无窗口）。
CI 用 --gui-test 检查窗口首帧和 Lua 两次点击，还模拟系统 Vulkan 不可用来检查自动回退。
Parallels 的手动 SwiftShader 方法已在 v0.1.0 测过，新包请以双击实测为准。

## 从源码构建

需要 CMake 3.28+、Git 和 C 编译器。除 Visual Studio 预设外，还需 Ninja。首次配置要能访问 GitHub 与 lua.org。Windows/Linux GUI 构建需要 Vulkan 头文件，Raven 在没有 SDK 时会下载；运行时不需要 Vulkan SDK。以下命令从工程目录执行。

| 目标 | 配置预设 | 附加条件 |
|---|---|---|
| 无显示测试 | `headless` | 无需 X11 或 GPU |
| Linux x64 GUI | `linux-gui` | X11 开发包与 Vulkan；打开窗口需要 X11 会话 |
| Windows x64 交叉编译 | `win-mingw` | 推荐 llvm-mingw UCRT 20261202。旧版 MinGW 的 Media Foundation 头文件不全 |
| Windows x64 原生 | `win-msvc` | VS 2022 的「使用 C++ 的桌面开发」和 Windows SDK，Release 预设使用 `/MT` |
| macOS Universal | `mac-universal` | macOS 上的 Xcode 工具链；配置 arm64+x86_64、Cocoa/Metal、部署目标为 macOS 13.0（尚未实测） |

```sh
cmake --preset headless
cmake --build --preset headless
ctest --preset headless
```

把示例中的 `headless` 换成上表所需的预设。仅 `headless`、`win-msvc` 和 `mac-universal` 定义了 CTest 预设。启用窗口的 Linux 构建用 `./out/linux-gui/RavenHello` 启动，也可以用 `--render-test preview.png` 执行离屏 Vulkan 渲染、模拟两次点击并输出 PNG。Windows 交叉编译后可用 `cmake --install out/win-mingw --prefix dist` 收集 EXE 和许可证。VS 2022 对应命令为 `cmake --install out/win-msvc --config Release --prefix dist`。

## GitHub Actions 与发布

推送到 `main` 会构建各平台及 Windows 绿色兼容包。推送版本标签（例如 `v0.1.0`），或在 Actions 中从 `main` 手动运行并填写 `release_tag`，构建和测试全部通过才会发布 Release。同一个 Release 包含 Windows x86/x64 MSVC 普通版和绿色兼容版，以及 Windows x64 MinGW、Linux x64、macOS Universal 和 SHA-256 校验文件。Linux 会做无显示测试和 Vulkan 离屏渲染，MSVC 和 macOS 会做无显示测试，macOS 还会检查两个架构切片。

### Windows 软件渲染依赖

仓库优先使用 `vendor/swiftshader/windows-x86` 和 `vendor/swiftshader/windows-x64` 内的预编译 DLL，按架构选择并核验 SHA-256。两套 DLL 都取自 v0.1.3 已验证的便携 Release，目录中附带许可与来源。仓库内文件存在但校验失败时，构建停止，不会自动换用其他 DLL。只有未携带该架构文件的源码副本才使用原有锁定下载或缓存构建路径。

本地可用 `pwsh -File ./scripts/package-windows.ps1 -Architecture x64` 或将 `x64` 换为 `x86` 生成便携包。以 `-WithoutSoftware` 生成普通包。系统 Vulkan 与 SwiftShader 的运行时顺序不变。

普通 Windows 包保持最小，只使用系统 Vulkan。绿色包额外携带从固定 SwiftShader 源码提交构建的 x64 Subzero 版 DLL，保留静态 Visual C++ 运行库和上游许可，不引入 Chrome 或额外 Vulkan loader。CI 检查直接加载入口、运行库导入、首帧和 Lua 两次点击，并报告普通 ZIP、绿色 ZIP 和裸 DLL 的字节数。

CI 缓存 SwiftShader DLL、许可和校验清单。缓存键纳入 runner 镜像版本和构建脚本哈希。未命中时重编，只有 main 上通过 GUI 检查的产物才写入共享缓存。需要长期固定同一二进制时，可用 PowerShell 7 执行 `./scripts/use-swiftshader.ps1 -Mode Build -Payload <新目录>`，将通过回归的目录内容打包上传到独立版本的 GitHub Release，再提交 `scripts/swiftshader-win64.lock.json`，以 `url` 和 `sha256` 锁定 ZIP。ZIP 解包根目录须包含 `software/`、`licenses/` 和 `SHA256SUMS.txt`。校验失败会中止构建。

当前 x64 依赖锁定到 v0.1.2 绿色包的 SHA-256。CI 只提取 SwiftShader DLL、许可证和校验清单，不复用其中旧版 RavenHello.exe。修改 SwiftShader 的源码提交或编译配方时，需构建并验证新的依赖包，再更新锁文件。

Windows x86 验证任务生成 `windows-x86-msvc` CI 工件，检查 PE32/i386、XML/Lua 自测和缺少渲染器时的退出路径。普通版使用系统提供的 32 位 Vulkan loader 和驱动。另有 `windows-x86-portable` CI 工件，单独构建和缓存 Win32 Subzero SwiftShader，并检查软件渲染首帧、两次 Lua 点击和模拟自动回退。两个 x86 工件均纳入正式 Release。Windows x64 CI 上的 WoW64 验证不等同于原生 32 位 Windows 图形驱动验证。

## 验证记录

| 环节 | 结果 |
|---|---|
| Linux x64 无显示测试 | CTest 通过。验证初始标签、Raven 两次点击分发、Lua 回调以及两次标签更新 |
| Linux x64 Vulkan | Mesa Lavapipe 离屏实际渲染，生成 500×300 PNG。此处未打开原生桌面窗口 |
| Linux → Windows x64 | llvm-mingw UCRT 20261202 交叉编译成功，产物为 PE32+ GUI EXE，约 3.8 MiB。导入表无 Raven、Lua 或编译器再发行库 DLL |
| 尚未验证 | Windows 启动/交互、Windows 和 macOS 的原生窗口启动与交互。CI 验证范围见 Actions 日志 |
