#include "DownloadService.h"
#include <windows.h>
#include <shellapi.h>
#include <filesystem>
extern "C" {
#include <lua.h>
#include <lauxlib.h>
}

static DownloadService& service() {
    static DownloadService instance;
    return instance;
}
static int snapshot(lua_State* L) {
    auto view = service().GetSnapshot();
    lua_pushstring(L, view.status.c_str());
    lua_newtable(L);
    int row = 1;
    for (const auto& t : view.tasks) {
        lua_newtable(L);
        lua_pushstring(L, std::to_string(t.id).c_str()); lua_setfield(L,-2,"id");
        lua_pushstring(L, t.url.c_str()); lua_setfield(L,-2,"url");
        lua_pushstring(L, t.name.c_str()); lua_setfield(L,-2,"name");
        lua_pushinteger(L,t.state); lua_setfield(L,-2,"state");
        lua_pushnumber(L,t.downloaded); lua_setfield(L,-2,"bytes");
        lua_pushnumber(L,t.total); lua_setfield(L,-2,"total");
        lua_pushnumber(L,t.speed); lua_setfield(L,-2,"speed");
        lua_pushnumber(L,t.error); lua_setfield(L,-2,"error");
        lua_rawseti(L,-2,row++);
    }
    return 2;
}
static int add(lua_State* L) {
    lua_pushboolean(L,service().AddTask(luaL_checkstring(L,1),luaL_optstring(L,2,"")));
    return 1;
}
static int command(lua_State* L) {
    std::string action = luaL_checkstring(L,1);
    std::string id = luaL_checkstring(L,2);
    for (const auto& t : service().GetSnapshot().tasks) {
        if (std::to_string(t.id) != id) continue;
        if (action == "toggle") service().ToggleTask(t.id);
        else if (action == "remove") service().RemoveTask(t.id);
        else if (action == "folder") {
            auto path = std::filesystem::u8path(t.folder);
            if (reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr,L"explore",path.c_str(),nullptr,nullptr,SW_SHOWNORMAL)) <= 32)
                return 0;
        } else return 0;
        lua_pushboolean(L,1);
        return 1;
    }
    return 0;
}
static int start(lua_State*) { service().Start(); return 0; }
extern "C" void register_download(lua_State* L) {
    static const luaL_Reg api[] = {{"start",start},{"snapshot",snapshot},{"add",add},{"command",command},{nullptr,nullptr}};
    luaL_register(L,"download",api);
    lua_pop(L,1);
}
