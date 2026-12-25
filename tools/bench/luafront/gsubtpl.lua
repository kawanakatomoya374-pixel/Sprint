local tpl="Hello {name}, you are {age} years old and live in {city}." local v={name="Bob",age=42,city="Tokyo"} local n=0 for i=1,80000 do n=n+#(tpl:gsub("{(%w+)}",v)) end print(n)
