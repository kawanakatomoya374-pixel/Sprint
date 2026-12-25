local t={} for i=1,20000 do t['item_with_a_long_name_'..i]=i end local s=0 for r=1,8 do for i=1,20000 do s=s+t['item_with_a_long_name_'..i] end end print(s)
