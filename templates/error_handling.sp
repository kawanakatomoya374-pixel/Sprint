# Error handling template: throw typed errors, catch by kind, always clean up with defer.
func parse_port(s):
    let n = to_int(s)
    if n < 1 or n > 65535:
        throw error("RangeError", "port out of range: " .. s)
    return n

func connect(s):
    defer print("closed", s)
    print("opening", s)
    return parse_port(s)

for s in ["8080", "70000"]:
    try:
        print("port", connect(s))
    catch e:
        print("failed:", e.kind, e.message)
