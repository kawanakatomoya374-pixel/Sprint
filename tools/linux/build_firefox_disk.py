#!/usr/bin/env python3
"""Builds a SprintFS data disk that runs Firefox on SprintOS (Linux compatibility layer, software rendering).
usage: build_firefox_disk.py FIREFOX_DIR OUT.img [MEGABYTES]
  FIREFOX_DIR: an unpacked Mozilla Firefox tarball (the directory holding `firefox`).
  The disk gets: Firefox at /firefox, the shared-library closure of Firefox/Xvfb/dash (host libraries at their own paths), fonts, fontconfig,
  /etc/xstart.sh (Xvfb + Firefox), /usr/bin/sp-xinput, /etc/sprintos.json (autostart "Linux display").
  Boot: qemu-system-x86_64 -drive format=raw,file=sprintos.img,if=ide -drive format=raw,file=OUT.img,if=none,id=d1 -device virtio-blk-pci,drive=d1 ..."""
import os, shutil, subprocess, sys, tempfile
ff, out = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2])
mb = sys.argv[3] if len(sys.argv) > 3 else "1500"
SP = os.environ.get("SPRINT", "build/sprint")
root = tempfile.mkdtemp(prefix="ffdisk")
stage = os.path.join(root, "stage"); os.makedirs(stage)
def put(host, guest):
    d = os.path.join(stage, guest.lstrip("/")); os.makedirs(os.path.dirname(d), exist_ok=True)
    if not os.path.exists(d): shutil.copy2(os.path.realpath(host), d)
seen = set()
def closure(path, env):
    for line in subprocess.run(["ldd", os.path.realpath(path)], capture_output=True, text=True, env=env).stdout.splitlines():
        p = line.split(); g = p[2] if "=>" in line and len(p) >= 3 else (p[0] if p else "")
        if g.startswith("/") and g not in seen and not g.startswith(ff): seen.add(g); put(g, g)
env = dict(os.environ, LD_LIBRARY_PATH=ff)
WRTEST = bool(os.environ.get("SP_WRTEST"))   # SP_WRTEST=1: no Firefox; /etc/xstart.sh runs /usr/bin/sp-wrtest (writes /root/Downloads/hello.txt and a 3 MiB file), for the download path
COSGUI = bool(os.environ.get("SP_COSGUI"))   # SP_COSGUI=1: no Firefox; /etc/xstart.sh runs a C-OS program (SP_COSPROG, default tests/cos/guitest.c-os) through sp-cosrun: its window appears on the desktop
PIGLIT = bool(os.environ.get("SP_PIGLIT"))   # SP_PIGLIT=1: no Firefox; /etc/xstart.sh runs sp-pgrun over a Piglit selection (tools/linux/piglit_pick.py; needs the `piglit` package) on the GBM render node and prints "PGRUN ..." lines
WLDMA = bool(os.environ.get("SP_WLDMA"))   # SP_WLDMA=1: like SP_WLEGL (Mesa/GBM libraries) but runs sp-wldmabuf: a GBM buffer from the render node, sent to the compositor as a linux-dmabuf
WLVIRGL = bool(os.environ.get("SP_WLVIRGL"))   # SP_WLVIRGL=1: like SP_WLDMA, but sp-wlvirgl renders with the GPU (virgl, no LIBGL_ALWAYS_SOFTWARE) into the GBM surface before exporting the front buffer as a dmabuf
FFWL = bool(os.environ.get("SP_FFWL"))   # SP_FFWL=1: Firefox on Wayland (sp-wlcomp + Mesa virgl GPU, WebGL/WebRender), shown as a desktop window
WLEGL = bool(os.environ.get("SP_WLEGL")) or FFWL or WLDMA or WLVIRGL or PIGLIT   # SP_WLEGL=1: like SP_WLTEST, with Mesa (EGL, GLES2, llvmpipe) and the EGL client sp-wlegl instead of sp-wlclient (a disk of about 600 MB)
WLPLAY = bool(os.environ.get("SP_WLPLAY"))   # SP_WLPLAY=1: like SP_WLTEST, with the FFmpeg video player sp-wlplay playing /usr/share/sp-test/clip.mp4 (tools/wayland/testclip.mp4)
WLTEST = bool(os.environ.get("SP_WLTEST")) or FFWL or (WLEGL and not PIGLIT) or WLPLAY   # SP_WLTEST=1: no Firefox; /etc/xstart.sh runs tools/wayland sp-wlcomp and sp-wlclient (the compositor shows its 640x400 screen as a desktop game window, /dev/shm/glwin1)
PROBE = bool(os.environ.get("SP_PROBE")) or WRTEST or (WLTEST and not FFWL) or PIGLIT   # SP_PROBE=1: no Firefox, Xvfb + sp-xprobe only (checks the input path; FIREFOX_DIR may be any directory)
GCCPACK = bool(os.environ.get("SP_GCC"))   # SP_GCC=1: the GCC pack brings its own glibc 2.31, dash and ld.so: no host libraries, no Firefox, no Xvfb on this disk
if not PROBE and not GCCPACK: shutil.copytree(ff, os.path.join(stage, "firefox"), symlinks=False, ignore=shutil.ignore_patterns("crashreporter*", "updater*", "pingsender", "gfxtest", "*.sig"))
for exe in [] if PROBE or GCCPACK else ["firefox", "firefox-bin", "libxul.so", "libmozgtk.so", "libmozsandbox.so", "libgkcodecs.so", "libmozavcodec.so"]:
    closure(os.path.join(ff, exe), env)
