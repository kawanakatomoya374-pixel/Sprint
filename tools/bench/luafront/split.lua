local s=("alpha,beta,gamma,delta"):rep(100,",") local n=0 for r=1,2000 do for w in s:gmatch("[^,]+") do n=n+#w end end print(n)
