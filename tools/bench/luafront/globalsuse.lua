score=0 lives=3 function addscore(n) score=score+n if score>1000 then score=0 lives=lives+1 end end for i=1,5000000 do addscore(i%7) end print(score,lives)
