local src="the quick brown fox jumps over the lazy dog"
local sub=string.sub
local tot=0
for r=1,20000 do
  local out=""
  for i=1,#src do out=sub(src,i,i)..out end
  tot=tot+#out+(sub(out,1,3)=="god" and 1 or 0)
end
print(tot)
