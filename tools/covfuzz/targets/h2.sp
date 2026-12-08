# HTTP/2 server: the bytes a client sends (preface, frames, HPACK blocks) after the TLS layer
import fuzz
import typed
import sslcore
import sslh2

class FakeTls:
    let q = nil
    func init(self, data):
        self.q = [data]
    func read(self, max, ms):
        if len(self.q) == 0:
            return []
        return self.q.remove_at(0)
    func write(self, b):
        return nil
    func close(self):
        return nil

func target(arr):
    let sv = sslh2.Server(FakeTls(typed.u8(arr)), (req) => {status: 200, headers: [], body: "ok"})
    sv.timeout = 10
    try:
        sv.serve(10)
    catch e:
        let t = to_string(e)
        if (t.starts_with("<E") and t.find("Error", 0) < 0) or t.find("closed", 0) >= 0 or t.find("timeout", 0) >= 0:
            return nil
        return "h2: " .. t
    return nil

fuzz.register(target)
