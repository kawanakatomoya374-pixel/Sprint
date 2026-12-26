# ---- the base of all objects, and bytes ---------------------------------------
class Base:
    let gone = false
    func kinds(self):
        return ["Object"]
    func type(self):
        return self.kinds()[0]
    func typeOf(self, n):
        return n in self.kinds()
    func release(self):
        let first = not self.gone
        self.gone = true
        return first

# the text that bytes hold: for a Lua program a string of just these bytes, else UTF-8, or ISO 8859-1 when it is not that
func text_of(b):
    if lua_mode:
        return _ldata.text(b)
    try:
        return str.from_bytes(b)
    catch e:
        let out = []
        for v in b:
            out.append(str.from_codepoint(v))
        return out.join("")
# how Lua names what was given
func got(v):
    if is_instance(v, Base):
        return v.type()
    let t = type(v)
    return "no value" if v == nil else "boolean" if t == "bool" else "number" if t == "int" or t == "float" else "table" if t == "array" else "userdata" if t == "native" or t == "instance" else t
func bad_enum(what, given, names):
    fail(f"Invalid {what} '{given}', expected one of: " .. ["'" .. n .. "'" for n in names].join(", "))
func one_of(what, given, names):
    if given not in names:
        bad_enum(what, given, names)
    return given

# everything that holds bytes. bytes_() gives them as a typed.u8 (or a string), not to be changed
class Data extends Base:
    let bytes = nil
    func init(self, bytes):
        self.bytes = bytes
    func bytes_(self):
        return self.bytes
    override func kinds(self):
        return ["Data", "Object"]
    func getString(self):
        return _ldata.text(self.bytes_()) if lua_mode else text_of(self.bytes_())
    func getSize(self):
        return len(self.bytes_())
    func getPointer(self):
        return self
    func getFFIPointer(self):
        return nil
    func clone(self):
        return Data(self.bytes_())
export class ByteData extends Data:
    override func kinds(self):
        return ["ByteData", "Data", "Object"]
    override func clone(self):
        return ByteData(_ldata.bytes(self.bytes))
class DataView extends Data:
    let of = nil
    let at = 0
    let n = 0
    override func init(self, of, at, n):
        self.of = of
        self.at = at
        self.n = n
    override func bytes_(self):
        return self.of.bytes_().slice(self.at, self.at + self.n)
    override func getSize(self):
        return self.n
    override func kinds(self):
        return ["DataView", "Data", "Object"]
    override func clone(self):
        return DataView(self.of, self.at, self.n)
class CompressedData extends Data:
    let format = "lz4"
    let raw = 0
    override func init(self, bytes, format, raw):
        self.bytes = bytes
        self.format = format
        self.raw = raw
    func getFormat(self):
        return self.format
    override func kinds(self):
        return ["CompressedData", "Data", "Object"]
    override func clone(self):
        return CompressedData(_ldata.bytes(self.bytes), self.format, self.raw)
export class FileData extends Data:
    let name = ""
    override func init(self, bytes, name):
        self.bytes = _ldata.bytes(bytes) if type(bytes) == "string" else bytes
        self.name = name
    override func kinds(self):
        return ["FileData", "Data", "Object"]
    override func clone(self):
        return FileData(_ldata.bytes(self.bytes), self.name)
    func getFilename(self):
        return self.name
    func getExtension(self):
        return extension(self.name)
func extension(name):
    let at = -1
    for i in range(len(name)):
        if name[i] == 46:
            at = i
        elif name[i] == 47:
            at = -1
    return name[at + 1:] if at >= 0 else ""

# the bytes of a string or a Data
func octets(v, n = nil):
    let b = v.bytes_() if is_instance(v, Data) else v
    if type(b) == "int" or type(b) == "float":
        b = to_string(b)
    if type(b) != "string" and not is_instance(v, Data) and type(b) in ["nil", "table", "bool", "function", "array"]:
        fail(f"bad argument (string or Data expected, got {got(b)})")
    if n != nil and to_int(n) < len(b):
        b = _ldata.bytes(b).slice(0, max2(0, to_int(n)))
    return b
