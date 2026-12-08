# Library template. In a real project this part lives in its own file and callers `import` it;
# only `export`ed names are visible to them.
func clamp(x, lo, hi):
    return lo if x < lo else (hi if x > hi else x)

export func lerp(a, b, t):
    return a + (b - a) * clamp(t, 0, 1)

export func remap(x, a0, a1, b0, b1):
    return lerp(b0, b1, (x - a0) / (a1 - a0))

export class Range:
    let lo = 0
    let hi = 0
    func init(self, lo, hi):
        self.lo = lo
        self.hi = hi
    func contains(self, x):
        return x >= self.lo and x <= self.hi

# self-check: runs when this file is executed directly (TODO: remove or move to a test file)
print(lerp(0, 10, 0.5), lerp(0, 10, 2), remap(5, 0, 10, 100, 200), Range(1, 3).contains(2))
