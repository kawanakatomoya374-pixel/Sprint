-- Breakout for LÖVE 11: sprint love examples/love/breakout
-- Left / right or the mouse move the paddle, space or a click starts, escape quits.
local Ball = require "ball"

local W, H = love.graphics.getDimensions()
local paddle, ball, bricks, sparks
local state, score, lives, best = "ready", 0, 3, 0
local colors = {{0.90, 0.30, 0.35}, {0.95, 0.60, 0.25}, {0.95, 0.85, 0.35}, {0.40, 0.80, 0.45}, {0.35, 0.60, 0.95}}

-- the sounds are made here: short square waves, and a quiet bass line that loops while the ball is in play
local function tone(freqs, step, volume)
    local rate = 44100
    local n = math.floor(rate * step)
    local data = love.sound.newSoundData(n * #freqs, rate, 16, 1)
    for k, f in ipairs(freqs) do
        for i = 0, n - 1 do
            local fade = math.min(1, i / 200, (n - i) / 800)
            local v = (i * f / rate) % 1 < 0.5 and 1 or -1
            data:setSample((k - 1) * n + i, f > 0 and v * volume * fade or 0)
        end
    end
    return love.audio.newSource(data, "static")
end
local sounds, music

local function play(name)
    sounds[name]:stop()
    sounds[name]:play()
end

local function reset_ball()
    ball = Ball.new(paddle.x + paddle.w / 2, paddle.y - 10)
    state = "ready"
end

local function new_game()
    paddle = {x = W / 2 - 50, y = H - 40, w = 100, h = 12, speed = 480}
    bricks = {}
    for row = 1, 5 do
        for col = 1, 10 do
            bricks[#bricks + 1] = {x = 22 + (col - 1) * 60, y = 50 + row * 24, w = 56, h = 20, color = colors[row], points = (6 - row) * 10}
        end
    end
    score, lives = 0, 3
    reset_ball()
end

local function burst(x, y, color)
    sparks:setColors(color[1], color[2], color[3], 1, color[1], color[2], color[3], 0)
    sparks:setPosition(x, y)
    sparks:emit(14)
end

function love.load()
    love.graphics.setBackgroundColor(0.07, 0.08, 0.13)
    love.graphics.setFont(love.graphics.newFont(16))
    local dot = love.image.newImageData(4, 4)
    dot:mapPixel(function() return 1, 1, 1, 1 end)
    sparks = love.graphics.newParticleSystem(love.graphics.newImage(dot), 256)
    sparks:setParticleLifetime(0.3, 0.7)
    sparks:setSpeed(40, 160)
    sparks:setSpread(math.pi * 2)
    sparks:setLinearAcceleration(0, 200, 0, 300)
    sounds = {brick = tone({880, 1320}, 0.04, 0.25), paddle = tone({440}, 0.06, 0.25), wall = tone({220}, 0.03, 0.2),
              lost = tone({330, 262, 196}, 0.14, 0.25), won = tone({523, 659, 784, 1047}, 0.12, 0.25)}
    music = tone({110, 0, 110, 131, 0, 131, 147, 0, 98, 0, 98, 123}, 0.18, 0.07)
    music:setLooping(true)
    best = tonumber(love.filesystem.read("best.txt") or "") or 0
    new_game()
end

function love.update(dt)
    dt = math.min(dt, 1 / 30)
    local move = 0
    if love.keyboard.isDown("left", "a") then move = move - 1 end
    if love.keyboard.isDown("right", "d") then move = move + 1 end
    paddle.x = math.max(0, math.min(W - paddle.w, paddle.x + move * paddle.speed * dt))
    sparks:update(dt)
    if state ~= "play" then
        ball.x = paddle.x + paddle.w / 2
        return
    end
    ball:update(dt)
    if ball.x < ball.r and ball.vx < 0 or ball.x > W - ball.r and ball.vx > 0 then
        ball.vx = -ball.vx
        play("wall")
    end
    if ball.y < ball.r and ball.vy < 0 then
        ball.vy = -ball.vy
        play("wall")
    end
    if ball.vy > 0 and ball:hit(paddle) then
        play("paddle")
        ball.vx = (ball.x - paddle.x - paddle.w / 2) * 6
        ball.vy = -math.min(420, math.abs(ball.vy) * 1.03)
    end
    for i = #bricks, 1, -1 do
        local b = bricks[i]
        if ball:hit(b) then
            table.remove(bricks, i)
            score = score + b.points
            play("brick")
            burst(b.x + b.w / 2, b.y + b.h / 2, b.color)
            break
        end
    end
    if #bricks == 0 then
        state = "won"
        play("won")
        music:stop()
    end
    if ball.y > H + 20 then
        lives = lives - 1
        play("lost")
        music:stop()
        if lives == 0 then state = "lost" else reset_ball() end
    end
    if (state == "won" or state == "lost") and score > best then
        best = score
        love.filesystem.write("best.txt", tostring(best))
    end
end

function love.draw()
    for _, b in ipairs(bricks) do
        love.graphics.setColor(b.color)
        love.graphics.rectangle("fill", b.x, b.y, b.w, b.h, 4, 4)
    end
    love.graphics.setColor(1, 1, 1)
    love.graphics.draw(sparks)
    love.graphics.setColor(0.8, 0.85, 1)
    love.graphics.rectangle("fill", paddle.x, paddle.y, paddle.w, paddle.h, 6, 6)
    ball:draw()
    love.graphics.setColor(1, 1, 1)
    love.graphics.print(("Score %d   Best %d"):format(score, best), 20, 16)
    love.graphics.printf("Lives " .. lives, 0, 16, W - 20, "right")
    local text = ({ready = "Tap or press space", won = "You win! Tap to play again", lost = "Game over. Tap to play again"})[state]
    if text then love.graphics.printf(text, 0, H / 2 + 40, W, "center") end
end

function love.mousemoved(x)
    paddle.x = math.max(0, math.min(W - paddle.w, x - paddle.w / 2))
end

function love.mousepressed()   -- a click or a tap starts the ball, as space does
    love.keypressed("space")
end

function love.keypressed(key)
    if key == "escape" then
        love.event.quit()
    elseif key == "space" then
        if state == "won" or state == "lost" then new_game() end
        state = "play"
        music:play()
    end
end
