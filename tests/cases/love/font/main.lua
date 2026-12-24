io.stdout:setvbuf("no")
local g=love.graphics
local function P(...) local t={} for i=1,select("#",...) do local v=select(i,...) t[i]=type(v)=="number" and ("%.4g"):format(v) or type(v)=="table" and "{"..table.concat(v,"|").."}" or tostring(v) end print(table.concat(t," ")) end
local function E(f,...) local ok,e=pcall(f,...) print(ok,(tostring(e):gsub("^[^:]*:%d+: ",""))) end
local def,serif,mono,light,none,img,bm,small
function love.load()
 def=g.getFont() serif=g.newFont(15) mono=g.newFont(14,"mono") none=g.newFont(13,"none") img=g.newImageFont("if.png","abc de") bm=g.newFont("bm.fnt")
 local dpi=g.newFont(12,"normal",2)
 for n,f in ipairs{def,serif,mono,none,img,bm,dpi} do
  P(n,f:getHeight(),f:getAscent(),f:getDescent(),f:getBaseline(),f:getLineHeight(),f:getDPIScale(),f:getFilter())
  P(f:getWidth("Hello AVAB\nab cde ABé"),f:getWidth(""),f:getKerning("A","V"),f:getKerning(65,66),f:hasGlyphs("ab"),f:hasGlyphs("A",66),f:hasGlyphs("日"))
  P(f:getWrap("one two  three abcdefghijklmnop ab  \n\nAAA BBB",40)) P(f:getWrap({{1,0,0},"ab cd ",{0,1,0,.5},"e de a"},20)) P(f:getWrap("",10)) P(f:getWrap("ab",1))
 end
 for n,r in ipairs{love.font.newTrueTypeRasterizer(12),love.font.newTrueTypeRasterizer(20),love.font.newRasterizer("bm.fnt"),love.font.newImageRasterizer("if.png","abc de",2),love.font.newRasterizer(18,"mono"),love.font.newTrueTypeRasterizer(10,"none",1.5)} do
  P("R",r:getHeight(),r:getAdvance(),r:getAscent(),r:getDescent(),r:getLineHeight(),r:getGlyphCount(),r:hasGlyphs("a"),r:hasGlyphs("A","B"),r:type(),r:typeOf("Object"))
  for _,c in ipairs{"A","a","é"," ",0x3042,9} do local d=r:getGlyphData(c) P(d:getGlyph(),d:getGlyphString(),d:getWidth(),d:getHeight(),d:getAdvance(),d:getFormat(),d:getSize(),d:getBearing()) P(d:getBoundingBox()) P(d:getDimensions()) if d:getSize()>0 then local q,z=d:getString(),{0,0,0,0} for i=1,#q do z[(i-1)%4+1]=z[(i-1)%4+1]+math.floor(q:byte(i)/64+.5) end P(z) end end
  local d=love.font.newGlyphData(r,"A") P(d:type(),d:typeOf("Data"),d:clone():getSize())
 end
 local t=g.newText(serif,"Hello") P(t:getWidth(),t:getHeight(),t:getDimensions()) P(t:add("ab\ncd",10,10)) P(t:addf("some words to wrap",50,"center",30,40,.2)) P(t:getWidth(),t:getHeight(),t:getWidth(1),t:getHeight(2),t:getWidth(3),t:getWidth(9)) t:clear() P(t:getDimensions()) t:setf({{1,0,0},"red ",{0,0,1},"blue words"},60,"right") P(t:getDimensions()) t:setFont(def) P(t:getDimensions(),t:getFont()==def)
 E(g.newFont,"nofile.ttf") E(g.newFont,"main.lua") E(g.newFont,0) E(g.newFont,12,"foo") E(g.newImageFont,"if.png") E(g.print) E(g.print,{}) E(g.printf,"a",0,0,10,"middle") E(g.setFont,nil) E(def.getWidth,def) E(def.setFallbacks,def,bm) E(love.font.newRasterizer,"main.lua") E(def.setFilter,def,"foo") E(love.font.newGlyphData,3,4) E(def.hasGlyphs,def)
 E(g.printf,"a",0,0) E(g.newText) E(def.getWrap,def,"a")
end
function love.draw()
 g.print("Hello AVA fi",2,2) g.setFont(serif) g.print("Hello AVAB\nline two",2,20) g.setFont(mono) g.print("Hello mono 123",2,60) g.setFont(none) g.print("Hello none 123",2,80)
 g.setFont(img) g.print("abc de cab",2,100) g.setFont(bm) g.print("AB ABé",2,115) g.setColor(1,.5,.2) g.print({{1,1,0},"AB",{0,1,1},"é AB"},70,115) g.setColor(1,1,1)
 g.setFont(serif) for i,a in ipairs{"left","right","center","justify"} do g.printf("one two three four five six seven",130+(i-1)*66,2,62,a) end
 g.printf({{1,0,0},"red text ",{0,1,0},"green words run on ",{0.3,0.3,1,.7},"blue"},130,90,80,"center")
 g.print("Rotated",230,100,.4,1.5,1.2,2,3,.1) g.print("scaled",290,95,0,2)
 def:setLineHeight(1.6) g.setFont(def) g.print("a\nb",350,90) def:setLineHeight(1)
 local f=g.newFont(12,"normal",2) g.print("dpi two",2,140) g.setFont(f) g.print("dpi two",60,140)
 local t=g.newText(serif,"Text") t:add("obj",30,10,.3) t:addf({{1,.5,0},"wrapped words"},50,"right",60,0) g.draw(t,130,140) g.draw(t,260,140,.1,1.2)
 g.setFont(img) g.printf("ab cd de abc",2,160,30,"justify")
end
local n=0
local function shot(d) local w,h=d:getDimensions() for y=0,h-1,3 do local r={} for x=0,w-1,4 do local a,b,c=d:getPixel(x,y) r[#r+1]=("%x%x%x"):format(a*7+0.5,b*7+0.5,c*7+0.5) end print(table.concat(r)) end end
function love.update() n=n+1 if n==2 then love.graphics.captureScreenshot(function(d) shot(d) love.event.quit() end) end end
