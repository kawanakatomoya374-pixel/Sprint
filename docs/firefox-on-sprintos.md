# Firefox on SprintOS

Firefox 162 runs on SprintOS through the Linux personality server (`linuxd`), drawing into Xvfb;
SprintOS shows that framebuffer in its "Linux display" window (software rendering, no GPU yet).

![Firefox welcome page in the Linux display window](firefox-on-sprintos.png)

Build the data disk (needs an unpacked Firefox tarball and the host libraries it links against):

    python3 tools/linux/build_firefox_disk.py FIREFOX_DIR OUT.img [MB]

Run (the data disk is the second IDE disk; give the VM at least 3 GB and 4 CPUs):

    qemu-system-x86_64 -accel kvm -m 3072 -smp 4 -vga std \
      -drive file=sprintos.img,format=raw,if=ide,index=0 \
      -drive file=OUT.img,format=raw,if=ide,index=1

`/etc/sprintos.json` on the data disk selects the autostart window; add `"debug": "trace"` to log
every system call of the Linux programs (slow, very large log). Start-up under emulation without
KVM takes about 30 minutes; with KVM it is much faster.
