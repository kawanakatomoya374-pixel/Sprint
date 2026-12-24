local State = {Idle = 0, Running = 1, Waiting = 2, Done = 3}
local function step(s, i)
  if s == State.Idle then return State.Running end
  if s == State.Running then if i % 5 == 0 then return State.Waiting else return State.Running end end
  if s == State.Waiting then if i % 3 == 0 then return State.Done else return State.Running end end
  return State.Idle
end
local function run()
  local s, done = State.Idle, 0
  for i = 0, 14999999 do
    s = step(s, i)
    if s == State.Done then done = done + 1 end
  end
  print(done, s == State.Idle)
end
run()