for exe in [] if GCCPACK else ["/usr/bin/Xvfb", "/usr/bin/xkbcomp", "/usr/bin/dash", "/usr/bin/sleep", "/usr/bin/cp", "/usr/bin/rm", "/usr/bin/mkdir", "/usr/bin/cat"]:
    put(exe, exe); closure(exe, os.environ)
WM = bool(os.environ.get("SP_WM"))   # SP_WM=1: openbox runs before Firefox (focus handling; Xvfb has no window manager)
if WM:
    put("/usr/bin/openbox", "/usr/bin/openbox"); closure("/usr/bin/openbox", os.environ)
    for d in ["/etc/xdg/openbox", "/usr/share/themes/Clearlooks", "/usr/share/themes/Default"]:
        if os.path.isdir(d): shutil.copytree(d, os.path.join(stage, d.lstrip("/")), symlinks=False, dirs_exist_ok=True)
if not GCCPACK: put("/usr/bin/dash", "/bin/sh")    # Xvfb starts xkbcomp through popen(), i.e. /bin/sh
if not GCCPACK: put("/lib/x86_64-linux-gnu/ld-linux-x86-64.so.2", "/lib64/ld-linux-x86-64.so.2")
# GTK/pango/gdk-pixbuf runtime data and fonts
for d in ["/etc/fonts", "/usr/share/fonts/truetype/dejavu", "/usr/share/fonts/truetype/liberation", "/usr/share/fonts/opentype/ipafont-gothic", "/usr/share/X11/xkb", "/usr/share/glib-2.0/schemas"]:
    if os.path.isdir(d): shutil.copytree(d, os.path.join(stage, d.lstrip("/")), symlinks=False, dirs_exist_ok=True)
for lib in ["libgdk_pixbuf-2.0.so.0"]: pass
here = os.path.dirname(os.path.abspath(__file__))
SKK = os.environ.get("SKK_DICT")     # SKK_DICT=SKK-JISYO.L: a big SKK dictionary for the input method (EUC-JP or UTF-8; stored as UTF-8 at /usr/share/skk/SKK-JISYO.L). Not part of this repository: see licenses/SKK-JISYO.md
if SKK:
    raw = open(SKK, "rb").read()
    try: txt = raw.decode("utf-8")
    except UnicodeDecodeError: txt = raw.decode("euc-jp")
    d = os.path.join(stage, "usr", "share", "skk"); os.makedirs(d, exist_ok=True)
    open(os.path.join(d, "SKK-JISYO.L"), "w", encoding="utf-8").write(txt)
