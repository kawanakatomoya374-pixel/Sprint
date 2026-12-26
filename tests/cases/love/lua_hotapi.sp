# the calls games make thousands of times a frame, in loops hot enough to be compiled; the expected text is what LÖVE 11.5 itself prints
import lovelua
lovelua.play("tests/cases/love/hotapi", {backend: "headless", frames: 5})
