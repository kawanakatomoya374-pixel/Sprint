local function run()
  local c = 0
  for r = 1, 200 do
    for n = 2, 5999 do
      local i, prime = 2, true
      while i * i <= n do
        if n % i == 0 then prime = false; break end
        i = i + 1
      end
      if prime then c = c + 1 end
    end
  end
  print(c)
end
run()
