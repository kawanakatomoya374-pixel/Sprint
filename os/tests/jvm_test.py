#!/usr/bin/env python3
"""A Java virtual machine on SprintOS. Builds a SprintFS disk with a jlink'ed OpenJDK runtime (java.base only) and a small class, boots init=jvmtest (fsd, netd, linuxd) and
lets /jre/bin/java run it in interpreter mode. What the JVM does is what Firefox does to the Linux layer: address-space reservations, mprotect, madvise, threads, futexes,
signals, /proc. The test reports how far it gets."""
import os, shutil, subprocess, sys, tempfile, time
IMG = sys.argv[1]
SP = os.environ.get("SPRINT", "build/sprint")
OUT = os.path.join(os.path.dirname(IMG), "shots")
os.makedirs(OUT, exist_ok=True)
fails = []
def check(c, what):
    print(("ok   " if c else "FAIL ") + what, flush=True)
    if not c: fails.append(what)
tmp = tempfile.mkdtemp()
src = os.path.join(tmp, "src"); os.makedirs(src)
open(os.path.join(src, "Hello.java"), "w").write('''public class Hello {
    public static void main(String[] a) throws Exception {
        System.out.println("hello from a JVM on SprintOS");
        long s = 0;
        for (int i = 0; i < 100000; i++) s += i;
        System.out.println("sum=" + s);
        Thread t = new Thread(() -> System.out.println("thread ran"));
        t.start(); t.join();
        System.out.println("cpus=" + Runtime.getRuntime().availableProcessors());
    }
}
''')
env = dict(os.environ); env.pop("JAVA_TOOL_OPTIONS", None); env.pop("_JAVA_OPTIONS", None)
r = subprocess.run(["javac", "-d", os.path.join(tmp, "classes"), os.path.join(src, "Hello.java")], capture_output=True, text=True, env=env)
check(r.returncode == 0, "javac compiles the test class")
jre = os.path.join(tmp, "jre")
r = subprocess.run(["jlink", "--add-modules", "java.base", "--output", jre, "--strip-debug", "--no-man-pages", "--no-header-files", "--compress=2"], capture_output=True, text=True, env=env)
check(r.returncode == 0, "jlink builds a java.base runtime")
fsimg = os.path.join(tmp, "fs.img")
def tool(*a):
    return subprocess.run([SP, "run", "--allow-read=" + tmp, "--allow-read=/", "--allow-write=" + tmp, "tools/sprintfs.sp", fsimg] + list(a), capture_output=True, text=True)
tool("mkfs", "160")
made = set()
def mkdirs(guest):
    parent = ""
    for comp in os.path.dirname(guest).strip("/").split("/"):
        if not comp: continue
        parent += "/" + comp
        if parent not in made: made.add(parent); tool("mkdir", parent)
def put(host, guest):
    if guest in made: return
    made.add(guest); mkdirs(guest)
    r = tool("put", os.path.realpath(host), guest)
    if r.returncode != 0: print("put failed:", guest, r.stdout[-200:], r.stderr[-200:])
# the runtime tree
for root, dirs, files in os.walk(jre):
    for f in files:
        h = os.path.join(root, f)
        put(h, "/jre/" + os.path.relpath(h, jre))
# the shared libraries the runtime needs, at the paths the loader looks for them
deps = set()
for root, dirs, files in os.walk(jre):
    for f in files:
        if f.endswith(".so") or f == "java":
            for line in subprocess.run(["ldd", os.path.join(root, f)], capture_output=True, text=True).stdout.splitlines():
                parts = line.split()
                if "=>" in line and len(parts) >= 3 and parts[2].startswith("/"): deps.add(parts[2])
                elif parts and parts[0].startswith("/"): deps.add(parts[0])
for d in sorted(deps):
    put(d, d)
put(os.path.join(tmp, "classes", "Hello.class"), "/jvm/Hello.class")
ser = os.path.join(OUT, "jvm.log")
if os.path.exists(ser): os.remove(ser)
q = subprocess.Popen(["qemu-system-x86_64", "-m", "1024", "-smp", "2", "-drive", "format=raw,file=" + IMG + ",if=ide,index=0", "-drive", "format=raw,file=" + fsimg + ",if=ide,index=1",
                      "-netdev", "user,id=n0", "-device", "e1000,netdev=n0", "-display", "none", "-no-reboot", "-serial", "file:" + ser], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
limit = float(os.environ.get("JVM_TIMEOUT", "2400"))
t0 = time.time()
while time.time() - t0 < limit and q.poll() is None:
    cur = open(ser, errors="replace").read() if os.path.exists(ser) else ""
    if "jvmtest: done" in cur: break
    time.sleep(2)
q.kill()
L = open(ser, errors="replace").read()
check("jvmtest: java is pid" in L, "linuxd starts /jre/bin/java")
check("hello from a JVM on SprintOS" in L, "the JVM boots and runs main()")
check("sum=4999950000" in L, "the interpreter computes")
check("thread ran" in L, "a Java thread starts and joins")
check("jvmtest: java exited with 0" in L, "the JVM exits cleanly")
sys.exit(1 if fails else 0)
