local n=0 local function perm(a,k) if k==0 then n=n+a[1]*a[#a] else for i=1,k do a[i],a[k]=a[k],a[i] perm(a,k-1) a[i],a[k]=a[k],a[i] end end end perm({1,2,3,4,5,6,7,8,9},9) print(n)
