# LÖVE games written in Lua, without a window: a game with conf.lua and a module, one with its own love.run, and the example
import lovelua
import love
func key(n, k):
    return {(n): [{"type": "key_down", "key": k}], (n + 25): [{"type": "key_up", "key": k}]}
func look(points):
    func seen(n, c):
        if n in points:
            let [x, y] = points[n]
            let v = c.argb(x, y)
            print(f"frame {n} at {x},{y}: {v >> 16 & 255} {v >> 8 & 255} {v & 255}")
    return seen
print("exit", lovelua.play("tests/cases/love/game", {backend: "headless", frames: 30, args: ["x"], on_frame: look({10: [80, 66], 12: [26, 14]}),
    events: key(5, "a") + key(20, "escape")}))
