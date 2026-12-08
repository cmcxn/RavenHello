# RavenHello LuaJIT DLL POC

Windows x86/x64 experiment. The baseline build and main branch are unchanged.

The portable ZIP contains the following files:

- `RavenHello.exe`: native launcher, validates the first frame and starts a fresh process for software fallback.
- `lua51.dll`: LuaJIT 2.1 runtime, with its Lua 5.1-compatible ABI.
- `raven.dll`: Raven UI and renderer. The matching upstream FFI binding is embedded in the launcher.
- `software/libvk_swiftshader.dll`: prebuilt CPU Vulkan renderer for this architecture. The normal ZIP excludes it. No Vulkan loader is bundled; the launcher first tries the Windows system loader.
- `app/ui.xml`: editable design. Keep widget names `message`, `hello` and action `hello.run` unless updating the corresponding Lua.
- `app/hello.lua`: editable click behavior. Returns a function whose result is the new label text.
- `app/app.lua`: editable UI wiring and event loop. Its expected strings are also used during CI tests.

Extract the entire ZIP and double-click RavenHello.exe. Edit Lua and XML as UTF-8, then close and reopen the app to pick up changes. No rebuild is needed and a running window does not live reload. The files are resolved from the executable directory, regardless of the current working directory. The scripts run as local application code, not in a sandbox.

In CI the original Lua 5.4 demo and this POC are built with the same MSVC settings and the same vendored SwiftShader per architecture. CI also edits all three packaged application files in a path containing Chinese characters, runs both software and fallback GUI tests, and checks the launcher hash remains unchanged.

Build changes to the launcher with `cmake -S poc -B out/luajit-poc -G "Visual Studio 17 2022" -A x64 -DLUAJIT_ROOT=<built-LuaJIT-source>` and `cmake --build out/luajit-poc --config Release`. For x86 use `-A Win32` and the matching LuaJIT build. Run `poc/build-luajit.cmd x64 <LuaJIT-source>` or its x86 equivalent to build the DLL and import library first. The workflow records the pinned source revision.
