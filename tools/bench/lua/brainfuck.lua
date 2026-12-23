local src = "++++++++[>++++++++[>++++++++[>++++++++<-]<-]<-]>>>."
local code = {}
for i = 1, #src do code[i] = src:byte(i) end
local jump, stack = {}, {}
for i = 1, #code do
  if code[i] == 91 then stack[#stack + 1] = i
  elseif code[i] == 93 then local o = table.remove(stack); jump[o] = i; jump[i] = o end
end
local out = 0
for rep = 1, 1500 do
  local tape = {}
  for i = 1, 16 do tape[i] = 0 end
  local p, pc = 1, 1
  while pc <= #code do
    local c = code[pc]
    if c == 43 then tape[p] = (tape[p] + 1) % 256
    elseif c == 45 then tape[p] = (tape[p] + 255) % 256
    elseif c == 62 then p = p + 1
    elseif c == 60 then p = p - 1
    elseif c == 91 then if tape[p] == 0 then pc = jump[pc] end
    elseif c == 93 then if tape[p] ~= 0 then pc = jump[pc] end
    elseif c == 46 then out = out + tape[p] + 1 end
    pc = pc + 1
  end
end
print(out)
