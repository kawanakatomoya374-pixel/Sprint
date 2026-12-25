local n=0 for py=0,119 do for px=0,159 do local x0,y0=px/160*3.5-2.5,py/120*2-1 local x,y,i=0,0,0 while x*x+y*y<=4 and i<100 do x,y=x*x-y*y+x0,2*x*y+y0 i=i+1 end n=n+i end end print(n)
