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

static void raven_error(RError code, RSeverity severity, const char *detail) {
    (void)code;
    if (severity >= R_SEVERITY_WARNING) fprintf(stderr, "Raven: %s\n", detail);
}

static int run(int mode, const char *png) {
    int rc = 1;
    Hello hello = {0};
    RInitDesc init = {0};
    init.app_name = "RavenHello";
    init.worker_threads = 2;
    if (mode == 1 || mode == 3) {
        init.headless = R_TRUE;
        if (mode == 1) init.backend = R_BACKEND_NULL;
        init.disable_render_thread = R_TRUE;
    }
#ifdef MINI_HEADLESS_BUILD
    if (mode != 1) {
        fputs("Headless build. Run with --self-test.\n", stderr);
        return 1;
    }
#endif
    Rerror_set_callback(raven_error);
    if (!Rinit_ex(&init)) {
        fputs("Raven initialization failed. Check Vulkan driver on Windows/Linux or Metal on macOS.\n", stderr);
#ifdef _WIN32
        if (!mode) MessageBoxW(NULL, L"Raven initialization failed. Check the graphics driver for Vulkan support.", L"Raven Hello", MB_ICONERROR);
#endif
        return 1;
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
    if (window == R_INVALID_ID) goto done;
    hello.message = Rwidget_find(window, "message");
    Rid button = Rwidget_find(window, "hello");
    if (hello.message == R_INVALID_ID || button == R_INVALID_ID) goto done;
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
int WINAPI WinMain(HINSTANCE instance, HINSTANCE prev, LPSTR line, int show) {
    int argc = 0;
    wchar_t **argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    int mode = argv && argc == 2 && wcscmp(argv[1], L"--self-test") == 0 ? 1 :
               argv && argc == 2 && wcscmp(argv[1], L"--gui-test") == 0 ? 2 : 0;
    (void)instance; (void)prev; (void)line; (void)show;
    if (argv) LocalFree(argv);
    return run(mode, NULL);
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
