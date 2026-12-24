io.stdout:setvbuf("no")
function love.errorhandler(m) print("ERR",m) print(debug.traceback()) return function() return 1 end end
local m=love.math
local function show(n,t) local r={} for i,v in ipairs(t) do r[i]=("%.9g"):format(v) end print(n,#t,table.concat(r," ")) end
local function pts(c) local t={} for i=1,c:getControlPointCount() do local x,y=c:getControlPoint(i) t[#t+1]=x t[#t+1]=y end return t end
function love.load()
 local c=m.newBezierCurve(10.1,20.2,50.3,-7.7,90.4,33.3,120,80)
 show("r",c:render()) show("r2",c:render(2)) show("r0",c:render(0)) show("seg",c:renderSegment(0.2,0.77)) show("seg3",c:renderSegment(0,1,3)) show("same",c:renderSegment(0.5,0.5)) show("rev",c:renderSegment(0.7,0.2,2))
 for i=0,10 do print(i,("%.9g %.9g"):format(c:evaluate(i/10))) end
 show("gs",pts(c:getSegment(0.25,0.8))) show("gs",pts(c:getSegment(0,0.3))) show("gs",pts(c:getSegment(0.6,1))) show("d",pts(c:getDerivative())) show("dd",pts(c:getDerivative():getDerivative()))
 c:insertControlPoint(1,2) show("i",pts(c)) c:insertControlPoint(3,4,1) show("i",pts(c)) c:insertControlPoint(5,6,-2) show("i",pts(c)) c:insertControlPoint(7,8,20) show("i",pts(c)) c:insertControlPoint(7,9,0) show("i",pts(c))
 c:removeControlPoint(-1) show("rm",pts(c)) c:removeControlPoint(2) show("rm",pts(c)) c:removeControlPoint(0) show("rm",pts(c))
 c:setControlPoint(-1,0.1,0.2) show("s",pts(c)) print(c:getControlPoint(-1)) print(c:getControlPoint(9))
 c:translate(0.3,-7) show("t",pts(c)) c:rotate(1.1) show("ro",pts(c)) c:rotate(-0.7,3,4) show("ro",pts(c)) c:scale(1.7) show("sc",pts(c)) c:scale(0.3,5,6) show("sc",pts(c)) print(c:getDegree(),c:type(),c:typeOf("Object"))
 local one=m.newBezierCurve({1,2}) local none=m.newBezierCurve({})
 for _,f in ipairs{function() local r=one:render() return r end,function() local r=one:evaluate(0.5) return r end,function() local r=c:evaluate(1.5) return r end,function() local r=one:getDerivative() return r end,function() local r=none:getControlPoint(1) return r end,function() local r=none:removeControlPoint(1) return r end,function() none:insertControlPoint(4,5) local r=none:getControlPoint(1) return r end,
  function() local r=c:getSegment(-1,1) return r end,function() local r=c:getSegment(0.5,0.5) return r end,function() local r=c:getSegment(0.5) return r end,function() local r=c:evaluate() return r end,function() local r=c:setControlPoint(1,2) return r end,function() local r=m.newBezierCurve(1,2,3) return r end,function() local r=m.newBezierCurve({1,"x"}) return r end,function() local r=c:evaluate("0.5") return r end} do print(pcall(f)) end
 local z=m.compress("hello hello hello","zlib") print(z:type(),z:getFormat(),m.decompress(z)) print(m.decompress(m.compress("abcabcabc"):getString(),"lz4")) print(pcall(m.compress,"a","foo"))
 love.event.quit()
end
