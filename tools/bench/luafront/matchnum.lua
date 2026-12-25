local n=0 for i=1,100000 do local a,b=('x='..i..' y='..i*2):match('x=(%d+) y=(%d+)') n=n+a+b end print(n)
