# examples/love/shadows: 3D with depth, a shadow map and a cube of distances, drawn without a graphics card
import lovelua
const HEX = "0123456789abcdef"
func hex(v):
    return HEX[v & 15:(v & 15) + 1]
let seen = []
func shot(n, c):
    for y in range(20, 480, 40):
        let row = ""
        for x in range(20, 640, 40):
            let p = c.argb(x, y)
            row ..= hex(p >> 20) .. hex(p >> 12) .. hex(p >> 4) .. " "
        seen.append(row.trim())
lovelua.play("examples/love/shadows", {backend: "headless", frames: 1, on_frame: shot})
for l in seen:
    print(l)
