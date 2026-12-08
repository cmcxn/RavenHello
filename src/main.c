#ifndef _WIN32
#define _GNU_SOURCE
#endif
#include <Raven.h>
#include <lua.h>
#include <lauxlib.h>
#include <lualib.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <wchar.h>
#define PATH_STR(x) L##x
#define pathlen wcslen
#define pathcopy wcscpy
typedef wchar_t PathChar;
#else
#include <unistd.h>
#include <dlfcn.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif
#define PATH_STR(x) x
#define pathlen strlen
#define pathcopy strcpy
typedef char PathChar;
#endif

#include "binding.h"

enum { HELLO_GUI = 0, HELLO_SELF_TEST, HELLO_GUI_TEST, HELLO_RENDER_TEST };
enum { HELLO_FAILED = 1, HELLO_GRAPHICS_UNAVAILABLE = 10 };

static PathChar executable_path[32768];
static size_t executable_dir_length;
static int backend_error;
#ifdef _WIN32
typedef void* (__cdecl *OpenVulkan)(void);
typedef void (__cdecl *Presented)(void);
__declspec(dllimport) void __cdecl RavenHelloSetHooks(OpenVulkan open, Presented present);

static int software_mode, pretend_no_system_driver;
static volatile LONG presented;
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
    if (severity >= R_SEVERITY_WARNING && detail) fprintf(stderr, "Raven: %s\n", detail);
#ifdef _WIN32
    if (severity >= R_SEVERITY_WARNING && detail) OutputDebugStringA(detail);
#endif
    if (severity >= R_SEVERITY_ERROR && code == R_ERROR_BACKEND) backend_error = 1;
}

#ifdef _WIN32
static int renderer_status(lua_State *L) {
    lua_pushboolean(L, InterlockedCompareExchange(&presented, 0, 0) != 0);
    lua_pushboolean(L, backend_error);
    lua_pushnumber(L, (lua_Number)GetTickCount64());
    return 3;
}
#endif

/* Asset paths are based on the executable, not the shell's working directory. */
static int push_asset(lua_State *L, const PathChar *relative, const char *chunk, int mode) {
    static PathChar path[32768];
    FILE *file = NULL;
    char *bytes = NULL;
    long size;
    int ok = 0;
    size_t skip;
    if (executable_dir_length + pathlen(relative) + 1 > sizeof(path) / sizeof(path[0])) return 0;
    memcpy(path, executable_path, executable_dir_length * sizeof(PathChar));
    pathcopy(path + executable_dir_length, relative);
#ifdef _WIN32
    if (_wfopen_s(&file, path, L"rb")) goto done;
#else
    file = fopen(path, "rb");
#endif
    if (!file) goto done;
    if (fseek(file, 0, SEEK_END) || (size = ftell(file)) < 0 || size > 16 * 1024 * 1024 ||
        fseek(file, 0, SEEK_SET)) goto done;
    bytes = malloc((size_t)size + 1);
    if (!bytes || fread(bytes, 1, (size_t)size, file) != (size_t)size) goto done;
    skip = size >= 3 && memcmp(bytes, "\xef\xbb\xbf", 3) == 0 ? 3 : 0;
    if (chunk)
        ok = luaL_loadbuffer(L, bytes + skip, (size_t)size - skip, chunk) == 0;
    else {
        lua_pushlstring(L, bytes + skip, (size_t)size - skip);
        ok = 1;
    }
done:
#ifdef _WIN32
    if (!ok && mode == HELLO_GUI) MessageBoxW(NULL, path, L"Cannot read or parse application file", MB_ICONERROR);
#else
    (void)mode;
    if (!ok) fprintf(stderr, "Cannot read or parse %s\n", path);
#endif
    free(bytes);
    if (file) fclose(file);
    return ok;
}

