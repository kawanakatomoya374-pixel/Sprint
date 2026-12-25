local function gcd(a,b) while b~=0 do a,b=b,a%b end return a end local s=0 for i=1,1500 do for j=1,400 do s=s+gcd(i,j) end end print(s)