d = os.path.join(stage, "usr", "share", "sp-test"); os.makedirs(d, exist_ok=True)
open(os.path.join(d, "dl.html"), "w").write('<meta charset=utf-8><a id=a download="hello.txt" href="data:text/plain;charset=utf-8,Hello%20SprintOS%0A">download hello.txt</a><br><input type=file id=f>\n')
subprocess.run(["musl-gcc", "-O2", "-static-pie", "-fPIE", "-o", os.path.join(root, "sp-xinput"), os.path.join(here, "sp-xinput.c")], check=True)
put(os.path.join(root, "sp-xinput"), "/usr/bin/sp-xinput")
subprocess.run(["musl-gcc", "-O2", "-static-pie", "-fPIE", "-o", os.path.join(root, "sp-xprobe"), os.path.join(here, "sp-xprobe.c")], check=True)
put(os.path.join(root, "sp-xprobe"), "/usr/bin/sp-xprobe")
subprocess.run(["musl-gcc", "-O2", "-static-pie", "-fPIE", "-o", os.path.join(root, "sp-wrtest"), os.path.join(here, "sp-wrtest.c")], check=True)
put(os.path.join(root, "sp-wrtest"), "/usr/bin/sp-wrtest")
if WLTEST:
    wb = os.path.join(root, "wl"); subprocess.run([os.path.join(here, "..", "wayland", "build.sh"), wb], check=True, capture_output=True)
    for n in ["sp-wlcomp", "sp-wlclient"] + (["sp-wlegl"] if WLEGL else []) + (["sp-wldmabuf"] if WLDMA else []) + (["sp-wlvirgl"] if WLVIRGL else []) + (["sp-wlplay"] if WLPLAY else []):
        put(os.path.join(wb, n), "/usr/bin/" + n); closure(os.path.join(wb, n), os.environ)
if WLPLAY: put(os.path.join(here, "..", "wayland", "testclip.mp4"), "/usr/share/sp-test/clip.mp4")
if WLEGL:       # Mesa as in os/tests/egl_test.py: the GL libraries are loaded by name at run time, so their closure is added by hand
    L64 = "/usr/lib/x86_64-linux-gnu"
    for r in ["libEGL.so.1", "libEGL_mesa.so.0", "libgbm.so.1", "libGLESv2.so.2", "libGLdispatch.so.0", "libwayland-egl.so.1", "dri/libdril_dri.so", "gbm/dri_gbm.so"] + [f for f in os.listdir(L64) if f.startswith("libgallium")]:
        put(os.path.join(L64, r), os.path.join(L64, r)); closure(os.path.join(L64, r), os.environ)
    for n in ["swrast_dri.so", "kms_swrast_dri.so", "virtio_gpu_dri.so"]:
        put(os.path.join(L64, "dri/libdril_dri.so"), os.path.join(L64, "dri", n))
    put("/usr/share/glvnd/egl_vendor.d/50_mesa.json", "/usr/share/glvnd/egl_vendor.d/50_mesa.json")
if FFWL:       # GTK on Wayland draws client-side decorations: it needs gdk-pixbuf loaders and the mime database for its icons
    for d in ["/usr/lib/x86_64-linux-gnu/gdk-pixbuf-2.0", "/usr/share/mime"]:
        shutil.copytree(d, os.path.join(stage, d.lstrip("/")), symlinks=False, dirs_exist_ok=True)
if PIGLIT:
    PL = "/usr/lib/x86_64-linux-gnu/piglit"
    lst, binf = os.path.join(root, "piglit.list"), os.path.join(root, "piglit.bins")
    subprocess.run([sys.executable, os.path.join(here, "piglit_pick.py"), lst, binf], check=True)
    penv = dict(os.environ, LD_LIBRARY_PATH=PL + "/lib")
    for b in open(binf).read().split():
        put(b, PL + "/bin/" + os.path.basename(b)); closure(b, penv)
    for r in os.listdir(PL + "/lib"):
        put(os.path.join(PL, "lib", r), PL + "/lib/" + r); closure(os.path.join(PL, "lib", r), penv)
    for r in ["libGL.so.1", "libGLX.so.0", "libGLX_mesa.so.0", "libGLESv1_CM.so.1"]:
        p = os.path.join("/usr/lib/x86_64-linux-gnu", r)
        if os.path.exists(p): put(p, p); closure(p, os.environ)
    subprocess.run(["gcc", "-shared", "-fPIC", "-O1", "-o", os.path.join(root, "libpgsegv.so"), os.path.join(here, "pgsegv.c"), "-ldl"], check=True)
    put(os.path.join(root, "libpgsegv.so"), "/usr/lib/libpgsegv.so"); closure(os.path.join(root, "libpgsegv.so"), os.environ)
    subprocess.run(["musl-gcc", "-O2", "-static-pie", "-fPIE", "-o", os.path.join(root, "sp-pgrun"), os.path.join(here, "sp-pgrun.c")], check=True)
    put(os.path.join(root, "sp-pgrun"), "/usr/bin/sp-pgrun"); put(lst, "/usr/share/sp-test/piglit.list")
