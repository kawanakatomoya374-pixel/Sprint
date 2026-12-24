io.stdout:setvbuf("no")
function love.errorhandler(m) print("ERR",m) print(debug.traceback()) return function() return 1 end end
local A,SO=love.audio,love.sound
local function P(n,...) print(n,...) end
local function E(n,f,...) local r={pcall(f,...)} for i=1,#r do r[i]=tostring(r[i]):gsub("0x%x+","0x"):gsub("^(table):.*","%1"):gsub("bad argument #%d to '[^']*'","bad argument") end print(n,table.concat(r,"\t")) end
local function M(o,m,...) local a={...} local n=select("#",...) E(m,function() local r={o[m](o,unpack(a,1,n))} return unpack(r) end) end
function love.load()
 print(A.getVolume(),A.getPosition()) print(A.getOrientation()) print(A.getVelocity()) print(A.getDopplerScale(),A.getDistanceModel(),A.getActiveSourceCount())
 print(A.getMaxSceneEffects(),A.getMaxSourceEffects(),A.isEffectsSupported(),A.setMixWithSystem(true))
 A.setVolume(0.3) A.setPosition(1.1,2,3) A.setVelocity(4,5) A.setOrientation(1,2,3,4,5,6.6) A.setDopplerScale(2)  A.setDistanceModel("linear")
 print(A.getVolume(),A.getPosition()) print(A.getOrientation()) print(A.getVelocity()) print(A.getDopplerScale(),A.getDistanceModel())
 E("dm",A.setDistanceModel,"x") E("vol",A.setVolume) E("vol",A.setVolume,-1) print(A.getVolume()) E("pos",A.setPosition,1) A.setVolume(1) A.setVelocity(0,0,0) A.setPosition(0,0,0) A.setOrientation(0,0,-1,0,1,0) A.setDistanceModel("inverseclamped") A.setDopplerScale(1)
 local function clear() A.newSource("m.ogg","stream") end clear()
 local sd=SO.newSoundData("m.wav")
 for _,f in ipairs{function() return A.newSource("m.wav","static") end,function() return A.newSource("m.ogg","stream") end,function() return A.newSource("a.ogg","stream") end,function() return A.newSource(sd) end,function() return A.newSource(SO.newDecoder("m.ogg")) end,function() return A.newQueueableSource(22050,16,1) end,function() return A.newQueueableSource(8000,8,2,3) end} do clear() local s=f()
  print("----",tostring(s):match("^%a+"),s:getType(),s:typeOf("Source"),s:getChannelCount())
  for _,m in ipairs{"getPitch","getVolume","getVolumeLimits","getPosition","getVelocity","getDirection","getCone","isRelative","isLooping","isPlaying","getAttenuationDistances","getRolloff","getAirAbsorption","getFreeBufferCount","getFilter","tell","getDuration"} do M(s,m) end
  M(s,"tell","samples") M(s,"getDuration","samples") M(s,"tell","x")
  M(s,"setPitch",0) M(s,"setPitch",0/0) M(s,"setPitch",1/0) M(s,"setPitch","a") M(s,"setPitch",1.3) M(s,"getPitch") M(s,"setPitch",1)
  M(s,"setVolumeLimits",0.1,0.7) M(s,"getVolumeLimits") M(s,"setVolumeLimits",0,2) M(s,"setVolume",0.33) M(s,"getVolume") M(s,"setVolume",-3) M(s,"getVolume") M(s,"setVolume",1)
  M(s,"setPosition",1,2) M(s,"getPosition") M(s,"setPosition",1) M(s,"setVelocity",1,2,3) M(s,"getVelocity") M(s,"setDirection",1,2.1,3) M(s,"getDirection") M(s,"setDirection",0,0,0) M(s,"setVelocity",0,0,0) M(s,"setPosition",0,0,0)
  M(s,"setCone",1,2,0.5) M(s,"getCone") M(s,"setCone",1,2,0.5,0.3) M(s,"getCone") M(s,"setRelative",true) M(s,"isRelative") M(s,"setRelative",false) M(s,"setRelative",3)
  M(s,"setLooping",true) M(s,"isLooping") M(s,"setLooping",false) M(s,"setLooping",1)
  M(s,"setAttenuationDistances",2,100) M(s,"getAttenuationDistances") M(s,"setAttenuationDistances",-1,3) M(s,"setRolloff",0.4) M(s,"getRolloff") M(s,"setRolloff",-1) M(s,"setAirAbsorption",3) M(s,"getAirAbsorption") M(s,"setAirAbsorption",-1)
  if s:getType()~="queue" then M(s,"seek",0.5) M(s,"tell") M(s,"tell","samples") M(s,"seek",-1) M(s,"seek",1000,"samples") M(s,"tell","samples") M(s,"seek",1,"y") M(s,"seek",0) end
  M(s,"queue",sd) M(s,"getFreeBufferCount") M(s,"queue",3) M(s,"queue",sd,10,20) M(s,"queue",sd,10,21) M(s,"queue",sd,10,1e9) M(s,"queue",sd,20) M(s,"queue",sd,0) M(s,"getFreeBufferCount") M(s,"getDuration") M(s,"getDuration","samples")
  print("cnt",A.getActiveSourceCount()) M(s,"play") M(s,"pause") print("cnt",A.getActiveSourceCount()) M(s,"isPlaying") M(s,"getFreeBufferCount") print(s:tell()<0.05)
  M(s,"seek",0.25) M(s,"tell") M(s,"isPlaying") M(s,"seek",100) M(s,"tell") M(s,"isPlaying") print("cnt",A.getActiveSourceCount())
  M(s,"stop") M(s,"tell") M(s,"isPlaying") M(s,"getFreeBufferCount") print("cnt",A.getActiveSourceCount()) M(s,"seek",0.35) M(s,"play") M(s,"pause") print(("%.1f %.1f"):format(s:tell(),s:tell("samples")/1000))
  M(s,"stop") M(s,"seek",100) M(s,"tell") M(s,"play") M(s,"isPlaying") print("tell<",s:tell()<0.05) M(s,"stop")
  clear() local c=s:clone() M(c,"getVolume") M(c,"getPitch") M(c,"getDuration") M(c,"getType") M(c,"getFreeBufferCount") M(c,"getChannelCount") print(c==s) M(s,"release")
 end
 E("n1",A.newSource,"m.wav") E("n2",A.newSource,"m.wav","queue") E("n3",A.newSource,"m.wav","foo") E("n4",A.newSource,"nofile.ogg","static") E("n5",A.newSource) E("n6",A.newSource,{},"static") E("n7",A.newSource,"main.lua","static") E("q1",A.newQueueableSource,44100) E("q2",A.newQueueableSource,44100,24,2) E("q3",A.newQueueableSource,44100,16,3) E("q4",A.newQueueableSource,44100,16,2,100)
 print(A.newQueueableSource(44100,16,2,100):getFreeBufferCount(),A.newQueueableSource(44100,16,2,0):getFreeBufferCount())
 clear() -- lists
 local a,b,c=A.newSource("m.wav","static"),A.newSource("a.ogg","stream"),A.newSource("a.mp3","stream")
 print(A.play(a,b),A.getActiveSourceCount(),a:isPlaying(),b:isPlaying()) print(A.play({c}),A.getActiveSourceCount()) local p=A.pause() print(type(p),#p,a:isPlaying(),A.getActiveSourceCount()) print(A.play(p),b:isPlaying()) A.pause(a,b) print(a:isPlaying(),b:isPlaying(),c:isPlaying()) A.stop(b) print(A.getActiveSourceCount()) A.stop({a}) print(A.getActiveSourceCount()) A.stop() print(A.getActiveSourceCount(),c:isPlaying())
 E("p0",A.play) E("p1",A.play,3) E("p2",A.play,{}) E("p3",A.stop,3) E("p4",A.pause,{3})
 local l={} for i=1,70 do l[i]=A.newSource("m.wav","static") io.write(tostring(l[i]:play())," ") end print(A.getActiveSourceCount()) A.stop() print(A.getActiveSourceCount())
 -- filter, effects
 M(a,"setFilter",{type="lowpass",volume=0.5,highgain=0.3}) local f=a:getFilter() print(f.type,f.volume,f.highgain,f.lowgain) M(a,"setFilter",{type="bandpass"}) M(a,"setFilter",{}) M(a,"setFilter",{type="x"}) M(a,"setFilter",{type="lowpass",lowgain=1}) M(a,"setFilter",{type="lowpass",volume="x"}) M(a,"setFilter",{type="highpass",volume="0.5"}) M(a,"setFilter") M(a,"getFilter") M(a,"setFilter",3)
 M(a,"setEffect","r") E("se",A.setEffect,"r",{type="reverb",decaytime=3,volume=0.5}) local e=A.getEffect("r") print(e.type,e.decaytime,e.volume,e.gain) E("ge",A.getEffect,"q") E("se",A.setEffect,"m",{type="ringmodulator",waveform="square",frequency=300}) local e=A.getEffect("m") print(e.waveform,e.frequency)
 E("se",A.setEffect,"x",{type="echo",zork=1}) E("se",A.setEffect,"x",{type="foo"}) E("se",A.setEffect,"x",{}) E("se",A.setEffect,"x",{type="echo",delay="q"}) E("se",A.setEffect,"x",{type="ringmodulator",waveform="q"}) E("se",A.setEffect,"x",{type="compressor",enable=1}) E("se",A.setEffect,"x",{type="reverb",highlimit=true}) print(A.getEffect("x").highlimit) E("se",A.setEffect,"x",3) E("se",A.setEffect,3) E("se",A.setEffect,"x",true)
 local l=A.getActiveEffects() print(#l,table.concat(l,",")) print(A.setEffect("x",false),A.setEffect("x",false),#A.getActiveEffects())
 M(a,"setEffect","r") M(a,"setEffect","m",true) M(a,"setEffect","r",{type="lowpass",highgain=0.2}) print((a:getEffect("r"))) local ok,t=a:getEffect("r") print(ok,type(t),t and t.highgain) print(a:getEffect("m")) print(a:getEffect("zz")) print(#a:getActiveEffects(),table.concat(a:getActiveEffects(),",")) M(a,"setEffect","r",false) M(a,"setEffect","r",false) print(#a:getActiveEffects())
 for i=1,5 do A.setEffect("e"..i,{type="echo"}) io.write(tostring(a:setEffect("e"..i))," ") end print(#a:getActiveEffects(),#a:clone():getActiveEffects())
 -- SoundData
 local d=SO.newSoundData(10,8000,16,2) for i,v in ipairs{0,1,-1,0.5,-0.5,2,-2,0.00001,1/3,-1/3} do d:setSample(i-1,v) end for i=0,9 do io.write(d:getSample(i)," ") end print()
 d:setSample(3,1,0.25) d:setSample(3,2,-0.25) print(d:getSample(6),d:getSample(7),d:getSample(3,1),d:getSample(3,2)) print(d:getSampleCount(),d:getDuration(),d:getSize(),#d:getString(),d:getBitDepth(),d:getSampleRate(),d:getChannelCount(),d:getChannels())
 M(d,"getSample",20) M(d,"getSample",-1) M(d,"getSample",0,3) M(d,"setSample",20,0) M(d,"setSample",0,3,0) M(d,"setSample",0) M(d,"getSample") M(d,"setSample",0.7,"x")
 local d8=SO.newSoundData(10,8000,8,1) print(d8:getSample(0),d8:getString():byte(1)) for i,v in ipairs{0,1,-1,0.5,-0.5,2,-2,0.001,1/3,-1/3} do d8:setSample(i-1,v) end for i=0,9 do io.write(d8:getSample(i)," ") end print()
 local c=d8:clone() c:setSample(0,1) print(d8:getSample(0),c:getSample(0),c:type(),c:typeOf("Data"))
 E("sd",SO.newSoundData,0) E("sd",SO.newSoundData,10,0) E("sd",SO.newSoundData,10,1,3) E("sd",SO.newSoundData,10,1,8,0) E("sd",SO.newSoundData) E("sd",SO.newSoundData,"zz") E("sd",SO.newSoundData,{}) E("sd",SO.newSoundData,10.7)
 E("de",SO.newDecoder,"main.lua") E("de",SO.newDecoder) local de=SO.newDecoder("a8.wav",1000) M(de,"getChannels") M(de,"getBitDepth") M(de,"getDuration") M(de,"seek",-1) M(de,"seek") print(de:decode():getSampleCount(),de:type(),de:clone():getSampleRate(),de:typeOf("Object")) M(de,"seek",0.595) print(de:decode():getSampleCount(),de:decode())
 for _,n in ipairs{"m.wav","a8.wav","a24.wav","f32.wav","a.flac","a24.flac"} do
  local d=SO.newSoundData(n) local h=5381 for i=0,d:getSampleCount()*d:getChannelCount()-1 do h=(h*33+math.floor(d:getSample(i)*32767+0.5)+70000)%2147483647 end
  print(n,d:getSampleRate(),d:getBitDepth(),d:getChannelCount(),d:getSampleCount(),h)
 end
 for _,n in ipairs{"a.ogg","m.ogg","a.mp3"} do
  local d,de=SO.newSoundData(n),SO.newDecoder(n,2000) local e,z=0,0 for i=0,d:getSampleCount()*d:getChannelCount()-1 do local v=d:getSample(i) e=e+v*v if v>0 then z=z+1 end end
  print(n,d:getSampleRate(),d:getBitDepth(),d:getChannelCount(),d:getSampleCount(),("%.2f"):format(e),("%.4f %.4f"):format(d:getDuration(),de:getDuration()))
  de:seek(0.3) local a=de:decode() or SO.newSoundData(1) local k=0 for i=0,a:getSampleCount()-1 do k=k+math.abs(a:getSample(i*a:getChannelCount())) end print(a:getSampleCount(),("%.1f"):format(k)) de:seek(0.59) a=de:decode() print(a and a:getSampleCount(),de:decode() and "more") de:seek(5) a=de:decode() print(a and a:getSampleCount())
 end
 love.event.quit()
end
