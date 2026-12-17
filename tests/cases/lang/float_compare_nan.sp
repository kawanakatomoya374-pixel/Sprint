import math
let nan = math.nan
let one = 1.0
let two = 2.0
print(one < two, one <= two, one > two, one >= two)
print(two < one, two <= one, two > one, two >= one)
print(one < one, one <= one, one > one, one >= one)
print(nan < one, nan <= one, nan > one, nan >= one)
print(one < nan, one <= nan, one > nan, one >= nan)
print(nan < nan, nan <= nan, nan > nan, nan >= nan)
print(-0.0 < 0.0, -0.0 <= 0.0, 1 < 1.5, 2.5 >= 2)
