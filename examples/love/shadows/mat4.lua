-- 4 x 4 matrices, row by row, as Shader:send takes them
local mat4 = {}

function mat4.mul(a, b)
    local o = {}
    for r = 0, 3 do
        for c = 1, 4 do
            o[r * 4 + c] = a[r * 4 + 1] * b[c] + a[r * 4 + 2] * b[4 + c] + a[r * 4 + 3] * b[8 + c] + a[r * 4 + 4] * b[12 + c]
        end
    end
    return o
end

function mat4.perspective(fov, aspect, near, far)
    local t = 1 / math.tan(fov / 2)
    return {t / aspect, 0, 0, 0, 0, t, 0, 0, 0, 0, -(far + near) / (far - near), -2 * far * near / (far - near), 0, 0, -1, 0}
end

function mat4.orthographic(size, near, far)
    return {1 / size, 0, 0, 0, 0, 1 / size, 0, 0, 0, 0, -2 / (far - near), -(far + near) / (far - near), 0, 0, 0, 1}
end

function mat4.normalize(x, y, z)
    local l = math.sqrt(x * x + y * y + z * z)
    return x / l, y / l, z / l
end

-- the view from `eye` in the direction (fx, fy, fz)
function mat4.view(eye, fx, fy, fz, up)
    fx, fy, fz = mat4.normalize(fx, fy, fz)
    local sx, sy, sz = mat4.normalize(fy * up[3] - fz * up[2], fz * up[1] - fx * up[3], fx * up[2] - fy * up[1])
    local ux, uy, uz = sy * fz - sz * fy, sz * fx - sx * fz, sx * fy - sy * fx
    local x, y, z = eye[1], eye[2], eye[3]
    return {sx, sy, sz, -(sx * x + sy * y + sz * z), ux, uy, uz, -(ux * x + uy * y + uz * z), -fx, -fy, -fz, fx * x + fy * y + fz * z, 0, 0, 0, 1}
end

-- scaled, turned about the y axis and moved
function mat4.place(x, y, z, sx, sy, sz, angle)
    local c, s = math.cos(angle or 0), math.sin(angle or 0)
    return {sx * c, 0, sz * s, x, 0, sy, 0, y, -sx * s, 0, sz * c, z, 0, 0, 0, 1}
end

return mat4
