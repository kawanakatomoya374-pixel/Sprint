local s=("hello world foo bar "):rep(200) local n=0 for r=1,300 do local a,c=s:gsub("%w+",string.upper) n=n+c+#a end print(n)
