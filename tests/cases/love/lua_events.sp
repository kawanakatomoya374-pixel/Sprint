# window events of a Lua game that wraps LÖVE's own love.run, custom events and an exit code
import lovelua
print(lovelua.play("tests/cases/love/events", {backend: "headless", args: ["one", "two"], events: {
    1: [{type: "focus", on: true}, {type: "mouse_over", on: true}, {type: "visible", on: true}, {type: "resize", w: 640, h: 360}, {type: "mouse_move", x: 5, y: 6}, {type: "mouse_move", x: 7, y: 9}],
    2: [{type: "wheel", dy: -1, dx: 2}, {type: "mouse_down", x: 7, y: 9, button: 4}, {type: "mouse_up", x: 7, y: 9, button: 4}, {type: "touch", what: "pressed", id: 4, x: 10.0, y: 20.0, pressure: 0.5},
        {type: "key_down", key: "menu", scancode: "application"}, {type: "key_up", key: "menu", scancode: "application"}],
    3: [{type: "touch", what: "moved", id: 4, x: 11.0, y: 22.0}, {type: "touch", what: "released", id: 4}, {type: "displayrotated", orientation: "landscape"},
        {type: "drop", path: "tests/cases/love/events/drop.txt", directory: false}, {type: "drop", path: "/some/dir", directory: true}]}}))
