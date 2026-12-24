-- love.data and love.filesystem; the expected text is what LÖVE 11.5 itself prints
local D,F=love.data,love.filesystem
local n=0
local function sh(v) if type(v)=='string' then return (string.format('%q',v):gsub('[^%g ]',function(c) return '\\x'..string.format('%02x',c:byte()) end)) elseif type(v)=='number' then return string.format('%.17g',v) elseif type(v)=='userdata' then return v:type() elseif type(v)=='table' then local k={} for a,b in pairs(v) do if a~='modtime' then k[#k+1]=tostring(a)..'='..sh(b) end end table.sort(k) return '{'..table.concat(k,',')..'}' end return tostring(v) end
local function P(...) n=n+1 local t={} for i=1,select('#',...) do t[i]=sh((select(i,...))) end print('N='..n,table.concat(t,' ')) end
local function E(f,...) local r={pcall(f,...)} if r[1] then P(unpack(r)) else P('ERR',(tostring(r[2]):gsub('^[^:]+:%d+: ',''))) end end
local bin='' for i=0,255 do bin=bin..string.char(i) end
local rep=('hello world '):rep(100)
for _,s in ipairs{'','a','ab','abc','abcd',bin,'\255\254'} do
 for _,f in ipairs{'base64','hex'} do local e=D.encode('string',f,s) P(f,e) P(D.decode('string',f,e)==s) end
 if #s%3==0 then P(D.encode('string','base64',s,8)) end
 for _,h in ipairs{'md5','sha1','sha224','sha256','sha384','sha512'} do P(h,D.encode('string','hex',D.hash(h,s))) end
end
for _,k in ipairs{55,56,63,64,65,111,112,119,120,127,128,129,1000} do for _,h in ipairs{'md5','sha1','sha256','sha512'} do P(h,k,D.encode('string','hex',D.hash(h,('q'):rep(k)))) end end
P(D.decode('string','base64','aGVs\nbG8=')) P(D.decode('string','base64','aGVsbG8')) P(D.decode('string','hex','0x4142 3')) P(D.decode('string','hex','zz1'))
for _,f in ipairs{'lz4','zlib','gzip','deflate'} do for _,s in ipairs{'a','hello',rep,bin,bin..bin} do
 local c=D.compress('data',f,s) P(f,c:type(),c:getFormat(),c:typeOf('Data'),c:typeOf('ByteData'),#c:getString()==c:getSize())
 P(D.decompress('string',c)==s, D.decompress('string',f,c:getString())==s, D.decompress('data',f,c):getString()==s, D.decompress('string',f,D.compress('string',f,s,9))==s) end end
E(D.compress,'string','foo','x') E(D.compress,'bar','zlib','x') E(D.encode,'string','foo','x') E(D.hash,'foo','x') E(D.decompress,'string','lz4','ab')
E(D.newByteData,0) E(D.newByteData,-1) E(D.newByteData,'')
local b=D.newByteData('hello world') P(b:getSize(),b:getString(),b:type(),b:typeOf('Object'),b:clone():getString())
local v=D.newDataView(b,6,5) P(v:getString(),v:getSize(),v:type(),v:clone():type(),D.newByteData(v):getString())
P(D.newByteData(b,3):getString(),D.newByteData(b,3,2):getString(),D.newByteData(4):getString())
E(D.newByteData,b,3,20) E(D.newByteData,b,-1) E(D.newDataView,b,6,9) E(D.newDataView,b,-1,9)
-- pack and unpack
local function K(f,...) local ok,s=pcall(D.pack,'string',f,...) if not ok then P('ERR',f,s) return end P(f,s) E(D.unpack,f,s) P(pcall(D.getPackedSize,f)) end
K('<i4',-2) K('>i4',-2) K('b',-128) K('b',128) K('B',255) K('B',256) K('h',5) K('H',65535) K('i3',-3) K('I3',70000) K('I3',17000000) K('i16',-5) K('I16',5) K('j',-7) K('l',2^40) K('J',2^53) K('T',9)
K('f',0.1) K('d',0.1) K('n',1/3) K('>d',0.1) K('s','abc') K('s1','abc') K('s2','') K('>s4','abc') K('z','abc') K('c5','abc') K('c2','abc') K('z','a\0b')
K('!8 b i8',1,2) K('!4 b i8',1,2) K('b Xi4 i4',1,2) K('!b Xi4 i4',1,2) K('bxxb',1,2) K('<i2 >i2 =i2',1,1,1) K('i17',1) K('c','x') K('y',1) K('!3 i3',1) K('b') K('b','x') K('b','12') K('i4',3.7) K('s',12) K('b X',1) K('!2 b d',1,1.5)
E(D.unpack,'i4','abc') E(D.unpack,'b','abc',2) E(D.unpack,'b','abc',-1) E(D.unpack,'b','abc',4) E(D.unpack,'b','abc',9) E(D.unpack,'bbb',D.newByteData('\1\2\3')) E(D.unpack,'z','abc') P(D.pack('data','i4',1):type())
-- files
for _,f in ipairs(F.getDirectoryItems('')) do F.remove(f) end
P(F.getDirectoryItems('')) P(F.getDirectoryItems('sub')) P(F.getDirectoryItems('nope')) P(F.getInfo('sub')) P(F.getInfo('sub/a.txt')) P(F.getInfo('nope')) P(F.getInfo('sub','file')) P(F.getInfo('sub/a.txt','file',{q=1})) P(F.getInfo('sub/a.txt',{q=2})) E(F.getInfo,'sub','foo')
P(F.read('sub/a.txt')) P(F.read('sub/a.txt',1)) P(F.read('string','sub/a.txt')) P(F.read('data','sub/a.txt')) P(F.read('data','sub/a.txt',2)) P(F.read('nope')) P(F.read('sub'))
P(F.write('w1.txt','one')) P(F.append('w1.txt','two')) P(F.read('w1.txt')) P(F.write('w1.txt','abcdef',3)) P(F.read('w1.txt')) P(F.write('nodir/w.txt','x')) P(F.read('nodir/w.txt')) P(F.append('new.txt','q')) P(F.read('new.txt'))
P(F.createDirectory('d1/d2')) P(F.getInfo('d1/d2')) P(F.getInfo('d1')) P(F.write('d1/d2/x','1')) P(F.remove('d1')) P(F.remove('d1/d2/x')) P(F.remove('d1/d2')) P(F.remove('d1')) P(F.getInfo('d1')) P(F.remove('main.lua')) P(F.remove('nope')) P(F.createDirectory('w1.txt')) P(F.createDirectory(''))
P(F.write('sub/a.txt','shadow')) P(F.read('sub/a.txt')) P(F.getRealDirectory('sub/a.txt')==F.getSaveDirectory()) P(F.remove('sub/a.txt')) P(F.read('sub/a.txt')) P(F.getRealDirectory('sub/a.txt')==F.getSource()) P(F.getRealDirectory('nope'))
for l in F.lines('lines.txt') do P(l) end E(F.lines,'nope')
local f=F.newFile('lines.txt') P(f:getMode(),f:isOpen(),f:getSize(),f:getFilename(),f:getExtension(),f:tell()) P(f:open('r')) P(f:open('r')) P(f:read(3)) P(f:tell(),f:isEOF()) P(f:seek(0)) P(f:read()) P(f:read(5)) P(f:isEOF(),f:seek(1),f:tell(),f:seek(100),f:seek(-1)) for l in f:lines() do P(l) end P(f:isOpen()) P(f:close()) P(f:close())
E(f.write,f,'x') P(f:read(4)) P(f:isOpen()) P(f:open('r')) E(f.write,f,'x') f:close() E(f.open,f,'q') P(F.newFile('nope','r')) P(F.newFile('nope'):open('r')) P(F.newFile('nope'):getSize()) P(F.newFile('nope'):read())
f=F.newFile('o.txt') P(f:open('w')) P(f:write('hello')) P(f:write(D.newByteData('data!'),3)) P(f:tell()) P(f:flush()) P(f:getBuffer()) P(f:setBuffer('full',64)) P(f:getBuffer()) P(f:seek(1)) P(f:read()) P(f:close()) P(F.read('o.txt')) P(f:open('a')) P(f:tell()) P(f:write('+')) P(f:close()) P(F.read('o.txt')) P(f:getSize()) E(f.setBuffer,f,'x',1) P(f:flush())
local fd=F.newFileData('abc','x/y.tar.gz') P(fd:getFilename(),fd:getExtension(),fd:getSize(),fd:getString(),fd:type(),fd:clone():getFilename()) P(F.newFileData('sub/a.txt'):getString()) P(F.newFileData('nope')) P(F.newFileData(D.newByteData('zz'),'n'):getString(),F.newFileData('','noext'):getExtension())
P(type(F.load('good.lua'))) E(F.load,'bad.lua') E(F.load,'nope.lua') P(F.load('good.lua')(5))
E(function() F.write('m.zip',F.read('m.zip')) end) P(F.mount('m.zip','mz')) P(F.getDirectoryItems('')) P(F.getDirectoryItems('mz')) P(F.read('mz/in/f.txt')) P(F.getInfo('mz/in')) P(F.getInfo('mz/in/f.txt')) P(F.getInfo('mz')) P(F.unmount('m.zip')) P(F.unmount('m.zip')) P(F.read('mz/in/f.txt')) P(F.mount('nope.zip','a')) P(F.mount('lines.txt','a'))
P(F.mount(F.newFileData('m.zip'),'a/b/c')) P(F.getInfo('a')) P(F.getDirectoryItems('a')) P(F.read('a/b/c/t.txt')) P(F.mount(F.read('data','m.zip'),'zz.zip','')) P(F.read('t.txt')) P(F.unmount('zz.zip')) P(F.read('t.txt'))
P(F.isFused(),F.areSymlinksEnabled(),F.getIdentity(),F.getRequirePath(),F.getCRequirePath()) P(F.exists('sub'),F.isFile('sub'),F.isDirectory('sub'),F.getSize('lines.txt'),F.isSymlink('sub')) P(F.getSize('nope'))
P(F.getInfo('/sub//a.txt')) P(F.getInfo('sub/../sub/a.txt')) P(F.getInfo('./sub/a.txt')) P(F.getInfo('sub/')) P(F.getInfo('')) P(F.getInfo('/'))
love.event.quit()
