local mode, software, xml, png, skin = ...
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
    local ids = setmetatable({}, {__index=function(table,key)
        local id = r.Rwidget_find(window,key)
        assert(id ~= r.R_INVALID_ID,key)
        table[key] = id
        return id
    end})
    local function show(key,visible)
        r.Rwidget_set_visibility(ids[key],visible and r.R_VISIBLE or r.R_COLLAPSED)
    end
    local function label(key,text) r.Rlabel_set_text(ids[key],text) end
    local texture = r.Rtexture_create(skin,#skin)
    assert(texture ~= r.R_INVALID_ID,"skin.png")
    local function region(key,x,y,w,h)
        local image = ids[key]
        r.Rimage_set_texture(image,texture)
        r.Rimage_set_region(image,x/600,y/900,(x+w)/600,(y+h)/900)
    end
    region("background",0,0,600,445)
    region("bird",0,506,47,43)
    region("panel",48,506,432,190)
    region("menuBg",48,506,432,190)
    for i=1,5 do region("card"..i,0,446,586,58) end
    local api, mock = download, {}
    if tested then
        api = {
            snapshot=function() return "模拟运行",mock end,
            add=function(url)
                table.insert(mock,1,{id=url,url=url,name=url:match("([^/]+)$"),state=5,total=104857600,bytes=38797312,speed=1048576,error=0})
                return true
            end,
            command=function(action,id)
                for i,t in ipairs(mock) do
                    if t.id == id then
                        if action == "remove" then table.remove(mock,i)
                        elseif action == "toggle" then t.state=t.state==5 and 7 or 5 end
                        return true
                    end
                end
            end
        }
    elseif api then api.start() end
    local rows,page,panel,notice = {},1,nil,""
    local states = {[3]="等待",[4]="正在启动",[5]="下载中",[6]="正在暂停",[7]="已暂停",[8]="已完成",[9]="失败"}
    local function refresh()
        local status = "当前平台尚未接入下载 SDK"
        if api then status,rows=api.snapshot() end
        page=math.max(1,math.min(page,math.ceil(#rows/5)))
        show("empty",#rows==0)
        show("dialog",panel=="dialog")
        show("menuPanel",panel=="menu")
        for i=1,5 do
            local t=rows[(page-1)*5+i]
            show("row"..i,t~=nil)
            if t then
                local p=t.total>0 and math.min(100,math.floor(t.bytes*100/t.total)) or 0
                region("ring"..i,(p%18)*32,700+math.floor(p/18)*32,32,32)
                label("pct"..i,t.total>0 and p.."%" or "--")
                label("name"..i,t.name)
                label("detail"..i,string.format("%s   %.1f / %.1f MB   %.0f KB/s",states[t.state] or "准备中",t.bytes/1048576,t.total/1048576,t.speed/1024))
                r.Rbutton_set_text(ids["toggle"..i],t.state==5 and "暂停" or "继续")
                r.Rwidget_set_enabled(ids["toggle"..i],t.state~=8 and 1 or 0)
            end
        end
        label("status",string.format("%s   ·   %d 项任务   %s",status,#rows,notice))
    end
    local function act(key)
        if key=="minimize" then r.Rwindow_minimize(window); return end
        if key=="close" or key=="exit" then r.Rwindow_close(window); return end
        if panel=="dialog" and key~="add" and key~="cancel" then return end
        if panel=="menu" and key~="menu" and key~="about" and key~="exit" then return end
        if key=="new" then panel="dialog"; label("error","")
        elseif key=="menu" then panel=panel~="menu" and "menu" or nil
        elseif key=="about" then notice="迅雷精简版 · Raven"; panel=nil
        elseif key=="cancel" then panel=nil
        elseif key=="prev" then page=page-1
        elseif key=="next" then page=page+1
        elseif key=="clear" then
            local idsToRemove={}
            for _,t in ipairs(rows) do if t.state==8 then table.insert(idsToRemove,t.id) end end
            for _,id in ipairs(idsToRemove) do api.command("remove",id) end
        elseif key=="add" then
            local url=ffi.string(r.Rtext_input_get_text(ids.url))
            if #url>4096 or not url:match("^https://[^/%s?#]+") or url:find("[%s%c]") then
                label("error","请输入有效的 HTTPS 地址")
            elseif api and api.add(url,ffi.string(r.Rtext_input_get_text(ids.path))) then
                panel=nil; page=1; notice="创建请求已提交"
            else label("error","下载服务尚未就绪") end
        else
            local action,n=key:match("^(%a+)(%d+)$")
            local t=n and rows[(page-1)*5+tonumber(n)]
            if t and action=="copy" then
                if t.url then r.Rclipboard_set_text(t.url); notice="链接已复制" end
            elseif t then notice=api.command(action,t.id) and "操作已提交" or "操作失败" end
        end
        refresh()
    end
    local keys={"minimize","close","new","menu","about","exit","cancel","prev","next","clear","add"}
    for i=1,5 do
        for _,name in ipairs({"toggle","copy","folder","remove"}) do table.insert(keys,name..i) end
    end
    for _,key in ipairs(keys) do
        callbacks[key]=ffi.cast("RActionCallback",function()
            local ok,err=pcall(act,key)
            if not ok then label("status",tostring(err)) end
        end)
        r.Raction_bind(key,callbacks[key],nil)
    end
    refresh()
    if tested then
        local function click(key)
            assert(r.Rtest_pump(3)~=0 and r.Rtest_click(ids[key])~=0,key)
        end
        click("new"); click("add")
        assert(ffi.string(r.Rlabel_get_text(ids.error))=="请输入有效的 HTTPS 地址")
        r.Rtext_input_set_text(ids.url,"https://example.org/RavenHello-windows-x64.zip")
        click("add"); click("toggle1"); assert(mock[1].state==7)
        api.add("https://example.org/MiniThunder-source.zip"); mock[1].state=8; mock[1].bytes=mock[1].total; mock[1].speed=0
        api.add("https://example.org/RavenSDK.zip"); mock[3].speed=0
        notice=""; refresh(); assert(r.Rtest_pump(3)~=0)
        if png then assert(r.Rtest_save_png(window,png)~=0) end
        click("clear"); assert(#rows==2)
        click("remove1"); click("remove1")
        assert(#rows==0 and ffi.string(r.Rlabel_get_text(ids.empty))=="暂无任务")
        return 0
    end
    while r.Rwait_frame(0.25)~=0 do refresh() end
    return r.Rget_exit_code()
end
jit.off(run,true)
local ok,result=pcall(run)
for key,cb in pairs(callbacks) do r.Raction_unbind(key); cb:free() end
if not ok then error(result) end
return result
