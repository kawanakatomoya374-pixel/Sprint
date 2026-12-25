local function dm(a,b) return math.floor(a/b),a%b end local s=0 for i=1,1e7 do local q,r=dm(i,7) s=s+q+r end print(s)
