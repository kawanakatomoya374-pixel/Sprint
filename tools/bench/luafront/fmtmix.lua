local l=0 for i=1,150000 do l=l+#string.format("%d:%s %5.2f %03d",i,"ab",i/7,i%1000) end print(l)
