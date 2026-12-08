# linalg: dense matrices as arrays of row arrays, vectors as flat arrays. Pure functions.
import math

export func zeros(r, c):
    return [[0.0 for j in range(c)] for i in range(r)]

export func identity(n):
    return [[1.0 if i == j else 0.0 for j in range(n)] for i in range(n)]

export func transpose(m):
    return [[m[i][j] for i in range(len(m))] for j in range(len(m[0]))]

export func dot(a, b):
    if len(a) != len(b):
        throw error("ValueError", "vector length mismatch")
    let s = 0
    for i in range(len(a)):
        s += a[i] * b[i]
    return s

export func norm(a):
    return math.sqrt(dot(a, a))

export func add(a, b):
    return [[a[i][j] + b[i][j] for j in range(len(a[0]))] for i in range(len(a))]

export func scale(m, k):
    return [[x * k for x in row] for row in m]

export func matmul(a, b):
    if len(a[0]) != len(b):
        throw error("ValueError", "matrix shape mismatch")
    let bt = transpose(b)
    return [[dot(row, col) for col in bt] for row in a]

export func matvec(m, v):
    return [dot(row, v) for row in m]

# solves a x = b by Gauss-Jordan elimination with partial pivoting; b is a vector
export func solve(a, b):
    let n = len(a)
    let m = [a[i].copy() for i in range(n)]
    let x = b.copy()
    for c in range(n):
        let p = c
        for r in range(c + 1, n):
            if math.abs(m[r][c]) > math.abs(m[p][c]):
                p = r
        if math.abs(m[p][c]) < 1e-12:
            throw error("ValueError", "matrix is singular")
        let tr = m[c]
        m[c] = m[p]
        m[p] = tr
        let tx = x[c]
        x[c] = x[p]
        x[p] = tx
        for r in range(n):
            if r != c:
                let f = m[r][c] / m[c][c]
                for k in range(c, n):
                    m[r][k] -= f * m[c][k]
                x[r] -= f * x[c]
    return [x[i] / m[i][i] for i in range(n)]

export func det(a):
    let n = len(a)
    let m = [a[i].copy() for i in range(n)]
    let d = 1.0
    for c in range(n):
        let p = c
        for r in range(c + 1, n):
            if math.abs(m[r][c]) > math.abs(m[p][c]):
                p = r
        if math.abs(m[p][c]) < 1e-12:
            return 0.0
        if p != c:
            let t = m[c]
            m[c] = m[p]
            m[p] = t
            d = -d
        d *= m[c][c]
        for r in range(c + 1, n):
            let f = m[r][c] / m[c][c]
            for k in range(c, n):
                m[r][k] -= f * m[c][k]
    return d

export func inverse(a):
    let n = len(a)
    let cols = []
    for j in range(n):
        let e = [1.0 if i == j else 0.0 for i in range(n)]
        cols.append(solve(a, e))
    return transpose(cols)
