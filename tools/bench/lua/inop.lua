local function run()
  local primes = {2, 3, 5, 7, 11, 13, 17, 19, 23, 29, 31, 37, 41, 43, 47}
  local vowels, letters = "aeiou", "abcdefghijklmnopqrstuvwxyz"
  local s = 0
  for i = 0, 1999999 do
    local v = i % 50
    for j = 1, #primes do if primes[j] == v then s = s + 1 break end end
    local k = i % 26 + 1
    if vowels:find(letters:sub(k, k), 1, true) then s = s + 2 end
  end
  print(s)
end
run()
