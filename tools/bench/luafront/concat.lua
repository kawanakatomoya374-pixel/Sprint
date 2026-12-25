local t={} for i=1,2e6 do t[#t+1]="a"..i end print(#table.concat(t,","))
