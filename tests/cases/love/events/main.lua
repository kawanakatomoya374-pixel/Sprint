for _, k in ipairs{"focus", "visible", "mousefocus", "resize", "mousemoved", "wheelmoved", "mousepressed", "mousereleased", "keypressed", "keyreleased", "directorydropped", "touchpressed", "touchmoved", "touchreleased", "displayrotated", "zork"} do
    love[k] = function(...) print(k, ...) end
end
function love.filedropped(f) print("filedropped", f:type(), f:getFilename(), f:open("r"), f:read(), f:getSize()) f:close() end
local usual, n = love.run, 0
function love.run()
    print("run")
    local step = usual()
    return function()
        n = n + 1
        if n == 5 then love.event.push("zork", 1, nil, 3) love.handlers.zork = function(...) love.zork("own", ...) end end
        if n == 8 then print(pcall(function() return love.handlers.nothing end)) return 7 end
        return step()
    end
end
function love.load(args, all) print("load", #args, args[1], all[2], love.path.leaf("/a/b.c"), love.path.getFull("/x/."), love.arg.getLow({[-3] = "a", [0] = "b"})) end
function love.update() if n == 2 then print(love.graphics.getDimensions(), love.touch.getPosition(4)) end end
