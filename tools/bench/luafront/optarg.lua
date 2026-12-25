local function f(a,b,o) b=b or 2 o=o or {} return a+b+(o.k or 1) end local o={k=5} local n=0 for i=1,2000000 do n=n+f(i)+f(i,3)+f(i,3,o) end print(n)
