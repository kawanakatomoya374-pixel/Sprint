-- numbers of both kinds at one place, in functions
local vals={1,2.5,-3,-3.0,0,0.0,-0.0,1/0,-1/0,0/0,2^53,-2^53,1e300,7,0.1}
local function ops(a,b) return a+b,a-b,a*b,a<b,a<=b,a>b,a>=b,a/b end
local function key(x) if x~=x then return 'nan' end return string.format('%.14g',x) end
local h={} for r=1,60 do local c=0 for i=1,#vals do for j=1,#vals do local s,d,p,l,le,g,ge,q=ops(vals[i],vals[j]) c=c+(l and 1 or 0)+(le and 2 or 0)+(g and 4 or 0)+(ge and 8 or 0) if r%20==1 then h[#h+1]=key(s)..key(d)..key(p)..key(q) end end end if r%20==1 then h[#h+1]=c end end
local sum=0 for i,s in ipairs(h) do for k=1,#tostring(s) do sum=(sum*31+tostring(s):byte(k))%1000000007 end end print(#h,sum)
local function add(t,x) t.v=t.v+x return t.v>10 end local n=0 for i=1,4000 do local t={v=i%3==0 and 1 or i%5+0.5} for k=1,3 do if add(t,k%2==0 and 1.5 or 4) then n=n+1 end end end print(n)
local s=0 local function mix(a,b) if a<b then return a*b elseif a>b then return a-b end return a+b end for i=1,20000 do local x=i%4==0 and i or i/2 s=s+mix(x,i%6==0 and 3.5 or 4)%1000 end print(string.format('%.6f',s))
