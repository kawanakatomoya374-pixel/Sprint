-- shaders, stencil and depth tests, meshes, textures of every kind; what they give is what LOVE 11.5 gives
local function scene1()
local g=love.graphics
local s1,s2,s3,img,m,cv,arr
function love.load()
 s1=g.newShader[[extern number k; extern vec3 col; vec4 effect(vec4 c, Image t, vec2 u, vec2 p) { return vec4(p.x/200.0, sin(p.y*0.1)*0.5+0.5, k, 1.0)*c*vec4(col,1.0); }]]
 s1:send("k",0.5) s1:sendColor("col",{1,0.8,0.9})
 s2=g.newShader[[extern vec2 off; varying vec2 vp;
 #ifdef VERTEX
 vec4 position(mat4 m, vec4 v) { vp=v.xy; v.x += sin(v.y*0.2)*5.0; return m*v; }
 #endif
 #ifdef PIXEL
 vec4 effect(vec4 c, Image t, vec2 u, vec2 p) { vec4 q=Texel(t,u+off); if (length(u-0.5)>0.45) discard; return q*c+vec4(fract(vp*0.05),0.0,0.0); }
 #endif]]
 s2:send("off",{0.1,0.05})
 local d=love.image.newImageData(16,16) d:mapPixel(function(x,y) return x/15,y/15,(x+y)%2,1 end)
 img=g.newImage(d) img:setWrap("repeat","mirroredrepeat")
 s3=g.newShader[[extern float a[3]; extern mat4 m; vec4 effect(vec4 c, Image t, vec2 u, vec2 p) { float s=0.0; for(int i=0;i<3;i++) s+=a[i]*float(i+1); vec4 v=m*vec4(u,0.0,1.0); float w=fwidth(u.x*30.0); return vec4(mod(floor(u.x*10.0)+floor(u.y*10.0),2.0)*s, v.x, w, 1.0); }]]
 s3:send("a",0.1,0.2,0.1) s3:send("m",{{0.5,0.2,0,0.1},{0,1,0,0},{0,0,1,0},{0,0,0,1}})
 m=g.newMesh({{0,0,0,0},{60,0,1,0},{60,60,1,1,0,1,0},{0,60,0,1}},"fan") m:setTexture(img)
 cv=g.newCanvas(60,60)
 arr=g.newArrayImage({d,d})
end
function love.draw()
 g.setShader(s1) g.rectangle("fill",5,5,60,60) g.setColor(1,0.5,0.5,0.6) g.circle("fill",40,60,20) g.setColor(1,1,1)
 g.setShader(s2) g.draw(img,100,40,0.2,3,3,8,8) g.setColor(0.5,1,0.5) g.draw(m,130,10) g.setColor(1,1,1)
 g.setShader(s3) g.rectangle("fill",200,5,50,50) g.draw(img,260,5,0,3,3) g.draw(m,320,10,0.3)
 g.setShader()
 g.setCanvas{cv,stencil=true} g.clear() g.stencil(function() g.circle("fill",30,30,20) end) g.setStencilTest("greater",0) g.rectangle("fill",0,0,60,60) g.setStencilTest() g.setCanvas()
 g.draw(cv,5,100)
 g.stencil(function() g.rectangle("fill",80,100,40,40) g.setStencilTest() end,"replace",2) g.stencil(function() g.circle("fill",110,120,25) end,"increment",1,true)
 g.setStencilTest("equal",3) g.setColor(1,0,0) g.rectangle("fill",70,90,100,100) g.setStencilTest("equal",2) g.setColor(0,1,0) g.rectangle("fill",70,90,100,100) g.setStencilTest("equal",1) g.setColor(0,0,1) g.rectangle("fill",70,90,100,100) g.setStencilTest() g.setColor(1,1,1)
 g.setColorMask(true,false,true,true) g.rectangle("fill",150,100,30,30) g.setColorMask() 
 g.draw(img,g.newQuad(-8,-8,48,48,16,16),200,80)
 g.draw(arr,260,80,0,2,2) g.drawLayer(arr,2,300,80,0,2,2)
 g.push() g.translate(300,130) g.scale(2) g.rotate(0.3) g.setShader(s3) g.line(0,20,20,25,30,10) g.setLineStyle("rough") g.line(0,40,20,45,30,30) g.setLineStyle("smooth") g.ellipse("line",60,10,10,20) g.pop() g.setShader()
end

return love.load, love.draw end
local function scene2()
local g=love.graphics
local function P(...) print(...) end
local function try(n,f,...) local r={pcall(f,...)} for i=1,#r do r[i]=tostring(r[i]):gsub("^.-main.lua:%d+: ","") end P(n,unpack(r)) end
local img,vf,m1,m2,depth,mrt,c1,c2,cube,cs,vol,vs,arr,as
function love.load()
 local function d(w,f) local d=love.image.newImageData(w,w) d:mapPixel(f) return d end
 local base=d(32,function(x,y) return (math.floor(x/4)+math.floor(y/4))%2,x/31,y/31,1 end)
 img=g.newImage(base,{mipmaps=true}) img:setFilter("linear","nearest")
 m1=g.newMesh({{"VertexPosition","float",3},{"VertexColor","byte",4}},{{-20,-20,-5,1,0,0},{20,-20,5,0,1,0},{0,20,0,0,0,1},{-20,10,5,1,1,0},{20,10,-5,0,1,1},{0,-25,0,1,0,1}},"triangles")
 m2=g.newMesh({{0,0},{6,0},{0,6}},"triangles")
 local inst=g.newMesh({{"Off","float",2},{"Tint","byte",4}},{{0,0,1,0,0,1},{10,3,0,1,0,1},{20,6,0,0,1,1},{30,9,1,1,1,0.5}},nil,"static")
 m2:attachAttribute("Off",inst,"perinstance") m2:attachAttribute("Tint",inst,"perinstance")
 vs=g.newShader[[varying vec4 tc; 
#ifdef VERTEX
attribute vec2 Off; attribute vec4 Tint;
vec4 position(mat4 m, vec4 v){ v.xy+=Off; tc=Tint; return m*v; }
#endif
#ifdef PIXEL
vec4 effect(vec4 c, Image t, vec2 u, vec2 p){ return c*tc; }
#endif]]
 depth=g.newShader[[#ifdef VERTEX
vec4 position(mat4 m, vec4 v){ vec4 p=m*vec4(v.xy,0.0,1.0); p.z=v.z/10.0; return p; }
#endif]]
 mrt=g.newShader[[void effect(){ love_Canvases[0]=vec4(1.0,0.0,0.5,1.0)*VaryingColor; love_Canvases[1]=vec4(VaryingTexCoord.xy,0.0,1.0); }]]
 c1=g.newCanvas(40,40) c2=g.newCanvas(40,40,{format="rgba16f"})
 local f={} for i=1,6 do f[i]=d(8,function(x,y) return i%2,(i%3)/2,(x+y)/14,1 end) end
 cube=g.newCubeImage(f)
 cs=g.newShader[[uniform CubeImage cu; vec4 effect(vec4 c, Image t, vec2 u, vec2 p){ vec2 a=(fract(p/50.0)*2.0-1.0); vec3 d=normalize(vec3(a, 1.0-length(a))); return Texel(cu,d.zxy)*0.7+Texel(cu,-d)*0.3; }]]
 cs:send("cu",cube)
 local l={} for i=1,4 do l[i]=d(4,function(x,y) return i/4,x/3,y/3,1 end) end
 vol=g.newVolumeImage(l) vol:setFilter("linear")
 as=g.newShader[[uniform VolumeImage v; vec4 effect(vec4 c, Image t, vec2 u, vec2 p){ return Texel(v,vec3(p.xy/40.0, fract(p.x/33.0))); }]]
 as:send("v",vol)
 try("hasUniform",as.hasUniform,as,"v") try("u2",as.hasUniform,as,"nope")
 try("send",as.send,as,"nope",1) try("send2",as.send,as,"v",3) try("send3",as.send,as,"v",img)
 try("send4",depth.send,depth,"TransformMatrix",3)
 try("warn",as.getWarnings,as)
 try("fmt",function() return img:getMipmapCount(),img:getMipmapFilter() end)
 try("cv",function() return c2:getFormat(),c2:getMSAA(),c2:getMipmapMode(),c2:isReadable(),c2:getDepth(),c2:getLayerCount() end)
 try("cube",function() return cube:getTextureType(),cube:getLayerCount(),cube:getDepth(),cube:getWidth(),vol:getDepth(),vol:getLayerCount() end)
 try("vol draw",g.draw,vol,0,0) try("cube draw",g.draw,cube,0,0)
 try("mesh",function() local t=m1:getVertexFormat() return #t,t[1][1],t[1][2],t[1][3],t[2][2],m1:getVertexCount(),m1:getDrawMode(),m1:getVertex(2) end)
 try("mva",m1.getVertexAttribute,m1,1,2) try("mva2",m1.getVertexAttribute,m1,1,3) try("ena",m1.isAttributeEnabled,m1,"Foo") try("ena2",m1.isAttributeEnabled,m1,"VertexColor")
 try("newcanvas",g.newCanvas,10,10,{format="foo"}) try("newcanvas",g.newCanvas,10,10,{foo=1}) try("newcanvas",g.newCanvas,-1,10)
 try("blend",g.setBlendMode,"multiply") try("blend",g.setBlendMode,"foo") try("blend",g.setBlendMode,"alpha","foo")
 try("st",g.setStencilTest,"foo",1) try("st",g.setStencilTest,"less") try("dm",g.setDepthMode,"foo",true) try("dm",g.setDepthMode,"less")
 try("cull",g.setMeshCullMode,"foo") try("wind",g.setFrontFaceWinding,"foo") try("wrap",img.setWrap,img,"foo") try("filt",img.setFilter,img,"foo")
 try("sh5",g.newShader,"vec4 effect(vec4 c, Image t, vec2 u, vec2 p){ return foo; }") 
 try("val",g.validateShader,false,"vec4 effect(vec4 c, Image t, vec2 u, vec2 p){ return c; }") 
 try("get",function() g.setColorMask(true,false,true,false) local a,b,c,d=g.getColorMask() g.setColorMask() return a,b,c,d,g.getColorMask() end)
 try("setcanvas",g.setCanvas,5) try("setcanvas",g.setCanvas,img) try("setcanvas2",g.setCanvas,{c1,g.newCanvas(5,5)}) try("setCanvas3",g.setCanvas,c1,c2) try("getc",function() local a,b=g.getCanvas() return a==c1,b==c2 end) g.setCanvas()
 try("self",function() g.setCanvas(c1) g.draw(c1) end) g.setCanvas()
 try("stc",function() g.setCanvas(c1) g.stencil(function() end) end) g.setCanvas()
end
function love.draw()
 for i=1,4 do g.draw(img,5+(i-1)*36,5,0,1/i,1/i) end
 g.draw(img,10,45,0.3,2,2)
 g.setCanvas{c1,depth=true} g.clear() g.push() g.origin() g.translate(20,20) g.setShader(depth) g.setDepthMode("less",true) g.draw(m1) g.setDepthMode() g.setShader() g.pop() g.setCanvas()
 g.setColor(1,1,1) g.draw(c1,150,5,0,2,2)
 g.setShader(vs) g.drawInstanced(m2,4,240,5,0,2,2) g.setShader()
 g.setCanvas(c1,c2) g.clear({0,0,0.3,1},{0,0.2,0,1}) g.setShader(mrt) g.draw(img,4,4) g.setShader() g.setCanvas()
 g.setBlendMode("alpha","premultiplied") g.draw(c1,240,50) g.draw(c2,290,50) g.setBlendMode("alpha")
 g.setShader(cs) g.rectangle("fill",0,100,100,100) g.setShader(as) g.rectangle("fill",105,100,90,90) g.setShader()
 g.setWireframe(true) g.rectangle("fill",210,110,40,40) g.circle("fill",230,170,20,8) g.setWireframe(false)
 g.setMeshCullMode("back") g.draw(m1,280,130) g.setMeshCullMode("front") g.draw(m1,330,130) g.setMeshCullMode("none") g.setPointSize(5) g.points(350,20,360,25,370,60) 
 local bm={"alpha","add","subtract","multiply","lighten","darken","screen","replace"}
 for i,b in ipairs(bm) do local pm=(b=="multiply" or b=="lighten" or b=="darken") g.setBlendMode("alpha") g.setColor(0.3,0.5,0.7,0.8) g.rectangle("fill",255+i*16,165,14,30) g.setBlendMode(b,pm and "premultiplied" or "alphamultiply") g.setColor(0.8,0.4,0.2,0.6) g.rectangle("fill",255+i*16,175,10,15) end g.setBlendMode("alpha") g.setColor(1,1,1)
 end

return love.load, love.draw end
local load1,draw1=scene1() local load2,draw2=scene2()
local n=0
function love.load() load1() load2() end
function love.draw() love.graphics.reset() if n<3 then draw1() else draw2() end end
local function shot(d) local w,h=d:getDimensions() for y=4,h-1,8 do local r={} for x=2,w-1,5 do local a,b,c=d:getPixel(x,y) r[#r+1]=("%x%x%x"):format(a*15+0.5,b*15+0.5,c*15+0.5) end print(table.concat(r)) end end
function love.update() n=n+1
 if n==2 then love.graphics.captureScreenshot(shot) end
 if n==5 then love.graphics.captureScreenshot(function(d) shot(d) love.event.quit() end) end
end
