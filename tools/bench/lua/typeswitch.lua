local items={1,2.5,"a",{1},{k=1},true}
local s=0
for r=1,200000 do for i=1,6 do local v=items[i] local t=type(v)
 if t=="number" then if v%1==0 then s=s+1 else s=s+2 end
 elseif t=="string" then s=s+3 elseif t=="table" then if v[1] then s=s+4 else s=s+5 end else s=s+5 end
end end
print(s)
