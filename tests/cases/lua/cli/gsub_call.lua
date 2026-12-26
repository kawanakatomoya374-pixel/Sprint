-- gsub with a function from compiled code; pieces and lengths of strings; numbers as text
local esc = {['"'] = '\\"', ["\n"] = "\\n"}
local function ec(c) return esc[c] or string.format("\\u%04x", c:byte()) end
local function quote(v) return '"' .. v:gsub('[%c"\\]', ec) .. '"' end
local n = 0
for i = 1, 400 do n = n + #quote("a\"b\n" .. i .. "\1") end
print(n, quote('x"y\n\2'))
-- what the callback gives: nil, false, a number, a string
local function pick(c) if c == "a" then return nil elseif c == "b" then return false elseif c == "c" then return 7 else return "<" .. c .. ">" end end
local function run(s) local r, k = s:gsub("%a", pick) return r, k end
local r, k
for _ = 1, 300 do r, k = run("abcd1e") end
print(r, k)
-- it fails, sometimes
local function bad(c) if c == "x" then error("no " .. c, 0) end if c == "t" then return {} end return c end
local function try(s) return (s:gsub(".", bad)) end
local good, fail = 0, 0
for i = 1, 400 do
  local ok, e = pcall(try, i % 7 == 0 and "abx" or "abc")
  if ok then good = good + 1 else fail = fail + 1; assert(e == "no x", e) end
end
print(good, fail)
for i = 1, 50 do local ok = pcall(try, "at") assert(not ok) end
-- nested, recursive, and one that lets the collector run
local function nest(s, d) return (s:gsub("%b()", function(x) return "[" .. nest(x:sub(2, -2), d + 1) .. d .. "]" end)) end
for _ = 1, 200 do r = nest("a(b(c)d)(e)", 0) end
print(r)
local function heavy(c) local t = {} for i = 1, 20 do t[i] = c .. i end return t[#t] end
local len = 0
for i = 1, 300 do len = len + #(("ab" .. i):gsub("%w", heavy)) end
print(len)
-- a coroutine around it
local co = coroutine.wrap(function() for i = 1, 200 do coroutine.yield((("k" .. i):gsub("%d", function(d) return d * 2 end))) end end)
local last for _ = 1, 200 do last = co() end
print(last)
-- the function changes for another kind of replacement
local function mixed(s, f) return (s:gsub("%w", f)) end
local out = {}
for i = 1, 300 do out[i % 3 + 1] = mixed("ab", i % 3 == 0 and ec or i % 3 == 1 and "%0%0" or {a = 1}) end
print(out[1], out[2], out[3])
-- lengths and pieces
local lit = {t = {"true", true}, f = {"false", false}}
local function word(s, i) local c = s:sub(i, i) if lit[c] then return lit[c][2], i + #lit[c][1] end local m = s:match("^-?%d+", i) return tonumber(m), i + #m end
local sum = 0
for i = 1, 500 do local v, j = word(i % 2 == 0 and "true," or "12345,", 1) sum = sum + j + (v == true and 1 or v) end
print(sum)
local function cuts(s) local t = {} for i = 1, #s do for j = i - 1, #s + 1 do t[#t + 1] = s:sub(i, j) end end return table.concat(t, ",") end
for _ = 1, 100 do r = cuts("abcd") end
print(r)
local function size(v) return #v end
for i = 1, 300 do sum = sum + size(i % 2 == 0 and "four" or {1, 2, 3}) end
print(sum)
-- a set of characters
local set = {} for c in (" \t,"):gmatch(".") do set[c] = true end
local function skip(s, i) for j = i, #s do if set[s:sub(j, j)] ~= true then return j end end return #s + 1 end
for i = 1, 300 do sum = sum + skip("  ,\tx", 1) + skip("  ", 1) + skip("", 1) end
print(sum)
for _, f in ipairs {"%.14g", "%g", "%.3g", "%10.4g", "%-10.4g|", "%+.5g", "%05g", "%#.3g", "%.0g", "%.17g"} do
  local t = {}
  for _, v in ipairs {0, -0.0, 1, 0.1, 123456789, 1e15, 1e16, 1.5e-5, 0.0001, -2.5, 1/3, 1e300, 5e-324, 1/0, -1/0, 99999.5, 999999.5} do t[#t + 1] = f:format(v) end
  print(table.concat(t, " "))
end
print(tonumber("1e1048575"), tonumber("1e1048576"), tonumber("-1e-9999999"), tonumber("0x1p1048577"), tonumber("0x1e1048577"), tonumber("1e0000000000005"))
