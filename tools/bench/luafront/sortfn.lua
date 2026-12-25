local t={} local x=42 for i=1,200000 do x=(x*1103515245+12345)%2147483648 t[i]={k=x} end table.sort(t,function(a,b) return a.k<b.k end) print(t[1].k,t[#t].k)
