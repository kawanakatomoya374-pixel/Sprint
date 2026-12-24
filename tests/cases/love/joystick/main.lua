io.stdout:setvbuf("no")
function love.errorhandler(m) print("ERR",m) return function() return 1 end end
local J=love.joystick
local function E(n,f,...) local r={pcall(f,...)} for i=1,#r do r[i]=tostring(r[i]):gsub("bad argument #%d to '[^']*'","bad argument") end print(n,unpack(r)) end
local g="030000005e0400009999000011010000"
print(#J.getJoysticks(),J.getJoystickCount()) E("g",J.getGamepadMappingString,g) E("g",J.getGamepadMappingString)
E("s",J.setGamepadMapping,g,"a","button",3) E("g",J.getGamepadMappingString,g) E("s",J.setGamepadMapping,g,"b","button",4) E("s",J.setGamepadMapping,g,"triggerleft","axis",3) E("s",J.setGamepadMapping,g,"dpup","hat",1,"u") E("s",J.setGamepadMapping,g,"leftstick","hat",2,"ld") E("g",J.getGamepadMappingString,g)
E("s",J.setGamepadMapping,g,"a","button",7) E("g",J.getGamepadMappingString,g) E("s",J.setGamepadMapping,g,"y","button",4) E("g",J.getGamepadMappingString,g)
E("e",J.setGamepadMapping,"abc","a","button",3) E("e",J.setGamepadMapping,g,"zz","button",3) E("e",J.setGamepadMapping,g,"a","buton",3) E("e",J.setGamepadMapping,g,"a","button") E("e",J.setGamepadMapping,g,"a","hat",1) E("e",J.setGamepadMapping,g,"a","hat",1,"q") E("e",J.setGamepadMapping,g,"a","button",0) E("e",J.setGamepadMapping) E("e",J.setGamepadMapping,g)
print(J.saveGamepadMappings())
E("l",J.loadGamepadMappings,"nothing") E("l",J.loadGamepadMappings) E("l",J.loadGamepadMappings,"") E("l",J.loadGamepadMappings,"# x\n030000005e0400009999000011010001,My Pad,a:b0,b:b1,platform:Linux,\n030000005e0400009999000011010002,Other,a:b0,platform:Windows,\n") E("g",J.getGamepadMappingString,"030000005e0400009999000011010001") E("g",J.getGamepadMappingString,"030000005e0400009999000011010002")
E("l",J.loadGamepadMappings,"030000005e0400009999000011010003,P3,a:b0,b:b1") E("g",J.getGamepadMappingString,"030000005e0400009999000011010003")
love.filesystem.write("maps.txt","030000005e0400009999000011010004,P4,+leftx:b0,-leftx:b1,a:a3~,b:+a4\n") E("l",J.loadGamepadMappings,"maps.txt") print(J.saveGamepadMappings("out.txt")==love.filesystem.read("out.txt")) print(J.saveGamepadMappings())
-- the rest needs a device: the test sends events of an imaginary one
for _,n in ipairs{"joystickadded","joystickremoved","joystickpressed","joystickreleased","joystickaxis","joystickhat","gamepadpressed","gamepadreleased","gamepadaxis"} do
 love[n]=function(j,...) print(n,j:getName(),...) end
end
local n,s=0,nil
local function look() print(s:isConnected(),s:getID()) print(s:getGUID(),s:getDeviceInfo()) print(s:getAxisCount(),s:getButtonCount(),s:getHatCount(),s:isGamepad(),s:isVibrationSupported(),s:getConnectedIndex()) print(s:getAxes()) print(s:getAxis(1),s:getAxis(9),s:getHat(1),s:getHat(3),s:isDown(1),s:isDown(2,3),s:isDown({1,2})) print(s:getGamepadAxis("leftx"),s:getGamepadAxis("triggerleft"),s:isGamepadDown("a"),s:isGamepadDown("a","dpup"),s:isGamepadDown{"b"}) print(s:getGamepadMapping("a")) print(s:getGamepadMapping("dpleft")) print(s:getGamepadMapping("leftx")) print(s:getGamepadMapping("guide")) print(s:getGamepadMappingString()) end
function love.update()
 n=n+1
 if n==2 then s=love.joystick.getJoysticks()[1] print(#love.joystick.getJoysticks(),s:type(),s:typeOf("Object")) look() E("x",s.getGamepadAxis,s,"q") E("x",s.isGamepadDown,s,"q") E("x",s.getGamepadMapping,s,"q") E("x",s.isDown,s) E("x",s.getAxis,s) E("x",s.isGamepadDown,s) print(s:setVibration(0.5,1,0.05),s:getVibration()) end
 if n==4 then look() print(s:getVibration()) end
 if n==8 then print(s:getVibration()) love.joystick.setGamepadMapping(s:getGUID(),"b","axis",2) end
 if n==10 then look() print(#love.joystick.getJoysticks()) end
 if n==12 then print(love.joystick.getJoystickCount(),love.joystick.getJoysticks()[1]==s,s:getID()) love.event.quit() end
end
