-- loops whose traces go on in one another in the middle of an iteration (programs of tools/luapathfuzz.py)
do
local floor = math.floor
local function cl(v) if v > 1e6 or v < -1e6 then return v * 1e-7 end return v end
local A, B = {}, {}
A.__index = A  B.__index = B
function A:val(q) return self.n + q % 8 end
function B:val(q) return self.n - q % 9 end
local cnt = 0
local arr, mix, es = {}, {}, {}
for i = 1, 16 do arr[i] = i * 7 % 23 ; mix[i] = i % 3 == 0 and i or i + 0.5 end
for i = 1, 7 do es[i] = setmetatable({n = i, x = i * 0.75, kind = ('abc'):sub(i % 3 + 1, i % 3 + 1), on = i % 2 == 0}, i % 4 == 0 and A or B) end
local function run(m)
  local i0 = 17
  local i1 = 29
  local f0 = 7.25
  local f1 = 0.5
  local f2 = 1.5
  local o0 = es[3]
  for q = 1, m do
   for k = 1, #es do
    local e = es[k]
    local t1 = i1
    f0 = cl(o0.x)
    f0 = cl(o0.x)
    if e.kind == 'c' then
      f0 = cl(e.x)
      i1, i0 = i0, i1
      e.n = ((k - o0.n)) % 1000003
      e.n = (o0.n) % 1000003
    elseif o0.x < f1 then
      f0, f2 = f2, f0
      if e.on then
        e.on = not e.on
        arr[o0.n % 16 + 1] = ((math.floor(f1) + i0)) % 1009
      elseif f1 > o0.x then
        if e.kind == 'c' then
          e.n = (((i1 % 11) + 40)) % 1000003
        end
      end
      if (f1 - f1) >= (f1 + 0.5) then
        i1 = ((k % 5)) % 1000003
        cnt = cnt + 1
        i0 = k + e:val(i0)
        if 29 % 4 == 4 then
          f1 = cl(f0)
          e.n = (o0.n) % 1000003
          i1, i0 = i0, i1
          i1, i0 = i0, i1
        elseif e.on then
          i0, i1 = i1, i0
          local t2 = math.floor(e.x)
        else
          i1 = (i1) % 1000003
          if e.on then
            i1, i0 = i0, i1
          else
            e.x = cl(o0.x)
            e.x = cl(mix[math.floor(f2) % 16 + 1])
          end
          local t3 = mix[arr[i1 % 16 + 1] % 16 + 1]
        end
      end
    elseif k % 2 < 3 then
      o0 = es[e.n % #es + 1]
      if 0.5 <= f1 then
        f2 = cl(f0)
        i1 = (math.floor((e.x + f0))) % 1000003
        if not e.on then
          i0 = ((i0 % 11)) % 1000003
          arr[i0 % 16 + 1] = (math.floor((e.x + 3.75))) % 1009
          f1 = cl(mix[i0 % 16 + 1])
        elseif e.kind == 'c' then
          i1 = k + e:val(i0)
          e.n = (arr[o0.n % 16 + 1]) % 1000003
          i1 = (2) % 1000003
          i1 = (arr[(25 % 2) % 16 + 1]) % 1000003
        else
          if i1 ~= math.floor(f2) then
            i1 = k + e:val((i0 % 2))
            i1 = (math.floor((3.75 - e.x))) % 1000003
          elseif e.kind == 'c' then
            i1 = (i0) % 1000003
            i1 = ((e.n % 13)) % 1000003
            i0 = (o0.n) % 1000003
          else
            e.n = (i0) % 1000003
            i1 = (i0) % 1000003
          end
          i1 = (((i0 - e.n) - (35 - k))) % 1000003
          f1 = cl(e.x)
        end
        e.n = ((e.n % 12)) % 1000003
      else
        o0 = es[(19 % 15) % #es + 1]
        if 3.75 <= mix[e.n % 16 + 1] then
          i0 = (arr[(29 + i1) % 16 + 1]) % 1000003
        end
        f0, f2 = f2, f0
        f0 = cl(o0.x)
      end
      if o0.n % 2 < 1 then
        f0 = cl((f0 * 0.5))
      elseif (f2 + e.x) > f2 then
        if 23 ~= 4 then
          f1, f0 = f0, f1
          i1 = (math.floor(mix[k % 16 + 1])) % 1000003
          e.n = (o0.n) % 1000003
        elseif o0.n % 6 == 2 then
          if i0 % 5 < 4 then
            f2, f0 = f0, f2
          else
            e.x = cl(1.25)
            i1 = (((32 % 15) + (i1 + e.n))) % 1000003
            e.x = cl(f0)
            e.x = cl(f2)
          end
          if e.kind == 'c' then
            arr[i0 % 16 + 1] = (i1) % 1009
            f0 = cl(e.x)
            i1 = ((35 + i0)) % 1000003
            i0 = ((k + i0)) % 1000003
          else
            f2 = cl((o0.x * 0.5))
            o0 = es[17 % #es + 1]
            f2, f1 = f1, f2
          end
        else
          i1 = k + e:val(4)
          if not e.on then
            local t4 = mix[(e.n + k) % 16 + 1]
            f1 = cl(o0.x)
            i1 = (k) % 1000003
            e.n = (((i1 + i0) - k)) % 1000003
          end
        end
        f2, f1 = f1, f2
        if not e.on then
          i0 = (e.n) % 1000003
          if (27 % 6) % 3 < 0 then
            f1 = cl(f2)
            e.x = cl(((1.25 + f0) * 0.5))
          end
        end
      elseif (f0 + e.x) >= (e.x - 3.75) then
        if 0 % 7 < 2 then
          arr[(i1 - 25) % 16 + 1] = (i0) % 1009
          f1 = cl(1.25)
        elseif e.n % 6 > 4 then
          if mix[i0 % 16 + 1] >= (e.x - 0.5) then
            i1 = (i1) % 1000003
            f0 = cl((o0.x * 0.5))
            i1 = (34) % 1000003
            i0 = ((e.n + (i0 - e.n))) % 1000003
          elseif (i0 - k) % 6 < 3 then
            arr[37 % 16 + 1] = (((k + 29) % 12)) % 1009
            i0 = (((i1 - i0) % 8)) % 1000003
            i0 = (math.floor(0.5)) % 1000003
          else
            i0 = (math.floor(-2.5)) % 1000003
          end
          if (1.25 - 0.5) > o0.x then
            i1 = (math.floor((0.5 + e.x))) % 1000003
          end
          if e.x > 1.25 then
            i0 = (i1) % 1000003
          else
            i1 = ((31 - math.floor(f2))) % 1000003
          end
          if 18 % 4 == 4 then
            e.x = cl(o0.x)
            i0 = ((i0 + k)) % 1000003
            i1 = k + e:val((39 - k))
          else
            i1 = (((k + k) - k)) % 1000003
            cnt = cnt + 1
            i1 = (11) % 1000003
            e.n = ((e.n % 17)) % 1000003
          end
        else
          e.x = cl(f0)
          e.x = cl(e.x)
        end
        i1 = (i1) % 1000003
        if i0 < (k - i0) then
          o0 = es[e.n % #es + 1]
          cnt = cnt + 1
          i1 = k + e:val(math.floor(f1))
        else
          i0 = k + e:val(o0.n)
        end
        i0 = k + e:val(math.floor(f1))
      else
        if e.kind == 'b' then
          o0 = es[arr[27 % 16 + 1] % #es + 1]
        end
        o0 = es[i1 % #es + 1]
      end
      o0 = es[i0 % #es + 1]
    elseif 20 % 9 > 3 then
      o0 = es[o0.n % #es + 1]
      e.x = cl(mix[math.floor(f2) % 16 + 1])
      i1, i0 = i0, i1
    end
    i1 = k + e:val(i1)
    if (i0 - i1) ~= arr[e.n % 16 + 1] then
      f0, f1 = f1, f0
    else
      f0 = cl(((f1 * 0.5) * 0.5))
      f0, f1 = f1, f0
      o0 = es[(k % 3) % #es + 1]
    end
  end
  end
  return i0, i1, f0, f1, f2, o0.n
end
for r = 1, 12 do
  local t = {run(1090)}
  for i = 1, #t do t[i] = string.format('%.10g', t[i]) end
  print(table.concat(t, ' '), cnt)
end
local s = 0 for i = 1, 16 do s = s + arr[i] end print(s)
for i = 1, #es do io.write(string.format('%.10g %.10g %s ', es[i].n, es[i].x, tostring(es[i].on))) end print()
end
do
local floor = math.floor
local function cl(v) if v > 1e6 or v < -1e6 then return v * 1e-7 end return v end
local A, B = {}, {}
A.__index = A  B.__index = B
function A:val(q) return self.n + q % 7 end
function B:val(q) return self.n - q % 2 end
local cnt = 0
local arr, mix, es = {}, {}, {}
for i = 1, 16 do arr[i] = i * 17 % 23 ; mix[i] = i % 5 == 0 and i or i + 0.5 end
for i = 1, 6 do es[i] = setmetatable({n = i, x = i * 0.75, kind = ('abc'):sub(i % 3 + 1, i % 3 + 1), on = i % 2 == 0}, i % 1 == 0 and A or B) end
local function run(m)
  local i0 = 11
  local i1 = 15
  local i2 = 27
  local i3 = 7
  local i4 = 12
  local f0 = 0.5
  local f1 = 1.5
  local f2 = 0.5
  local o0 = es[3]
  local o1 = es[1]
  local o2 = es[2]
  for k, e in ipairs(es) do
    o0 = es[i1 % #es + 1]
    e.on = not e.on
    if e.x > -2.5 then
      f2 = cl(e.x)
      i1 = (o1.n) % 1000003
      if e.kind == 'b' then
        i2 = (i2) % 1000003
        e.n = (((i4 + i2) + k)) % 1000003
      else
        f0, f1 = f1, f0
        if e.kind == 'b' then
          i2 = k + e:val(o2.n)
        else
          f0 = cl(e.x)
          e.on = not e.on
        end
        arr[math.floor(3.75) % 16 + 1] = (i4) % 1009
        arr[k % 16 + 1] = (i3) % 1009
      end
    else
      arr[12 % 16 + 1] = (k) % 1009
      if (1.25 * 0.5) < -2.5 then
        i0 = (i4) % 1000003
        o0 = es[e.n % #es + 1]
        arr[k % 16 + 1] = (arr[(e.n - i0) % 16 + 1]) % 1009
        i1, i4 = i4, i1
      else
        i0 = k + e:val(18)
        arr[-6 % 16 + 1] = (o1.n) % 1009
      end
      i3 = ((24 - arr[21 % 16 + 1])) % 1000003
    end
  end
  return i0, i1, i2, i3, i4, f0, f1, f2, o0.n, o1.n, o2.n
end
for r = 1, 12 do
  local t = {run(761)}
  for i = 1, #t do t[i] = string.format('%.10g', t[i]) end
  print(table.concat(t, ' '), cnt)
end
local s = 0 for i = 1, 16 do s = s + arr[i] end print(s)
for i = 1, #es do io.write(string.format('%.10g %.10g %s ', es[i].n, es[i].x, tostring(es[i].on))) end print()
end
do
local floor = math.floor
local function cl(v) if v > 1e6 or v < -1e6 then return v * 1e-7 end return v end
local A, B = {}, {}
A.__index = A  B.__index = B
function A:val(q) return self.n + q % 2 end
function B:val(q) return self.n - q % 3 end
local cnt = 0
local arr, mix, es = {}, {}, {}
for i = 1, 16 do arr[i] = i * 6 % 23 ; mix[i] = i % 7 == 0 and i or i + 0.5 end
for i = 1, 40 do es[i] = setmetatable({n = i, x = i * 0.75, kind = ('abc'):sub(i % 3 + 1, i % 3 + 1), on = i % 2 == 0}, i % 2 == 0 and A or B) end
local function run(m)
  local i0 = 1
  local i1 = 2
  local i2 = 13
  local f0 = -3.5
  local f1 = 0.5
  local o0 = es[1]
  local o1 = es[1]
  for q = 1, m do
   for k = 1, #es do
    local e = es[k]
    if e.n % 2 ~= 0 then
      if 9 ~= 25 then
        e.n = (math.floor(0.5)) % 1000003
      end
      arr[i2 % 16 + 1] = (i2) % 1009
    elseif (e.x - e.x) >= (1.25 * 0.5) then
      f0 = cl((o1.x - (0.5 + e.x)))
      i1 = (22) % 1000003
    end
    if (12 + k) ~= (e.n + i1) then
      if k % 9 > 3 then
        if not e.on then
          i2 = (i1) % 1000003
          if o0.x > mix[e.n % 16 + 1] then
            i0 = (arr[o1.n % 16 + 1]) % 1000003
            i1 = (math.floor(o1.x)) % 1000003
            arr[(e.n - i0) % 16 + 1] = (0) % 1009
            f0 = cl(f1)
          else
            i0 = (o1.n) % 1000003
            e.x = cl(0.5)
            cnt = cnt + 1
          end
          o1 = es[o1.n % #es + 1]
        elseif e.on then
          f0 = cl(e.x)
        else
          if (i2 + 30) % 2 == 1 then
            i2 = (k) % 1000003
            arr[(21 + i1) % 16 + 1] = (arr[arr[e.n % 16 + 1] % 16 + 1]) % 1009
            e.n = (i0) % 1000003
            i2 = ((k % 17)) % 1000003
          else
            f1 = cl(0.5)
          end
        end
        e.n = ((i2 + math.floor(1.25))) % 1000003
        arr[e.n % 16 + 1] = (math.floor((1.25 + f1))) % 1009
      else
        arr[i0 % 16 + 1] = (k) % 1009
        i2, i1 = i1, i2
        cnt = cnt + 1
        arr[(i0 % 5) % 16 + 1] = (e.n) % 1009
      end
      i0, i1 = i1, i0
      if not e.on then
        if o0.n % 9 < 3 then
          if e.on then
            o0 = es[1 % #es + 1]
            i0 = (28) % 1000003
            cnt = cnt + 1
            i2 = ((arr[0 % 16 + 1] - i0)) % 1000003
          end
          if 18 > e.n then
            local t1 = k
          end
          e.x = cl(o1.x)
        else
          cnt = cnt + 1
          i2 = k + e:val(25)
          i2 = (math.floor(f1)) % 1000003
        end
        i2 = (i0) % 1000003
        i0 = (arr[(i2 + 34) % 16 + 1]) % 1000003
      else
        if e.x <= f0 then
          if arr[30 % 16 + 1] % 5 > 3 then
            f1 = cl((e.x - 3.75))
            i1 = (arr[(i2 % 9) % 16 + 1]) % 1000003
            i0 = k + e:val(e.n)
            e.n = (i0) % 1000003
          end
          arr[7 % 16 + 1] = (20) % 1009
          f0 = cl(mix[arr[i2 % 16 + 1] % 16 + 1])
          f0 = cl(mix[math.floor(e.x) % 16 + 1])
        else
          if e.kind == 'a' then
            e.on = not e.on
            i1 = ((math.floor(0.5) % 5)) % 1000003
            f0 = cl(f1)
          elseif k % 4 ~= 2 then
            i2 = (math.floor((e.x - f1))) % 1000003
            i2 = (18) % 1000003
            i1 = (i2) % 1000003
            i1 = (i2) % 1000003
          else
            e.on = not e.on
          end
          i1 = k + e:val((i0 - i0))
          local t2 = 3
        end
      end
      e.n = ((k - k)) % 1000003
    end
    local t3 = f1
    if i2 % 5 ~= 1 then
      if e.on then
        o1 = es[e.n % #es + 1]
        f1 = cl(e.x)
        i1 = ((i0 % 2)) % 1000003
        if mix[i0 % 16 + 1] < mix[k % 16 + 1] then
          f1 = cl(t3)
          local t4 = t3
          e.x = cl(e.x)
        elseif e.x <= 0.5 then
          o0 = es[arr[23 % 16 + 1] % #es + 1]
          f0 = cl((t3 + mix[k % 16 + 1]))
          if e.on then
            e.n = (k) % 1000003
          else
            o1 = es[arr[i1 % 16 + 1] % #es + 1]
            i0 = (math.floor(mix[k % 16 + 1])) % 1000003
          end
        elseif math.floor(f0) < i0 then
          arr[i1 % 16 + 1] = (arr[math.floor(f0) % 16 + 1]) % 1009
          i1, i0 = i0, i1
        else
          if not e.on then
            i1 = (e.n) % 1000003
            f0 = cl(((e.x + e.x) - f0))
            i2 = (12) % 1000003
          elseif (t3 - 0.5) > (-2.5 - e.x) then
            i2 = (e.n) % 1000003
            e.n = (i1) % 1000003
            i1 = (arr[i2 % 16 + 1]) % 1000003
            cnt = cnt + 1
          end
        end
      else
        i2 = (math.floor(o1.x)) % 1000003
      end
      i2 = ((math.floor(0.5) + e.n)) % 1000003
      f1, f0 = f0, f1
      if i1 % 9 ~= 2 then
        i1 = k + e:val(o1.n)
        if e.kind == 'a' then
          e.x = cl(mix[i0 % 16 + 1])
          if o1.x < mix[e.n % 16 + 1] then
            arr[o1.n % 16 + 1] = (i1) % 1009
          elseif 1.25 <= mix[k % 16 + 1] then
            f1 = cl(mix[i2 % 16 + 1])
            o0 = es[i0 % #es + 1]
            i1 = k + e:val((i2 + e.n))
          elseif 1 ~= o1.n then
            e.n = (k) % 1000003
            local t5 = e.x
            e.n = (arr[math.floor(e.x) % 16 + 1]) % 1000003
          elseif i0 % 9 < 3 then
            e.on = not e.on
            f0 = cl(t3)
            e.x = cl(e.x)
          end
          f0 = cl(mix[o1.n % 16 + 1])
        else
          e.x = cl(t3)
          i2 = (math.floor((t3 - e.x))) % 1000003
          e.on = not e.on
        end
      end
    else
      f1, f0 = f0, f1
      if e.on then
        e.on = not e.on
        if 1.25 < (f0 + t3) then
          i2 = (k) % 1000003
          i2 = k + e:val(i0)
          if (t3 + f1) <= (t3 * 0.5) then
            i1 = ((k + i0)) % 1000003
            f1, f0 = f0, f1
          elseif e.on then
            f1 = cl(f1)
            arr[(e.n - i1) % 16 + 1] = (math.floor(t3)) % 1009
            e.n = (e.n) % 1000003
          elseif o1.x < (e.x + t3) then
            o0 = es[e.n % #es + 1]
            i2 = (17) % 1000003
          elseif 16 % 9 > 0 then
            i1 = (e.n) % 1000003
          elseif arr[i1 % 16 + 1] ~= (19 % 7) then
            i0 = (k) % 1000003
          elseif e.on then
            f1 = cl((o1.x * 0.5))
          elseif not e.on then
            arr[math.floor(e.x) % 16 + 1] = (e.n) % 1009
            e.x = cl(((f0 - t3) * 0.5))
          elseif k % 5 == 4 then
            arr[k % 16 + 1] = (((i1 + 10) % 2)) % 1009
            i0 = (e.n) % 1000003
            i1 = (arr[o1.n % 16 + 1]) % 1000003
          end
        elseif not e.on then
          if 1.25 <= (e.x * 0.5) then
            i2 = (e.n) % 1000003
            o0 = es[e.n % #es + 1]
            i0 = k + e:val((i1 + i1))
          end
          local t6 = e.n
        elseif not e.on then
          i0 = (17) % 1000003
          cnt = cnt + 1
          f0 = cl(o1.x)
          local t7 = (o1.x * 0.5)
        elseif 1.25 > -2.5 then
          e.x = cl(t3)
          f0 = cl((t3 + (0.5 - t3)))
        end
        f0 = cl(((t3 + f1) * 0.5))
        f0 = cl(((t3 * 0.5) * 0.5))
      elseif f1 <= -2.5 then
        f0 = cl(((e.x + e.x) + mix[k % 16 + 1]))
      elseif i2 > o1.n then
        e.n = ((k - i1)) % 1000003
        arr[o1.n % 16 + 1] = (i1) % 1009
        f1 = cl(mix[e.n % 16 + 1])
        if e.on then
          i0 = k + e:val(i1)
          arr[arr[i0 % 16 + 1] % 16 + 1] = (i0) % 1009
        end
      else
        i0 = ((k % 7)) % 1000003
        i0 = (i1) % 1000003
        f0, f1 = f1, f0
      end
      i0 = (arr[(i2 % 14) % 16 + 1]) % 1000003
      if (i2 - k) % 5 ~= 1 then
        if e.on then
          o1 = es[i0 % #es + 1]
          f0 = cl(f0)
        else
          cnt = cnt + 1
          e.n = ((o1.n - o1.n)) % 1000003
          arr[arr[k % 16 + 1] % 16 + 1] = (arr[-8 % 16 + 1]) % 1009
          if not e.on then
            f1 = cl(((f1 + t3) - f0))
            i2 = (-4) % 1000003
            e.x = cl((t3 + f0))
            f0 = cl((o0.x + f1))
          elseif (t3 + 1.25) <= (t3 * 0.5) then
            local t8 = mix[7 % 16 + 1]
            i2 = (i2) % 1000003
          end
        end
        cnt = cnt + 1
      end
    end
    local t9 = (o1.x * 0.5)
  end
  end
  return i0, i1, i2, f0, f1, o0.n, o1.n
end
for r = 1, 12 do
  local t = {run(955)}
  for i = 1, #t do t[i] = string.format('%.10g', t[i]) end
  print(table.concat(t, ' '), cnt)
end
local s = 0 for i = 1, 16 do s = s + arr[i] end print(s)
for i = 1, #es do io.write(string.format('%.10g %.10g %s ', es[i].n, es[i].x, tostring(es[i].on))) end print()
end
do
local floor = math.floor
local function cl(v) if v > 1e6 or v < -1e6 then return v * 1e-7 end return v end
local A, B = {}, {}
A.__index = A  B.__index = B
function A:val(q) return self.n + q % 5 end
function B:val(q) return self.n - q % 9 end
local cnt = 0
local arr, mix, es = {}, {}, {}
for i = 1, 16 do arr[i] = i * 17 % 23 ; mix[i] = i % 9 == 0 and i or i + 0.5 end
for i = 1, 28 do es[i] = setmetatable({n = i, x = i * 0.75, kind = ('abc'):sub(i % 3 + 1, i % 3 + 1), on = i % 2 == 0}, i % 3 == 0 and A or B) end
local function run(m)
  local i0 = 2
  local i1 = 15
  local i2 = 16
  local i3 = 14
  local f0 = 0.5
  local f1 = 7.25
  local f2 = 7.25
  local f3 = 0.5
  local f4 = 1.5
  local o0 = es[3]
  local o1 = es[3]
  for q = 1, m do
   for k = 1, #es do
    local e = es[k]
    e.x = cl(e.x)
    i3 = ((i1 % 14)) % 1000003
  end
  end
  return i0, i1, i2, i3, f0, f1, f2, f3, f4, o0.n, o1.n
end
for r = 1, 12 do
  local t = {run(324)}
  for i = 1, #t do t[i] = string.format('%.10g', t[i]) end
  print(table.concat(t, ' '), cnt)
end
local s = 0 for i = 1, 16 do s = s + arr[i] end print(s)
for i = 1, #es do io.write(string.format('%.10g %.10g %s ', es[i].n, es[i].x, tostring(es[i].on))) end print()
end
do
local floor = math.floor
local function cl(v) if v > 1e6 or v < -1e6 then return v * 1e-7 end return v end
local A, B = {}, {}
A.__index = A  B.__index = B
function A:val(q) return self.n + q % 8 end
function B:val(q) return self.n - q % 4 end
local cnt = 0
local arr, mix, es = {}, {}, {}
for i = 1, 16 do arr[i] = i * 17 % 23 ; mix[i] = i % 8 == 0 and i or i + 0.5 end
for i = 1, 31 do es[i] = setmetatable({n = i, x = i * 0.75, kind = ('abc'):sub(i % 3 + 1, i % 3 + 1), on = i % 4 == 0}, i % 3 == 0 and A or B) end
local function run(m)
  local i0 = 5
  local i1 = 3
  local i2 = 14
  local f0 = 7.25
  local f1 = -3.5
  local f2 = 0.5
  local o0 = es[2]
  for k = 1, m do
    local e = es[k % #es + 1]
    i2 = k + e:val((e.n % 2))
    i2 = (i2) % 1000003
    local t1 = i1
    e.on = not e.on
    f0, f1 = f1, f0
  end
  return i0, i1, i2, f0, f1, f2, o0.n
end
for r = 1, 12 do
  local t = {run(386)}
  for i = 1, #t do t[i] = string.format('%.10g', t[i]) end
  print(table.concat(t, ' '), cnt)
end
local s = 0 for i = 1, 16 do s = s + arr[i] end print(s)
for i = 1, #es do io.write(string.format('%.10g %.10g %s ', es[i].n, es[i].x, tostring(es[i].on))) end print()
end
do
local floor = math.floor
local function cl(v) if v > 1e6 or v < -1e6 then return v * 1e-7 end return v end
local A, B = {}, {}
A.__index = A  B.__index = B
function A:val(q) return self.n + q % 7 end
function B:val(q) return self.n - q % 3 end
local cnt = 0
local arr, mix, es = {}, {}, {}
for i = 1, 16 do arr[i] = i * 17 % 23 ; mix[i] = i % 7 == 0 and i or i + 0.5 end
for i = 1, 26 do es[i] = setmetatable({n = i, x = i * 0.75, kind = ('abc'):sub(i % 3 + 1, i % 3 + 1), on = i % 3 == 0}, i % 1 == 0 and A or B) end
local function run(m)
  local i0 = 22
  local f0 = 1.5
  local f1 = -3.5
  local f2 = 0.5
  local f3 = -3.5
  local o0 = es[1]
  local o1 = es[2]
  for k, e in ipairs(es) do
    arr[(k + i0) % 16 + 1] = ((i0 + (i0 % 11))) % 1009
    i0 = (15) % 1000003
    e.n = (-4) % 1000003
    f0 = cl(((f3 + f1) + (3.75 * 0.5)))
    i0 = k + e:val(i0)
    if e.on then
      f0 = cl(-2.5)
      e.n = (o1.n) % 1000003
    end
  end
  return i0, f0, f1, f2, f3, o0.n, o1.n
end
for r = 1, 12 do
  local t = {run(942)}
  for i = 1, #t do t[i] = string.format('%.10g', t[i]) end
  print(table.concat(t, ' '), cnt)
end
local s = 0 for i = 1, 16 do s = s + arr[i] end print(s)
for i = 1, #es do io.write(string.format('%.10g %.10g %s ', es[i].n, es[i].x, tostring(es[i].on))) end print()
end
do
local floor = math.floor
local function cl(v) if v > 1e6 or v < -1e6 then return v * 1e-7 end return v end
local A, B = {}, {}
A.__index = A  B.__index = B
function A:val(q) return self.n + q % 5 end
function B:val(q) return self.n - q % 7 end
local cnt = 0
local arr, mix, es = {}, {}, {}
for i = 1, 16 do arr[i] = i * 11 % 23 ; mix[i] = i % 2 == 0 and i or i + 0.5 end
for i = 1, 19 do es[i] = setmetatable({n = i, x = i * 0.75, kind = ('abc'):sub(i % 3 + 1, i % 3 + 1), on = i % 4 == 0}, i % 3 == 0 and A or B) end
local function run(m)
  local i0 = 9
  local i1 = 19
  local i2 = 29
  local f0 = 1.5
  local f1 = -3.5
  local o0 = es[3]
  local o1 = es[1]
  local o2 = es[1]
  for k, e in ipairs(es) do
    e.n = ((i1 % 13)) % 1000003
    i2, i0 = i0, i2
    local t1 = (f1 - f0)
    arr[o1.n % 16 + 1] = (arr[(35 + 23) % 16 + 1]) % 1009
    if i2 ~= (i1 % 6) then
      f0 = cl(mix[i2 % 16 + 1])
      f1 = cl((mix[i2 % 16 + 1] - o0.x))
      f0 = cl(o1.x)
      e.on = not e.on
    elseif not e.on then
      e.x = cl((e.x - (e.x - e.x)))
      e.n = (arr[15 % 16 + 1]) % 1000003
      e.x = cl((f0 * 0.5))
    else
      e.n = (k) % 1000003
      arr[math.floor(t1) % 16 + 1] = ((arr[i1 % 16 + 1] + (e.n % 8))) % 1009
      cnt = cnt + 1
    end
  end
  return i0, i1, i2, f0, f1, o0.n, o1.n, o2.n
end
for r = 1, 12 do
  local t = {run(892)}
  for i = 1, #t do t[i] = string.format('%.10g', t[i]) end
  print(table.concat(t, ' '), cnt)
end
local s = 0 for i = 1, 16 do s = s + arr[i] end print(s)
for i = 1, #es do io.write(string.format('%.10g %.10g %s ', es[i].n, es[i].x, tostring(es[i].on))) end print()
end
do
local floor = math.floor
local function cl(v) if v > 1e6 or v < -1e6 then return v * 1e-7 end return v end
local A, B = {}, {}
A.__index = A  B.__index = B
function A:val(q) return self.n + q % 7 end
function B:val(q) return self.n - q % 9 end
local cnt = 0
local arr, mix, es = {}, {}, {}
for i = 1, 16 do arr[i] = i * 10 % 23 ; mix[i] = i % 7 == 0 and i or i + 0.5 end
for i = 1, 29 do es[i] = setmetatable({n = i, x = i * 0.75, kind = ('abc'):sub(i % 3 + 1, i % 3 + 1), on = i % 4 == 0}, i % 4 == 0 and A or B) end
local function run(m)
  local i0 = 6
  local f0 = -3.5
  local f1 = -3.5
  local o0 = es[2]
  local o1 = es[1]
  for q = 1, m do
   for k = 1, #es do
    local e = es[k]
    e.x = cl((o1.x * 0.5))
    e.n = (-6) % 1000003
    local t1 = i0
    arr[(i0 - 33) % 16 + 1] = ((math.floor(e.x) - i0)) % 1009
  end
  end
  return i0, f0, f1, o0.n, o1.n
end
for r = 1, 12 do
  local t = {run(877)}
  for i = 1, #t do t[i] = string.format('%.10g', t[i]) end
  print(table.concat(t, ' '), cnt)
end
local s = 0 for i = 1, 16 do s = s + arr[i] end print(s)
for i = 1, #es do io.write(string.format('%.10g %.10g %s ', es[i].n, es[i].x, tostring(es[i].on))) end print()
end
