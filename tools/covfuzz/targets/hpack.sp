# HPACK (RFC 7541) header block decoding
import fuzz
import typed
import sslhpack

func target(arr):
    try:
        sslhpack.Decoder(4096, 65536).decode(typed.u8(arr))
    catch e:
        let t = to_string(e)
        if t.starts_with("<E") and t.find("Error", 0) < 0:
            return nil
        return "hpack: " .. t
    return nil

fuzz.register(target)
