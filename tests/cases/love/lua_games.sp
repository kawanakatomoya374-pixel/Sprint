# what large LÖVE games turned out to need; all of the expected text but its line about the ffi is what LÖVE 11.5 itself prints
import lovelua
lovelua.play("tests/cases/love/games", {backend: "headless", frames: 9})
