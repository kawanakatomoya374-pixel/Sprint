# jvmtest: starts the file system server, the network server and the Linux personality server and runs a Java virtual machine (OpenJDK, a jlink'ed java.base runtime
# on the disk) on a small class (the QEMU test os-jvm-test runs this as the init program). The JVM stresses what Firefox stresses: large address-space reservations,
# mprotect, madvise, many threads, futexes, signals (SIGSEGV for null checks and safepoints), /proc and timers.
import psys as sys
import ipc
import io

let fsd = sys.spawn("fsd")
let netd = sys.spawn("netd")
for i in range(500):
    if ipc.lookup("net") != nil:
        break
    sys.sleep_ms(10)
let lxd = sys.spawn("linuxd")
let srv = nil
for i in range(500):
    srv = ipc.lookup("linux")
    if srv != nil:
        break
    sys.sleep_ms(10)
print("jvmtest: linuxd is pid", srv)
io.flush()
ipc.send(srv, "verbose")
ipc.recv_from()
let java = "/jre/bin/java"
let args = ["java", "-Xint", "-Xshare:off", "-XX:+UseSerialGC", "-XX:-UsePerfData", "-Xmx64m", "-Xss512k", "-XX:ReservedCodeCacheSize=16m", "-XX:+DisableAttachMechanism", "-cp", "/jvm", "Hello"]
ipc.send(srv, "run\t" .. java .. "\t" .. args.join("\x1f") .. "\tPATH=/jre/bin\x1fHOME=/root\x1fJAVA_HOME=/jre")
while true:
    let m = ipc.recv_from()
    let q = m[1].split("\t")
    if q[0] == "ok":
        print("jvmtest: java is pid " .. q[1])
        io.flush()
    elif q[0] == "err":
        print("jvmtest: java: " .. q[1])
        io.flush()
        break
    elif q[0] == "exit":
        print("jvmtest: java exited with " .. q[2])
        io.flush()
        break
print("jvmtest: done")
io.flush()
