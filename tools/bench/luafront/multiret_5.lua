local function polar(r,a) return r*math.cos(a),r*math.sin(a) end local sx,sy=0,0 for i=1,1000000 do local x,y=polar(i%10,i*0.01) sx=sx+x sy=sy+y end print(string.format("%.4f %.4f",sx,sy))