func contained(how, bytes, make = nil):
    if how == "string":
        return text_of(bytes) if lua_mode else _ldata.text(bytes)
    if how != "data":
        bad_enum("container type", how, ["data", "string"])
    return Data(bytes) if make == nil else make(bytes)

# ---- love.data ----------------------------------------------------------------
let codings = ["base64", "hex"]
let packers = ["lz4", "zlib", "gzip", "deflate"]
func d_newByteData(a, at = nil, n = nil):
    if type(a) == "int" or type(a) == "float":
        if a <= 0:
            fail("Data size must be a positive number.")
        return ByteData(typed.u8(to_int(a)))
    let b = _ldata.bytes(octets(a))
    if len(b) == 0:
        fail("ByteData size must be greater than 0.")
    if type(a) == "string":
        return ByteData(b)
    at = to_int(at ?? 0)
    n = to_int(n ?? len(b) - at)
    if at < 0:
        fail("Offset argument must not be negative.")
    if n <= 0:
        fail("Size argument must be greater than zero.")
    if at + n > len(b):
        fail("Offset and size arguments must fit within the given Data's size.")
    return ByteData(b.slice(at, at + n))
func d_newDataView(d, at, n):
    at = to_int(at)
    n = to_int(n)
    if at < 0 or n < 0:
        fail("DataView offset and size must not be negative.")
    if at + n > d.getSize():
        fail("Offset and size of Data View must fit within the original Data's size.")
    return DataView(d, at, n)
func d_encode(how, format, v, line = nil):
    one_of("encode format", format, codings)
    return contained(how, _ldata.encode(format == "hex", octets(v), to_int(line ?? 0)))
func d_decode(how, format, v):
    one_of("decode format", format, codings)
    return contained(how, _ldata.decode(format == "hex", octets(v)))
func packed(format, v, level):
    let b = _ldata.bytes(octets(v))
    let l = to_int(level ?? -1)
    if format == "lz4":
        return _ldata.lz4(b, l)
    l = 6 if l < 0 else min2(l, 9)
    return archive.zlib_pack(b, l) if format == "zlib" else archive.gzip(b, l) if format == "gzip" else compress.deflate(b, l)
func unpacked(format, b):
    if format == "lz4":
        return _ldata.unlz4(b)
    b = _ldata.bytes(b)
    try:      # like zlib's own automatic choice, zlib and gzip each take the other
        if format == "deflate":
            return compress.inflate(b)[0]
        return archive.gunzip(b) if len(b) > 1 and b[0] == 31 and b[1] == 139 else archive.zlib_unpack(b)
    catch e:
        fail("Could not decompress " .. format .. "-compressed data: " .. e.message)
func d_compress(how, format, v, level = nil):
    one_of("compressed data format", format, packers)
    let n = len(octets(v))
    return contained(how, packed(format, v, level), b => CompressedData(b, format, n))
func d_decompress(how, a, b = nil):
    if is_instance(a, CompressedData):
        return contained(how, unpacked(a.format, a.bytes))
    one_of("compressed data format", a, packers)
    return contained(how, unpacked(a, octets(b)))
func d_hash(f, v):
    let r = _ldata.hash(f, octets(v))
    if r == nil:
        bad_enum("hash function", f, ["md5", "sha1", "sha224", "sha256", "sha384", "sha512"])
    return contained("string", r)
func d_pack(how, f, ...v):
    return contained(how, _ldata.pack(f, [x.bytes_() if is_instance(x, Data) else x for x in v]))
export const data = {newByteData: d_newByteData, newDataView: d_newDataView, encode: d_encode, decode: d_decode, compress: d_compress, decompress: d_decompress, hash: d_hash,
    pack: d_pack, unpack: (f, v, at = nil) => _ldata.unpack(f, octets(v), at ?? 1), getPackedSize: f => _ldata.packsize(f)}

