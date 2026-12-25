local function mul(a,b,r) for i=0,3 do for j=1,4 do r[i*4+j]=a[i*4+1]*b[j]+a[i*4+2]*b[4+j]+a[i*4+3]*b[8+j]+a[i*4+4]*b[12+j] end end return r end
local a,b,r={0.5,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1.5},{1,0,0,0.5,0,1,0,0,0,0,1,0,0,0,0,1},{} for i=1,16 do r[i]=0.5 end for i=1,150000 do mul(a,b,r) end print(r[1],r[4])
