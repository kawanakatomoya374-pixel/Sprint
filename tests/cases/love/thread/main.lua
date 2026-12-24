io.stdout:setvbuf("no")
function love.errorhandler(m) print("ERR",m) return function() return 1 end end
local T=love.thread
local function E(n,f,...) local r={pcall(f,...)} for i=1,#r do r[i]=tostring(r[i]):gsub("0x%x+","0x") end print(n,unpack(r)) end
function love.threaderror(t,e) print("threaderror",t:type(),(e:gsub("\n.*",""))) end
function love.load()
 local c=T.newChannel() print(c:type(),c:typeOf("Object"),c:getCount(),c:pop(),c:peek())
 print(c:push(1),c:push("a"),c:push(true),c:push({1,2,{x=3}}),c:getCount(),c:peek(),c:hasRead(1),c:pop(),c:hasRead(1),c:pop(),c:pop()) local t=c:pop() print(t[1],t[3].x) print(c:getCount(),c:push(nil),c:pop(),c:getCount())
 local a={1} c:push(a) a[1]=2 print(c:pop()[1])
 E("p",c.push,c,print) E("p",c.push,c,{print}) E("p",c.push,c,coroutine.create(print)) E("h",c.hasRead,c) E("s",c.supply,c,1,0.05) print(c:getCount()) c:clear() print(c:getCount(),c:hasRead(100),c:hasRead(3)) print(c:demand(0.02))
 print(c:performAtomic(function(x,a,b) x:push(a) return x==c,b,x:getCount() end,5,6)) E("pa",c.performAtomic,c) E("pa",c.performAtomic,c,function() error("no",0) end)
 print(T.getChannel("x")==T.getChannel("x"),T.getChannel("x")==c) E("g",T.getChannel) E("n",T.newThread) E("n",T.newThread,"none.lua") E("n",T.newThread,{})
 local w=T.newThread("worker.lua") print(w:type(),w:typeOf("Object"),w:isRunning(),w:getError(),w:start("arg",3,{k=4}),w:start(),w:isRunning())
 local i,o=T.getChannel("in"),T.getChannel("out") print(o:demand(),o:demand(),o:demand(),o:demand()) for k=1,5 do i:push(k) end local s=0 for k=1,5 do s=s+o:demand() end print("sum",s) i:push({n=7,s="str"}) local r=o:demand() print(r.n,r.s) print(i:supply("sup"),o:demand())
 print(o:demand(0.03)) i:push("quit") w:wait() print(w:isRunning(),w:getError(),w:start("again",1,{k=1}))  print(o:demand(),o:demand(),o:demand(),o:demand()) i:push("quit") w:wait()
 local e=T.newThread("local x = ...\nerror('bad '..x)") e:start("thing") e:wait() print((e:getError():gsub("\n.*","")),e:isRunning())
 local e=T.newThread("\nthis is not lua") e:start() e:wait() print((e:getError():gsub("\n.*","")))
 local e=T.newThread("\nlocal c=... print(love.update,love.timer,love.graphics,love.thread~=nil,love.filesystem~=nil,love.event,type(love.data),type(require('love.timer')),love.timer.getTime()>0,somevar) require'm' print(modval,type(package.loaded.m)) c:push(select('#',...)) c:push(love.filesystem.read('m.lua'))") somevar=5 e:start(c,1,nil) e:wait() print(e:getError()) print(c:pop(),c:pop(),c:pop(),modval)
 E("st",e.start,e,print) E("st",e.start,e,1,{print})
 local d=T.newThread(love.filesystem.newFileData("local c=... require 'love.timer' for i=1,3 do love.timer.sleep(0.01) c:push(i) end local co=coroutine.wrap(function() coroutine.yield(c:demand()) coroutine.yield(9) end) c:push(co()) c:push(co())","fd")) local q=T.newChannel() d:start(q) print(q:demand(),q:demand(),q:demand()) q:push("in") love.timer.sleep(0.05) print(q:getCount(),q:pop(),q:pop()) d:wait()
 local e=T.newThread("\nlocal t={} t.x.y=1") e:start()
 n=0
end
function love.update() n=n+1 love.timer.sleep(0.01) if n==20 then love.event.quit() end end
