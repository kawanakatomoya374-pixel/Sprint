local names={'a','b','c','d'}
local t={a=1,b=2.5,c=3}
local s,miss=0,0
for i=1,4000 do
  local k=names[i%4+1]
  local v=t[k]
  if v~=nil then s=s+v else miss=miss+1 end
  if i%1000==0 then t.d=i t.b=nil elseif i%1000==7 then t.d=nil t.b=i+0.5 end
end
print(s,miss)
local names={'a','b','c','d'}
local t={a=1,b=2.5,c=3}
local s,miss,n=0,0,0
for i=1,60 do
  local k=names[i%4+1]
  local v=t[k]
  if v~=nil then s=s+v else miss=miss+1 end
  n=n+1
end
print(s,miss,n)
