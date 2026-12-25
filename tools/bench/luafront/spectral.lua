local function A(i,j) local ij=i+j-1 return 1.0/(ij*(ij-1)*0.5+i) end
local function Av(x,y,N) for i=1,N do local a=0 for j=1,N do a=a+x[j]*A(i,j) end y[i]=a end end
local function Atv(x,y,N) for i=1,N do local a=0 for j=1,N do a=a+x[j]*A(j,i) end y[i]=a end end
local N=300 local u,v,t={}, {}, {} for i=1,N do u[i]=1 end for i=1,10 do Av(u,t,N) Atv(t,v,N) Av(v,t,N) Atv(t,u,N) end
local a,b=0,0 for i=1,N do local ui,vi=u[i],v[i] a=a+ui*vi b=b+vi*vi end print(string.format("%0.9f",math.sqrt(a/b)))
