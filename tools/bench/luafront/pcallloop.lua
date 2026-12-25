local ok,bad=0,0 local function f(i) if i%10==0 then error("x") end return i end for i=1,500000 do local s,v=pcall(f,i) if s then ok=ok+v else bad=bad+1 end end print(ok,bad)
