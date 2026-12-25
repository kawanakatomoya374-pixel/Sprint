do -- pp
local function pop(n) local T={} for i=1,n do T[i]=i end local s=0 while #T>0 do s=s+T[#T]*(#T%3) T[#T]=nil end return s,#T end
print(pop(3000)) print(pop(5))
local function swaprm(n) local T,s={},0 for i=1,60 do T[i]=i end for f=1,n do local i=f*7%#T+1 local x=T[i] T[i]=T[#T] T[#T]=nil s=s+x*#T T[#T+1]=x+1 end for i=1,#T do s=s*3%1000003+T[i] end return s,#T end
print(swaprm(5000))
local function z(n) local T={[0]=5} local s=0 for i=1,n do T[#T+1]=i if i%50==0 then for k=1,50 do T[#T]=nil end end s=s+#T end return s,T[0],#T end
print(z(2000))
local function put(n) local T={1,2,3,4,5,6,7,8} local s=0 for i=1,n do T[i%8+1]=i s=s+#T T[#T]=T[1] T[#T]=T[2] s=s+T[#T] end return s end
print(put(3000))
local function drain(n) local s=0 for r=1,n do local q={} for i=1,30 do q[#q+1]=i end while #q>0 do local x=q[#q] q[#q]=nil if x%7==0 and x>7 then q[#q+1]=x-7 end s=s+x*#q end end return s end
print(drain(300))
end
do -- nx
local function sum(t) local s,k,v=0 k,v=next(t) while k do s=s+v k,v=next(t,k) end return s end
local t={} for i=1,50 do t[i]=i t["k"..i]=i*2 end local z=0 for i=1,300 do z=z+sum(t) end print(z)
local function clear(t) local n=0 while true do local k,v=next(t) if k==nil then return n end t[k]=nil n=n+(v or 0) end end
local q=0 for r=1,200 do local u={} for i=1,20 do u[i]=i u["a"..i]=i end q=q+clear(u) end print(q)
local e,f=0,0 for i=1,3000 do local u=i%2==0 and {} or {x=i} if next(u)==nil then e=e+1 else f=f+1 end end print(e,f)
local function first(t) local k=next(t) return k end local c=0 for i=1,2000 do c=c+first({[i]=1}) end print(c)
local function both(t) local r={next(t)} return #r end local d=0 for i=1,1000 do d=d+both({7}) end print(d)
local g={} for i=1,100 do g[i]=i end local function h(t) local a,b=next(t) local x,y=next(t,a) return a+b+x+y end local w=0 for i=1,1000 do w=w+h(g) end print(w)
end
do -- cb
local f={} for i=1,64 do f[i]=(i*7)%3==0 end
local function a(n) local c,d=0,0 for i=1,n do if f[i%64+1] then c=c+1 end if not f[(i*3)%64+1] then d=d+i end end return c,d end print(a(5000))
local o={on=true,off=false,n=0} local function b(n) local c=0 for i=1,n do if o.on then c=c+2 end if not o.off then c=c+1 end if i%100==0 then o.on=not o.on end if i%70==0 then o.off=not o.off end end return c end print(b(5000))
local g={} local function c(n) for i=1,n do if f[i%64+1] then g[i]=i else g[i]=-i end end local s=0 for i=1,n do s=s*3%10007+g[i] end return s end print(c(3000))
local h={} for i=1,64 do h[i]=0 end local function d(n) for i=1,n do local k=i%64+1 if f[k] then h[k]=h[k]+1 end if not f[k] then h[k]=h[k]-1 end end local s=0 for i=1,64 do s=s*3%10007+h[i] end return s end print(d(3000))
local m={} for i=1,64 do m[i]=i%5~=0 and (i%2==0) or nil end local function e(n) local c=0 for i=1,n do if m[i%64+1] then c=c+1 end end return c end print(e(3000))
local function sv(n) local s={} for i=2,n do s[i]=true end for i=2,n do if s[i] then for j=i*i,n,i do s[j]=false end end end local c=0 for i=2,n do if s[i] then c=c+1 end end return c end print(sv(3000),sv(20))
end
do -- cb2
local x,y=true,false local n=0 for i=1,5000 do x=not x if x then n=n+1 end y=not (x and y) if y then n=n+i end end print(n,x,y)
local o={v=false} local function f(k) for i=1,k do o.v=not o.v end return o.v end print(f(1001),f(1000),f(2001))
local t={true,false,true} local function g(k) for i=1,k do t[i%3+1]=not t[(i*2)%3+1] end return tostring(t[1])..tostring(t[2])..tostring(t[3]) end print(g(1000),g(77))
local z=nil local c=0 for i=1,1000 do z=not z if z then c=c+1 end end print(c,z)
local q=0 for i=1,1000 do local w=not (i%3==0) if w==true then q=q+1 end end print(q)
end
do -- ch
local src=("ab1 {x_9}\n\200\255-"):rep(30)
local function cls(s) local n,d,w,h,o=0,0,0,0,0 for i=1,#s do local c=s:sub(i,i) if c=="{" or c=="}" then n=n+1 elseif c>="0" and c<="9" then d=d+1 elseif c==" " then w=w+1 elseif c>"~" then h=h+1 elseif c~="ab" and c<"b" then o=o+1 end end return n,d,w,h,o end
print(cls(src))
local function same(s) local k=0 for i=2,#s do local a,b=s:sub(i,i),s:sub(i-1,i-1) if a==b then k=k+1 end if a<b then k=k+3 end if a<="ab" then k=k+5 end if a=="" or a=="ab" then k=k+1000 end if a>"" then k=k+7 end end return k end
print(same(src),same("aabbccddeeffaabbccddeeff"))
local function ty(...) local r=0 for i=1,2000 do local v=select(i%5+1,...) local t=type(v) if t=="number" then r=r+1 elseif t=="string" then r=r+2 elseif type(v)=="nil" then r=r+3 elseif type(v)~="table" then r=r+5 end if type(v)==type(i) then r=r+7 end end return r end
print(ty(1,"a",{},nil,true)) print(ty(1.5,2,print,"x",nil))
end
