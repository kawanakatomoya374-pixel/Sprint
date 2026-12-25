local t,x={},42 for i=1,40000 do x=(x*1103515245+12345)%2147483648 t[i]="k"..x end table.sort(t) print(t[1],t[#t])
