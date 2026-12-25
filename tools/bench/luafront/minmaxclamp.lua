local min,max,floor=math.min,math.max,math.floor local s=0 for i=1,3000000 do s=s+max(0,min(255,floor(i%400-50))) end print(s)
