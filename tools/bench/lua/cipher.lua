local function crypt(data, key, dir)
  local out, k = {}, #key
  for i = 1, #data do
    local c = data[i]
    if c >= 97 and c <= 122 then c = 97 + (c - 97 + dir * (key[(i - 1) % k + 1] - 97) + 26) % 26 end
    out[i] = c
  end
  return out
end
local function bytes(s) local t = {} for i = 1, #s do t[i] = s:byte(i) end return t end
local text = bytes(string.rep("the quick brown fox jumps over the lazy dog. ", 500))
local key = bytes("lemon")
local check = 0
for rep = 0, 199 do
  local enc = crypt(text, key, 1)
  local dec = crypt(enc, key, -1)
  check = check + enc[rep + 1] + dec[rep + 1]
end
local d = crypt(crypt(text, key, 1), key, -1)
local parts = {}
for i = 1, #d do parts[i] = string.char(d[i]) end
local s = table.concat(parts)
print(check, #s, s:sub(1, 9))
