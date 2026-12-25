local function t(x,y,z) if y>=x then return z end return t(t(x-1,y,z),t(y-1,z,x),t(z-1,x,y)) end print(t(18,12,6)) print(t(20,12,6))
