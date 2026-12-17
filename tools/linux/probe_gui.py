import subprocess, socket, time, os, sys
img, disk, out = sys.argv[1:4]; mode = sys.argv[4] if len(sys.argv) > 4 else ""
os.makedirs(out, exist_ok=True); mon = out + "/mon.sock"
if os.path.exists(mon): os.remove(mon)
q = subprocess.Popen(["qemu-system-x86_64","-m","1024","-smp","2","-vga","std","-display","none","-monitor","unix:%s,server,nowait"%mon,"-serial","file:"+out+"/ser.log","-drive","file=%s,format=raw,if=ide,index=0"%img,"-drive","file=%s,format=raw,if=none,id=d1"%disk,"-device","virtio-blk-pci,drive=d1"],stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
time.sleep(3); s = socket.socket(socket.AF_UNIX); s.connect(mon)
def c(x,t=0.4): s.send((x+"\n").encode()); time.sleep(t)
time.sleep(150); c("screendump %s/before.ppm"%out,2)
for i in range(12): c("mouse_move -120 -120",0.15)
c("mouse_move 150 150",0.3); c("mouse_move 20 20",0.3)
c("mouse_button 1",0.3); c("mouse_button 0",0.5); time.sleep(2)
for k in "hello": c("sendkey "+k,0.8)
time.sleep(5); c("screendump %s/after.ppm"%out,2); q.kill()