# ---- the file system ------------------------------------------------------------
# Files are looked for in several places, one after the other: the save directory, the game itself, and what love.filesystem.mount added. A place
# is a directory, or a table of files in memory (an archive, or saved files when the program was given no directory for them).
class Packed:      # a file in a zip archive, unpacked when it is read
    let z = nil
    let e = nil
    func init(self, z, e):
        self.z = z
        self.e = e
class Grown:       # a file in memory that is written piece by piece
    let parts = []
    let size = 0
    func init(self, b):
        self.parts = [b]
        self.size = len(b)
    func add(self, b):
        self.parts.append(b)
        self.size += len(b)
    func join(self):
        if len(self.parts) > 1:
            self.parts = [_ldata.concat(self.parts)]
        return self.parts[0]
func mem_size(v):
    return v.e.size if is_instance(v, Packed) else v.size if is_instance(v, Grown) else len(v)
class Place:
    let point = ""
    let dir = nil
    let mem = {}
    let dirs = {}
    let name = ""
    let time = nil
    func init(self, name, dir = nil, point = ""):
        self.name = name
        self.dir = dir
        self.point = point
        self.mem = {}
        self.dirs = {}
        self.time = nil
    func put_mem(self, name, v):
        self.mem[name] = v
        self.put_dir(parent_of(name))
    func put_dir(self, name):
        while name != "":
            self.dirs[name] = true
            name = parent_of(name)
    # where p is in this place; nil: outside
    func inside(self, p):
        if self.point == "":
            return p
        if p == self.point:
            return ""
        return p[len(self.point) + 1:] if p.starts_with(self.point .. "/") else nil
    # [type, size, time] or nil
    func stat(self, p):
        let r = self.inside(p)
        if r == nil:
            return ["directory", nil, nil] if p == "" or self.point.starts_with(p .. "/") else nil
        if r in self.mem:
            let v = self.mem[r]
            return ["file", mem_size(v), v.e.mtime if is_instance(v, Packed) else self.time ?? to_int(clock)]
        if p == "":
            return ["directory", nil, nil]
        if r == "" or r in self.dirs:
            return ["directory", 0, self.time]
        if self.dir != nil:
            let s = disk_stat(self.dir .. "/" .. r)
            if s != nil:
                return ["directory", 0, s[2]] if s[0] == "dir" else s
        return nil
    func list(self, p, into):
        let r = self.inside(p)
        if r == nil:
            if p == "" or self.point.starts_with(p .. "/"):
                into[(self.point if p == "" else self.point[len(p) + 1:]).split("/")[0]] = true
            return
        if self.dir != nil:
            let full = self.dir if r == "" else self.dir .. "/" .. r
            if disk_stat(full)?[0] == "dir":
                for n in fs.list_dir(full):
                    into[n] = true
        for part in [self.mem, self.dirs]:
            for k in table.keys(part):
                let rest = k if r == "" else k[len(r) + 1:] if k.starts_with(r .. "/") else ""
                if rest != "":
                    into[rest.split("/")[0]] = true
func disk_stat(path):
    try:
        return fs.stat(path)
    catch e:      # in a directory that does not exist, or not readable
        return nil
func parent_of(name):
    let i = len(name) - 1
    while i > 0 and name[i] != 47:
        i -= 1
    return name[:i] if i > 0 else ""
