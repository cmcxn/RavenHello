local mode, software, xml, png = ...
local r, ffi = raven, raven.ffi
local tested, self_test = mode ~= 0, mode == 1
local callbacks = {}
local function run()
    if tested then r.Rtest_set_deterministic(1) end
    local window = r.Rwindow_create_from_xml(xml, #xml)
    if window == r.R_INVALID_ID then
        if renderer_status and not self_test then
            local _, failed = renderer_status()
            if failed then return 10 end
        end
        return 1
    end
    if renderer_status and not self_test then
        r.Rwindow_set_title(window, software and "Mini 迅雷 - SwiftShader (CPU)" or "Mini 迅雷 - System Vulkan")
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
    local widgets = {}
    for _, name in ipairs({"url","status","task","progress","notice","add","toggle","remove"}) do
        widgets[name] = r.Rwidget_find(window,name)
        assert(widgets[name] ~= r.R_INVALID_ID,name)
    end
    local function label(name,text) r.Rlabel_set_text(widgets[name],text) end
    local api = download
    if tested then
        local tasks = {}
        api = {
            snapshot = function() return "测试模式",tasks end,
            add = function(url)
                tasks[1] = {id="9007199254740993",name=url,state=5,bytes=1,total=4,speed=1,error=0}
                return true
            end,
            command = function(action,id)
                assert(tasks[1].id == id)
                if action == "remove" then tasks = {} else tasks[1].state = 7 end
                return true
            end
        }
    elseif api then api.start() end
    local index, rows = 1, {}
    local states = {[3]="等待",[4]="正在启动",[5]="下载中",[6]="正在暂停",[7]="已暂停",[8]="已完成",[9]="失败"}
    local function refresh()
        local status = "当前平台尚未接入下载 SDK"
        if api then status, rows = api.snapshot() end
        index = math.max(1,math.min(index,#rows))
        local t = rows[index]
        label("status",status)
        label("task",t and string.format("%d / %d   %s",index,#rows,t.name) or "暂无任务")
        label("progress",t and string.format("%s   %.0f / %.0f 字节   %.0f KB/s%s",
            states[t.state] or "准备中",t.bytes,t.total,t.speed/1024,t.error ~= 0 and ("   错误 "..t.error) or "") or "")
    end
    local function act(action)
        if action == "previous" then index = index - 1
        elseif action == "next" then index = index + 1
        elseif action == "add" then
            local url = ffi.string(r.Rtext_input_get_text(widgets.url))
            if #url > 4096 or not url:match("^https://[^/%s?#]+") or url:find("[%s%c]") then
                label("notice","请输入有效的 HTTPS 地址")
            else
                local queued = api and api.add(url)
                label("notice",queued and "创建请求已提交" or "下载服务尚未就绪")
                if queued then index = 1 end
            end
        elseif rows[index] and api then
            local ok = api.command(action,rows[index].id)
            label("notice",ok and (action == "folder" and "" or "操作已提交") or "操作失败")
        end
        refresh()
    end
    for _, name in ipairs({"add","toggle","remove","folder","previous","next"}) do
        local cb = ffi.cast("RActionCallback",function()
            local ok, err = pcall(act,name)
            if not ok then label("notice",tostring(err)) end
        end)
        callbacks[name] = cb
        r.Raction_bind(name,cb,nil)
    end
    refresh()
    if tested then
        local function click(name)
            assert(r.Rtest_pump(3) ~= 0 and r.Rtest_click(widgets[name]) ~= 0)
        end
        click("add")
        assert(ffi.string(r.Rlabel_get_text(widgets.notice)) == "请输入有效的 HTTPS 地址")
        r.Rtext_input_set_text(widgets.url,"https://example.org/demo")
        click("add")
        assert(#rows == 1)
        click("toggle")
        assert(rows[1].state == 7)
        if png then assert(r.Rtest_save_png(window,png) ~= 0) end
        click("remove")
        assert(ffi.string(r.Rlabel_get_text(widgets.task)) == "暂无任务")
        return 0
    end
    while r.Rwait_frame(0.25) ~= 0 do refresh() end
    return r.Rget_exit_code()
end
jit.off(run,true)
local ok, result = pcall(run)
for name, cb in pairs(callbacks) do
    r.Raction_unbind(name)
    cb:free()
end
if not ok then error(result) end
return result
