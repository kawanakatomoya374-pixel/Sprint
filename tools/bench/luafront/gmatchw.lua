local t=('alpha beta gamma delta '):rep(200) local n=0 for r=1,60 do for w in t:gmatch('%a+') do n=n+#w end end print(n)