class Files:
    let places = []
    let own = nil          # where files are written
    let game = nil
    let source = nil
    let save = nil
    let save_base = nil
    let identity = ""
    let mem = {}           # the files of `own` when they live in memory
    let links = true
    func init(self):
        self.own = Place("save")
        self.game = Place("game")
        self.mem = self.own.mem
        self.places = [self.own, self.game]
    func set_source(self, dir):
        self.source = dir
        self.game.dir = dir
        self.game.name = dir
    # base: the directory that holds one directory for every identity; dir: the one to use
    func set_save(self, dir, base = nil):
        self.save = dir
        self.own.dir = dir
        self.own.name = dir ?? "save"
        self.save_base = base
    func clean(self, name):
        if lua_mode and "." in name and "." in name.split("/"):      # LÖVE knows no such directory
            return nil
        return clean_path(name)
    func find(self, name):
        let p = self.clean(name)
        if p != nil:
            for q in self.places:
                if q.stat(p) != nil:
                    return q
        return nil
    func stat(self, name):
        let p = self.clean(name)
        if p != nil:
            for q in self.places:
                let s = q.stat(p)
                if s != nil:
                    return s
        return nil
    func bytes(self, name):
        let q = self.find(name)
        if q == nil:
            fail(f"Could not open file {name}. Does not exist.")
        let r = q.inside(self.clean(name)) ?? ""
        if r in q.mem:
            let v = q.mem[r]
            if is_instance(v, Packed):
                v = archive.zip_data(v.z, v.e)
                q.mem[r] = v
            return v.join() if is_instance(v, Grown) else v
        if q.stat(self.clean(name))[0] == "directory":
            fail("Could not read from file.")
        return fs.read_bytes(q.dir .. "/" .. r)
    func has(self, name):
        return self.find(name) != nil
    func ready(self, dir):      # makes the directory and those above it
        if dir == "" or there(dir):
            return
        try:
            fs.make_dir(dir)
        catch e:
            self.ready(parent_of(dir))
            fs.make_dir(dir)
    func put(self, name, data, append):
        let p = self.clean(name)
        if p == nil or p == "":
            fail(f"Could not open file {name}.")
        let above = parent_of(p)
        if above != "" and self.own.stat(above) == nil:
            fail(f"Could not open file {name} (not found)")
        let b = _ldata.bytes(data)
        let had = self.stat(name) if append else nil
        if had != nil and had[0] != "file":
            fail(f"Could not open file {name}. Not a file.")
        if self.save == nil:
            let v = self.mem[p]
            if append and v != nil:
                if not is_instance(v, Grown):
                    v = Grown(v)
                    self.mem[p] = v
                v.add(b)
            else:
                self.own.put_mem(p, b)
        else:
            let full = self.save .. "/" .. p
            self.ready(self.save)
            if append:
                fs.append_file(full, _ldata.text(b))
            else:
                fs.write_bytes(full, b)
        return true
    func make_dir(self, name):
        let p = self.clean(name)
        if p == nil:
            return false
        let over = ""
        for part in p.split("/"):          # a file among the directories above it
            over = part if over == "" else over .. "/" .. part
            if self.own.stat(over)?[0] == "file":
                return false
        if self.save == nil:
            if p != "":
                self.own.put_dir(p)
            return true
        try:
            self.ready(self.save if p == "" else self.save .. "/" .. p)
            return true
        catch e:
            return false
    func remove(self, name):
        let p = self.clean(name)
        if p == nil or p == "":
            return false
        let s = self.own.stat(p)
        if s == nil:
            return false
        if s[0] == "directory":
            let inner = {}
            self.own.list(p, inner)
            if len(table.keys(inner)) > 0:
                return false
        if p in self.mem:
            delete(self.mem, p)
        elif p in self.own.dirs:
            delete(self.own.dirs, p)
        else:
            fs.remove(self.save .. "/" .. p)
        return true
    func set_identity(self, n, append = false):
        self.identity = n
        if self.save_base != nil:
            self.set_save(self.save_base .. "/" .. n, self.save_base)
        self.places = [q for q in self.places if q != self.own]
        self.places.insert(len(self.places) if append else 0, self.own)
    # what: a real path, or bytes with a name
    func mount(self, what, name, point, append):
        let at = self.clean(point ?? "") ?? ""
        for q in self.places:
            if q.name == name:
                return true
        let q = Place(name, nil, at)
        if what == nil:
            if not there(name):
                return false
            if fs.is_dir(name):
                q.dir = name
            else:
                what = fs.read_bytes(name)
        if what != nil and not fill_place(q, what):
            return false
        self.places.insert(len(self.places) if append else 0, q)
        return true
    func unmount(self, name):
        for q in self.places:
            if q.name == name and q != self.own and q != self.game:
                self.places = [o for o in self.places if o != q]
                return true
        return false
