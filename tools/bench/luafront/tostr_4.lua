local l=0 for i=1,300000 do l=l+#tostring(i)+#tostring(i/8) end print(l)
