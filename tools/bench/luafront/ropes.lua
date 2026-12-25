local parts={} local n=0 for r=1,60 do for i=1,500 do parts[i]='<li class="c'..i%5 ..'">'..i..'</li>' end local s='<ul>'..table.concat(parts)..'</ul>' n=n+#s end print(n)
