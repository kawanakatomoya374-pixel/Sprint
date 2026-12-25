local g={} for x=1,50 do for y=1,50 do g[x..","..y]=x*y end end local s=0 for r=1,40 do for x=1,50 do for y=1,50 do s=s+(g[x..","..y] or 0) end end end print(s)
