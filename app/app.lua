local mode, software, xml, png = ...
local r = raven
local ffi = r.ffi
local tested, self_test = mode ~= 0, mode == 1
local callback
local function run()
    if tested then r.Rtest_set_deterministic(1) end
    local window = r.Rwindow_create_from_xml(xml, #xml)
    if window == r.R_INVALID_ID then
        if not renderer_status then return 1 end
        local _, backend_error = renderer_status()
        return (not self_test and backend_error) and 10 or 1
    end
    local label = r.Rwidget_find(window, "message")
    local button = r.Rwidget_find(window, "hello")
    assert(label ~= r.R_INVALID_ID and button ~= r.R_INVALID_ID, "missing XML widgets")
    local failed = false
    callback = ffi.cast("RActionCallback", function()
        local ok, message = pcall(hello_click)
        if not ok or type(message) ~= "string" then
            failed, message = true, "Lua callback failed"
        end
        r.Rlabel_set_text(label, message)
    end)
    r.Raction_bind("hello.run", callback, nil)
    if renderer_status and not self_test then
        r.Rwindow_set_title(window, software and "Raven Hello LuaJIT - SwiftShader (CPU)" or "Raven Hello LuaJIT - System Vulkan")
        local _, _, start = renderer_status()
        while true do
            local ready, backend_error, now = renderer_status()
            if ready then break end
            if backend_error or now - start >= 10000 then return 10 end
            if r.Rwait_frame(0.05) == 0 then
                local _, error_after_frame = renderer_status()
                return error_after_frame and 10 or (tested and 1 or r.Rget_exit_code())
            end
        end
    end
    if tested then
        local function expect(text)
            assert(r.Rtest_pump(3) ~= 0 and ffi.string(r.Rlabel_get_text(label)) == text, text)
        end
        expect("Hello, Raven!")
        assert(r.Rtest_click(button) ~= 0)
        expect("Hello from Lua!  #1")
        assert(r.Rtest_click(button) ~= 0)
        expect("Hello from Lua!  #2")
        if png then assert(r.Rtest_save_png(window, png) ~= 0, "failed to save render") end
        return failed and 1 or 0
    end
    while r.Rwait_frame(-1.0) ~= 0 do end
    return failed and 1 or r.Rget_exit_code()
end
-- Rtest_click can invoke a Lua FFI callback synchronously.
jit.off(run, true)
local ok, result = pcall(run)
if callback then
    r.Raction_unbind("hello.run")
    callback:free()
end
if not ok then error(result) end
return result
