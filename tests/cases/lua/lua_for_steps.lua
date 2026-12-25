local n=0 for x=1,0,-0.25 do n=n+x end print(n) for x=0,1,0.1 do io.write(x," ") end print()
local st=0.5 for x=0,2,st do io.write(x," ") end st=-0.5 for x=2,0,st do io.write(x," ") end print()
for x=1,2,0x1 do io.write(x," ") end for x=0.5,3 do io.write(x," ") end for x=1,0,0.5 do print("no") end
local s=0 for r=1,50 do for i=10,1,-(r%3+1)/2 do s=s+i end for i=1,5,r/10 do s=s+i end end print(string.format("%.9f",s)) print(pcall(function() for i=1,2,"x" do end end)~=nil)
