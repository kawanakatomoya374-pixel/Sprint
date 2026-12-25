-- one-character pieces, bytes and string methods in loops that get compiled, with the edges in between
local texts = {"hello", "", "a", "\0\255x", ("ab"):rep(40), "caf\195\169"}
local function chars(s, extra)
  local r = {}
  for i = 1 - extra, #s + extra do r[#r + 1] = s:sub(i, i) end
  return r
end
local function sum(s, extra)
  local n = 0
  for i = 1, #s + extra do n = n + (s:byte(i) or 1000) end
  return n
end
local total, len = 0, 0
for k = 1, 400 do
  for q, s in ipairs(texts) do
    local extra = k % 50 == 0 and 2 or 0
    local r = chars(s, extra)
    if extra == 0 and table.concat(r) ~= s then error("chars " .. q) end
    len = len + #r + #table.concat(r)
    total = total + sum(s, extra)
  end
end
print(total, len)
-- a trie: tables keyed by characters
local root = {}
for w in ("the then there and an ant any answer"):gmatch("%a+") do
  local n = root
  for i = 1, #w do local c = w:sub(i, i); n[c] = n[c] or {}; n = n[c] end
  n.word = w
end
local hits = 0
for _ = 1, 300 do
  for _, w in ipairs{"the", "them", "an", "answer", "x", ""} do
    local n = root
    for i = 1, #w do n = n[w:sub(i, i)]; if not n then break end end
    if n and n.word then hits = hits + 1 end
  end
end
print(hits)
-- the library changes under compiled code
local function up(s) local n = 0; for i = 1, 200 do n = n + #s:up2() end; return n end
string.up2 = function(s) return s .. "!" end
print(up("ab"), up("ab"))
string.up2 = function(s) return s end
print(up("ab"))
string.up2 = nil
print((pcall(up, "ab")))
local old = string.sub
string.sub = function(s, i, j) return "<" .. old(s, i, j) .. ">" end
print(table.concat(chars("abc", 0)))
string.sub = old
print(table.concat(chars("abc", 0)))
-- numbers as positions and as texts, results of several values
local v = {}
for i = 1, 100 do v[#v + 1] = (("12345"):sub(i % 5 + 1.0, i % 5 + 1)) .. ("12345"):sub(-2, -2) .. string.sub(12345, "2", 2) end
print(table.concat(v))
local function two(i) if i % 40 == 0 then return end return i, i end
local c = 0
for i = 1, 400 do local x = two(i); c = c + (x or 0) end
print(c, (pcall(string.sub)), (pcall(function() for i = 1, 100 do local s = i < 90 and "x" or {}; s:sub(1, 1) end end)))
