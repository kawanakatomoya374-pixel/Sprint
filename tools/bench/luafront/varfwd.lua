local function f(a,b,c) return a+b+c end local function g(...) return f(...) end local function h(...) return g(...) end local n=0 for i=1,2000000 do n=n+h(i,1,2) end print(n)
