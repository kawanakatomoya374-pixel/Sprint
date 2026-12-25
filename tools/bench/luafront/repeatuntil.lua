local s=0 for i=1,500000 do local x=i repeat local d=x%10 s=s+d x=(x-d)/10 until x==0 end print(s)
