local function f(x) if type(x)=='number' then return string.format('%.6g',x) end return tostring(x) end
local function p(...) local t={} for i=1,select('#',...) do t[i]=f((select(i,...))) end print(table.concat(t,' ')) end
function love.load()
  local P=love.physics
  P.setMeter(64)
  local w=P.newWorld(0,9.81*64,true)
  local g=P.newBody(w,400,580,'static') P.newFixture(g,P.newRectangleShape(800,40))
  local ch=P.newBody(w,0,0) P.newFixture(ch,P.newChainShape(false,0,300,100,350,200,360,300,340,500,560))
  local bs={}
  for i=1,40 do
    local b=P.newBody(w,60+i*13%300,-i*25,'dynamic')
    local s
    if i%4==0 then s=P.newCircleShape(8+i%5) elseif i%4==1 then s=P.newRectangleShape(20,12+i%7) elseif i%4==2 then s=P.newPolygonShape(-10,-10,12,-8,15,6,0,14) else s=P.newRectangleShape(3,2,18,9,0.4) end
    local fx=P.newFixture(b,s,1+i%3) fx:setRestitution(0.2+(i%4)*0.1) fx:setFriction(0.3)
    fx:setUserData(i) bs[i]=b
  end
  bs[40]:setBullet(true) bs[40]:setLinearVelocity(3000,4000)
  local nb,ne,np,imp=0,0,0,0
  w:setCallbacks(function(a,b,c) nb=nb+1 local x,y=c:getNormal() if nb%50==0 then p('begin',a:getUserData(),b:getUserData(),x,y,c:getPositions()) end end,
    function(a,b,c) ne=ne+1 end, function(a,b,c) np=np+1 end, function(a,b,c,n1,t1,n2,t2) imp=imp+n1+(n2 or 0) end)
  local j={}
  local a1=P.newBody(w,600,100,'static')
  local pv=a1
  for i=1,6 do local b=P.newBody(w,600+i*20,100,'dynamic') P.newFixture(b,P.newRectangleShape(18,6),2) j[#j+1]=P.newRevoluteJoint(pv,b,600+i*20-10,100) pv=b end
  local s1=P.newBody(w,700,300,'dynamic') P.newFixture(s1,P.newCircleShape(15))
  j[#j+1]=P.newDistanceJoint(a1,s1,600,100,700,300) j[#j]:setFrequency(2) j[#j]:setDampingRatio(0.3)
  local s2=P.newBody(w,750,200,'dynamic') P.newFixture(s2,P.newCircleShape(15))
  j[#j+1]=P.newPrismaticJoint(a1,s2,750,200,1,0.5) j[#j]:setLimits(-50,80) j[#j]:setMotorEnabled(true) j[#j]:setMotorSpeed(40) j[#j]:setMaxMotorForce(5000)
  local s3=P.newBody(w,100,-200,'dynamic') P.newFixture(s3,P.newCircleShape(12))
  local s4=P.newBody(w,140,-200,'dynamic') P.newFixture(s4,P.newRectangleShape(20,20))
  j[#j+1]=P.newWeldJoint(s3,s4,120,-200) j[#j]:setFrequency(5)
  local s5=P.newBody(w,300,-300,'dynamic') P.newFixture(s5,P.newRectangleShape(60,15))
  local s6=P.newBody(w,280,-290,'dynamic') P.newFixture(s6,P.newCircleShape(9)):setFriction(0.9)
  j[#j+1]=P.newWheelJoint(s5,s6,280,-290,0,1) j[#j]:setMotorEnabled(true) j[#j]:setMotorSpeed(10) j[#j]:setMaxMotorTorque(4000)
  local s7=P.newBody(w,650,-50,'dynamic') P.newFixture(s7,P.newCircleShape(9))
  local s8=P.newBody(w,720,-50,'dynamic') P.newFixture(s8,P.newCircleShape(12))
  j[#j+1]=P.newPulleyJoint(s7,s8,650,-150,720,-150,650,-50,720,-50,1.5)
  j[#j+1]=P.newRopeJoint(a1,s7,600,100,650,-50,220)
  j[#j+1]=P.newMouseJoint(s8,740,-20) j[#j]:setTarget(760,40)
  local s9=P.newBody(w,500,0,'dynamic') P.newFixture(s9,P.newCircleShape(12))
  j[#j+1]=P.newFrictionJoint(ch,s9,500,0) j[#j]:setMaxForce(300) j[#j]:setMaxTorque(100)
  j[#j+1]=P.newMotorJoint(ch,s9,0.4) j[#j]:setLinearOffset(480,50) j[#j]:setMaxForce(900)
  j[#j+1]=P.newGearJoint(j[1],j[2],2)
  for k=1,300 do
    w:update(1/60)
    if k==100 then bs[3]:destroy() bs[5]:applyLinearImpulse(200,-300) bs[6]:applyForce(100,20,3,4) bs[7]:applyAngularImpulse(500) bs[8]:setType('kinematic') bs[9]:setFixedRotation(true) end
    if k%60==0 then for i=1,40 do if not bs[i]:isDestroyed() then p(k,i,bs[i]:getX(),bs[i]:getY(),bs[i]:getAngle(),bs[i]:getLinearVelocity()) end end
      for i=1,#j do p('j',i,j[i]:getType(),j[i]:getAnchors()) p('  r',j[i]:getReactionForce(60)) p('  t',j[i]:getReactionTorque(60)) end
      p('n',nb,ne,np,imp,w:getContactCount(),w:getBodyCount(),w:getJointCount()) end
  end
  w:rayCast(0,0,400,600,function(f,x,y,nx,ny,fr) p('ray',f:getUserData(),x,y,nx,ny,fr) return 1 end)
  w:queryBoundingBox(100,300,300,400,function(f) p('box',f:getUserData()) return true end)
  local f1=bs[1]:getFixtures()[1] local f2=bs[2]:getFixtures()[1]
  p(P.getDistance(f1,f2)) p(f1:getBoundingBox()) p(f1:getMassData()) p(bs[2]:getMassData()) p(f1:getShape():getPoints()) p(f1:getFilterData())
  f1:setCategory(2,5) f1:setMask(3) p(f1:getCategory()) p(f1:getMask()) p(f1:getFilterData())
  p(f1:rayCast(0,0,800,600,1)) p(bs[1]:getWorldPoints(1,2,3,4)) p(j[1]:getJointAngle(),j[1]:getJointSpeed(),j[8]:getAxis()) p(tostring(w):match('^%a+'),w:type(),bs[1]:typeOf('Object'),j[1]:typeOf('Joint'))
  p(P.newRectangleShape(2,3):computeMass(1.5))
  w:destroy() p(w:isDestroyed(),bs[1]:isDestroyed())
  love.event.quit()
end
