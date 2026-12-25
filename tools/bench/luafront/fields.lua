local v={x=1,y=2,z=3} for i=1,2e7 do v.x=v.y+v.z v.y=v.x-v.z v.z=v.y%5+1 end print(v.x,v.y,v.z)
