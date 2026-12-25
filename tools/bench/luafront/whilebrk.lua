local s=0 for i=1,300000 do local j=0 while true do j=j+1 if j>i%13 then break end if j%2==0 then s=s+j end end repeat j=j-1 until j<=3 s=s+j end print(s)
