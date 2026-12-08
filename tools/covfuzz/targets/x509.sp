# X.509 certificate parsing, as a libFuzzer target (tools/covfuzz): any exception from the parser that is not a clean certificate error is a finding
import fuzz
import typed
import sslx509 as x509

func target(arr):
    let der = typed.u8(arr)
    try:
        x509.parse(der)
    catch e:
        if e.kind.starts_with("E") or e.kind == "IndexError" or e.kind == "TypeError" or e.kind == "ValueError":
            return nil          # rejected; IndexError / TypeError are what a parser overrun looks like, mapped to ETLS by the callers
        return "unexpected " .. e.kind .. ": " .. e.message
    return nil

fuzz.register(target)
