local function classify(n)
  if n == 0 then return 1
  elseif n == 1 or n == 2 or n == 3 then return 2
  elseif n >= 4 and n <= 9 then return 3
  elseif n >= 10 and n <= 99 then return 4
  else return 5 end
end
local s = 0
for i = 0, 9999999 do s = s + classify(i % 128) end
print(s)
