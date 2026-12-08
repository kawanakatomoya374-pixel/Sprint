# QPACK (RFC 9204): a static-only field section, then encoder-stream data followed by a section that may refer to the dynamic table
# input: byte 0 selects the mode; the rest is the data (mode 1: first half = encoder stream, second half = section)
import fuzz
import typed
import sslcore
import sslqpack

func clean(e):
    let t = to_string(e)
    return t.starts_with("<E") and t.find("Error", 0) < 0

func target(arr):
    if len(arr) == 0:
        return nil
    let mode = arr[0] & 1
    let b = typed.u8(arr.slice(1))
    try:
        if mode == 0:
            sslqpack.decode(b)
        else:
            let h = len(b) >> 1
            let d = sslqpack.Decoder(4096, 16)
            d.encoder_data(b.slice(0, h))
            d.decode_section(b.slice(h, len(b)), 0, 65536)
    catch e:
        if clean(e):
            return nil
        return "qpack: " .. to_string(e)
    return nil

fuzz.register(target)
