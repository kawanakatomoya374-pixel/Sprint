io.stdout:setvbuf("no")
function love.errorhandler(m) print("ERR",m) print(debug.traceback()) return function() return 1 end end
local g=love.graphics
local function b32(v) return string.char(math.floor(v/16777216)%256,math.floor(v/65536)%256,math.floor(v/256)%256,v%256) end
local function l32(v) return b32(v):reverse() end
local function l(...) local r={} for i=1,select("#",...) do local v=select(i,...) r[i]=type(v)=="number" and l32(v) or v end return table.concat(r) end
local function pat(n) local t={} for i=1,n do t[i]=string.char((i*37+math.floor(i/7)*11)%256) end return table.concat(t) end
local function dds(w,h,mips,pf,data,dx10) return l("DDS ",124,0x1007,h,w,0,0,mips,("\0"):rep(44),32,pf,0x1000,0,0,0,0,dx10 or "",data) end
local function fourcc(s) return l(4,s,0,0,0,0,0) end
local function rgb(fl,bits,r,g,b,a) return l(fl,0,bits,r,g,b,a) end
local function pvr3(w,h,fmt,ch,mips,data,meta) return l("PVR\3",0,fmt,0,0,ch,h,w,1,1,1,mips,#(meta or ""),meta or "",data) end
local function pvr2(w,h,ty,mips,data) return l(52,h,w,mips,ty,#data,4,0,0,0,0,"PVR!",1,data) end
local function pkm(w,h,ty,data) local function s(v) return string.char(math.floor(v/256),v%256) end return "PKM 20"..s(ty)..s(w)..s(h)..s(w)..s(h)..data end
local function astc(x,y,z,w,h,data) local function t(v) return string.char(v%256,math.floor(v/256),0) end return "\19\171\161\92"..string.char(x,y,z)..t(w)..t(h)..t(1)..data end
local function ktx(code,w,h,mips,data,o) o=o or {} return l("\171KTX 11\187\r\n\26\n",0x04030201,0,1,0,code,0x1908,w,h,o.d or 0,o.a or 0,o.f or 1,mips,#(o.kv or ""),o.kv or "",data) end
local files={
 dxt1=dds(8,8,1,fourcc"DXT1",pat(32)), dxt1m=dds(8,8,4,fourcc"DXT1",pat(32+8+8+8)), dxt5=dds(10,6,1,fourcc"DXT5",pat(96)), dxt2=dds(4,4,1,fourcc"DXT2",pat(16)), ati2=dds(4,4,1,fourcc"ATI2",pat(16)),
 bc7=dds(8,4,1,fourcc"DX10",pat(32),l(98,3,0,1,0)), short=dds(8,8,2,fourcc"DXT1",pat(32)), mips0=dds(4,4,0,fourcc"DXT1",pat(8)),
 rgba=dds(3,2,1,rgb(0x41,32,0xff,0xff00,0xff0000,0xff000000),pat(24)), bgra=dds(3,2,1,rgb(0x41,32,0xff0000,0xff00,0xff,0xff000000),pat(24)), bgrx=dds(3,2,1,rgb(0x40,32,0xff0000,0xff00,0xff,0),pat(24)),
 r565=dds(3,2,1,rgb(0x40,16,0xf800,0x7e0,0x1f,0),pat(12)), a1=dds(3,2,1,rgb(0x41,16,0x7c00,0x3e0,0x1f,0x8000),pat(12)), lum=dds(3,2,1,rgb(0x20000,8,0xff,0,0,0),pat(6)), la=dds(3,2,1,rgb(0x20001,16,0xff,0,0,0xff00),pat(12)),
 a8=dds(3,2,1,rgb(2,8,0,0,0,0xff),pat(6)), f16=dds(2,1,1,l(4,113,0,0,0,0,0),pat(16)), rgb10=dds(2,2,1,rgb(0x40,32,0x3ff00000,0xffc00,0x3ff,0xc0000000),pat(16)), rgb24=dds(2,2,1,rgb(0x40,24,0xff0000,0xff00,0xff,0),pat(12)),
 pvr_dxt=pvr3(8,8,7,0,1,pat(32),pat(16)), pvr_bc4s=pvr3(4,4,12,1,1,pat(8)), pvr_astc=pvr3(12,12,40,0,1,pat(16)), pvr_etcm=pvr3(8,8,22,0,4,pat(56)), pvr_tc=pvr3(8,8,3,0,1,pat(32)), pvr_bad=pvr3(8,8,60,0,1,pat(32)), pvr_short=pvr3(16,16,7,0,1,pat(32)),
 pvr2=pvr2(8,8,0x36,1,pat(32)), pvr2t=pvr2(16,16,0x18,1,pat(64)), pkm1=pkm(4,4,1,pat(8)), pkm7=pkm(4,8,8,pat(32)), pkmbad=pkm(4,4,9,pat(8)),
 ast=astc(5,4,1,10,6,pat(64)), astbad=astc(7,7,1,7,7,pat(16)), astshort=astc(4,4,1,8,8,pat(20)),
 ktxm=ktx(0x9274,8,8,4,l(32,pat(32),8,pat(8),8,pat(8),8,pat(8)),{kv="abcd1234"}), ktxbad=ktx(0x1908,4,4,1,l(8,pat(8))), ktxarr=ktx(0x9274,4,4,1,l(8,pat(8)),{a=2}), ktx3=ktx(0x9274,4,4,1,l(8,pat(8)),{d=2}), ktxcube=ktx(0x9274,4,4,1,l(8,pat(8)),{f=6}),
 ktxeof=ktx(0x9274,4,4,3,l(8,pat(8))), png="\137PNGnot", none=pat(200)}
local names={} for k in pairs(files) do names[#names+1]=k end table.sort(names)
local F={{0x8D64,8,4,4,"ETC1"},{0x9270,8,4,4,"EACr"},{0x9271,8,4,4,"EACrs"},{0x9272,16,4,4,"EACrg"},{0x9273,16,4,4,"EACrgs"},{0x9274,8,4,4,"ETC2rgb"},{0x9276,8,4,4,"ETC2rgba1"},{0x9278,16,4,4,"ETC2rgba"},
{0x83F0,8,4,4,"DXT1"},{0x83F2,16,4,4,"DXT3"},{0x83F3,16,4,4,"DXT5"},{0x8DBB,8,4,4,"BC4"},{0x8DBC,8,4,4,"BC4s"},{0x8DBD,16,4,4,"BC5"},{0x8DBE,16,4,4,"BC5s"},{0x8E8C,16,4,4,"BC7"},{0x8E8E,16,4,4,"BC6hs"},{0x8E8F,16,4,4,"BC6h"}}
for i,s in ipairs{"4x4","5x4","5x5","6x5","6x6","8x5","8x6","8x8","10x5","10x6","10x8","10x10","12x10","12x12"} do local w,h=s:match("(%d+)x(%d+)") F[#F+1]={0x93B0+i-1,16,tonumber(w),tonumber(h),"ASTC"..s} end
local seed=12345
local function rnd() seed=(seed*16807)%2147483647 return math.floor(seed/256)%256 end
local function dump(im,m) local w,h=im:getPixelDimensions() local c=g.newCanvas(w,h) g.setCanvas(c) g.clear(0,0,0,0) g.setBlendMode("replace","premultiplied") g.draw(im) g.setCanvas() g.setBlendMode("alpha")
 local d=c:newImageData() local s=d:getString() local t={} for i=1,math.min(#s,64) do t[i]=("%x"):format(math.floor(s:byte(i)/16)) end return table.concat(t) end
function love.load()
 local S=love.filesystem.newFileData
 for _,n in ipairs(names) do local fd=S(files[n],n..".bin")
  print(n,love.image.isCompressed(fd))
  local ok,cd=pcall(love.image.newCompressedData,fd)
  if not ok then print("  cd",cd) else
   print("  cd",cd:getFormat(),cd:getMipmapCount(),cd:getSize(),cd:type(),cd:typeOf("Data"),#cd:getString(),cd:getString():byte(1,3))
   for m=1,cd:getMipmapCount() do print("  mip",m,cd:getWidth(m),cd:getHeight(m),cd:getDimensions(m)) end
   print("  range",pcall(cd.getWidth,cd,9)) print("  range",pcall(cd.getDimensions,cd,0))
   local c=cd:clone() print("  clone",c:getFormat(),c:getSize(),c:getString()==cd:getString())
  end
  local ok,id=pcall(love.image.newImageData,fd)
  if not ok then print("  id",id) else print("  id",id:getFormat(),id:getDimensions()) print("  px",id:getPixel(0,0)) print("  px",id:getPixel(1,0)) end
  for _,set in ipairs{false,{mipmaps=true}} do
  local ok,im=pcall(g.newImage,fd,set or nil)
  if not ok then print("  im",im) else print("  im",im:isCompressed(),im:getFormat(),im:getMipmapCount(),im:getDimensions()) im:setFilter("nearest","nearest") if n~="bc" then local ok,e=pcall(dump,im) print("  "..tostring(e)) end end end
 end
 for _,f in ipairs(F) do
  local N=6 local t={}
  for k=1,N*N do local b={} for i=1,f[2] do b[i]=rnd() end
   if f[5]=="BC7" then local m=k%9 b[1]=m<8 and (math.floor(b[1]/2^(m+1))*2^(m+1)+2^m)%256 or 0 end
   if f[5]=="BC6h" or f[5]=="BC6hs" then b[1]=b[1]-b[1]%32+k%32 end
   if f[5]:sub(1,4)=="ASTC" and k%16==0 then b[1]=0xfc b[2]=0xfd+(k%3==0 and 2 or 0) if k%32==0 then for i=3,8 do b[i]=255 end end end
   if f[5]:sub(1,4)=="ASTC" and k%4==1 then b[2]=b[2]-math.floor(b[2]/8)%4*8  b[2]=b[2]-math.floor(b[2]/32)*32+({0,1,4,5,6,8,9,10,12,13})[k%10+1]%8*32 end
   for i=1,f[2] do b[i]=string.char(b[i]) end t[k]=table.concat(b) end
  local w,h=N*f[3],N*f[4]
  local im=g.newImage(love.image.newCompressedData(S(ktx(f[1],w,h,1,l(#t*f[2],table.concat(t))),"x.ktx"))) im:setFilter("nearest","nearest")
  local c=g.newCanvas(w,h,{format="rgba32f"}) g.setCanvas(c) g.setBlendMode("replace","premultiplied") g.draw(im) g.setCanvas() g.setBlendMode("alpha")
  local d=c:newImageData() local r={}
  for y=0,h-1,f[4] do for x=0,w-1,f[3] do local a,b,e,q=d:getPixel(x+(y*7+x)%f[3],y+(x*5+y/f[4])%f[4]) r[#r+1]=("%.3g,%.3g,%.3g,%.3g"):format(a,b,e,q) end end
  print(f[5],table.concat(r," "))
 end
 local cd=love.image.newCompressedData(S(files.dxt1,"a.dds")) local i=g.newImage(cd)
 print(pcall(i.replacePixels,i,love.image.newCompressedData(S(files.dxt1m,"a.dds"))))
 print(pcall(i.replacePixels,i,love.image.newImageData(8,8))) print(pcall(i.replacePixels,i,love.image.newCompressedData(S(files.bc7,"a.dds"))))
 local a=g.newArrayImage({cd,cd}) print(a:getLayerCount(),a:getFormat(),a:isCompressed())
 print(pcall(g.newArrayImage,{cd,love.image.newImageData(8,8)}))
 love.event.quit()
end
