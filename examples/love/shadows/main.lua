-- 3D for LÖVE 11: sprint love examples/love/shadows
-- A sun with a shadow map (soft edges) and a lamp that casts shadows in all directions (a cube of distances).
-- Arrows or the mouse with a button held turn the camera, the wheel zooms, space stops the time, escape quits.
local mat4 = require "mat4"
local shapes = require "shapes"
local g = love.graphics

local SUN_SIZE, LAMP_SIZE = 1024, 256
local sun_map, lamp_map, lamp_depth, checks
local sun_pass, lamp_pass, light
local cube, ball
local time, stopped = 0, false
local turn, height, distance = 0.4, 0.55, 8.5
local sun = {mat4.normalize(0.5, 1, 0.35)}
local objects = {}

-- the directions of the six sides of a cube texture, and what is up there
local sides = {{{1, 0, 0}, {0, -1, 0}}, {{-1, 0, 0}, {0, -1, 0}}, {{0, 1, 0}, {0, 0, 1}}, {{0, -1, 0}, {0, 0, -1}}, {{0, 0, 1}, {0, -1, 0}}, {{0, 0, -1}, {0, -1, 0}}}

function love.load()
    sun_pass = g.newShader([[
        uniform mat4 view; uniform mat4 model;
        vec4 position(mat4 m, vec4 p) { return view * model * p; }]], [[
        void effect() { love_PixelColor = vec4(1.0); }]])
    lamp_pass = g.newShader([[
        uniform mat4 view; uniform mat4 model; varying vec3 at;
        vec4 position(mat4 m, vec4 p) { vec4 w = model * p; at = w.xyz; return view * w; }]], [[
        varying vec3 at; uniform vec3 lamp;
        vec4 effect(vec4 c, Image t, vec2 uv, vec2 xy) { return vec4(distance(at, lamp) / 20.0, 0.0, 0.0, 1.0); }]])
    light = g.newShader([[
        uniform mat4 view; uniform mat4 model; uniform mat4 sun_view;
        attribute vec3 VertexNormal;
        varying vec3 at; varying vec3 normal; varying vec4 in_sun;
        vec4 position(mat4 m, vec4 p) {
            vec4 w = model * p;
            at = w.xyz;
            normal = mat3(model) * VertexNormal;
            in_sun = sun_view * w;
            return view * w;
        }]], [[
        varying vec3 at; varying vec3 normal; varying vec4 in_sun;
        uniform sampler2DShadow sun_map; uniform samplerCube lamp_map;
        uniform vec3 sun; uniform vec3 lamp; uniform vec3 eye; uniform float texel;
        float sunlight(vec3 n) {
            vec3 q = in_sun.xyz * 0.5 + 0.5;
            float bias = max(0.004 * (1.0 - dot(n, sun)), 0.0015), sum = 0.0;
            for (int i = -1; i <= 1; i++)
                for (int j = -1; j <= 1; j++) sum += shadow2D(sun_map, vec3(q.xy + vec2(float(i), float(j)) * texel, q.z - bias)).r;
            return sum / 9.0;
        }
        vec4 effect(vec4 c, Image t, vec2 uv, vec2 xy) {
            vec3 n = normalize(normal), v = normalize(eye - at), to_lamp = lamp - at;
            float far = length(to_lamp);
            float a = max(dot(n, sun), 0.0) * sunlight(n);
            float b = max(dot(n, to_lamp / far), 0.0) / (1.0 + 0.15 * far * far);
            if (textureCube(lamp_map, -to_lamp).r * 20.0 < far - 0.08) b = 0.0;
            float shine = pow(max(dot(n, normalize(sun + v)), 0.0), 32.0) * a;
            vec4 base = Texel(t, uv) * c;
            return vec4(base.rgb * (0.12 + 0.75 * a + vec3(1.0, 0.6, 0.3) * 2.5 * b) + vec3(0.4) * shine, base.a);
        }]])
    cube, ball = shapes.cube(), shapes.sphere(24)

    sun_map = g.newCanvas(SUN_SIZE, SUN_SIZE, {format = "depth24", readable = true})
    sun_map:setDepthSampleMode("gequal")      -- 1 where the depth in the map is not less than the one asked for
    sun_map:setFilter("linear", "linear")
    lamp_map = g.newCanvas(LAMP_SIZE, LAMP_SIZE, {type = "cube", format = "r32f"})
    lamp_map:setFilter("nearest", "nearest")
    lamp_depth = g.newCanvas(LAMP_SIZE, LAMP_SIZE, {format = "depth24"})

    local d = love.image.newImageData(64, 64)
    d:mapPixel(function(x, y)
        local k = (math.floor(x / 8) + math.floor(y / 8)) % 2 == 0 and 1 or 0.65
        return k, k, k, 1
    end)
    checks = g.newImage(d, {mipmaps = true})
    checks:setWrap("repeat", "repeat")
    cube:setTexture(checks)
    ball:setTexture(checks)
