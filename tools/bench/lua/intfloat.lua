local s=0.0
for i=0,9999999 do s=s+i*0.5+i/4 end
print(string.format("%.0f",s))
