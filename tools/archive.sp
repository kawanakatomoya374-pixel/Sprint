# archive.sp: gzip, tar, zip and xz on the host (the same `archive` module the OS uses).
#
#   sprint run --allow-read=. --allow-write=. tools/archive.sp COMMAND ARGS
#     gzip FILE [OUT]            FILE.gz            gunzip FILE.gz [OUT]       unxz FILE.xz [OUT]
#     tar c OUT PATH...          a .tar, or .tar.gz / .tgz when OUT ends so         tar t FILE      list a .tar / .tar.gz / .tar.xz / .zip
#     tar x FILE [DIR]           extract (default DIR is .)                         zip OUT PATH...  unzip FILE [DIR]
import fs
import sys
import archive

func usage():
    print("usage: archive.sp gzip|gunzip|unxz FILE [OUT]  |  tar c OUT PATH...  |  tar t FILE  |  tar x FILE [DIR]  |  zip OUT PATH...  |  unzip FILE [DIR]")
    sys.exit(2)

# a file or a directory tree as archive entries
func collect(path, out):
    if fs.is_dir(path):
        out.append({name: path, kind: "dir"})
        let names = fs.list_dir(path)
        names.sort()
        for n in names:
            collect(path .. "/" .. n, out)
    else:
        out.append({name: path, kind: "file", data: fs.read_bytes(path)})

func clean(name):
    let n = name
    while n.starts_with("./"):
        n = n.slice(2, len(n))
    return n

func mkdirs(path):
    let parts = path.split("/")
    let cur = ""
    for p in parts:
        if p == "":
            cur = cur if cur != "" else "/"
            continue
        cur = p if cur == "" else (cur .. p if cur == "/" else cur .. "/" .. p)
        if not fs.exists(cur):
            fs.make_dir(cur)

func last_part(path):
    let parts = path.split("/")
    return parts[len(parts) - 1]

func parent(path):
    let parts = path.split("/")
    parts.pop()
    return parts.join("/")

func extract(entries, dest):
    for e in entries:
        let name = clean(e.name)
        if name == "" or name.starts_with("/") or ".." in name.split("/"):
            print("skipped unsafe name: " .. e.name)
            continue
        let target = dest .. "/" .. name
        if e.kind == "dir":
            mkdirs(target)
        elif e.kind == "file":
            mkdirs(parent(target))
            fs.write_bytes(target, e.data)
        else:
            print("skipped " .. e.kind .. ": " .. e.name)

let a = sys.args
if len(a) < 2:
    usage()
let cmd = a[0]
try:
    if cmd == "gzip":
        let out = a[2] if len(a) > 2 else a[1] .. ".gz"
        fs.write_bytes(out, archive.gzip(fs.read_bytes(a[1]), 6, last_part(a[1])))
    elif cmd == "gunzip":
        let out = a[2] if len(a) > 2 else (a[1].slice(0, len(a[1]) - 3) if a[1].ends_with(".gz") else a[1] .. ".out")
        fs.write_bytes(out, archive.gunzip(fs.read_bytes(a[1])))
    elif cmd == "unxz":
        let out = a[2] if len(a) > 2 else (a[1].slice(0, len(a[1]) - 3) if a[1].ends_with(".xz") else a[1] .. ".out")
        fs.write_bytes(out, archive.unxz(fs.read_bytes(a[1])))
    elif cmd == "tar" and len(a) >= 3 and a[1] == "c":
        let es = []
        for p in a.slice(3, len(a)):
            collect(clean(p), es)
        let t = archive.tar_build(es)
        let out = a[2]
        fs.write_bytes(out, archive.gzip(t, 6) if (out.ends_with(".gz") or out.ends_with(".tgz")) else t)
    elif cmd == "tar" and len(a) >= 3 and a[1] == "t":
        for e in archive.unpack(fs.read_bytes(a[2])):
            print(e.kind, len(e.data), e.name)
    elif cmd == "tar" and len(a) >= 3 and a[1] == "x":
        extract(archive.unpack(fs.read_bytes(a[2])), a[3] if len(a) > 3 else ".")
    elif cmd == "zip" and len(a) >= 3:
        let es = []
        for p in a.slice(2, len(a)):
            collect(clean(p), es)
        fs.write_bytes(a[1], archive.zip_build(es, 6))
    elif cmd == "unzip" and len(a) >= 2:
        extract(archive.unpack(fs.read_bytes(a[1])), a[2] if len(a) > 2 else ".")
    else:
        usage()
catch e:
    print("archive: " .. e.message)
    sys.exit(1)
