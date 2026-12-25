local s=0 for i=1,1e7 do s=s+math.sin(i)*math.cos(i)+math.floor(i/3)+math.max(i%5,2)+math.abs(-i%3) end print(string.format("%.6f",s))
