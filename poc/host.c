#include <Raven.h>
#include <lua.h>
#include <lauxlib.h>
#include <lualib.h>
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <wchar.h>
#endif

#include "ui.h"
#include "hello.h"
#include "app.h"
#include "binding.h"

enum { HELLO_GUI = 0, HELLO_SELF_TEST, HELLO_GUI_TEST, HELLO_RENDER_TEST };
enum { HELLO_FAILED = 1, HELLO_GRAPHICS_UNAVAILABLE = 10 };

typedef void* (__cdecl *OpenVulkan)(void);
typedef void (__cdecl *Presented)(void);
__declspec(dllimport) void __cdecl RavenHelloSetHooks(OpenVulkan open, Presented present);

#if defined(_WIN32) && !defined(MINI_HEADLESS_BUILD)
static int software_mode, pretend_no_system_driver, backend_error;
static volatile LONG presented;
static wchar_t executable_path[32768];
static wchar_t software_path[32768];

static void* __cdecl ravenhello_open_vulkan(void) {
    if (software_mode) {
        return LoadLibraryExW(software_path, NULL,
                              LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
    }
    if (pretend_no_system_driver) return NULL;
    return LoadLibraryExW(L"vulkan-1.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
}

static void __cdecl ravenhello_vulkan_presented(void) {
    InterlockedExchange(&presented, 1);
}
#endif

static void raven_error(RError code, RSeverity severity, const char *detail) {
    (void)code;
    if (severity >= R_SEVERITY_WARNING) fprintf(stderr, "Raven: %s\n", detail);
#if defined(_WIN32) && !defined(MINI_HEADLESS_BUILD)
    if (severity >= R_SEVERITY_WARNING && detail) OutputDebugStringA(detail);
    if (severity >= R_SEVERITY_ERROR && code == R_ERROR_BACKEND) backend_error = 1;
#endif
}

static int renderer_status(lua_State *L) {
    lua_pushboolean(L, InterlockedCompareExchange(&presented, 0, 0) != 0);
    lua_pushboolean(L, backend_error);
    lua_pushnumber(L, (lua_Number)GetTickCount64());
    return 3;
}

static int run(int mode, const char *unused) {
    int rc = HELLO_FAILED;
    int initialized = 0;
    RInitDesc init = {0};
    lua_State *L = luaL_newstate();
    (void)unused;
    if (!L) return rc;
    init.app_name = "RavenHello LuaJIT";
    init.worker_threads = 2;
    init.disable_render_thread = R_TRUE;
    if (mode == HELLO_SELF_TEST) {
        init.headless = R_TRUE;
        init.backend = R_BACKEND_NULL;
    }
    backend_error = 0;
    InterlockedExchange(&presented, 0);
    RavenHelloSetHooks(ravenhello_open_vulkan, ravenhello_vulkan_presented);
    Rerror_set_callback(raven_error);
    if (!Rinit_ex(&init)) {
        if (mode != HELLO_SELF_TEST && backend_error) rc = HELLO_GRAPHICS_UNAVAILABLE;
        goto done;
    }
    initialized = 1;
    luaL_openlibs(L);
    /* Use the same executable-local raven.dll already in the PE import table. */
    if (luaL_loadbuffer(L, (const char *)embedded_binding, sizeof embedded_binding - 1, "@raven.lua") ||
        lua_pcall(L, 0, 1, 0)) goto script_error;
    lua_setglobal(L, "raven");
    if (luaL_loadbuffer(L, (const char *)embedded_hello, sizeof embedded_hello - 1, "@hello.lua") ||
        lua_pcall(L, 0, 1, 0)) goto script_error;
    lua_setglobal(L, "hello_click");
    lua_pushcfunction(L, renderer_status);
    lua_setglobal(L, "renderer_status");
    if (luaL_loadbuffer(L, (const char *)embedded_app, sizeof embedded_app - 1, "@app.lua")) goto script_error;
    lua_pushinteger(L, mode);
    lua_pushboolean(L, software_mode);
    lua_pushlstring(L, (const char *)embedded_ui, sizeof embedded_ui - 1);
    if (lua_pcall(L, 3, 1, 0) || !lua_isnumber(L, -1)) goto script_error;
    rc = (int)lua_tointeger(L, -1);
    goto done;
script_error:
    fprintf(stderr, "LuaJIT: %s\n", lua_tostring(L, -1) ? lua_tostring(L, -1) : "unexpected result");
    if (lua_tostring(L, -1)) OutputDebugStringA(lua_tostring(L, -1));
done:
    if (initialized) {
        Raction_unbind("hello.run");
        Rshutdown();
    }
    lua_close(L);
    return rc;
}

#ifdef _WIN32
#ifndef MINI_HEADLESS_BUILD
static int get_paths(void) {
    DWORD size = GetModuleFileNameW(NULL, executable_path, ARRAYSIZE(executable_path));
    if (!size || size >= ARRAYSIZE(executable_path)) return 0;
    const wchar_t *slash = wcsrchr(executable_path, L'\\');
    const wchar_t suffix[] = L"software\\libvk_swiftshader.dll";
    if (!slash) return 0;
    size_t parent_size = (size_t)(slash - executable_path) + 1;
    if (parent_size + ARRAYSIZE(suffix) > ARRAYSIZE(software_path)) return 0;
    memcpy(software_path, executable_path, parent_size * sizeof(wchar_t));
    memcpy(software_path + parent_size, suffix, sizeof(suffix));
    return 1;
}

static int launch_software(int mode) {
    static wchar_t command[32768];
    const wchar_t *flags = mode == HELLO_GUI_TEST ? L"\" --software --gui-test" : L"\" --software";
    size_t length = wcslen(executable_path);
    STARTUPINFOW start = {0};
    PROCESS_INFORMATION process = {0};
    DWORD rc = HELLO_FAILED;
    start.cb = sizeof(start);
    if (length + wcslen(flags) + 2 > ARRAYSIZE(command)) return HELLO_FAILED;
    command[0] = L'"';
    memcpy(command + 1, executable_path, length * sizeof(wchar_t));
    wcscpy(command + 1 + length, flags);
    if (!CreateProcessW(executable_path, command, NULL, NULL, FALSE, 0, NULL, NULL, &start, &process))
        return HELLO_FAILED;
    CloseHandle(process.hThread);
    if (WaitForSingleObject(process.hProcess, INFINITE) == WAIT_OBJECT_0)
        GetExitCodeProcess(process.hProcess, &rc);
    CloseHandle(process.hProcess);
    return (int)rc;
}
#endif

int WINAPI WinMain(HINSTANCE instance, HINSTANCE prev, LPSTR line, int show) {
    int argc = 0, mode = HELLO_GUI, system_only = 0, simulate = 0, software = 0, valid = 1;
    wchar_t **argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    (void)instance; (void)prev; (void)line; (void)show;
    if (!argv) return HELLO_FAILED;
    for (int i = 1; i < argc; ++i) {
        if (wcscmp(argv[i], L"--self-test") == 0 && mode == HELLO_GUI) mode = HELLO_SELF_TEST;
        else if (wcscmp(argv[i], L"--gui-test") == 0 && mode == HELLO_GUI) mode = HELLO_GUI_TEST;
        else if (wcscmp(argv[i], L"--system") == 0) system_only = 1;
        else if (wcscmp(argv[i], L"--software") == 0) software = 1;
        else if (wcscmp(argv[i], L"--test-fallback") == 0) simulate = 1;
        else valid = 0;
    }
    LocalFree(argv);
    if (!valid || (software && system_only) || (simulate && (software || system_only || mode != HELLO_GUI_TEST)))
        return 2;
#if defined(MINI_HEADLESS_BUILD)
    return run(mode, NULL);
#else
    if (mode == HELLO_SELF_TEST) return run(mode, NULL);
    if (!get_paths()) return HELLO_FAILED;
    software_mode = software;
    pretend_no_system_driver = simulate;
    int rc = run(mode, NULL);
    if (rc == HELLO_GRAPHICS_UNAVAILABLE && !software && !system_only) {
        if (GetFileAttributesW(software_path) != INVALID_FILE_ATTRIBUTES) {
            OutputDebugStringA("RavenHello: falling back to SwiftShader\n");
            /* A new process starts with an empty Vulkan loader and renderer state. */
            return launch_software(mode);
        }
    }
    if (rc && mode == HELLO_GUI) {
        MessageBoxW(NULL, rc == HELLO_GRAPHICS_UNAVAILABLE ?
                    L"Vulkan window startup failed. Try the portable Windows package with software rendering." :
                    L"Raven Hello could not start or encountered an error.",
                    L"Raven Hello", MB_ICONERROR);
    }
    return rc;
#endif
}
#endif
