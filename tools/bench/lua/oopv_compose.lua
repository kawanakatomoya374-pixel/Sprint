local Engine = {}; Engine.__index = Engine
function Engine:tick(d) self.rpm = (self.rpm + d) % 7919; return self.rpm end
local Wheel = {}; Wheel.__index = Wheel
function Wheel:spin(r) self.turns = (self.turns + r) % 104729; return self.turns end
local Car = {}; Car.__index = Car
function Car:update(d) return self.w:spin(self.eng:tick(d)) end
local c = setmetatable({eng = setmetatable({rpm = 1}, Engine), w = setmetatable({turns = 0}, Wheel)}, Car)
local s = 0
for i = 0, 2999999 do s = (s + c:update(i % 13)) % 1000003 end
print(s)
