local cap = 1000
local slot, keys, vals, prev, nxt = {}, {}, {}, {}, {}
for i = 0, 1000 do keys[i] = 0; vals[i] = 0; prev[i] = 0; nxt[i] = 0 end
local used, seed, hits, sum = 0, 1, 0, 0
for it = 1, 5000000 do
  seed = (seed * 16807) % 2147483647
  local k = seed % 1500
  local s = slot[k]
  if s ~= nil then
    hits = hits + 1; sum = sum + vals[s]
    nxt[prev[s]] = nxt[s]; prev[nxt[s]] = prev[s]
  else
    if used < cap then used = used + 1; s = used
    else
      s = prev[0]; nxt[prev[s]] = nxt[s]; prev[nxt[s]] = prev[s]
      slot[keys[s]] = nil
    end
    keys[s] = k; vals[s] = k * 3; slot[k] = s
  end
  prev[s] = 0; nxt[s] = nxt[0]; prev[nxt[0]] = s; nxt[0] = s
end
print(hits, sum)
