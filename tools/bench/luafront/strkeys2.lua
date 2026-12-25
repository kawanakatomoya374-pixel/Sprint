local t={} for i=1,2000 do t['p'..i%97 ..'_'..i%31]=i end local n=0 for r=1,30 do for i=1,2000 do local v=t['p'..i%97 ..'_'..i%31] if v then n=n+v end end end print(n)
