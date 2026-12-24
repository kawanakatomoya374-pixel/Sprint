/* The interpreter of shader code, included twice by lib_gl.c (for the machine's basic instructions, and for AVX2 where it has them):
 * RUN is the name, RUN_ATTR what it is compiled for. Every instruction does LANES values. */
#define LP LOOP_HINT for (int i = 0; i < LANES; i++)
#define F1(e) { const float a = A[i].f; D[i].f = (e); }
#define F2(e) { const float a = A[i].f, b = B[i].f; D[i].f = (e); }
#define M2(e) { const float a = A[i].f, b = B[i].f; D[i].i = -(int32_t)(e); }
#define I2(e) { const int32_t a = A[i].i, b = B[i].i; D[i].i = (int32_t)(e); }
#define U2(e) { const uint32_t a = A[i].u, b = B[i].u; D[i].u = (e); }
/* one: only the instruction at o; else until O_END */
RUN_ATTR static void RUN(const Ins *restrict code, Cell (*r)[LANES], struct Bind *bind, const int one) {
    const Ins *o = code;
    for (;; o++) {
        Cell *D = r[o->d];
        const Cell *A = r[o->a], *B = r[o->b], *C = r[o->c];
        switch ((Opc)o->op) {
            case O_MOV: if (D != A) memcpy(D, A, sizeof *r); break;
            case O_MOVM: LP { const int32_t m = B[i].i; D[i].i = (A[i].i & m) | (D[i].i & ~m); } break;
            case O_FADD: LP F2(a + b) break;
            case O_FSUB: LP F2(a - b) break;
            case O_FMUL: LP F2(a * b) break;
            case O_FDIV: LP F2(a / b) break;
            case O_FMAD: LP { const float p = A[i].f * B[i].f; D[i].f = p + C[i].f; } break;
            case O_FNEG: LP D[i].u = A[i].u ^ 0x80000000u; break;
            case O_FMIN: LP F2(b < a ? b : a) break;
            case O_FMAX: LP F2(a < b ? b : a) break;
            case O_FABS: LP D[i].u = A[i].u & 0x7fffffffu; break;
            case O_FSQRT: LP F1(sqrtf(a)) break;
            case O_FRSQ: LP F1(1.0f / sqrtf(a)) break;
            case O_FFLOOR: LP F1(f_floor(a)) break;
            case O_FCEIL: LP F1(-f_floor(-a)) break;
            case O_FTRUNC: LP F1(a < 0.0f ? -f_floor(-a) : f_floor(a)) break;
            case O_FROUND: LP F1((float)f_near(a)) break;
            case O_FFRACT: LP F1(a - f_floor(a)) break;
            case O_FSIN: LP F1(f_sin((double)a * 0.31830988618379067154)) break;
            case O_FCOS: LP F1(f_sin((double)a * 0.31830988618379067154 + 0.5)) break;
            case O_FTAN: for (int i = 0; i < LANES; i++) F1(tanf(a)) break;
            case O_FASIN: for (int i = 0; i < LANES; i++) F1(asinf(a)) break;
            case O_FACOS: for (int i = 0; i < LANES; i++) F1(acosf(a)) break;
            case O_FATAN: for (int i = 0; i < LANES; i++) F1(atanf(a)) break;
            case O_FATAN2: for (int i = 0; i < LANES; i++) F2(atan2f(a, b)) break;
            case O_FPOW: LP F2(f_exp2((double)b * f_log2(a))) break;
            case O_FEXP: LP F1(f_exp2((double)a * 1.44269504088896340736)) break;
            case O_FEXP2: LP F1(f_exp2((double)a)) break;
            case O_FLOG: LP { const float a = A[i].f; const float v = (float)(f_log2(a) * 0.69314718055994530942); D[i].f = v < -1e20f ? -INFINITY : v; } break;
            case O_FLOG2: LP { const float a = A[i].f; const float v = (float)f_log2(a); D[i].f = v < -1e20f ? -INFINITY : v; } break;
            case O_FSINH: for (int i = 0; i < LANES; i++) F1(sinhf(a)) break;
            case O_FCOSH: for (int i = 0; i < LANES; i++) F1(coshf(a)) break;
            case O_FTANH: for (int i = 0; i < LANES; i++) F1(tanhf(a)) break;
            case O_FASINH: for (int i = 0; i < LANES; i++) F1(asinhf(a)) break;
            case O_FACOSH: for (int i = 0; i < LANES; i++) F1(acoshf(a)) break;
            case O_FATANH: for (int i = 0; i < LANES; i++) F1(atanhf(a)) break;
            case O_FMOD: LP F2(a - b * f_floor(a / b)) break;
            case O_FSIGN: LP F1((float)(a > 0.0f) - (float)(a < 0.0f)) break;
            case O_FLT: LP M2(a < b) break;
            case O_FLE: LP M2(a <= b) break;
            case O_FEQ: LP M2(a == b) break;
            case O_FNE: LP M2(a != b) break;
            case O_FISNAN: LP D[i].i = -(int32_t)((A[i].u & 0x7fffffffu) > 0x7f800000u); break;
            case O_FISINF: LP D[i].i = -(int32_t)((A[i].u & 0x7fffffffu) == 0x7f800000u); break;
            case O_IADD: LP U2(a + b) break;
            case O_ISUB: LP U2(a - b) break;
            case O_IMUL: LP U2(a * b) break;
            case O_IDIV: for (int i = 0; i < LANES; i++) I2(b == 0 ? 0 : b == -1 ? (int32_t)(0u - (uint32_t)a) : a / b) break;
            case O_IMOD: for (int i = 0; i < LANES; i++) I2(b == 0 || b == -1 ? 0 : a % b) break;
            case O_UDIV: for (int i = 0; i < LANES; i++) U2(b == 0 ? 0xffffffffu : a / b) break;
            case O_UMOD: for (int i = 0; i < LANES; i++) U2(b == 0 ? 0 : a % b) break;
            case O_INEG: LP D[i].u = 0u - A[i].u; break;
            case O_IAND: LP U2(a & b) break;
            case O_IOR: LP U2(a | b) break;
            case O_IXOR: LP U2(a ^ b) break;
            case O_INOT: LP D[i].u = ~A[i].u; break;
            case O_ISHL: LP U2(a << (b & 31)) break;
            case O_ISHR: LP I2(a >> (b & 31)) break;
            case O_USHR: LP U2(a >> (b & 31)) break;
            case O_IMIN: LP I2(a < b ? a : b) break;
            case O_IMAX: LP I2(a > b ? a : b) break;
            case O_UMIN: LP U2(a < b ? a : b) break;
            case O_UMAX: LP U2(a > b ? a : b) break;
            case O_IABS: LP { const uint32_t a = A[i].u, s = 0u - (a >> 31); D[i].u = (a ^ s) - s; } break;
            case O_ISIGN: LP { const int32_t a = A[i].i; D[i].i = (a > 0) - (a < 0); } break;
            case O_ILT: LP I2(-(int32_t)(a < b)) break;
            case O_ILE: LP I2(-(int32_t)(a <= b)) break;
            case O_IEQ: LP I2(-(int32_t)(a == b)) break;
            case O_INE: LP I2(-(int32_t)(a != b)) break;
            case O_ULT: LP U2(0u - (uint32_t)(a < b)) break;
            case O_ULE: LP U2(0u - (uint32_t)(a <= b)) break;
            case O_ANDN: LP U2(a & ~b) break;
            case O_SEL: LP { const int32_t m = A[i].i; D[i].i = (B[i].i & m) | (C[i].i & ~m); } break;
            case O_F2I: LP { const float a = A[i].f; const float b = a > -2147483648.0f ? a : -2147483648.0f; D[i].i = (int32_t)(b < 2147483520.0f ? b : 2147483520.0f); } break;
            case O_F2U: for (int i = 0; i < LANES; i++) { const float a = A[i].f; D[i].u = a > -2147483648.0f && a < 4294967296.0f ? (uint32_t)(int64_t)a : 0u; } break;
            case O_I2F: LP D[i].f = (float)A[i].i; break;
            case O_U2F: for (int i = 0; i < LANES; i++) D[i].f = (float)A[i].u; break;
            case O_M2F: LP D[i].f = A[i].i ? 1.0f : 0.0f; break;
            case O_M2I: LP D[i].i = A[i].i & 1; break;
            case O_DDX: { Cell t[LANES]; for (int i = 0; i < LANES; i++) t[i].f = A[i | 1].f - A[i & ~1].f; memcpy(D, t, sizeof t); break; }
            case O_DDY: { Cell t[LANES]; const float s = bind ? bind->ysign : 1.0f; for (int i = 0; i < LANES; i++) t[i].f = (A[i | 8].f - A[i & ~8].f) * s; memcpy(D, t, sizeof t); break; }
            case O_GATHER: {
                Cell t[LANES];
                for (int i = 0; i < LANES; i++) { const int32_t k = B[i].i; t[i] = r[o->a + (k < 0 ? 0 : k > o->imm ? o->imm : k)][i]; }
                memcpy(D, t, sizeof t);
                break;
            }
            case O_SCATTER:
                for (int i = 0; i < LANES; i++) if (C[i].i) { const int32_t k = B[i].i; r[o->d + (k < 0 ? 0 : k > o->imm ? o->imm : k)][i] = A[i]; }
                break;
            case O_TEX: tex_op(o, r, bind); break;
            case O_TEXSIZE: texsize_op(o, r, bind); break;
            case O_JMP: o = code + o->imm - 1; if (--bind->fuel < 0) return; break;
            case O_JNONE: { int32_t any = 0; LP any |= A[i].i; if (!any) o = code + o->imm - 1; break; }
            case O_PURE_END: case O_END: return;
        }
        if (one) return;
    }
}
#undef LP
#undef F1
#undef F2
#undef M2
#undef I2
#undef U2
#undef RUN
#undef RUN_ATTR
