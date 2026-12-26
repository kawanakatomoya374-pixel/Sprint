# near.py A B: are the pictures (raw RGBA) of the two directories the same, but for a few pixels at the edges of shapes?
import glob, os, sys
bad = 0
names = sorted(os.path.basename(p) for p in glob.glob(sys.argv[1] + "/*.raw"))
if len(names) != 6:
    sys.exit("gpu: %d pictures instead of 6" % len(names))
for n in names:
    a, b = open(os.path.join(sys.argv[1], n), "rb").read(), open(os.path.join(sys.argv[2], n), "rb").read()
    far = sum(1 for i in range(0, len(a), 4) if a[i:i + 4] != b[i:i + 4] and max(abs(a[i + k] - b[i + k]) for k in range(4)) > 24) if len(a) == len(b) else len(a)
    if far > len(a) // 4 * 0.012:
        print("gpu: %s differs in %d of %d pixels" % (n, far, len(a) // 4))
        bad = 1
sys.exit(bad)
