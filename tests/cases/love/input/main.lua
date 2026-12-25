require "hd"
local w,k,m,s,e,t=love.window,love.keyboard,love.mouse,love.system,love.event,love.timer
function love.load() local d=love.image.newImageData(16,16)
try("vis",m.isVisible) try("vis",m.setVisible,false) try("vis",m.isVisible) try("vis",m.setVisible) try("g",m.isGrabbed) try("g",m.setGrabbed) try("r",m.getRelativeMode) try("r",m.setRelativeMode,true) try("r",m.getRelativeMode) try("r",m.setRelativeMode,false) try("r",m.setRelativeMode)
try("p",m.setPosition,30) try("x",m.setX) try("y",m.setY,"q") try("down",m.isDown) try("down",m.isDown,1) try("down",m.isDown,{1,2}) try("down",m.isDown,"l") try("down",m.isDown,-1) try("cs",m.isCursorSupported) try("cur",m.getCursor)
for _,x in ipairs{"arrow","ibeam","wait","crosshair","waitarrow","sizenwse","sizenesw","sizewe","sizens","sizeall","no","hand"} do try(x,function() local c=m.getSystemCursor(x) return c:getType(),c:type(),c:typeOf("Object") end) end try("sc",m.getSystemCursor,"zz") try("sc",m.getSystemCursor)
try("nc",function() local c=m.newCursor(d,3,4) m.setCursor(c) return c:getType(),m.getCursor()==c end) try("nc",m.newCursor,d,99,99) try("nc",m.newCursor) try("nc",m.newCursor,"nope.png") try("sc",m.setCursor,3) try("sc",m.setCursor) try("cur",m.getCursor)
print("--sys") try("os",s.getOS) try("pc",function() return type(s.getProcessorCount()) end) try("pw",s.getPowerInfo) try("url",s.openURL) try("vib",s.vibrate) try("vib",s.vibrate,"a") try("bg",s.hasBackgroundMusic) try("clip",s.setClipboardText)
print("--touch") try("t",love.touch.getTouches) try("t",love.touch.getPosition,1) try("t",love.touch.getPosition) try("t",love.touch.getPressure,love.touch)
print("--timer") try("sl",t.sleep) try("sl",t.sleep,"a") try("sl",t.sleep,0) try("fps",function() return type(t.getFPS()),type(t.getDelta()),type(t.getAverageDelta()),type(t.getTime()),type(t.step()) end)
print("--event") e.clear() try("push",e.push) try("push",e.push,"foo",1,"a",true,nil,{1}) try("push",e.push,"bar",print) try("push",e.push,3) try("push",e.push,"baz",nil,nil,2) try("poll",function() local o={} for a,b,c,d,f,g,h in e.poll() do o[#o+1]={a,b,c,d,f,g,h} end return o end) e.push("q1",7) try("wait",e.wait) try("quit",e.quit,"zz") try("quit",e.quit,3) try("poll",function() local o={} for a,b in e.poll() do o[#o+1]=tostring(a)..tostring(b) end return o end) try("push",e.push,"x",love.image) try("poll_i",function() return type(e.poll_i) end)
try("quit",e.quit,"restart") e.clear()
try("nh",function() return love.handlers.foo end) try("hv",love.isVersionCompatible,"11.0") try("hv",love.isVersionCompatible,"0.10.2") try("hv",love.isVersionCompatible,11,3) try("hv",love.isVersionCompatible,"zz") try("hv",love.isVersionCompatible)
try("clip",s.setClipboardText,"abc é") try("clip",s.getClipboardText) try("clip",s.setClipboardText,12) try("clip",s.getClipboardText)
love.event.quit()
end