func clean_path(name):
    let out = []
    for part in name.replace("\\", "/").split("/"):
        if part == "" or part == ".":
            continue
        if part == "..":
            return nil
        out.append(part)
    return out.join("/")
func there(path):
    return disk_stat(path) != nil
# the files of an archive, kept packed when it is a zip
func fill_place(q, bytes):
    try:
        if len(bytes) > 3 and bytes[0] == 0x50 and bytes[1] == 0x4b:
            for e in archive.zip_list(bytes):
                add_entry(q, e, Packed(bytes, e))
        else:
            for e in archive.unpack(bytes):
                add_entry(q, e, e.data)
        return true
    catch e:
        return false
func add_entry(q, e, v):
    let name = clean_path(e.name)
    if name == nil or name == "":
        return
    if e.kind == "file":
        q.put_mem(name, v)
    else:
        q.put_dir(name)
export let files = Files()
export func mount_game(path):      # a .love file (or a directory) is the game
    if fs.is_file(path):
        files.game.name = path
        files.game.time = fs.stat(path)[2]
        files.source = path
        if not fill_place(files.game, fs.read_bytes(path)):
            fail(f"{path} is not an archive")
    else:
        files.set_source(path)

let file_modes = ["c", "r", "w", "a"]
export class File extends Base:
    let name = ""
    let mode = "c"
    let at = 0
    let data = nil
    let buffer = ["none", 0]
    func init(self, name):
        self.name = name
        self.buffer = ["none", 0]
    override func kinds(self):
        return ["File", "Object"]
    func open(self, mode):
        one_of("file open mode", mode, file_modes)
        if mode == "c":
            return self.close()
        if self.mode != "c":      # already open
            return false
        try:
            if mode == "r":
                self.data = files.bytes(self.name)
            elif mode == "w":
                files.put(self.name, "", false)
                self.at = 0
            else:
                files.put(self.name, "", true)
        catch e:
            return [nil, e.message]
        self.at = len(files.bytes(self.name)) if mode == "a" else 0
        self.mode = mode
        return true
    func close(self):
        if self.mode == "c":
            return false
        self.mode = "c"
        self.data = nil
        return true
    func isOpen(self):
        return self.mode != "c"
    func getMode(self):
        return self.mode
    func getFilename(self):
        return self.name
    func getExtension(self):
        return extension(self.name)
    # read([container, ]count) -> what was read, how many bytes
    func read(self, a = nil, b = nil):
        let how = "string"
        if type(a) == "string":
            how = a
            a = b
        let was = self.mode != "c"
        if not was:
            let r = self.open("r")
            if r != true:
                return r
        if self.mode != "r":
            return [nil, "File is not opened for reading."]
        let all = len(self.data)
        if self.at > all:
            self.at = all
        let to = all if a == nil else min2(all, self.at + max2(0, to_int(a)))
        let s = self.data if self.at == 0 and to == all else self.data.slice(min2(self.at, to), to)
        self.at = to
        if not was:
            self.close()
        return [text_of(s) if how == "string" else contained(how, _ldata.bytes(s), v => FileData(v, self.name)), len(s)]
    func write(self, s, n = nil):
        if self.mode not in ["w", "a"]:
            return [nil, "File is not opened for writing."]
        let b = octets(s, n)
        files.put(self.name, b, true)
        self.at += len(b)
        return true
    func flush(self):
        if self.mode not in ["w", "a"]:
            return [nil, "File is not opened for writing."]
        return true
    func lines(self):
        let opened = self.mode == "r"
        if not opened:
            self.close()
            if self.open("r") != true:
                fail("Could not open file.")
        return line_reader(self.data if self.at == 0 else self.data.slice(min2(self.at, len(self.data)), len(self.data)), self)
    func getSize(self):
        try:
            return len(files.bytes(self.name))
        catch e:
            return [nil, e.message]
    func isEOF(self):
        return self.data == nil or self.at >= len(self.data)
    func seek(self, p):
        if self.mode == "c" or p < 0 or p >= 9007199254740992.0:
            return false
        self.at = to_int(p)
        return true
    func tell(self):
        return [nil, "Invalid position."] if self.mode == "c" else self.at
    func setBuffer(self, mode, size = nil):
        one_of("file buffer mode", mode, ["none", "line", "full"])
        if (size ?? 0) < 0:
            return false
        self.buffer = [mode, 0 if self.mode == "c" and mode == "none" else to_int(size ?? 0)]
        return true
    func getBuffer(self):
        return self.buffer
