-- things that change while a frame is drawn and between frames: canvases, meshes, pictures, uniforms, the window itself
local g=love.graphics
local n=0
local cv,mesh,idx,im,data,sb,sh,big
local function sum(d) local s=0 for y=0,d:getHeight()-1,7 do for x=0,d:getWidth()-1,5 do local r,gg,b=d:getPixel(x,y) s=(s*31+math.floor(r*15+.5)*256+math.floor(gg*15+.5)*16+math.floor(b*15+.5))%1000003 end end return s end
function love.load()
  mesh=g.newMesh({{0,0,0,0,1,0,0},{40,0,1,0,0,1,0},{40,40,1,1,0,0,1},{0,40,0,1,1,1,1}},"fan","dynamic")
  data=love.image.newImageData(16,16) im=g.newImage(data) im:setFilter("nearest") sb=g.newSpriteBatch(im,8)
  sh=g.newShader[[uniform float k; uniform Image other; vec4 effect(vec4 c, Image t, vec2 u, vec2 p){ return Texel(t,u)*c*k+Texel(other,u)*0.5; }]]
end
function love.draw()
  n=n+1
  if n==4 then love.window.setMode(260,180) print("mode",g.getDimensions()) end
  if n==6 then love.window.updateMode(300,220,{}) print("mode",g.getDimensions()) end
  if n==8 then love.window.setMode(300,200,{resizable=true}) end
  g.clear(0.1,0.1,0.2)
  -- canvases made and dropped every frame
  for i=1,6 do local c=g.newCanvas(20+i,20+n) g.setCanvas(c) g.clear(i/6,0.5,0) g.setColor(1,1,1) g.circle("fill",10,10,4) g.setCanvas() g.draw(c,(i-1)*40,2) end
  collectgarbage()
  -- a mesh that changes between two draws of the same frame
  mesh:setVertex(1,-n,0,0,0,1,0,0) g.draw(mesh,20,50) mesh:setVertex(1,n,5,0,0,0,1,1) g.draw(mesh,80,50) mesh:setVertexMap(1,2,3) g.draw(mesh,140,50) mesh:setVertexMap() mesh:setDrawRange(2,3) g.draw(mesh,200,50) mesh:setDrawRange()
  -- an image that changes between two draws
  data:setPixel(n%16,3,1,0,0,1) im:replacePixels(data) g.draw(im,10,100,0,3) data:mapPixel(function(x,y) return x/15,y/15,n/12,1 end) im:replacePixels(data) g.draw(im,70,100,0,3)
  -- a uniform that changes between two draws
  g.setShader(sh) sh:send("other",im) sh:send("k",0.3) g.draw(im,130,100,0,3) sh:send("k",1) g.draw(im,190,100,0,3) g.setShader()
  -- a canvas read back and drawn on again
  local c=g.newCanvas(30,30) g.setCanvas(c) g.clear(0,0,0,1) g.rectangle("fill",5,5,10,10) g.setCanvas() local d=c:newImageData() g.setCanvas(c) g.setColor(1,0,1) g.rectangle("fill",15,15,10,10) g.setCanvas() g.setColor(1,1,1) g.draw(c,250,60) local e=c:newImageData()
  print(n,"readback",sum(d),sum(e))
  sb:clear() for i=1,5 do sb:setColor(i/5,1,n/12) sb:add(i*12,150,i*n*0.1) end sb:flush() g.draw(sb) sb:set(1,100,150) g.draw(sb,80,0)
  g.print(("%d stats"):format(n),5,185)
  if n==2 or n==5 or n==7 or n==11 then local k=n g.captureScreenshot(function(i) print("shot",k,i:getWidth(),i:getHeight()) love.filesystem.write("changes"..k..".raw",i:getString()) end) end
  if n==12 then sh:release() cv=nil love.event.quit() end
end
