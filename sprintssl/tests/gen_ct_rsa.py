# writes ct_rsa_key.h (a throw-away RSA-2048 key as C byte arrays) for ct_more.c: python3 gen_ct_rsa.py OUT.h
import sys
from cryptography.hazmat.primitives.asymmetric import rsa
k = rsa.generate_private_key(65537, 2048)
n = k.private_numbers()
def arr(name, v, size):
    b = v.to_bytes(size, "big")
    return "static const unsigned char %s[%d] = {%s};\n" % (name, size, ",".join(str(x) for x in b))
open(sys.argv[1], "w").write("".join([arr("RSA_N", n.public_numbers.n, 256), arr("RSA_E", n.public_numbers.e, 3), arr("RSA_P", n.p, 128), arr("RSA_Q", n.q, 128), arr("RSA_DP", n.dmp1, 128), arr("RSA_DQ", n.dmq1, 128), arr("RSA_QI", n.iqmp, 128)]))
