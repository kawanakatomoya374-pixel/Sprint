local s=("The quick brown fox"):rep(100) local h=0 for r=1,3000 do for i=1,#s do h=(h*31+s:byte(i))%1000003 end end print(h)
