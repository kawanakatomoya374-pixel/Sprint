export class FileData:
    let bytes = nil
    let name = ""
    func init(self, bytes, name):
        self.bytes = bytes
        self.name = name
    func getString(self):
        return text_of(self.bytes)
    func getSize(self):
        return len(self.bytes)
    func getFilename(self):
        return self.name
    func getExtension(self):
        let p = self.name.split(".")
        return p[^1] if len(p) > 1 else ""
    func clone(self):
        return FileData(self.bytes.copy(), self.name)
    func type(self):
        return "FileData"
    func typeOf(self, n):
        return n in ["FileData", "Data", "Object"]
    func release(self):
        return true

