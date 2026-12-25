local s=0 for i=1,3000000 do if i%3==0 then goto cont end if i%5==0 then goto cont end s=s+i ::cont:: end print(s)
