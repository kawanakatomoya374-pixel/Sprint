# loveboot: what LÖVE itself writes in Lua: paths and arguments, the event handlers, the default frame loop and the error screen.
# Part of lovelua, written for Sprint after the behaviour of LÖVE 11.5
export const TEXT = """local love = ...
local debug, print, tostring, error = debug, print, tostring, error
love.path, love.arg = {}, {}
function love.path.normalslashes(p) return p:gsub("\\\\", "/") end
function love.path.endslash(p) return p:sub(-1) == "/" and p or p .. "/" end
function love.path.abs(p)
    local q = love.path.normalslashes(p)
    return q:find("^/") ~= nil or q:find("^%a:") ~= nil
end
function love.path.getFull(p)
    p = love.path.normalslashes(p)
    if love.path.abs(p) then return p end
    local full = love.path.endslash((love.path.normalslashes(love.filesystem.getWorkingDirectory()))) .. p
    return full:match("(.-)/%.$") or full
end
function love.path.leaf(p) return (love.path.normalslashes(p):match("([^/]*)$")) end
function love.arg.getLow(a)
    local low = math.huge
    for k in pairs(a) do if type(k) == "number" and k < low then low = k end end
    return a[low], low
end
love.arg.options = {console = {a = 0}, fused = {a = 0}, game = {a = 1}}
love.arg.optionIndices = {}
function love.arg.parseOption(m, i)
    m.set = true
    if m.a > 0 then
        m.arg = {}
        for j = i, i + m.a - 1 do love.arg.optionIndices[j] = true table.insert(m.arg, arg[j]) end
    end
    return m.a
end
function love.arg.parseOptions() end
function love.arg.parseGameArguments(a)
    local out, _, low = {}, love.arg.getLow(a)
    local o = low
    for i = low, #a do
        if not love.arg.optionIndices[i] then out[o] = a[i] o = o + 1 end
    end
    return out
end
function love.createhandlers()
    local h = {quit = function() end, lowmemory = function()
        if love.lowmemory then love.lowmemory() end
        collectgarbage() collectgarbage()
    end}
    -- how many values each event brings
    for name, n in ("keypressed3 keyreleased2 textinput1 textedited3 mousemoved5 mousepressed5 mousereleased5 wheelmoved2 touchpressed6 touchreleased6 touchmoved6 joystickpressed2 joystickreleased2 joystickaxis3 joystickhat3 gamepadpressed2 gamepadreleased2 gamepadaxis3 joystickadded1 joystickremoved1 focus1 mousefocus1 visible1 threaderror2 resize2 filedropped1 directorydropped1 displayrotated2"):gmatch("(%a+)(%d)") do
        n = tonumber(n)
        h[name] = function(...)
            local f = love[name]
            if f then return f(unpack({...}, 1, n)) end
        end
    end
    love.handlers = setmetatable(h, {__index = function(_, name) error("Unknown event: " .. name) end})
end
function love.run()
    if love.load then love.load(love.arg.parseGameArguments(arg), arg) end
    if love.timer then love.timer.step() end
    local dt = 0
    return function()
        if love.event then
            love.event.pump()
            for name, a, b, c, d, e, f in love.event.poll() do
                if name == "quit" then
                    if not love.quit or not love.quit() then return a or 0 end
                end
                love.handlers[name](a, b, c, d, e, f)
            end
        end
        if love.timer then dt = love.timer.step() end
        if love.update then love.update(dt) end
        if love.graphics and love.graphics.isActive() then
            love.graphics.origin()
            love.graphics.clear(love.graphics.getBackgroundColor())
            if love.draw then love.draw() end
            love.graphics.present()
        end
        if love.timer then love.timer.sleep(0.001) end
    end
end
function love.threaderror(t, err) error("Thread error (" .. tostring(t) .. ")\\n\\n" .. err, 0) end
function love.boot() end
function love.init() end
local function printed(msg)
    print(debug.traceback("Error: " .. tostring(msg), 2))
end
function love.errorhandler(msg)
    msg = tostring(msg)
    printed(msg)
    if not love.window or not love.graphics or not love.event then return end
    if not love.window.isOpen() then
        local ok, done = pcall(love.window.setMode, 800, 600)
        if not ok or not done then return end
    end
    if love.mouse then
        love.mouse.setVisible(true) love.mouse.setGrabbed(false) love.mouse.setRelativeMode(false) love.mouse.setCursor()
    end
    if love.joystick then for _, j in ipairs(love.joystick.getJoysticks()) do j:setVibration() end end
    if love.audio then love.audio.stop() end
    love.graphics.reset()
    love.graphics.setNewFont(14)
    love.graphics.setColor(1, 1, 1)
    love.graphics.origin()
    local clean = {}
    for c in msg:gmatch(require("utf8").charpattern) do clean[#clean + 1] = c end
    clean = table.concat(clean)
    local lines = {"Error\\n", clean}
    if #clean ~= #msg then lines[#lines + 1] = "Invalid UTF-8 string in error message." end
    lines[#lines + 1] = "\\n"
    for l in (debug.traceback() .. "\\n"):gmatch("(.-)\\n") do
        lines[#lines + 1] = (l:gsub("stack traceback:", "Traceback\\n"))
    end
    local text = table.concat(lines, "\\n"):gsub("\\t", ""):gsub("%[string \\"(.-)\\"%]", "%1")
    local whole = text
    local function copy()
        if not love.system then return end
        love.system.setClipboardText(whole)
        text = text .. "\\nCopied to clipboard!"
    end
    if love.system then text = text .. "\\n\\nPress Ctrl+C or tap to copy this error" end
    return function()
        love.event.pump()
        for e, a in love.event.poll() do
            if e == "quit" or e == "keypressed" and a == "escape" then return 1 end
            if e == "keypressed" and a == "c" and love.keyboard.isDown("lctrl", "rctrl") then copy() end
            if e == "touchpressed" then
                local name = love.window.getTitle()
                if name == "" or name == "Untitled" then name = "Game" end
                local pressed = love.window.showMessageBox("Quit " .. name .. "?", "", {"OK", "Cancel", love.system and "Copy to clipboard" or nil})
                if pressed == 1 then return 1 elseif pressed == 3 then copy() end
            end
        end
        love.graphics.clear(89 / 255, 157 / 255, 220 / 255)
        love.graphics.printf(text, 70, 70, love.graphics.getWidth() - 70)
        love.graphics.present()
        if love.timer then love.timer.sleep(0.1) end
    end
end
love.errhand = love.errorhandler
"""