prefs = open(os.path.join(here, "..", "..", "docs", "xstart-firefox-net.sh.example")).read().split("<<'EOF'\n")[1].split("\nEOF")[0]
xs = """#!/bin/dash
export LANG=C.UTF-8 HOME=/root DISPLAY=:1 GDK_BACKEND=x11 LIBGL_ALWAYS_SOFTWARE=1 NO_AT_BRIDGE=1 GSETTINGS_BACKEND=memory XDG_RUNTIME_DIR=/tmp LD_LIBRARY_PATH=/firefox FONTCONFIG_PATH=/etc/fonts
export MOZ_SHM_NO_SEALS=1 MOZ_DISABLE_CONTENT_SANDBOX=1 MOZ_DISABLE_GMP_SANDBOX=1 MOZ_DISABLE_RDD_SANDBOX=1 MOZ_DISABLE_SOCKET_PROCESS_SANDBOX=1 MOZ_ACCELERATED=0 MOZ_WEBRENDER=0 MOZ_CRASHREPORTER_DISABLE=1 MOZ_DISABLE_AUTO_SAFE_MODE=1
mkdir -p /tmp/.X11-unix /dev/shm /tmp/ffprof /root/.config /root/Downloads
rm -f /dev/shm/Xvfb_screen0 /tmp/.X1-lock /tmp/.X11-unix/X1
/usr/bin/Xvfb :1 -screen 0 1024x600x24 -fbdir /dev/shm -nolisten tcp -fp built-ins -extension MIT-SHM >/tmp/Xvfb.log 2>&1 &
sleep 20
echo "=== Xvfb.log"; cat /tmp/Xvfb.log; ls -la /dev/shm
""" + ("/usr/bin/openbox >/tmp/openbox.log 2>&1 &\nsleep 5\necho openbox started\n" if WM else "") + """cat > /tmp/ffprof/user.js <<'EOF'
""" + prefs + """
user_pref("browser.shell.checkDefaultBrowser", false);
user_pref("browser.startup.homepage_override.mstone", "ignore");
user_pref("datareporting.policy.dataSubmissionEnabled", false);
user_pref("browser.aboutwelcome.enabled", false);
user_pref("trailhead.firstrun.didSeeAboutWelcome", true);
user_pref("termsofuse.bypassNotification", true);
user_pref("datareporting.policy.dataSubmissionPolicyBypassNotification", true);
user_pref("browser.startup.firstrunSkipsHomepage", true);
user_pref("browser.messaging-system.whatsNewPanel.enabled", false);
user_pref("browser.download.folderList", 2);
user_pref("browser.download.dir", "/root/Downloads");
user_pref("browser.download.useDownloadDir", true);
user_pref("browser.download.always_ask_before_handling_new_types", false);
user_pref("browser.download.panel.shown", true);
""" + ("""user_pref("browser.tabs.remote.autostart", false);
user_pref("fission.autostart", false);
""" if os.environ.get("SP_NOE10S") else "") + """EOF
echo "ff: starting"
""" + ("export MOZ_LOG='" + os.environ["SP_MOZLOG"] + "'\n" if os.environ.get("SP_MOZLOG") else "") + """""" + ("""(while :; do sleep 60; echo "=== procs"; for p in /proc/[0-9]*; do read -r c < $p/comm 2>/dev/null && echo "${p#/proc/} $c"; done; done) &
""" if os.environ.get("SP_DIAG") else "") + """exec /firefox/firefox-bin --no-remote --profile /tmp/ffprof "${FF_URL:-""" + os.environ.get("FF_START_URL", "about:blank") + """}"
"""
if PROBE: xs = xs.split("cat > /tmp/ffprof/user.js")[0] + "exec /usr/bin/sp-xprobe ${PROBE_MODE}\n"
if WLTEST: xs = "#!/bin/dash\nmkdir -p /dev/shm /root\nmkdir -m 700 -p /tmp/xdg\nexport XDG_RUNTIME_DIR=/tmp/xdg WL_GLWIN=/dev/shm/glwin1 WL_W=640 WL_H=400\n/usr/bin/sp-wlcomp &\nsleep 5\n" + ("export LIBGL_ALWAYS_SOFTWARE=1 LIBGL_DEBUG=verbose EGL_LOG_LEVEL=debug WLEGL_SURF=0\n(WLEGL_HOLD=3000 /usr/bin/sp-wlegl; echo \"wlegl rc=$?\") &\n" if WLEGL else "(WLPLAY_HOLD=3000 /usr/bin/sp-wlplay /usr/share/sp-test/clip.mp4 2; echo \"wlplay rc=$?\") &\n" if WLPLAY else "WLCLIENT_WRAP=1 WLCLIENT_INPUT=1 WLCLIENT_HOLD=3000 /usr/bin/sp-wlclient &\n") + "sleep 100000\n"
if FFWL:
    xs = ("#!/bin/dash\nexport LANG=C.UTF-8 HOME=/root NO_AT_BRIDGE=1 GSETTINGS_BACKEND=memory LD_LIBRARY_PATH=/firefox FONTCONFIG_PATH=/etc/fonts\n"
      "mkdir -p /dev/shm /root /root/Downloads /tmp/ffprof\nmkdir -m 700 -p /tmp/xdg\nexport XDG_RUNTIME_DIR=/tmp/xdg WL_GLWIN=/dev/shm/glwin1 WL_W=1024 WL_H=600\n"
      "/usr/bin/sp-wlcomp &\nsleep 5\n"
      "export MOZ_DISABLE_WAYLAND_PROXY=1 MOZ_ENABLE_WAYLAND=1 GDK_BACKEND=wayland WAYLAND_DISPLAY=wayland-0 MOZ_DISABLE_CONTENT_SANDBOX=1 MOZ_DISABLE_GMP_SANDBOX=1 MOZ_DISABLE_RDD_SANDBOX=1 MOZ_DISABLE_SOCKET_PROCESS_SANDBOX=1 MOZ_CRASHREPORTER_DISABLE=1 MOZ_DISABLE_AUTO_SAFE_MODE=1 MOZ_SHM_NO_SEALS=1\n"
      "cat > /tmp/ffprof/user.js <<'EOF'\n" + prefs + "\nuser_pref(\"browser.shell.checkDefaultBrowser\", false);\nuser_pref(\"browser.aboutwelcome.enabled\", false);\nuser_pref(\"datareporting.policy.dataSubmissionEnabled\", false);\n"
      "user_pref(\"webgl.force-enabled\", true);\nuser_pref(\"webgl.disabled\", false);\nuser_pref(\"gfx.webrender.all\", true);\nuser_pref(\"gfx.webrender.software\", false);\nuser_pref(\"layers.acceleration.force-enabled\", true);\nuser_pref(\"widget.dmabuf.force-enabled\", true);\n"
      "EOF\necho ff-wayland: starting\nexec /firefox/firefox-bin --no-remote --profile /tmp/ffprof \"${FF_URL:-" + os.environ.get("FF_START_URL", "about:support") + "}\"\n")
