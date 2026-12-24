io.stdout:setvbuf("no")
function love.errorhandler(m) print("ERR",m) print(debug.traceback()) return function() return 1 end end
function love.load()
 local l=love.filesystem.getDirectoryItems("") table.sort(l)
 for _,n in ipairs(l) do if not n:match("%.lua$") then
  local ok,d=pcall(love.image.newImageData,n)
  if not ok then print(n,d) else local s=d:getString() print(n,d:getFormat(),d:getWidth(),d:getHeight(),#s,love.data.encode("string","hex",love.data.hash("md5",s)),d:getPixel(1,2))
   if d:getFormat()=="rgba16" then local e=love.image.newImageData(d:encode("png")) print("  again",e:getFormat(),e:getString()==s) end end
 end end love.event.quit()
end
