local g={world={map={tiles={size={w=3,h=4}}}}} local s=0 for i=1,3000000 do s=s+g.world.map.tiles.size.w*g.world.map.tiles.size.h end print(s)