if WLDMA: xs = "#!/bin/dash\nmkdir -p /dev/shm /root\nmkdir -m 700 -p /tmp/xdg\nexport XDG_RUNTIME_DIR=/tmp/xdg WL_GLWIN=/dev/shm/glwin1 WL_W=640 WL_H=400\n/usr/bin/sp-wlcomp &\nsleep 5\nexport LIBGL_ALWAYS_SOFTWARE=0 LIBGL_DEBUG=verbose MESA_DEBUG=1 EGL_LOG_LEVEL=debug\n(WLDMA_SRC=gbm WLDMA_HOLD=3000 /usr/bin/sp-wldmabuf; echo \"wldma rc=$?\") &\nsleep 100000\n"
if WLVIRGL: xs = "#!/bin/dash\nmkdir -p /dev/shm /root\nmkdir -m 700 -p /tmp/xdg\nexport XDG_RUNTIME_DIR=/tmp/xdg WL_GLWIN=/dev/shm/glwin1 WL_W=640 WL_H=400\n/usr/bin/sp-wlcomp &\nsleep 5\nexport LIBGL_DEBUG=verbose MESA_DEBUG=1 EGL_LOG_LEVEL=debug\n(WLVIRGL_HOLD=3000 /usr/bin/sp-wlvirgl; echo \"wlvirgl rc=$?\") &\nsleep 100000\n"
if PIGLIT: xs = "#!/bin/dash\nmkdir -p /dev/shm /root /tmp\nexport "+os.environ.get("SP_PGENV","")+" PG_SKIPWHY=1 LD_PRELOAD=${PG_PRELOAD:-/usr/lib/libpgsegv.so} PIGLIT_PLATFORM=gbm EGL_PLATFORM=${EGL_PLATFORM:-surfaceless} PIGLIT_SOURCE_DIR=/usr/lib/x86_64-linux-gnu/piglit LIBGL_DEBUG=quiet MESA_DEBUG=silent PG_TIMEOUT=${PG_TIMEOUT:-90} PG_FILTER=${PG_FILTER:-" + os.environ.get("SP_PGFILTER", "") + "}\nB=/usr/lib/x86_64-linux-gnu/piglit/bin/egl-blob-cache\n$B -auto -fbo\necho \"diag rc=$?\"\n/usr/bin/sp-pgrun /usr/share/sp-test/piglit.list\necho \"piglit rc=$?\"\nsleep 100000\n"
if COSGUI:
    subprocess.run(["musl-gcc", "-O2", "-static-pie", "-fPIE", "-pthread", "-fno-stack-protector", "-o", os.path.join(root, "sp-cosrun"), os.path.join(here, "..", "cos", "sp-cosrun.c")], check=True)
    put(os.path.join(root, "sp-cosrun"), "/usr/bin/sp-cosrun")
    cosprog = os.environ.get("SP_COSPROG", os.path.join(here, "..", "..", "tests", "cos", "guitest.c-os"))
    put(cosprog, "/usr/share/sp-test/cosprog.c-os")
    xs = "#!/bin/dash\nmkdir -p /dev/shm /root /tmp\nexport " + os.environ.get("SP_COSENV", "") + "\n/usr/bin/sp-cosrun /usr/share/sp-test/cosprog.c-os\necho \"cosgui rc=$?\"\nsleep 100000\n"