# the window itself reads what was dropped on it, whatever directories the program may use; it does so for no other file
func dropped_bytes(path):
    return (win.ctl("dropped", path) if win != nil else nil) ?? fs.read_bytes(path)
class DroppedFile extends File:
    let path = ""
    override func init(self, path):
        self.path = path
        self.name = path
        self.buffer = ["none", 0]
    override func kinds(self):
        return ["DroppedFile", "File", "Object"]
    override func open(self, mode):
        one_of("file open mode", mode, file_modes)
        if self.mode != "c":
            return false
        if mode == "r":
            self.data = dropped_bytes(self.path)
        elif mode == "w":
            fs.write_bytes(self.path, typed.u8(0))
        self.at = 0
        self.mode = mode
        return true
    override func write(self, s, n = nil):
        if self.mode not in ["w", "a"]:
            return [nil, "File is not opened for writing."]
        fs.append_file(self.path, _ldata.text(octets(s, n)))
        return true
    override func getSize(self):
        return len(self.data if self.data != nil else dropped_bytes(self.path))
    override func lines(self):
        return line_reader(fs.read_bytes(self.path), self)
# the lines of some bytes, without their ends: an array, or for Lua a function that gives one after the other
func line_reader(b, file = nil):
    let s = text_of(b)
    let n = len(s)
    let at = 0
    func next_line():
        if at >= n:
            if file != nil:
                file.close()
            return nil
        let e = s.find("\n", at)
        let to = n if e < 0 else e
        let l = s[at:to - 1] if to > at and s[to - 1] == 13 else s[at:to]
        at = to + 1
        return l
    if lua_mode:
        return next_line
    let out = []
    let l = next_line()
    while l != nil:
        out.append(l)
        l = next_line()
    return out

let file_kinds = ["file", "directory", "symlink", "other"]
func f_info(name, a = nil, b = nil):
    let filter = a if type(a) == "string" else nil
    let into = b if filter != nil else a
    if filter != nil:
        one_of("file type", filter, file_kinds)
    let s = files.stat(name)
    if s == nil or filter != nil and s[0] != filter:
        return nil
    let out = into ?? {}
    out["type"] = s[0]
    if s[1] != nil:
        out["size"] = s[1]
    if s[2] != nil:
        out["modtime"] = s[2]
    return out
func f_items(dir):
    let seen = {}
    let p = files.clean(dir)
    if p != nil:
        for q in files.places:
            if q.stat(p)?[0] == "directory":
                q.list(p, seen)
    let out = table.keys(seen)
    out.sort()
    return listed(out)
func f_read(a, b = nil, n = nil):
    let how = "string"
    if type(b) == "string":
        how = a
        a = b
        b = n
    let d = nil
    try:
        d = files.bytes(a)
    catch e:
        return [nil, e.message]
    if b != nil and to_int(b) < len(d):
        d = d.slice(0, max2(0, to_int(b)))
    return [text_of(d) if how == "string" else contained(how, _ldata.bytes(d), v => FileData(v, a)), len(d)]
func f_store(name, v, n, append):
    let b = octets(v, n)
    try:
        return files.put(name, b, append)
    catch e:
        return [nil, e.message]
