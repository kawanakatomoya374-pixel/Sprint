local function show(v,d) if type(v)=="table" and (d or 0)<3 then local k={} for i in pairs(v) do k[#k+1]=i end table.sort(k,function(a,b) return tostring(a)<tostring(b) end) local o={} for _,i in ipairs(k) do o[#o+1]=tostring(i).."="..show(v[i],(d or 0)+1) end return "{"..table.concat(o,",").."}" end return (tostring(v):gsub("0x%x+","ADDR")) end
local function t(n,f,...) local r={pcall(f,...)} local o={} for i=1,table.maxn(r) do o[i]=show(r[i]) end print(n,unpack(o)) end
local vals={0,-0.0,1,-1,2.5,-2.5,1e15,1e16,1e100,2^53,2^31,-2^31,1/0,-1/0,0/0,"10","0x1F"," 7 ","abc","",true,{}}
for _,fn in ipairs{"floor","ceil","abs","sqrt","sin","cos","tan","asin","acos","atan","exp","log","log10","sinh","cosh","tanh","deg","rad","frexp","modf"} do for i,v in ipairs(vals) do t("math."..fn..i,math[fn],v) end t("math."..fn,math[fn]) end
for _,fn in ipairs{"fmod","pow","atan2","ldexp","max","min"} do for i=1,17 do for _,b in ipairs{0,1,-1,3,-3,0.5,1/0,"2"} do t("math."..fn..i.."/"..tostring(b),math[fn],vals[i],b) end end t(fn,math[fn]) t(fn,math[fn],1) end
for i,v in ipairs(vals) do t("tostring"..i,tostring,v) t("tonumber"..i,tonumber,v) for _,b in ipairs{2,8,10,16,36,37,1} do t("tonumber"..i.."b"..b,tonumber,v,b) end end
for _,s in ipairs{"1e","0x","0x.8p1","1e5","  0x10  ","1 2","1.","..5",".5","5e+3","5e-3","inf","nan","0b101","1_000","0x1p4","-0x10","- 1","+5","1e400","9007199254740993","123456789012345678901234567890","0xffffffffffffffff","z","ZZ"} do t("tn:"..s,tonumber,s) t("tn16:"..s,tonumber,s,16) t("tn36:"..s,tonumber,s,36) end
for _,fn in ipairs{"band","bor","bxor"} do for _,a in ipairs{0,1,-1,255,2^31,2^32,2^33+5,-5.7,1.5,1e15} do t("bit."..fn,bit[fn],a,0x0f0f0f0f) t("bit."..fn.."3",bit[fn],a,3,5) end t("bit."..fn,bit[fn]) end
for _,fn in ipairs{"lshift","rshift","arshift","rol","ror"} do for _,a in ipairs{1,-1,255,2^31,0x12345678,-0x12345678} do for _,n in ipairs{0,1,4,31,32,33,-1} do t("bit."..fn..a.."/"..n,bit[fn],a,n) end end end
for _,a in ipairs{0,1,-1,255,0x12345678,2^40+1,"12"} do t("bnot",bit.bnot,a) t("bswap",bit.bswap,a) t("tobit",bit.tobit,a) for _,n in ipairs{1,4,8,-4,-8,0,9} do t("tohex",bit.tohex,a,n) end t("tohex",bit.tohex,a) end
t("bit",bit.band,"x") t("bit",bit.tobit,{}) t("bit",bit.tobit)
print(1/0,-1/0,0/0 ~= 0/0, 1e15,1e14,123456789012,0.1,1/3,100,1e300*1e10, 2^63, -2^63, 5%3,-5%3,5%-3,5.5%2,-5.5%2,1e15%7, 5%(1/0),-5%(1/0), 3/2, 4/2, 7/0, 2^0.5, 2^-1)
print(10==10.0,"10"==10,"a"<"b","a"<"B","Z"<"a",""<"a", "10"+5, "3"*"4", 10 .."", 1.5 .."x", -0.0, 0.0)