if os.environ.get("SP_STUDIO"):     # SP_STUDIO=1: C-OS Studio (the IDE) and TinyCC (tcc.c-os) with the C-OS SDK, run through sp-cosrun; /usr/bin/tcc and /usr/bin/cosrun for the shell. SP_STUDIODIR = C-OS's build/studio
    sd = os.environ.get("SP_STUDIODIR", "/home/user/claude-workspace/build/studio")
    if not COSGUI:
        subprocess.run(["musl-gcc", "-O2", "-static-pie", "-fPIE", "-pthread", "-fno-stack-protector", "-o", os.path.join(root, "sp-cosrun"), os.path.join(here, "..", "cos", "sp-cosrun.c")], check=True)
        put(os.path.join(root, "sp-cosrun"), "/usr/bin/sp-cosrun")
    put(os.path.join(sd, "studio.c-os"), "/bin/studio.c-os"); put(os.path.join(sd, "tcc.c-os"), "/bin/tcc.c-os")
    shutil.copytree(os.path.join(sd, "sdk"), os.path.join(stage, "system", "sdk"), dirs_exist_ok=True)
    os.makedirs(os.path.join(stage, "C-OS Studio", "deliverables"), exist_ok=True)
    open(os.path.join(stage, "C-OS Studio", "deliverables", "hello.c"), "w").write('#include <stdio.h>\n\nint main(void) {\n    printf("Hello from SprintOS!\\n");\n    return 0;\n}\n')
    SHEBANG_SH = "/usr/bin/dash" if os.environ.get("SP_GCC") else "/bin/sh"      # (the GCC pack has no /bin/sh, but /usr/bin/dash)
    for name, body in (("tcc", '#!%s\nexec /usr/bin/sp-cosrun /bin/tcc.c-os "$@"\n' % SHEBANG_SH), ("cosrun", '#!%s\nexec /usr/bin/sp-cosrun "$@"\n' % SHEBANG_SH)):
        wp = os.path.join(stage, "usr", "bin", name); os.makedirs(os.path.dirname(wp), exist_ok=True); open(wp, "w").write(body); os.chmod(wp, 0o755)
