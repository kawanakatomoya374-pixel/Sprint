local v={name="bob",n="12",x="yy"} local t="hi ${name}, you have ${n} items and ${x} ${name}" local l=0 for i=1,40000 do l=l+#(t:gsub("%${(%w+)}",v)) end print(l)
