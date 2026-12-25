local n=0 for i=1,8000 do local t={} for w in ("alpha,beta,gamma,delta,eps"):gmatch("[^,]+") do t[#t+1]=w end n=n+#table.concat(t,";") end print(n)
