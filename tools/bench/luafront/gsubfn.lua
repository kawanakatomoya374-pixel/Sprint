local s=("hello world foo bar "):rep(50) local n=0 for i=1,200 do local r=s:gsub("%w+",function(w) n=n+#w return w:upper() end) if #r~=#s then print("x") end end print(n)
