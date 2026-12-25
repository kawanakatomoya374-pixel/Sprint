local env=setmetatable({}, {__index=_G})
local f=load("x=1 print(x, math.floor(2.5)) return y","c","t",env) print(f(), env.x, x)
setmetatable(_G,{__index=function(t,k) return "miss "..k end,__newindex=function(t,k,v) print("new",k) rawset(t,k,v) end})
print(foo) bar=3 print(bar) bar=4
print(rawget(_G,"zork"))
local function mk() return zz end
setfenv(mk,setmetatable({zz=5},{__index=_G})) print(mk(), getfenv(mk).zz, getfenv(1)==_G)
local function own() setfenv(1,{print=print,q=9}) print(q) local function inner() return q end return inner end
print(own()()) print(q)
print(pcall(setfenv,mk,3))
module("my.mod",package.seeall)
function hello() return "hi "..tostring(_NAME).." ".._PACKAGE end
print(hello(), type(_M))
v=3
print(_G.my.mod.v, package.loaded["my.mod"].v)
