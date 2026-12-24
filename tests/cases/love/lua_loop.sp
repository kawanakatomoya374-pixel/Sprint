# a game with a love.run of its own, then an error in a callback
import lovelua
print("exit", lovelua.play("tests/cases/love/loop", {backend: "headless", events: {3: [{"type": "key_down", "key": "a"}], 18: [{"type": "key_down", "key": "escape"}]}}))
try:
    lovelua.play("tests/cases/love/nothing", {backend: "headless"})
catch e:
    print(e.message)
