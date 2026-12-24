local is_even, is_odd
function is_even(n) if n == 0 then return true end return is_odd(n - 1) end
function is_odd(n) if n == 0 then return false end return is_even(n - 1) end
local function run()
  local c = 0
  for i = 0, 29999 do if is_even(i % 900) then c = c + 1 end end
  print(c)
end
run()
