local function set(...) local r={} for i=1,select("#",...) do r[select(i,...)]=true end return r end
local space=set(" ","\t","\r","\n") local delim=set(" ","\t","\r","\n","]","}",",") local lit={["true"]=true,["false"]=false,["null"]=nil}
local function nextc(s,i,st,neg) for j=i,#s do if st[s:sub(j,j)]~=neg then return j end end return #s+1 end
local parse local function pstr(s,i) local r="" local j=i+1 local k=j while j<=#s do local x=s:byte(j) if x==92 then r=r..s:sub(k,j-1) j=j+1 r=r..s:sub(j,j) k=j+1 elseif x==34 then r=r..s:sub(k,j-1) return r,j+1 end j=j+1 end error("str") end
local function pnum(s,i) local x=nextc(s,i,delim) local t=s:sub(i,x-1) return tonumber(t),x end
local function plit(s,i) local x=nextc(s,i,delim) local w=s:sub(i,x-1) return lit[w],x end
local function parr(s,i) local r,n={},1 i=i+1 while true do local x i=nextc(s,i,space,true) if s:sub(i,i)=="]" then i=i+1 break end x,i=parse(s,i) r[n]=x n=n+1 i=nextc(s,i,space,true) local c=s:sub(i,i) i=i+1 if c=="]" then break end end return r,i end
local function pobj(s,i) local r={} i=i+1 while true do local k,v i=nextc(s,i,space,true) if s:sub(i,i)=="}" then i=i+1 break end k,i=parse(s,i) i=nextc(s,i,space,true) i=nextc(s,i+1,space,true) v,i=parse(s,i) r[k]=v i=nextc(s,i,space,true) local c=s:sub(i,i) i=i+1 if c=="}" then break end end return r,i end
local cm={['"']=pstr,["-"]=pnum,["t"]=plit,["f"]=plit,["n"]=plit,["["]=parr,["{"]=pobj} for d=0,9 do cm[tostring(d)]=pnum end
parse=function(s,i) local f=cm[s:sub(i,i)] if f then return f(s,i) end error("unexpected") end
local src='{"name":"player","hp":10,"pos":[1.5,2.5,-3],"tags":["a","b\\n","c"],"on":true,"inv":[{"id":1,"n":2},{"id":2,"n":5}],"nothing":null}' local n=0 for i=1,4000 do local t=parse(src,1) n=n+t.hp+#t.tags+t.inv[2].n+t.pos[3] end print(n)
