-- one small picture for every way to draw; run.sh compares what OpenGL and the software renderer make of them
local g=love.graphics
local cells,names={},{}
local function cell(n,f) cells[#cells+1]=f names[#names+1]=n end
local W,H=100,60
local img,tri,mb
local function pic() local d=love.image.newImageData(32,32) d:mapPixel(function(x,y) return x/31,y/31,((x+y)%8<4) and 1 or 0.2,(x-16)^2+(y-16)^2<220 and 1 or 0.3 end) return d end
function love.load()
  img=g.newImage(pic())
  for _,m in ipairs{"alpha","add","subtract","replace","screen"} do for _,a in ipairs{"alphamultiply","premultiplied"} do
    cell(m.." "..a:sub(1,5),function() g.setColor(0.3,0.5,0.7) g.rectangle("fill",5,5,60,40) g.setBlendMode(m,a) g.setColor(1,0.8,0.6,0.7) g.draw(img,10,12) g.circle("fill",60,30,20) g.setBlendMode("alpha") end) end end
  for _,m in ipairs{"multiply","lighten","darken","none"} do cell(m,function() g.setColor(0.3,0.5,0.7) g.rectangle("fill",5,5,60,40) g.setBlendMode(m,"premultiplied") g.setColor(1,0.8,0.6,0.7) g.draw(img,10,12) g.circle("fill",60,30,20) g.setBlendMode("alpha") end) end
  local c1,c2=g.newCanvas(40,40),g.newCanvas(40,40)
  cell("two targets",function() g.setCanvas(c1,c2) g.clear(0,0,0,0) g.setColor(1,0.5,0.2) g.circle("fill",20,20,15) g.draw(img,0,0) g.setCanvas() g.setColor(1,1,1) g.draw(c1,5,8) g.draw(c2,50,8) end)
  local eff=g.newShader[[vec4 effect(vec4 c, Image t, vec2 u, vec2 p){ return vec4(u,p.x/100.0,1.0); }]]
  cell("two targets sh",function() g.setCanvas(c1,c2) g.clear(0,0,0,0) g.setShader(eff) g.circle("fill",20,20,15) g.draw(img,0,0) g.setShader() g.setCanvas() g.setColor(1,1,1) g.draw(c1,5,8) g.draw(c2,50,8) end)
  local old=g.newShader[[void effect(){ gl_FragColor=vec4(VaryingTexCoord.xy,0.5,1.0); }]]
  cell("two fragcolor",function() g.setCanvas(c1,c2) g.clear(0,0,0,0) g.setShader(old) g.draw(img,0,0) g.setShader() g.setCanvas() g.setColor(1,1,1) g.draw(c1,5,8) g.draw(c2,50,8) end)
  cell("stencil",function() g.stencil(function() g.circle("fill",30,30,20) g.circle("fill",50,30,20) end,"increment") g.setStencilTest("equal",2) g.setColor(1,1,0) g.rectangle("fill",0,0,100,60) g.setStencilTest("less",2) g.setColor(0,0.5,1) g.rectangle("fill",0,0,100,60) g.setStencilTest() end)
  cell("scissor",function() g.setScissor(((#cells>0) and 0 or 0)+g.X+10,g.Y+10,40,25) g.setColor(1,0,0) g.rectangle("fill",0,0,100,60) g.setScissor() end)
  cell("mask",function() g.setColorMask(true,false,true,true) g.setColor(1,1,1) g.draw(img,4,4) g.setColorMask() end)
  tri=g.newMesh({{5,5,0,0,1,0,0},{60,5,1,0,0,1,0},{5,50,0,1,0,0,1}},"triangles")
  for _,k in ipairs{"back","front"} do for _,w in ipairs{"cw","ccw"} do cell("cull "..k.." "..w,function() g.setMeshCullMode(k) g.setFrontFaceWinding(w) g.setColor(1,1,1) g.draw(tri,0,0) g.draw(tri,95,0,0,-0.5,1) g.setCanvas(c1) g.clear(0,0,0,0) g.draw(tri,0,0,0,0.5) g.setCanvas() g.setMeshCullMode("none") g.draw(c1,50,25) g.setFrontFaceWinding("ccw") end) end end
  cell("wire",function() g.setWireframe(true) g.setColor(1,1,1) g.circle("fill",30,30,20) g.draw(tri,40,0) g.setWireframe(false) end)
  cell("points",function() g.setPointSize(5) g.setColor(1,1,1) g.points(10,10,20.5,20.5,30,30) g.setPointSize(1) g.points(40,10,41,11,42.5,12.5) g.setPointSize(8) g.points({{60,20,1,0,0},{70,30,0,1,0,0.5}}) g.setPointSize(1) end)
  local ms=g.newCanvas(40,40,{msaa=4})
  cell("msaa canvas",function() g.setCanvas(ms) g.clear(0,0,0,0) g.setColor(1,1,1) g.draw(tri,3,3,0.2,0.6) g.setCanvas() g.draw(ms,5,5) g.draw(ms,50,5,0,1.2) end)
  cell("msaa stencil",function() g.setCanvas{ms,stencil=true} g.clear() g.stencil(function() g.circle("fill",20,20,14) end) g.setStencilTest("greater",0) g.setColor(1,0.5,0) g.rectangle("fill",0,0,40,40) g.setStencilTest() g.setCanvas() g.setColor(1,1,1) g.draw(ms,5,5) end)
  local mip=g.newImage(pic(),{mipmaps=true})
  cell("mipmaps",function() g.setColor(1,1,1) g.draw(mip,2,2,0,0.5) g.draw(mip,30,2,0.3,0.3) g.draw(mip,50,2,0,0.13) mip:setMipmapFilter("nearest",1) g.draw(mip,60,2,0,0.4) mip:setMipmapFilter("linear",0) end)
  local wr=g.newImage(pic()) local q=g.newQuad(-20,-10,80,50,32,32)
  for _,m in ipairs{"repeat","mirroredrepeat","clampzero","clamp"} do cell("wrap "..m,function() wr:setWrap(m) g.setColor(1,1,1) g.draw(wr,q,5,5) end) end
  cell("nearest",function() local i=wr i:setWrap("clamp") i:setFilter("nearest","nearest") g.setColor(1,1,1) g.draw(i,5,2,0.1,1.7) i:setFilter("linear","linear") end)
  for _,f in ipairs{"r8","rg8","rgba4","rgb5a1","rgb565","rgb10a2","rg11b10f","r16f","rgba16f","r32f","rgba32f","srgba8","rgba16"} do local cv=g.newCanvas(40,40,{format=f})
    cell("fmt "..f,function() g.setCanvas(cv) g.clear(0.1,0.2,0.3,1) g.setColor(1,1,1,0.8) g.draw(img,4,4) g.setCanvas() g.setColor(1,1,1) g.draw(cv,5,5) end) end
  local dc=g.newCanvas(40,40,{format="depth24",readable=true}) local dsh=g.newShader[[vec4 position(mat4 m, vec4 p){ vec4 q=m*p; q.z=p.x/60.0*2.0-1.0; return q; }]]
  cell("read depth",function() g.setCanvas{depthstencil=dc} g.clear(false,false,1) g.setDepthMode("less",true) g.setShader(dsh) g.rectangle("fill",0,0,30,40) g.setShader() g.setDepthMode() g.setCanvas() g.setColor(1,1,1) g.draw(dc,5,5) end)
  local arr=g.newArrayImage{pic(),love.image.newImageData(32,32)} local ash=g.newShader[[uniform ArrayImage a; vec4 effect(vec4 c, Image t, vec2 u, vec2 p){ return mix(Texel(a,vec3(u,0.0)),Texel(a,vec3(u,1.0)),0.5); }]]
  cell("array",function() g.setColor(1,1,1) g.drawLayer(arr,1,4,4) ash:send("a",arr) g.setShader(ash) g.draw(img,50,4) g.setShader() end)
  local vol=g.newVolumeImage{pic(),love.image.newImageData(32,32),pic(),pic()} local vsh=g.newShader[[uniform VolumeImage a; vec4 effect(vec4 c, Image t, vec2 u, vec2 p){ return Texel(a,vec3(u,u.x)); }]]
  cell("volume",function() vsh:send("a",vol) g.setShader(vsh) g.draw(img,4,4) g.setShader() end)
  local inst=g.newMesh({{"InstancePosition","float",2},{"VertexColor","byte",4}},{{0,0,1,0,0,1},{20,5,0,1,0,1},{40,10,0,0,1,1},{60,15,1,1,0,1}},"points") local m2=g.newMesh({{0,0},{15,0},{0,15}},"triangles")
  m2:attachAttribute("InstancePosition",inst,"perinstance") m2:attachAttribute("VertexColor",inst,"perinstance") local ish=g.newShader[[attribute vec2 InstancePosition; vec4 position(mat4 m, vec4 p){ p.xy+=InstancePosition; return m*p; }]]
  cell("instanced",function() g.setColor(1,1,1) g.setShader(ish) g.drawInstanced(m2,4,5,5) g.setShader() end)
  local sb=g.newSpriteBatch(img,20) for i=0,5 do sb:setColor(1,i/5,1-i/5) sb:add(i*10,i*4,i*0.2,0.5) end
  cell("batch",function() g.setColor(1,1,1) g.draw(sb,2,2) end)
  cell("lines",function() for i,j in ipairs{"none","bevel","miter"} do g.setLineJoin(j) g.setLineWidth(i*2) g.setLineStyle(i==2 and "rough" or "smooth") g.setColor(1,1,0.5) g.line(5+i*25,5,i*25,30,20+i*25,30,10+i*25,50) end g.setLineWidth(1) g.setLineStyle("smooth") g.setLineJoin("miter") end)
  cell("shapes",function() g.setColor(0.6,0.9,1) g.rectangle("fill",5,5,30,20,6) g.rectangle("line",40,5,30,20,6) g.ellipse("line",20,42,15,9) g.arc("fill",55,42,15,0.3,2.5) g.polygon("fill",75,30,95,35,85,55) end)
  local pw=g.newShader[[varying vec3 q; vec4 position(mat4 m, vec4 p){ q=VertexTexCoord.xyz; vec4 r=m*p; r.w=1.0+VertexTexCoord.x; r.xy*=r.w; return r; }]]
  local pp=g.newShader([[varying vec2 q; vec4 position(mat4 m, vec4 p){ q=p.xy; return m*p; }]],[[varying vec2 q; uniform mat3 k; uniform vec4 v[3]; uniform bool b; uniform ivec2 iv; vec4 effect(vec4 c, Image t, vec2 u, vec2 p){ vec3 r=k*vec3(q/60.0,1.0); vec4 o=vec4(fract(r),1.0)*0.5+v[1]*0.3+v[2]*0.2; if(b) o.r+=float(iv.y)*0.1; return o; }]])
  cell("uniforms",function() pp:send("k",{{1,2,0.1},{0.5,1,0.2},{0,1,0.5}}) pp:send("v",{1,1,1,1},{1,0,0,1},{0,0,1,1}) pp:send("b",true) pp:send("iv",{3,4}) g.setShader(pp) g.rectangle("fill",5,5,40,40) pp:send("b",false) g.rectangle("fill",50,5,40,40) g.setShader() end)
  cell("persp",function() g.setShader(pw) g.setColor(1,1,1) g.draw(img,10,5,0,1.4) g.setShader() end)
  local der=g.newShader[[vec4 effect(vec4 c, Image t, vec2 u, vec2 p){ return vec4(dFdx(p.x)*0.5,dFdy(p.y)*0.5+0.25,fwidth(u.x)*10.0,1.0)*(gl_FrontFacing?1.0:0.5); }]]
  cell("derivs",function() g.setShader(der) g.draw(img,5,5) g.draw(img,80,5,0,-1,1) g.setCanvas(c1) g.clear() g.draw(img,0,0) g.setCanvas() g.setShader() g.draw(c1,60,20,0,0.8) end)
  cell("readback",function() g.setCanvas(c1) g.clear(0,0,0,0) g.draw(img) g.setCanvas() local d=c1:newImageData() d:mapPixel(function(x,y,r,gg,b,a) return b,r,gg,a end) g.setColor(1,1,1) local k=g.newImage(d) g.draw(k,5,5) d:setPixel(3,3,1,1,1,1) k:replacePixels(d) g.draw(k,50,5) end)
  cell("clear many",function() g.setCanvas(c1,c2) g.clear({1,0,0,1},{0,0,1,0.5}) g.setCanvas() g.setColor(1,1,1) g.draw(c1,5,5) g.draw(c2,50,5) end)
  cell("video tex",function() g.setColor(1,1,1) g.push() g.translate(30,20) g.rotate(0.5) g.scale(1.5,0.7) g.shear(0.2,0.1) g.draw(img,0,0,0,1,1,8,8) g.pop() end)
  cell("text",function() g.setColor(1,0.8,0.8) g.print("AVA text",5,5) g.printf("wrapped centred words",5,20,60,"center") g.print("rot",70,20,0.6,1.5) end)
end
function love.draw()
  g.clear(0.08,0.1,0.12,1) for i,f in ipairs(cells) do local x,y=((i-1)%8)*W,math.floor((i-1)/8)*H g.push("all") g.X,g.Y=x,y g.translate(x,y) f() g.pop() end
  g.captureScreenshot(function(i) love.filesystem.write("all.raw",i:getString()) end) love.draw=function() love.event.quit() end
end