if os.environ.get("SP_STUDIOTEST"):   # SP_STUDIOTEST=1 (with SP_STUDIO=1): /etc/xstart.sh compiles C-OS Studio's hello.c with tcc and runs it (prints "tcc rc=" and "hello rc=")
    xs = "#!/bin/dash\nexport PATH=/usr/bin:/bin\nmkdir -p /dev/shm /root /tmp\ncd '/C-OS Studio/deliverables'\ntcc -I/system/sdk/include hello.c -o /tmp/hello\necho \"tcc rc=$?\"\ncosrun /tmp/hello\necho \"hello rc=$?\"\nCOS_STDOUT=/tmp/c.log cosrun /tmp/hello\necho \"cosstdout: $(cat /tmp/c.log)\"\n" + ("gcc hello.c -o /tmp/hellog\necho \"gcc rc=$?\"\n/tmp/hellog\necho \"hellog rc=$?\"\n" if os.environ.get("SP_GCC") else "") + "sleep 100000\n"
if WRTEST: xs = "#!/bin/dash\nmkdir -p /root/Downloads\n/usr/bin/sp-wrtest\necho wrtest done\nsleep 100000\n"
p = os.path.join(stage, "etc", "xstart.sh"); os.makedirs(os.path.dirname(p), exist_ok=True); open(p, "w").write(xs); os.chmod(p, 0o755)
cfg = '"autostart": "%s"' % os.environ.get("SP_AUTOSTART", "Linux display")
if os.environ.get("SP_STORE"): cfg += ', "store": "%s"' % os.environ["SP_STORE"]
if os.environ.get("SP_STORETEST"): cfg += ', "storetest": "%s"' % os.environ["SP_STORETEST"]
if os.environ.get("SP_AI"):       # SP_AI=1: the local AI: llama.cpp (llama-completion-base / -avx2 from SP_AIBIN, built by tools/linux/build_llama.sh) and the launcher sp-ai in /opt/ai/bin;
    ai_bin = os.environ.get("SP_AIBIN", "/tmp/lcpp/opt/bin")        # SP_AIFILE=file.gguf puts a model at /opt/ai/models/ (so that nothing has to be downloaded); the CA bundle of this machine is added for HTTPS
    subprocess.run(["musl-gcc", "-O2", "-static-pie", "-fPIE", "-o", os.path.join(root, "sp-ai"), os.path.join(here, "sp-ai.c")], check=True)
    put(os.path.join(root, "sp-ai"), "/opt/ai/bin/sp-ai")
    for n in ["llama-completion-generic", "llama-completion-base", "llama-completion-avx2"] + [n for n in ["llama-server-generic", "llama-server-base", "llama-server-avx2"] if os.path.exists(os.path.join(ai_bin, n))]:
        put(os.path.join(ai_bin, n), "/opt/ai/bin/" + n); os.chmod(os.path.join(stage, "opt/ai/bin", n), 0o755); closure(os.path.join(ai_bin, n), os.environ)
    if os.environ.get("SP_AIFILE"): put(os.environ["SP_AIFILE"], "/opt/ai/models/" + os.path.basename(os.environ["SP_AIFILE"]))
    if os.path.exists("/etc/ssl/certs/ca-certificates.crt"): put("/etc/ssl/certs/ca-certificates.crt", "/etc/ssl/certs/ca-certificates.crt")
