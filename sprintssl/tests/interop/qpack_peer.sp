# QPACK encoder driven by interop_quic.py (against pylsqpack's decoder). stdin: "G <i>" -> prints "E <encoder stream hex>" and "S <stream> <section hex>"; "D <hex>" feeds decoder-stream bytes back.
import io
import sslcore
import sslqpack

let enc = sslqpack.Encoder()
enc.configure(4096, 16)
while true:
    let l = io.read_line()
    if l == nil:
        break
    let f = l.trim().split(" ")
    if f[0] == "G":
        let i = to_int(f[1])
        let hs = [[":method", "GET"], [":scheme", "https"], [":authority", "example.com"], [":path", "/item/" .. to_string(i % 3)], ["user-agent", "sprint-peer/1.0"], ["x-token", "tok" .. to_string(i % 2)], ["cookie", "s=" .. to_string(i)]]
        let blk = enc.encode(hs, 4 * i)
        print("E " .. sslcore.hex(enc.take_out()))
        print("S " .. to_string(4 * i) .. " " .. sslcore.hex(blk))
    elif f[0] == "D":
        enc.decoder_data(sslcore.unhex(f[1]))
    print("K " .. to_string(enc.known))
    io.flush()
