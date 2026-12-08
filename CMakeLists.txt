cmake_minimum_required(VERSION 3.28)
project(RavenHello VERSION 0.2.0 LANGUAGES C)
include(FetchContent)
include(CTest)
if(NOT WIN32 OR NOT MSVC)
  message(FATAL_ERROR "RavenHello targets Windows MSVC x86/x64")
endif()
set(LUAJIT_ROOT "" CACHE PATH "LuaJIT source tree built using msvcbuild.bat DLL mode")
if(NOT EXISTS "${LUAJIT_ROOT}/src/lua51.lib" OR NOT EXISTS "${LUAJIT_ROOT}/src/lua51.dll")
  message(FATAL_ERROR "Build the matching LuaJIT architecture first and set LUAJIT_ROOT")
endif()
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")
set(RAVEN_MSVC_STATIC_RUNTIME ON CACHE BOOL "" FORCE)
set(RAVEN_BUILD_SHARED ON CACHE BOOL "" FORCE)
foreach(feature WEB EXAMPLES TESTS TOOLS)
  set(RAVEN_BUILD_${feature} OFF CACHE BOOL "" FORCE)
endforeach()
find_package(Git REQUIRED)
FetchContent_Declare(raven GIT_REPOSITORY https://github.com/oscar-soirey/Raven.git
  GIT_TAG 21e6f04d455ce5bcd9bf65248558831984e8f383
  PATCH_COMMAND "${CMAKE_COMMAND}" "-DGIT=${GIT_EXECUTABLE}"
    "-DPATCH=${CMAKE_CURRENT_SOURCE_DIR}/cmake/patches/raven-win-startup.patch"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/ApplyRavenPatch.cmake"
  EXCLUDE_FROM_ALL)
FetchContent_MakeAvailable(raven)
target_sources(raven PRIVATE src/raven-dll-hooks.c)

function(embed name input)
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${input}")
  file(READ "${input}" data)
  if(name STREQUAL "binding")
    string(REPLACE "ffi.load(os.getenv(\"RAVEN_LIBRARY\") or \"raven\")" "ffi.load(\"raven\")" data "${data}")
  endif()
  string(HEX "${data}" hex)
  string(REGEX REPLACE "(..)" "0x\\1," hex "${hex}")
  file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/generated/${name}.h"
    "static const unsigned char embedded_${name}[] = {${hex}0};\n")
endfunction()
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/generated")
embed(binding "${raven_SOURCE_DIR}/bindings/luajit/raven.lua")
add_executable(RavenHello WIN32 src/main.c)
set_target_properties(RavenHello PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED YES)
target_compile_options(RavenHello PRIVATE /utf-8)
target_compile_definitions(RavenHello PRIVATE LUA_BUILD_AS_DLL)
target_include_directories(RavenHello PRIVATE "${LUAJIT_ROOT}/src" "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_link_libraries(RavenHello PRIVATE raven::raven shell32 "${LUAJIT_ROOT}/src/lua51.lib")
set(app_files "${CMAKE_CURRENT_SOURCE_DIR}/app/app.lua"
  "${CMAKE_CURRENT_SOURCE_DIR}/app/hello.lua" "${CMAKE_CURRENT_SOURCE_DIR}/app/ui.xml")
# Sync editable assets even when only a script/XML file changed and the EXE did not relink.
add_custom_target(RavenHelloRuntime ALL
  COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:RavenHello>/app"
  COMMAND "${CMAKE_COMMAND}" -E copy_if_different ${app_files} "$<TARGET_FILE_DIR:RavenHello>/app"
  COMMAND "${CMAKE_COMMAND}" -E copy_if_different "$<TARGET_FILE:raven>"
    "${LUAJIT_ROOT}/src/lua51.dll" "$<TARGET_FILE_DIR:RavenHello>"
  DEPENDS RavenHello VERBATIM)
add_test(NAME jit_xml_lua COMMAND RavenHello --self-test)
set_tests_properties(jit_xml_lua PROPERTIES TIMEOUT 20)
install(TARGETS RavenHello raven RUNTIME DESTINATION .)
install(FILES "${LUAJIT_ROOT}/src/lua51.dll" DESTINATION .)
install(FILES ${app_files} DESTINATION app)
install(FILES "${LUAJIT_ROOT}/COPYRIGHT" DESTINATION licenses RENAME LuaJIT-COPYRIGHT.txt)
install(FILES "${raven_SOURCE_DIR}/LICENSE" DESTINATION licenses RENAME Raven-LICENSE.txt)
install(FILES "${raven_SOURCE_DIR}/NOTICE" "${raven_SOURCE_DIR}/THIRD_PARTY.md" DESTINATION licenses)
install(DIRECTORY "${raven_SOURCE_DIR}/third_party/" DESTINATION licenses/raven-third-party
  FILES_MATCHING PATTERN "LICENSE*" PATTERN "OFL*")
