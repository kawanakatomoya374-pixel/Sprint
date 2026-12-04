local bit = require("bit")
local band, bor, bxor, rshift, lshift = bit.band, bit.bor, bit.bxor, bit.rshift, bit.lshift
local K = {1116352408, 1899447441, 3049323471, 3921009573, 961987163, 1508970993, 2453635748, 2870763221, 3624381080, 310598401, 607225278, 1426881987, 1925078388, 2162078206, 2614888103, 3248222580, 3835390401, 4022224774, 264347078, 604807628, 770255983, 1249150122, 1555081692, 1996064986, 2554220882, 2821834349, 2952996808, 3210313671, 3336571891, 3584528711, 113926993, 338241895, 666307205, 773529912, 1294757372, 1396182291, 1695183700, 1986661051, 2177026350, 2456956037, 2730485921, 2820302411, 3259730800, 3345764771, 3516065817, 3600352804, 4094571909, 275423344, 430227734, 506948616, 659060556, 883997877, 958139571, 1322822218, 1537002063, 1747873779, 1955562222, 2024104815, 2227730452, 2361852424, 2428436474, 2756734187, 3204031479, 3329325298}
local function u(x) if x < 0 then return x + 4294967296 end return x end
local function rotr(x, n) return bit.ror(x, n) end
local function block(h, w)
  for i = 16, 63 do
    local s0 = bxor(rotr(w[i-15], 7), rotr(w[i-15], 18), rshift(w[i-15], 3))
    local s1 = bxor(rotr(w[i-2], 17), rotr(w[i-2], 19), rshift(w[i-2], 10))
    w[i] = bit.tobit(w[i-16] + s0 + w[i-7] + s1)
  end
  local a, b, c, d, e, f, g, hh = h[0], h[1], h[2], h[3], h[4], h[5], h[6], h[7]
  for i = 0, 63 do
    local S1 = bxor(rotr(e, 6), rotr(e, 11), rotr(e, 25))
    local ch = bxor(band(e, f), band(bit.bnot(e), g))
    local t1 = bit.tobit(hh + S1 + ch + K[i+1] + w[i])
    local S0 = bxor(rotr(a, 2), rotr(a, 13), rotr(a, 22))
    local maj = bxor(band(a, b), band(a, c), band(b, c))
    local t2 = bit.tobit(S0 + maj)
    hh = g; g = f; f = e; e = bit.tobit(d + t1); d = c; c = b; b = a; a = bit.tobit(t1 + t2)
  end
  h[0] = bit.tobit(h[0] + a); h[1] = bit.tobit(h[1] + b); h[2] = bit.tobit(h[2] + c); h[3] = bit.tobit(h[3] + d)
  h[4] = bit.tobit(h[4] + e); h[5] = bit.tobit(h[5] + f); h[6] = bit.tobit(h[6] + g); h[7] = bit.tobit(h[7] + hh)
end
local h = {[0]=1779033703, 3144134277, 1013904242, 2773480762, 1359893119, 2600822924, 528734635, 1541459225}
for i = 0, 7 do h[i] = bit.tobit(h[i]) end
local w = {}
for i = 0, 63 do w[i] = 0 end
for n = 0, 19999 do
  for i = 0, 15 do w[i] = bit.tobit((n * 16 + i) * 2654435761 % 4294967296) end
  block(h, w)
end
print(u(h[0]), u(h[7]))
