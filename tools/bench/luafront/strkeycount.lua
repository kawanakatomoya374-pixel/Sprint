local w={"the","quick","brown","fox","jumps","over","lazy","dog"} local c={} for i=1,1000000 do local k=w[i%8+1] c[k]=(c[k] or 0)+1 end print(c.the,c.dog)
