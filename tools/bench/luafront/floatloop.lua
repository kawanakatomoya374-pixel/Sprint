local s=0 for r=1,200 do for x=0,1,0.0005 do s=s+x*x-x end end print(string.format("%.6f",s))