end

local function arrange(t)
    objects = {
        {cube, mat4.place(0, -1.1, 0, 6, 0.3, 6), {0.70, 0.75, 0.80}},
        {cube, mat4.place(-2, 0.2, -1, 0.9, 0.9, 0.9, t + 0.5), {0.90, 0.40, 0.30}},
        {ball, mat4.place(1.6, 0.4 + 0.2 * math.sin(t * 2), -1.2, 1, 1, 1, t), {0.30, 0.70, 0.95}},
        {ball, mat4.place(0.2, -0.2, 1.6, 0.6, 0.6, 0.6), {0.95, 0.85, 0.40}},
        {cube, mat4.place(2.4, -0.4, 1.6, 0.4, 0.4, 0.4, 0.3 - t), {0.50, 0.90, 0.50}}
    }
end

local function draw_all(shader)
    for _, o in ipairs(objects) do
        shader:send("model", o[2])
        g.setColor(o[3])
        g.draw(o[1])
    end
end

function love.update(dt)
    if not stopped then time = time + dt end
    local down = love.keyboard.isDown
    turn = turn + ((down "right" and 1 or 0) - (down "left" and 1 or 0)) * dt * 1.5
    height = math.max(0.05, math.min(1.5, height + ((down "up" and 1 or 0) - (down "down" and 1 or 0)) * dt))
end

function love.draw()
    arrange(time)
    local lamp = {math.sin(time) * 0.8, 1.9, 0.4}
    g.setDepthMode("lequal", true)

    -- what the sun sees
    local sun_view = mat4.mul(mat4.orthographic(9, 1, 30), mat4.view({sun[1] * 15, sun[2] * 15, sun[3] * 15}, -sun[1], -sun[2], -sun[3], {0, 1, 0}))
    g.setCanvas({depthstencil = sun_map})
    g.clear()
    g.setShader(sun_pass)
    sun_pass:send("view", sun_view)
    draw_all(sun_pass)

    -- how far everything is from the lamp
    local wide = mat4.perspective(math.pi / 2, 1, 0.05, 40)
    g.setShader(lamp_pass)
    lamp_pass:send("lamp", lamp)
    for i, side in ipairs(sides) do
        g.setCanvas({{lamp_map, face = i}, depthstencil = lamp_depth})
        g.clear(1, 1, 1, 1)
        lamp_pass:send("view", mat4.mul(wide, mat4.view(lamp, side[1][1], side[1][2], side[1][3], side[2])))
        draw_all(lamp_pass)
    end

    -- the picture
    local eye = {math.sin(turn) * math.cos(height) * distance, math.sin(height) * distance, math.cos(turn) * math.cos(height) * distance}
    g.setCanvas()
    g.clear(0.35, 0.5, 0.7)
    g.setShader(light)
    light:send("view", mat4.mul(mat4.perspective(math.rad(50), g.getWidth() / g.getHeight(), 0.1, 60), mat4.view(eye, -eye[1], -0.2 - eye[2], -eye[3], {0, 1, 0})))
    light:send("sun_view", sun_view)
    light:send("sun_map", sun_map)
    light:send("lamp_map", lamp_map)
    light:send("sun", sun)
    light:send("lamp", lamp)
    light:send("eye", eye)
    light:send("texel", 1 / SUN_SIZE)
    draw_all(light)

    g.setShader()
    g.setDepthMode()
    g.setColor(1, 1, 1)
    g.print(love.timer.getFPS() .. " fps", 8, 8)
end

function love.mousemoved(x, y, dx, dy)
    if love.mouse.isDown(1) then
        turn = turn - dx * 0.01
        height = math.max(0.05, math.min(1.5, height + dy * 0.01))
    end
end

function love.wheelmoved(x, y) distance = math.max(4, math.min(20, distance - y)) end

function love.keypressed(key)
    if key == "escape" then love.event.quit() elseif key == "space" then stopped = not stopped end
end