static int run(int mode, const char *png) {
    int rc = HELLO_FAILED;
    int initialized = 0;
    RInitDesc init = {0};
    lua_State *L = luaL_newstate();
    if (!L) return rc;
    init.app_name = "RavenHello LuaJIT";
    init.worker_threads = 2;
    init.disable_render_thread = R_TRUE;
    if (mode == HELLO_RENDER_TEST) init.headless = R_TRUE;
    if (mode == HELLO_SELF_TEST) {
        init.headless = R_TRUE;
        init.backend = R_BACKEND_NULL;
    }
    backend_error = 0;
#ifdef _WIN32
    InterlockedExchange(&presented, 0);
    RavenHelloSetHooks(ravenhello_open_vulkan, ravenhello_vulkan_presented);
#endif
    Rerror_set_callback(raven_error);
    if (!Rinit_ex(&init)) {
        if (mode != HELLO_SELF_TEST && backend_error) rc = HELLO_GRAPHICS_UNAVAILABLE;
        goto done;
    }
    initialized = 1;
    luaL_openlibs(L);
#ifndef _WIN32
    /* Reuse the image already linked by the C host, not a second copy from the build tree. */
    Dl_info raven_info;
    void *raven_init = dlsym(RTLD_DEFAULT, "Rinit_ex");
    if (!raven_init || !dladdr(raven_init, &raven_info) || !raven_info.dli_fname) {
        fputs("Could not locate the loaded Raven library.\n", stderr);
        goto done;
    }
    lua_pushstring(L, raven_info.dli_fname);
    lua_setglobal(L, "raven_library_path");
#endif
    if (luaL_loadbuffer(L, (const char *)embedded_binding, sizeof embedded_binding - 1, "@raven.lua") ||
        lua_pcall(L, 0, 1, 0)) goto script_error;
    lua_setglobal(L, "raven");
    if (!push_asset(L, PATH_STR("app/hello.lua"), "@app/hello.lua", mode) ||
        lua_pcall(L, 0, 1, 0)) goto script_error;
    lua_setglobal(L, "hello_click");
#ifdef _WIN32
    lua_pushcfunction(L, renderer_status);
    lua_setglobal(L, "renderer_status");
#endif
    if (!push_asset(L, PATH_STR("app/app.lua"), "@app/app.lua", mode)) goto script_error;
    lua_pushinteger(L, mode);
#ifdef _WIN32
    lua_pushboolean(L, software_mode);
#else
    lua_pushnil(L);
#endif
    if (!push_asset(L, PATH_STR("app/ui.xml"), NULL, mode)) goto done;
    if (png) lua_pushstring(L, png); else lua_pushnil(L);
    if (lua_pcall(L, 4, 1, 0) || !lua_isnumber(L, -1)) goto script_error;
    rc = (int)lua_tointeger(L, -1);
    goto done;
script_error:
    fprintf(stderr, "LuaJIT: %s\n", lua_tostring(L, -1) ? lua_tostring(L, -1) : "unexpected result");
#ifdef _WIN32
    if (lua_tostring(L, -1)) OutputDebugStringA(lua_tostring(L, -1));
#endif
done:
    if (initialized) {
        Raction_unbind("hello.run");
        Rshutdown();
    }
    lua_close(L);
    return rc;
}

#ifdef _WIN32
static int get_paths(void) {
    DWORD size = GetModuleFileNameW(NULL, executable_path, ARRAYSIZE(executable_path));
    if (!size || size >= ARRAYSIZE(executable_path)) return 0;
    const wchar_t *slash = wcsrchr(executable_path, L'\\');
    const wchar_t suffix[] = L"software\\libvk_swiftshader.dll";
    if (!slash) return 0;
    size_t parent_size = (size_t)(slash - executable_path) + 1;
    executable_dir_length = parent_size;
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
    if (!get_paths()) return HELLO_FAILED;
    if (mode == HELLO_SELF_TEST) return run(mode, NULL);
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
}

#else
static int get_paths(void) {
#ifdef __APPLE__
    uint32_t capacity = sizeof(executable_path);
    if (_NSGetExecutablePath(executable_path, &capacity) != 0) return 0;
#else
    ssize_t size = readlink("/proc/self/exe", executable_path, sizeof(executable_path) - 1);
    if (size < 0 || (size_t)size >= sizeof(executable_path) - 1) return 0;
    executable_path[size] = 0;
#endif
    const char *slash = strrchr(executable_path, '/');
    if (!slash) return 0;
    executable_dir_length = (size_t)(slash - executable_path) + 1;
    return 1;
}

int main(int argc, char **argv) {
    if (!get_paths()) return HELLO_FAILED;
    if (argc == 2 && strcmp(argv[1], "--self-test") == 0) return run(HELLO_SELF_TEST, NULL);
    if (argc == 2 && strcmp(argv[1], "--gui-test") == 0) return run(HELLO_GUI_TEST, NULL);
    if (argc == 3 && strcmp(argv[1], "--render-test") == 0) return run(HELLO_RENDER_TEST, argv[2]);
    if (argc == 1) return run(HELLO_GUI, NULL);
    return 2;
}
#endif
