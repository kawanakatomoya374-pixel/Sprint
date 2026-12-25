local g=love.graphics
local function try(n,f,...) local r={pcall(f,...)} for i=1,select("#",unpack(r)) do r[i]=tostring(r[i]):gsub("0x%x+","ADDR") end print(n,unpack(r)) end
local function look(v) local c=g.newCanvas(v:getDimensions()) g.setCanvas(c) g.draw(v) g.setCanvas() local d=c:newImageData() local o={}
 for _,p in ipairs{{2,2},{20,10},{39,23}} do local r,gg,b=d:getPixel(p[1],p[2]) o[#o+1]=("%d,%d,%d"):format(r*255+.5,gg*255+.5,b*255+.5) end return table.concat(o," "),love.data.encode("string","hex",love.data.hash("md5",d:getString())) end
local a,b,f
function love.load()
 try("nofile",g.newVideo,"nope.ogv") try("notvid",g.newVideo,"main.lua") try("audio",g.newVideo,"b.ogv",{audio=true}) try("set",g.newVideo,"a.ogv",3)
 a=g.newVideo("a.ogv") b=g.newVideo("b.ogv",{dpiscale=2}) f=0
 print(a:type(),a:typeOf("Drawable"),a:getDimensions()) print(a:getSource():type(),b:getSource(),a:getStream():type(),a:getStream():getFilename())
 print(b:getWidth(),b:getHeight(),b:getPixelDimensions()) print(b:getFilter()) b:setFilter("nearest") print(b:getFilter()) try("filter",b.setFilter,b,"bad")
 b=g.newVideo("b.ogv") print("before",look(b)) a:play() b:play()
end
function love.update() f=f+1
 if f%15==0 then print(f,a:isPlaying(),b:isPlaying(),("%.2f"):format(b:tell())) print("a",look(a)) print("b",look(b)) end
 if f==50 then b:pause() b:seek(0.3) end if f==80 then b:play() end
 if f==100 then b:getStream():setSync(a:getStream()) print(b:tell()==a:tell()) b:getStream():setSync()
  local sh=g.newShader[[ vec4 effect(vec4 c,Image t,vec2 uv,vec2 xy){ return VideoTexel(uv).brga; } ]] g.setShader(sh) print("shader",look(b)) g.setShader() end
 if f==130 then print(a:release(),a:release()) love.event.quit() end
end
