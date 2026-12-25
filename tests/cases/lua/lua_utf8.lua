local utf8=require"utf8"
local function t(n,f,...) local r={pcall(f,...)} for i=1,8 do r[i]=tostring(r[i]) end print(n,table.concat(r," ")) end
for _,s in ipairs{"","abc","héllo","日本語","😀x","\xff","a\x80","\xc0\x80","\xed\xa0\x80","\xf4\x90\x80\x80"} do
 t("len",utf8.len,s) t("cp",utf8.codepoint,s,1,-1) for n=-3,3 do t("off"..n,utf8.offset,s,n) end
 t("codes",function() local o={} for p,c in utf8.codes(s) do o[#o+1]=p..":"..c end return table.concat(o,",") end)
 t("pat",function() local o={} for c in s:gmatch(utf8.charpattern) do o[#o+1]=#c end return table.concat(o,",") end) end
t("ch",utf8.char,72,228,8364,0x10ffff) t("ch",utf8.char) t("ch",utf8.char,-1) t("ch",utf8.char,"x") t("ch",utf8.char,0x110000)
t("l",utf8.len,"abc",5) t("l",utf8.len,"abc",4) t("l",utf8.len,"abc",1,4) t("l",utf8.len,"abc",-2) t("l",utf8.len) t("l",utf8.len,"héé",3)
t("o",utf8.offset,"abc",1,9) t("o",utf8.offset,"é",1,2) t("c",utf8.codepoint,"abc",4) t("c",utf8.codepoint,"abc",0) t("c",utf8.codepoint,"abc",1,9) t("c",utf8.codes)