func f_newFile(name, mode = nil):
    let f = File(name)
    if mode != nil:
        let r = f.open(mode)
        if r != true:
            return r if type(r) == "array" else [nil, "Could not open file."]
    return f
func f_newFileData(d, name = nil):
    if name != nil:
        return FileData(_ldata.bytes(octets(d)), name)
    if is_instance(d, File):
        let r = d.read("data")
        return r[0] if r[0] != nil else r
    try:
        return FileData(_ldata.bytes(files.bytes(d)), d)
    catch e:
        return [nil, e.message]
func f_mount(a, b = nil, c = nil, d = nil):
    if is_instance(a, Data):
        if is_instance(a, FileData) and (c == nil or type(c) == "bool"):
            return files.mount(a.bytes_(), a.name, b, c ?? false)
        return files.mount(a.bytes_(), b, c, d ?? false)
    if is_instance(a, DroppedFile):
        return files.mount(nil, a.path, b, c ?? false)
    # an archive or a directory in the save directory
    let q = files.find(a)
    if q == nil or q == files.game:      # (LÖVE wants it in the save directory)
        return false
    if files.stat(a)[0] == "directory":
        if q.dir == nil:
            return false
        return files.mount(nil, q.dir .. "/" .. files.clean(a), b, c ?? false)
    return files.mount(files.bytes(a), a, b, c ?? false)
func f_unmount(a):
    if is_instance(a, Data):
        return is_instance(a, FileData) and files.unmount(a.name)
    if files.unmount(a):
        return true
    let q = files.find(a)
    return q != nil and q.dir != nil and files.unmount(q.dir .. "/" .. files.clean(a))
func f_real(name):
    let q = files.find(name)
    if q == nil:
        return [nil, "File does not exist on disk."]
    return q.name
func f_old(name, at, what):
    let s = files.stat(name)
    return s[at] ?? [nil, what] if s != nil else [nil, "File does not exist"]
func f_lines(name):
    let f = File(name)
    if not files.has(name):
        fail(f"Could not open file {name}. Does not exist.")
    f.open("r")
    return line_reader(f.data, f)
func f_links(on):
    files.links = on
let c_path = "??"
func f_c_path(p):
    c_path = p
func f_base():
    let p = files.source
    return "" if p == nil else parent_of(p) if parent_of(p) != "" else "."
export const filesystem = {
    read: f_read, write: (n, d, size = nil) => f_store(n, d, size, false), append: (n, d, size = nil) => f_store(n, d, size, true),
    getInfo: f_info, getDirectoryItems: f_items, createDirectory: n => files.make_dir(n), remove: n => files.remove(n),
    exists: n => files.has(n), isFile: n => files.stat(n)?[0] == "file", isDirectory: n => files.stat(n)?[0] == "directory", isSymlink: n => files.stat(n)?[0] == "symlink",
    getSize: n => 0 if not files.has(n) else f_old(n, 1, "Could not determine file size."), getLastModified: n => f_old(n, 2, "Could not determine file modification date."),
    lines: f_lines, newFile: f_newFile, newFileData: f_newFileData, mount: f_mount, unmount: f_unmount, getRealDirectory: f_real,
    setIdentity: (n, append = nil) => files.set_identity(n, append ?? false), getIdentity: () => files.identity,
    getSource: () => files.source ?? "", setSource: s => nil, getSourceBaseDirectory: f_base, getSaveDirectory: () => files.save ?? "", getWorkingDirectory: () => ".",
    getUserDirectory: () => "", getAppdataDirectory: () => files.save_base ?? "", getExecutablePath: () => "sprint", init: (...a) => nil,
    isFused: () => false, setFused: on => nil, setSymlinksEnabled: f_links, areSymlinksEnabled: () => files.links,
    getRequirePath: () => "?.lua;?/init.lua", setRequirePath: p => nil, getCRequirePath: () => c_path, setCRequirePath: f_c_path}
