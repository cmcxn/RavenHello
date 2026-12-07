#include <Raven.h>
#include <raven/raven_testing.h>
#include <lua.h>
#include <lauxlib.h>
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

enum { HELLO_GUI = 0, HELLO_SELF_TEST, HELLO_GUI_TEST, HELLO_RENDER_TEST };
enum { HELLO_FAILED = 1, HELLO_GRAPHICS_UNAVAILABLE = 10 };

typedef struct {
    lua_State *lua;
    Rid message;
    int failed, handler;
} Hello;

static void on_hello(Rid sender, const char *action, void *data) {
    Hello *hello = data;
    (void)sender;
    (void)action;
    lua_rawgeti(hello->lua, LUA_REGISTRYINDEX, hello->handler);
    if (lua_pcall(hello->lua, 0, 1, 0) != LUA_OK ||
        lua_type(hello->lua, -1) != LUA_TSTRING) {
        fprintf(stderr, "Lua callback failed: %s\n", lua_tostring(hello->lua, -1) ?
                lua_tostring(hello->lua, -1) : "expected a string");
        hello->failed = 1;
        Rlabel_set_text(hello->message, "Lua callback failed");
    } else {
        Rlabel_set_text(hello->message, lua_tostring(hello->lua, -1));
    }
    lua_pop(hello->lua, 1);
}

static int check_text(Rid label, const char *expected) {
    const char *actual = Rlabel_get_text(label);
    if (actual && strcmp(actual, expected) == 0) return 1;
    fprintf(stderr, "Expected '%s', got '%s'\n", expected, actual ? actual : "(null)");
    return 0;
}

#if defined(_WIN32) && !defined(MINI_HEADLESS_BUILD)
static int software_mode, pretend_no_system_driver, backend_error;
static volatile LONG presented;
static wchar_t executable_path[32768];
static wchar_t software_path[32768];

void* ravenhello_open_vulkan(void) {
    if (software_mode) {
        return LoadLibraryExW(software_path, NULL,
                              LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
    }
    if (pretend_no_system_driver) return NULL;
    return LoadLibraryExW(L"vulkan-1.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
}

void ravenhello_vulkan_presented(void) {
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

static int run(int mode, const char *png) {
    int rc = 1;
    Hello hello = {0};
    RInitDesc init = {0};
    init.app_name = "RavenHello";
    init.worker_threads = 2;
    if (mode == HELLO_SELF_TEST || mode == HELLO_RENDER_TEST) {
        init.headless = R_TRUE;
        if (mode == HELLO_SELF_TEST) init.backend = R_BACKEND_NULL;
        init.disable_render_thread = R_TRUE;
    }
#if defined(_WIN32) && !defined(MINI_HEADLESS_BUILD)
    /* Keep startup callbacks on the UI thread, including the first present. */
    init.disable_render_thread = R_TRUE;
    backend_error = 0;
    InterlockedExchange(&presented, 0);
#endif
#ifdef MINI_HEADLESS_BUILD
    if (mode != HELLO_SELF_TEST) {
        fputs("Headless build. Run with --self-test.\n", stderr);
        return 1;
    }
#endif
    Rerror_set_callback(raven_error);
    if (!Rinit_ex(&init)) {
        fputs("Raven initialization failed. Check Vulkan driver on Windows/Linux or Metal on macOS.\n", stderr);
#if defined(_WIN32) && !defined(MINI_HEADLESS_BUILD)
        if (mode != HELLO_SELF_TEST && backend_error) return HELLO_GRAPHICS_UNAVAILABLE;
#endif
        return HELLO_FAILED;
    }
    if (mode) Rtest_set_deterministic(R_TRUE);
    hello.lua = luaL_newstate();
    if (!hello.lua) goto done;
    if (luaL_loadbufferx(hello.lua, (const char *)embedded_hello, sizeof embedded_hello - 1, "@hello.lua", "t") ||
        lua_pcall(hello.lua, 0, 1, 0) || !lua_isfunction(hello.lua, -1)) {
        fputs("Cannot load the embedded Lua callback.\n", stderr);
        goto done;
    }
    hello.handler = luaL_ref(hello.lua, LUA_REGISTRYINDEX);
    Raction_bind("hello.run", on_hello, &hello);
    Rid window = Rwindow_create_from_xml((const char *)embedded_ui, sizeof embedded_ui - 1);
    if (window == R_INVALID_ID) {
#if defined(_WIN32) && !defined(MINI_HEADLESS_BUILD)
        if (backend_error && mode != HELLO_SELF_TEST) rc = HELLO_GRAPHICS_UNAVAILABLE;
#endif
        goto done;
    }
    hello.message = Rwidget_find(window, "message");
    Rid button = Rwidget_find(window, "hello");
    if (hello.message == R_INVALID_ID || button == R_INVALID_ID) goto done;
#if defined(_WIN32) && !defined(MINI_HEADLESS_BUILD)
    if (mode != HELLO_SELF_TEST) {
        ULONGLONG deadline = GetTickCount64() + 10000;
        Rwindow_set_title(window, software_mode ? "Raven Hello - SwiftShader (CPU)" : "Raven Hello - System Vulkan");
        while (!InterlockedCompareExchange(&presented, 0, 0)) {
            if (backend_error || GetTickCount64() >= deadline) {
                rc = HELLO_GRAPHICS_UNAVAILABLE;
                goto done;
            }
            if (!Rwait_frame(0.05)) {
                rc = backend_error ? HELLO_GRAPHICS_UNAVAILABLE :
                     (mode == HELLO_GUI ? Rget_exit_code() : HELLO_FAILED);
                goto done;
            }
        }
        OutputDebugStringA(software_mode ? "RavenHello: first frame via SwiftShader\n" :
                                           "RavenHello: first frame via system Vulkan\n");
    }
#endif
    if (mode) {
        if (!Rtest_pump(3) || !check_text(hello.message, "Hello, Raven!") ||
            !Rtest_click(button) || !Rtest_pump(3) || !check_text(hello.message, "Hello from Lua!  #1") ||
            !Rtest_click(button) || !Rtest_pump(3) || !check_text(hello.message, "Hello from Lua!  #2") ||
            hello.failed) goto done;
        if (png && !Rtest_save_png(window, png)) goto done;
        puts("PASS: embedded XML, Raven click dispatch, Lua callback, label updated twice.");
        rc = 0;
    } else {
        while (Rwait_frame(-1.0)) {}
        rc = hello.failed ? 1 : Rget_exit_code();
    }
done:
    Raction_unbind("hello.run");
    Rshutdown();
    if (hello.lua) lua_close(hello.lua);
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
#else
int main(int argc, char **argv) {
    if (argc == 2 && strcmp(argv[1], "--self-test") == 0) return run(1, NULL);
    if (argc == 2 && strcmp(argv[1], "--gui-test") == 0) return run(2, NULL);
    if (argc == 3 && strcmp(argv[1], "--gui-test") == 0) return run(2, argv[2]);
    if (argc == 3 && strcmp(argv[1], "--render-test") == 0) return run(3, argv[2]);
    if (argc != 1) return 2;
    return run(0, NULL);
}
#endif
