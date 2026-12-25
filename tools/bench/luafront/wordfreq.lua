local txt=('the quick brown fox jumps over the lazy dog and the cat '):rep(100) local t=0 for r=1,30 do local c={} for w in txt:gmatch('%a+') do c[w]=(c[w] or 0)+1 end t=t+c.the+c.dog end print(t)
