local parts={}
for i=0,59999 do parts[#parts+1]=tostring(i*7%1000) end
local text=table.concat(parts,",")
local tot=0
for r=1,8 do
  for x in string.gmatch(text,"[^,]+") do tot=tot+#x end
end
print(tot,#text)
