-- string.format: numbers that lie exactly between two texts go away from zero, as in LuaJIT (which wrote the expected text)
local v={0.5,1.5,2.5,0.125,0.375,2.25,146.5,145.5,788.1640625,12345.5,1e15+0.5,-0.5,-2.5,1048576.5,0.00048828125,3.0517578125e-05,1/1024,8.5e10,5,25,15,1e22,123456789012345680,2^53+2,0.0625}
for _,x in ipairs(v) do local t={} for _,f in ipairs{"%.0f","%.1f","%.2f","%.3f","%.0e","%.1e","%.2e","%.3e","%.1g","%.2g","%.3g","%.4g","%.6g","%.9g","%.10g","%.13g","%.14g","%.15g","%.16g","%.17g","%.20f","%.7f","%g","%f","%e"} do t[#t+1]=f:format(x) end print(table.concat(t," ")) end
print(0.5,1048576.5,0.1,1/3,1e14+0.5, 1e13+0.55)
