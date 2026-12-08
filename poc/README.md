# RavenHello LuaJIT + raven.dll POC

This Windows-only experiment leaves the main build unchanged. LuaJIT is linked into the EXE. The matched upstream LuaJIT binding calls raven.dll through FFI. The EXE retains Windows startup, a system-only Vulkan loader lookup, isolated SwiftShader retry, and native error/first-present state. The UI XML and Lua click handler are the same as the Lua 5.4 baseline. The POC Lua owns the window, label updates, click binding and GUI test. CI rebuilds the baseline and POC with matching MSVC architectures and uses the same vendored SwiftShader on each side.

The comparison counts nonblank handwritten application lines (including comments and tests), excludes build files, shared XML, upstream FFI declarations and third-party code, and reports actual ZIP bytes.
