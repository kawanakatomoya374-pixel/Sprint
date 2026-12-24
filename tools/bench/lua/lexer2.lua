local byte, sub = string.byte, string.sub
local function run()
  local src = "let total = price * (qty + 12) - discount / 3.5 ; if total >= limit then print total end "
  local kw = {["let"] = 1, ["if"] = 1, ["then"] = 1, ["print"] = 1, ["end"] = 1}
  local n, sum = #src, 0
  for r = 1, 20000 do
    local toks, nt, i = {}, 0, 1
    while i <= n do
      local c = byte(src, i)
      if c == 32 then i = i + 1
      elseif (c >= 97 and c <= 122) or c == 95 then
        local j = i
        while j <= n and byte(src, j) >= 97 and byte(src, j) <= 122 do j = j + 1 end
        local w = sub(src, i, j - 1)
        nt = nt + 1
        toks[nt] = {kind = kw[w] and "kw" or "id", text = w}
        i = j
      elseif c >= 48 and c <= 57 then
        local j = i
        while j <= n and ((byte(src, j) >= 48 and byte(src, j) <= 57) or byte(src, j) == 46) do j = j + 1 end
        nt = nt + 1
        toks[nt] = {kind = "num", text = sub(src, i, j - 1)}
        i = j
      else
        nt = nt + 1
        toks[nt] = {kind = "op", text = sub(src, i, i)}
        i = i + 1
      end
    end
    for k = 1, nt do
      local t = toks[k]
      if t.kind == "kw" then sum = sum + #t.text
      elseif t.kind == "id" then sum = sum + 2
      else sum = sum + 1 end
    end
  end
  print(sum)
end
run()