for env_name, key in [("SP_AILMODEL", "ai_lmodel"), ("SP_AITEST", "aitest"), ("SP_AIBASE", "ai_base"), ("SP_AIKEY", "ai_key"), ("SP_AIFILE", "ai_model"), ("SP_AILOCAL", "ai_local"), ("SP_AIENGINE", "ai_engine")]:
    if os.environ.get(env_name): cfg += ', "%s": "%s"' % (key, os.environ[env_name].replace('"', '\\"'))   # AI Chat test aids: the chat sends SP_AITEST by itself
if os.environ.get("SP_AICTX"): cfg += ', "ai_ctx": %d' % int(os.environ["SP_AICTX"])
if os.environ.get("SP_DEBUG"): cfg += ', "debug": %s' % ("true" if os.environ["SP_DEBUG"] == "true" else '"%s"' % os.environ["SP_DEBUG"])
open(os.path.join(stage, "etc", "sprintos.json"), "w").write("{" + cfg + "}\n")
size = subprocess.run(["du", "-sm", stage], capture_output=True, text=True).stdout.split()[0]
print("staged %s MB in %s" % (size, stage)); sys.stdout.flush()
if os.path.exists(out): os.remove(out)
def tool(*a):
    r = subprocess.run([SP, "run", "--max-heap", "12884901888", "--allow-read=" + stage, "--allow-read=" + os.path.dirname(out), "--allow-read=" + os.environ.get("SP_GCCDIR", "/tmp/gccb/out"), "--allow-write=" + os.path.dirname(out), "tools/sprintfs.sp", out] + list(a), capture_output=True, text=True)
    if r.returncode: print(r.stdout[-500:], r.stderr[-500:]); sys.exit(1)
    return r.stdout
tool("mkfs", mb)
for d in sorted(os.listdir(stage)):
    p = os.path.join(stage, d)
    if os.path.isdir(p): tool("putdir", p, "/" + d)
if os.environ.get("SP_GCC"):     # SP_GCC=1: GCC 14 (the C-OS app store's pack, SP_GCCPACK = its folder, default $COS_APPS/apps/gcc) with its driver, cc1, cc1plus and collect2 replaced by the static-PIE ones of tools/linux/build_gcc_pie.sh (SP_GCCDIR/out)
    pack = os.environ.get("SP_GCCPACK", os.path.join(os.environ.get("COS_APPS", "/home/user/C-OS-APPS"), "apps", "gcc")); pie = os.environ.get("SP_GCCDIR", "/tmp/gccb/out")
    r = subprocess.run([SP, "run", "--max-heap", "8589934592", "--allow-read=" + os.path.dirname(out), "--allow-write=" + os.path.dirname(out), "--allow-read=" + os.path.dirname(pack), "tools/packinstall.sp", out, pack, "/"], capture_output=True, text=True)
    print(r.stdout.strip().splitlines()[-1] if r.stdout.strip() else r.stderr[-300:])
    if r.returncode: sys.exit(1)
    L = "/usr/libexec/gcc/x86_64-linux-gnu/14/"
    for name, dest in (("gcc", "/usr/bin/x86_64-linux-gnu-gcc-14"), ("g++", "/usr/bin/x86_64-linux-gnu-g++-14"), ("cpp", "/usr/bin/x86_64-linux-gnu-cpp-14"), ("cc1", L + "cc1"), ("cc1plus", L + "cc1plus"), ("collect2", L + "collect2")):
        try: tool("rm", dest)
        except SystemExit: pass
        tool("put", os.path.join(pie, name), dest)
    tool("ln-s", "../../x86_64-linux-gnu/c++/14", "/usr/include/c++/14/x86_64-linux-gnu")      # (the pack's C++ headers keep bits/c++config.h under /usr/include/x86_64-linux-gnu; this GCC looks for it below /usr/include/c++/14/<target>)
print(tool("info"))
