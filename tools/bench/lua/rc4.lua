local function rc4_init(S, key)
  for i = 0, 255 do S[i] = i end
  local j = 0
  for i = 0, 255 do
    j = (j + S[i] + key[i % #key + 1]) % 256
    S[i], S[j] = S[j], S[i]
  end
end
local function rc4_run(S, n)
  local i, j, acc = 0, 0, 0
  for k = 1, n do
    i = (i + 1) % 256
    j = (j + S[i]) % 256
    S[i], S[j] = S[j], S[i]
    acc = (acc * 31 + S[(S[i] + S[j]) % 256]) % 16777216
  end
  return acc
end
local S = {}
for i = 0, 255 do S[i] = 0 end
local key = {11, 22, 33, 44, 55, 66, 77, 88}
local total = 0
for r = 1, 40 do rc4_init(S, key); total = (total + rc4_run(S, 200000)) % 16777216 end
print(total)
