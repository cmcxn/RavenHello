# Mini 迅雷 · Raven 分支

Windows x86 / x64 的最小下载客户端。解压对应架构的包后运行 RavenHello.exe。界面和交互位于 app/ui.xml 和 app/app.lua，重启即可加载修改。便携包先使用系统 Vulkan，初始化失败时重试包内 SwiftShader。

首次运行前在当前用户环境配置迅雷开放平台的 XL_DL_APP_ID 和 XL_DL_API_KEY，或写入 %LOCALAPPDATA%\MiniThunderRaven\credentials.local，每行一个 KEY=VALUE。凭据仅供开发者在自己的机器联调。公共包不附带账号。Windows 下载模块使用固定提交的官方 C++ SDK，安装时携带同位数 dk.dll。

输入 HTTPS 地址，新任务默认保存到用户的下载文件夹。可切换任务、查看下载字节数和速度、暂停或继续、打开目录、移除记录并保留文件。SDK 在独立的本地配置目录保存任务。Linux 和 macOS 仅提供 Raven 界面。

构建沿用 .github/workflows/build.yml 的 MSVC / LuaJIT 步骤。--self-test 使用内存任务验证交互，--gui-test 同时验证实际渲染路径。真实下载验收需自行提供有效账号，创建 HTTPS 任务，暂停并退出，重启后继续，核对文件 SHA-256 并验证移除记录后文件仍存在。

下载服务和 WinHTTP 令牌客户端移植自 https://gitee.com/bolts/mini-thunder 。下载 SDK 来自 https://github.com/xunlei-open/xunlei-dlsdk 。
