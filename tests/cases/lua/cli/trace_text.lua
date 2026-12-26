-- the library's functions of strings inside hot loops: pieces, searches, texts made of numbers, and what happens when an argument stops fitting
local s,n="hello wonderful world",0
local out={}
for i=1,2000 do local a,b=i%25-2,i%27-3 out[i]=s:sub(a,b)..'|'..s:sub(i%23+1,i%23+1)..'|'..s:sub(i%23+1)..'|'..s:sub(-(i%5+1),-2) end
local function sum(t) local h=0 for i=1,#t do for j=1,#t[i] do h=(h*31+t[i]:byte(j))%1000000007 end end return h end
print(sum(out),out[77],out[1999])
local r={} for i=1,1500 do local a,b=s:find("o",i%22+1) r[#r+1]=(a or 'x')..','..(b or 'y') local c,d,e=s:find("(%a)o",i%22+1) r[#r+1]=tostring(c)..tostring(d)..tostring(e) end
print(sum(r),r[40],r[41])
local p={"%s+","[%w]+","d$","","^h","%"} for i=1,900 do local ok,a,b=pcall(string.find,s,p[i%6+1],i%5+1) if i>890 then print(ok,ok and a,ok and b) end end
local function search(text,pat) local c,at=0,1 while true do local a,b=text:find(pat,at) if not a then break end c=c+a*3+b at=b+1 end return c end
for _,pat in ipairs{"o","l+","%a+","(l)(d?)","zz"} do local c=0 for i=1,60 do c=c+search(s,pat) end print(pat,c) end
local q={} for i=1,1200 do local x if i%3==0 then x=i*0.25 else x=i*1000000007 end q[i]=string.format("%d:%s:%5.2f|%x",i,x,x,i)..x..tostring(x) end print(q[3],q[1199],q[1200])
local ok,e=pcall(function() local z for i=1,500 do z=("x"):rep(i%4)..(i<400 and i or {}) end return z end) print(ok,(tostring(e):gsub("^.-:%d+: ","")))
print(pcall(function() local z for i=1,500 do z=string.char(i<300 and i%256 or i-44) end return z end)==false)
local acc='' for i=1,3000 do acc=acc..i..(i%2==0 and ',' or ';') end print(#acc,acc:sub(-20))
local u=0 for i=1,900 do local w=("Ab%dZz"):format(i) if w:upper():lower()==w:lower() and w:reverse():reverse()==w then u=u+#w end end print(u)
local keys,c={},0 for i=1,3000 do local k="k"..(i%700) keys[k]=(keys[k] or 0)+i end for _,v in pairs(keys) do c=c+v end print(c,keys.k13,keys["k"..699])
local m={} for i=1,400 do local a,b=i,i*2 for j=1,3 do m[#m+1]=("%d-%s%%"):format(a+j,b)..j..":"..a.."/"..b end end print(sum(m),m[#m])
