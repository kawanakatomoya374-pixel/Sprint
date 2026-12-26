-- meshes with normals
local shapes = {}
local format = {{"VertexPosition", "float", 3}, {"VertexTexCoord", "float", 2}, {"VertexNormal", "float", 3}}

local function mesh(vertices, map)
    local m = love.graphics.newMesh(format, vertices, "triangles", "static")
    m:setVertexMap(map)
    return m
end

function shapes.cube()
    local v, map = {}, {}
    for i, n in ipairs {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}} do
        local a = {n[2], n[3], n[1]}
        local b = {n[2] * a[3] - n[3] * a[2], n[3] * a[1] - n[1] * a[3], n[1] * a[2] - n[2] * a[1]}
        for k = 0, 3 do
            local p, q = (k == 1 or k == 2) and 1 or -1, k >= 2 and 1 or -1
            v[#v + 1] = {n[1] + a[1] * p + b[1] * q, n[2] + a[2] * p + b[2] * q, n[3] + a[3] * p + b[3] * q, (p + 1) / 2, (q + 1) / 2, n[1], n[2], n[3]}
        end
        for _, j in ipairs {1, 2, 3, 1, 3, 4} do map[#map + 1] = (i - 1) * 4 + j end
    end
    return mesh(v, map)
end

function shapes.sphere(n)
    local v, map = {}, {}
    for i = 0, n do
        for j = 0, 2 * n do
            local t, p = i / n * math.pi, j / n * math.pi
            local x, y, z = math.sin(t) * math.cos(p), math.cos(t), -math.sin(t) * math.sin(p)
            v[#v + 1] = {x, y, z, j / n, i / n, x, y, z}
        end
    end
    for i = 0, n - 1 do
        for j = 1, 2 * n do
            local a = i * (2 * n + 1) + j
            local b = a + 2 * n + 1
            for _, k in ipairs {a, b, a + 1, a + 1, b, b + 1} do map[#map + 1] = k end
        end
    end
    return mesh(v, map)
end

return shapes
