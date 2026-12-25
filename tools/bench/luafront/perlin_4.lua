local p={} for i=0,255 do p[i]=(i*167+13)%256 end for i=0,255 do p[i+256]=p[i] end local floor=math.floor local function fade(t) return t*t*t*(t*(t*6-15)+10) end local function lerp(t,a,b) return a+t*(b-a) end
local function grad(h,x,y) h=h%4 if h==0 then return x+y elseif h==1 then return -x+y elseif h==2 then return x-y else return -x-y end end
local function noise(x,y) local X,Y=floor(x)%256,floor(y)%256 x=x-floor(x) y=y-floor(y) local u,v=fade(x),fade(y) local A,B=p[X]+Y,p[X+1]+Y return lerp(v,lerp(u,grad(p[A],x,y),grad(p[B],x-1,y)),lerp(u,grad(p[A+1],x,y-1),grad(p[B+1],x-1,y-1))) end
local s=0 for y=1,700 do for x=1,700 do s=s+noise(x*0.05,y*0.05) end end print(string.format("%.6f",s))
