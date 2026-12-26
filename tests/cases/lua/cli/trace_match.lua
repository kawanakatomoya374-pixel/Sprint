-- string.match, gmatch and tonumber in hot loops
local function sum(t) local h=0 for i=1,#t do local x=tostring(t[i]) for j=1,#x do h=(h*31+x:byte(j))%1000000007 end end return h end
local L={} for i=1,300 do L[i]=i..","..(i*3%101)..",name"..i..","..(i/4) end
local s,c=0,0 for r=1,5 do for i=1,#L do local a,b,n,f=L[i]:match("^(%d+),(%d+),(%w+),([%d%.]+)$") s=s+tonumber(a)+tonumber(b)+#n+tonumber(f) end end print(s)
local text=("alpha=1, beta=22,gamma=x; delta=4.5 "):rep(20)
for _,p in ipairs{"%a+","(%a+)=(%w+)","()%a+=","^alpha","[^,]*","%d+%.?%d*","","zz","(%a)(%a)(%a)(%a)(%a)(%a)(%a)(%a)(%a)"} do
  local out={} for r=1,3 do for a,b in text:gmatch(p) do out[#out+1]=tostring(a)..":"..tostring(b) end end print(p,#out,sum(out),out[3])
end
local out={} for i=1,900 do out[#out+1]=tostring(text:match("(%a+)=(%d+)",i%#text+1)) out[#out+1]=tostring(text:match("%d+",-(i%40)-1)) end print(sum(out),out[5],out[6])
local nums={"1","2.5","x","0x10","-3"," 7 ","1e3","","99999999999","0.1"} local a,b,k=0,0,0
for i=1,2000 do local v=tonumber(nums[i%#nums+1]) if v then a=a+v if v%1==0 then b=b+1 end else k=k+1 end end print(a,b,k)
local h=0 for i=1,2000 do h=h+tonumber(string.format("%02x",i%256),16)+tonumber(i)+(tonumber(("z%d"):format(i)) or 1) end print(h)
-- the state of gmatch is written although the turn is given up later, and only once
local f=("1 2 3 4 5 6 7 8 9 10 "):rep(60):gmatch("%d+") local z,seen=0,{} for i=1,700 do local w=f() if not w then print("end",i) break end local v=tonumber(w) seen[v]=(seen[v] or 0)+1 if v==7 and i%5==0 then z=z..""+1 else z=z+v end end print(z,seen[1],seen[10])
local g=("a b c d "):rep(100):gmatch("%a") local x={} for i=1,130 do x[#x+1]=g()..(g() or "-")..tostring(g()) end print(sum(x),#x,x[130])
print(pcall(function() for i=1,300 do local q=("abc"):match(i<250 and "b" or "(b") if not q then return "none" end end end)==false)
print(select(2,pcall(function() local t=0 for i=1,300 do t=t+tonumber(i<260 and "3" or "w") end return t end)):gsub("^.-:%d+: ",""))
for _,t in ipairs{("1"):rep(79),("1"):rep(80),"1"..("0"):rep(310),"0."..("3"):rep(100),("7"):rep(90).."x"} do print(#t,tonumber(t)) end
