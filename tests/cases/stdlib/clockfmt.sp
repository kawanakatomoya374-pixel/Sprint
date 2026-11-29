import clockfmt

# the taskbar clock: offset and 12 / 24 hour faces, across midnight in both directions
let t = [2026, 11, 29, 23, 5, 0]
print(clockfmt.clock(t))
print(clockfmt.clock(t, 9))
print(clockfmt.clock(t, 9, false))
print(clockfmt.clock([2026, 11, 29, 2, 30, 0], -5))
print(clockfmt.clock([2026, 11, 29, 0, 0, 0], 0, false))
print(clockfmt.clock([2026, 11, 29, 12, 0, 0], 0, false))
print(clockfmt.clock([2026, 11, 29, 13, 7, 0], 0, false))
print(clockfmt.local_hour(23, 14), clockfmt.local_hour(0, -12), clockfmt.local_hour(5, 0))
