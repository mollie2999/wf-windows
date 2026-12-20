/*
 * Pure C port of scripts/patch_swf_medium.py (4 core patches + 11 AVM2
 * widescreen UI/background fixes in DoABC tag 323 / "boot_ffc6").
 *
 * Asset-free: contains only patch logic, multiname IDs, and tiny signature
 * checks — zero embedded game SWF data. Works identically on Windows without
 * Python, under Wine on Linux, and natively on Linux/macOS.
 */

#include "swf_patch.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "miniz.h"

/* ------------------------------------------------------------------------- */
/* Error & byte buffer helpers                                               */
/* ------------------------------------------------------------------------- */

static void set_err(char *buf, size_t cap, const char *fmt, ...) {
    if (!buf || cap == 0) return;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, cap, fmt, ap);
    va_end(ap);
}

typedef struct {
    uint8_t *data;
    size_t len;
    size_t cap;
    int oom;
} buf_t;

static void buf_free(buf_t *b) {
    free(b->data);
    b->data = NULL;
    b->len = 0;
    b->cap = 0;
    b->oom = 0;
}

static int buf_reserve(buf_t *b, size_t add) {
    if (b->oom) return 0;
    if (b->len + add < b->len) { b->oom = 1; return 0; }
    size_t need = b->len + add;
    if (need <= b->cap) return 1;
    size_t nc = b->cap ? b->cap : 64;
    while (nc < need) {
        if (nc > ((size_t)-1) / 2) { nc = need; break; }
        nc *= 2;
    }
    uint8_t *p = (uint8_t *)realloc(b->data, nc);
    if (!p) { b->oom = 1; return 0; }
    b->data = p;
    b->cap = nc;
    return 1;
}

static int buf_push(buf_t *b, uint8_t v) {
    if (!buf_reserve(b, 1)) return 0;
    b->data[b->len++] = v;
    return 1;
}

static int buf_append(buf_t *b, const void *src, size_t n) {
    if (n == 0) return 1;
    if (!buf_reserve(b, n)) return 0;
    memcpy(b->data + b->len, src, n);
    b->len += n;
    return 1;
}

static int buf_append_u30(buf_t *b, uint32_t val) {
    do {
        uint8_t byte = (uint8_t)(val & 0x7FU);
        val >>= 7;
        if (val) byte |= 0x80U;
        if (!buf_push(b, byte)) return 0;
    } while (val);
    return 1;
}

static int buf_append_s32(buf_t *b, int32_t val) {
    return buf_append_u30(b, (uint32_t)val);
}

static void write_s24_le(uint8_t *dst, int32_t val) {
    uint32_t v = (uint32_t)val & 0xFFFFFFU;
    dst[0] = (uint8_t)(v & 0xFFU);
    dst[1] = (uint8_t)((v >> 8) & 0xFFU);
    dst[2] = (uint8_t)((v >> 16) & 0xFFU);
}

static uint16_t read_u16_le(const uint8_t *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static uint32_t read_u32_le(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void write_u16_le(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)(v & 0xFFU);
    p[1] = (uint8_t)((v >> 8) & 0xFFU);
}

static void write_u32_le(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xFFU);
    p[1] = (uint8_t)((v >> 8) & 0xFFU);
    p[2] = (uint8_t)((v >> 16) & 0xFFU);
    p[3] = (uint8_t)((v >> 24) & 0xFFU);
}

/* ------------------------------------------------------------------------- */
/* Bounds-checked ABC reader                                                 */
/* ------------------------------------------------------------------------- */

typedef struct {
    const uint8_t *buf;
    size_t len;
    size_t p;
    int err;
} rdr_t;

static uint8_t r_u8(rdr_t *r) {
    if (r->err || r->p >= r->len) { r->err = 1; return 0; }
    return r->buf[r->p++];
}

static uint16_t r_u16(rdr_t *r) {
    if (r->err || r->len - r->p < 2) { r->err = 1; return 0; }
    uint16_t v = read_u16_le(r->buf + r->p);
    r->p += 2;
    return v;
}

static int32_t r_s24(rdr_t *r) {
    if (r->err || r->len - r->p < 3) { r->err = 1; return 0; }
    int32_t v = (int32_t)r->buf[r->p] |
                ((int32_t)r->buf[r->p + 1] << 8) |
                ((int32_t)r->buf[r->p + 2] << 16);
    r->p += 3;
    if (v & 0x800000) v -= (1 << 24);
    return v;
}

static uint32_t r_u30(rdr_t *r) {
    uint32_t res = 0;
    unsigned shift = 0;
    for (int i = 0; i < 5; i++) {
        uint8_t b = r_u8(r);
        if (r->err) return 0;
        res |= (uint32_t)(b & 0x7FU) << shift;
        if (!(b & 0x80U)) return res;
        shift += 7;
    }
    return res;
}

static int32_t r_s32(rdr_t *r) {
    return (int32_t)r_u30(r);
}

static double r_f64(rdr_t *r) {
    if (r->err || r->len - r->p < 8) { r->err = 1; return 0.0; }
    double d = 0.0;
    memcpy(&d, r->buf + r->p, 8);
    r->p += 8;
    return d;
}

static void r_skip(rdr_t *r, size_t n) {
    if (r->err || r->len - r->p < n) { r->err = 1; return; }
    r->p += n;
}

static int skip_traits(rdr_t *r) {
    uint32_t count = r_u30(r);
    for (uint32_t i = 0; i < count && !r->err; i++) {
        r_u30(r);
        uint8_t kb = r_u8(r);
        uint8_t k = kb & 0x0FU;
        if (k == 0 || k == 6) {
            r_u30(r); r_u30(r);
            if (r_u30(r) != 0) r_u8(r);
        } else if (k == 1 || k == 2 || k == 3 || k == 4 || k == 5) {
            r_u30(r); r_u30(r);
        } else {
            r->err = 1;
            return 0;
        }
        if ((kb >> 4) & 0x4U) {
            uint32_t mc = r_u30(r);
            for (uint32_t j = 0; j < mc && !r->err; j++) r_u30(r);
        }
    }
    return !r->err;
}

/* ------------------------------------------------------------------------- */
/* AVM2 opcode table & instruction walker / relocator                        */
/* ------------------------------------------------------------------------- */

enum {
    FMT_BAD = 0,
    FMT_NONE,
    FMT_U8,
    FMT_U30,
    FMT_U30_U30,
    FMT_S24,
    FMT_SWITCH,
    FMT_DEBUG
};

static uint8_t opcode_format(uint8_t op) {
    switch (op) {
        case 0x02: case 0x03: case 0x07: case 0x09:
        case 0x1C: case 0x1D: case 0x1E: case 0x1F: case 0x20: case 0x21:
        case 0x23: case 0x26: case 0x27: case 0x28: case 0x29: case 0x2A: case 0x2B:
        case 0x30: case 0x47: case 0x48: case 0x57: case 0x64:
        case 0x70: case 0x71: case 0x72: case 0x73: case 0x74: case 0x75: case 0x76: case 0x77: case 0x78:
        case 0x82: case 0x85: case 0x87: case 0x90: case 0x91: case 0x93: case 0x95: case 0x96: case 0x97:
        case 0xA0: case 0xA1: case 0xA2: case 0xA3: case 0xA4: case 0xA5: case 0xA6: case 0xA7:
        case 0xA8: case 0xA9: case 0xAA: case 0xAB: case 0xAC: case 0xAD: case 0xAE: case 0xAF:
        case 0xB0: case 0xB1: case 0xB3: case 0xB4:
        case 0xC0: case 0xC1: case 0xC4: case 0xC5: case 0xC6: case 0xC7:
        case 0xD0: case 0xD1: case 0xD2: case 0xD3: case 0xD4: case 0xD5: case 0xD6: case 0xD7:
            return FMT_NONE;
        case 0x24: case 0x65:
            return FMT_U8;
        case 0x04: case 0x05: case 0x06: case 0x08: case 0x25:
        case 0x2C: case 0x2D: case 0x2E: case 0x2F: case 0x31:
        case 0x40: case 0x41: case 0x42: case 0x49: case 0x53: case 0x55: case 0x56:
        case 0x58: case 0x59: case 0x5A: case 0x5D: case 0x5E: case 0x5F:
        case 0x60: case 0x61: case 0x62: case 0x63: case 0x66: case 0x68: case 0x6A:
        case 0x6C: case 0x6D: case 0x6E: case 0x6F: case 0x80: case 0x86:
        case 0x92: case 0x94: case 0xB2: case 0xC2: case 0xC3:
        case 0xF0: case 0xF1: case 0xF2:
            return FMT_U30;
        case 0x32: case 0x43: case 0x44: case 0x45: case 0x46:
        case 0x4A: case 0x4C: case 0x4E: case 0x4F:
            return FMT_U30_U30;
        case 0x0C: case 0x0D: case 0x0E: case 0x0F: case 0x10: case 0x11: case 0x12:
        case 0x13: case 0x14: case 0x15: case 0x16: case 0x17: case 0x18: case 0x19: case 0x1A:
            return FMT_S24;
        case 0x1B:
            return FMT_SWITCH;
        case 0xEF:
            return FMT_DEBUG;
        default:
            return FMT_BAD;
    }
}

typedef struct {
    size_t fp;      /* field offset in original code */
    size_t base;    /* base offset for relative branch */
    int64_t tgt;    /* original absolute target offset */
} b_ref_t;

typedef struct {
    size_t start;
    size_t end;
    size_t ref_idx;
    size_t ref_cnt;
} insn_t;

typedef struct {
    insn_t *insns;
    size_t icount;
    size_t icap;
    b_ref_t *refs;
    size_t rcount;
    size_t rcap;
} prog_t;

static void prog_free(prog_t *pr) {
    free(pr->insns);
    free(pr->refs);
    memset(pr, 0, sizeof(*pr));
}

static int prog_push_ref(prog_t *pr, size_t fp, size_t base, int64_t tgt) {
    if (pr->rcount == pr->rcap) {
        size_t nc = pr->rcap ? pr->rcap * 2 : 32;
        b_ref_t *p = (b_ref_t *)realloc(pr->refs, nc * sizeof(b_ref_t));
        if (!p) return 0;
        pr->refs = p;
        pr->rcap = nc;
    }
    pr->refs[pr->rcount].fp = fp;
    pr->refs[pr->rcount].base = base;
    pr->refs[pr->rcount].tgt = tgt;
    pr->rcount++;
    return 1;
}

static int prog_parse(prog_t *pr, const uint8_t *code, size_t len, char *err, size_t err_cap) {
    memset(pr, 0, sizeof(*pr));
    rdr_t r = { code, len, 0, 0 };
    while (r.p < len) {
        size_t start = r.p;
        uint8_t op = r_u8(&r);
        uint8_t fmt = opcode_format(op);
        if (fmt == FMT_BAD) {
            set_err(err, err_cap, "unknown AVM2 opcode 0x%02x at %zu", op, start);
            prog_free(pr);
            return 0;
        }
        size_t rstart = pr->rcount;
        if (fmt == FMT_U8) {
            r_u8(&r);
        } else if (fmt == FMT_U30) {
            r_u30(&r);
        } else if (fmt == FMT_U30_U30) {
            r_u30(&r); r_u30(&r);
        } else if (fmt == FMT_S24) {
            size_t fp = r.p;
            int32_t off = r_s24(&r);
            if (!r.err && !prog_push_ref(pr, fp, r.p, (int64_t)r.p + off)) {
                prog_free(pr); return 0;
            }
        } else if (fmt == FMT_SWITCH) {
            size_t fp = r.p;
            int32_t dflt = r_s24(&r);
            if (!r.err && !prog_push_ref(pr, fp, start, (int64_t)start + dflt)) {
                prog_free(pr); return 0;
            }
            uint32_t cnt = r_u30(&r);
            for (uint32_t i = 0; i <= cnt && !r.err; i++) {
                size_t cfp = r.p;
                int32_t co = r_s24(&r);
                if (!r.err && !prog_push_ref(pr, cfp, start, (int64_t)start + co)) {
                    prog_free(pr); return 0;
                }
            }
        } else if (fmt == FMT_DEBUG) {
            r_u8(&r); r_u30(&r); r_u8(&r); r_u30(&r);
        }
        if (r.err) {
            set_err(err, err_cap, "truncated AVM2 opcode 0x%02x at %zu", op, start);
            prog_free(pr);
            return 0;
        }
        if (pr->icount == pr->icap) {
            size_t nc = pr->icap ? pr->icap * 2 : 64;
            insn_t *p = (insn_t *)realloc(pr->insns, nc * sizeof(insn_t));
            if (!p) { prog_free(pr); return 0; }
            pr->insns = p;
            pr->icap = nc;
        }
        pr->insns[pr->icount].start = start;
        pr->insns[pr->icount].end = r.p;
        pr->insns[pr->icount].ref_idx = rstart;
        pr->insns[pr->icount].ref_cnt = pr->rcount - rstart;
        pr->icount++;
    }
    return 1;
}

static int is_boundary(const prog_t *pr, size_t code_len, int64_t pos) {
    if (pos == (int64_t)code_len) return 1;
    if (pos < 0 || pos > (int64_t)code_len) return 0;
    size_t lo = 0, hi = pr->icount;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (pr->insns[mid].start == (size_t)pos) return 1;
        if (pr->insns[mid].start < (size_t)pos) lo = mid + 1;
        else hi = mid;
    }
    return 0;
}

static int splice_and_relocate(const uint8_t *code, size_t len,
                               size_t at, size_t delete_len,
                               const uint8_t *ins, size_t ins_len,
                               uint8_t **out_code, size_t *out_len,
                               char *err, size_t err_cap) {
    prog_t pr;
    if (!prog_parse(&pr, code, len, err, err_cap)) return 0;

    size_t end_del = at + delete_len;
    if (end_del < at || end_del > len ||
        !is_boundary(&pr, len, (int64_t)at) ||
        !is_boundary(&pr, len, (int64_t)end_del)) {
        set_err(err, err_cap, "splice range (%zu..%zu) not on instruction boundaries", at, end_del);
        prog_free(&pr);
        return 0;
    }

    if (delete_len > 0) {
        for (size_t i = 0; i < pr.rcount; i++) {
            int64_t t = pr.refs[i].tgt;
            if (t > (int64_t)at && t < (int64_t)end_del) {
                set_err(err, err_cap, "branch targets inside deleted range");
                prog_free(&pr);
                return 0;
            }
        }
    }

    int64_t delta = (int64_t)ins_len - (int64_t)delete_len;
    buf_t out = {0};
    int ok = 1;
    for (size_t i = 0; i < pr.icount && ok; i++) {
        const insn_t *in = &pr.insns[i];
        if (in->start == at && ins_len > 0) {
            if (!buf_append(&out, ins, ins_len)) { ok = 0; break; }
        }
        if (in->start >= at && in->start < end_del) continue;
        size_t chunk_len = in->end - in->start;
        size_t base_out = out.len;
        if (!buf_append(&out, code + in->start, chunk_len)) { ok = 0; break; }
        for (size_t j = 0; j < in->ref_cnt; j++) {
            const b_ref_t *rf = &pr.refs[in->ref_idx + j];
            int64_t new_base = (rf->base >= end_del) ? ((int64_t)rf->base + delta) : (int64_t)rf->base;
            int64_t new_tgt = (rf->tgt >= (int64_t)end_del) ? (rf->tgt + delta) : rf->tgt;
            if (rf->tgt == (int64_t)at && in->start < at) new_tgt = (int64_t)at;
            int64_t rel = new_tgt - new_base;
            if (rel < -(1 << 23) || rel >= (1 << 23)) {
                set_err(err, err_cap, "relocated branch out of s24 range");
                ok = 0;
                break;
            }
            write_s24_le(out.data + base_out + (rf->fp - in->start), (int32_t)rel);
        }
    }
    if (ok && at == len && ins_len > 0) {
        if (!buf_append(&out, ins, ins_len)) ok = 0;
    }
    prog_free(&pr);
    if (!ok) {
        buf_free(&out);
        if (err && err[0] == '\0') set_err(err, err_cap, "out of memory relocating bytecode");
        return 0;
    }

    /* Verify relocated instruction stream & branch targets */
    prog_t chk;
    if (!prog_parse(&chk, out.data, out.len, err, err_cap)) {
        buf_free(&out);
        return 0;
    }
    for (size_t i = 0; i < chk.rcount; i++) {
        if (!is_boundary(&chk, out.len, chk.refs[i].tgt)) {
            set_err(err, err_cap, "relocated branch lands off instruction boundary");
            prog_free(&chk);
            buf_free(&out);
            return 0;
        }
    }
    prog_free(&chk);

    *out_code = out.data;
    *out_len = out.len;
    return 1;
}

/* ------------------------------------------------------------------------- */
/* ABC context                                                               */
/* ------------------------------------------------------------------------- */

typedef struct {
    uint32_t mid;
    uint32_t ms;
    uint32_t lc;
    uint32_t isd;
    uint32_t msd;
    uint32_t ec;
    uint8_t *code;
    size_t code_len;
    int code_owned;
    const uint8_t *tail;
    size_t tail_len;
} abc_body_t;

typedef struct {
    const uint8_t *orig;
    size_t orig_len;

    size_t ints_start, ints_end;
    int32_t *ints;
    size_t int_count; /* includes slot 0 */
    size_t int_cap;
    size_t orig_int_count;

    size_t uints_start, uints_end;

    size_t dbls_start, dbls_end;
    double *dbls;
    size_t dbl_count; /* includes slot 0 */
    size_t dbl_cap;
    size_t orig_dbl_count;

    size_t strs_start, strs_end;
    size_t bodies_start;

    abc_body_t *bodies;
    size_t body_count;
} abc_ctx_t;

static void abc_free(abc_ctx_t *ctx) {
    free(ctx->ints);
    free(ctx->dbls);
    if (ctx->bodies) {
        for (size_t i = 0; i < ctx->body_count; i++) {
            if (ctx->bodies[i].code_owned) free(ctx->bodies[i].code);
        }
        free(ctx->bodies);
    }
    memset(ctx, 0, sizeof(*ctx));
}

static int abc_parse(abc_ctx_t *ctx, const uint8_t *abc, size_t len, char *err, size_t err_cap) {
    memset(ctx, 0, sizeof(*ctx));
    ctx->orig = abc;
    ctx->orig_len = len;
    rdr_t r = { abc, len, 0, 0 };

    r_u16(&r); r_u16(&r); /* minor, major */

    /* ints */
    ctx->ints_start = r.p;
    uint32_t n = r_u30(&r);
    size_t ic = (n > 0) ? (size_t)n : 1;
    ctx->ints = (int32_t *)malloc(ic * sizeof(int32_t));
    if (!ctx->ints) { set_err(err, err_cap, "OOM reading ABC ints"); return 0; }
    ctx->ints[0] = 0;
    ctx->int_count = ic;
    ctx->int_cap = ic;
    ctx->orig_int_count = ic;
    for (size_t i = 1; i < ic && !r.err; i++) ctx->ints[i] = r_s32(&r);
    ctx->ints_end = r.p;

    /* uints */
    ctx->uints_start = r.p;
    n = r_u30(&r);
    for (uint32_t i = 1; i < n && !r.err; i++) r_u30(&r);
    ctx->uints_end = r.p;

    /* doubles */
    ctx->dbls_start = r.p;
    n = r_u30(&r);
    size_t dc = (n > 0) ? (size_t)n : 1;
    ctx->dbls = (double *)malloc(dc * sizeof(double));
    if (!ctx->dbls) { set_err(err, err_cap, "OOM reading ABC doubles"); abc_free(ctx); return 0; }
    ctx->dbls[0] = 0.0;
    ctx->dbl_count = dc;
    ctx->dbl_cap = dc;
    ctx->orig_dbl_count = dc;
    for (size_t i = 1; i < dc && !r.err; i++) ctx->dbls[i] = r_f64(&r);
    ctx->dbls_end = r.p;

    /* strings */
    ctx->strs_start = r.p;
    n = r_u30(&r);
    for (uint32_t i = 1; i < n && !r.err; i++) {
        uint32_t sl = r_u30(&r);
        r_skip(&r, sl);
    }
    ctx->strs_end = r.p;

    /* namespaces */
    n = r_u30(&r);
    for (uint32_t i = 1; i < n && !r.err; i++) { r_u8(&r); r_u30(&r); }
    /* ns_sets */
    n = r_u30(&r);
    for (uint32_t i = 1; i < n && !r.err; i++) {
        uint32_t sc = r_u30(&r);
        for (uint32_t j = 0; j < sc && !r.err; j++) r_u30(&r);
    }
    /* multinames */
    n = r_u30(&r);
    for (uint32_t i = 1; i < n && !r.err; i++) {
        uint8_t k = r_u8(&r);
        if (k == 0x07 || k == 0x0D || k == 0x09 || k == 0x0E) {
            r_u30(&r); r_u30(&r);
        } else if (k == 0x0F || k == 0x10 || k == 0x1B || k == 0x1C) {
            r_u30(&r);
        } else if (k == 0x1D) {
            r_u30(&r);
            uint32_t pc = r_u30(&r);
            for (uint32_t j = 0; j < pc && !r.err; j++) r_u30(&r);
        }
    }
    /* methods */
    uint32_t mc = r_u30(&r);
    for (uint32_t i = 0; i < mc && !r.err; i++) {
        uint32_t pc = r_u30(&r);
        r_u30(&r);
        for (uint32_t j = 0; j < pc && !r.err; j++) r_u30(&r);
        r_u30(&r);
        uint8_t fl = r_u8(&r);
        if (fl & 0x08U) {
            uint32_t oc = r_u30(&r);
            for (uint32_t j = 0; j < oc && !r.err; j++) { r_u30(&r); r_u8(&r); }
        }
        if (fl & 0x80U) {
            for (uint32_t j = 0; j < pc && !r.err; j++) r_u30(&r);
        }
    }
    /* metadata */
    uint32_t mdc = r_u30(&r);
    for (uint32_t i = 0; i < mdc && !r.err; i++) {
        r_u30(&r);
        uint32_t ic2 = r_u30(&r);
        for (uint32_t j = 0; j < ic2 && !r.err; j++) { r_u30(&r); r_u30(&r); }
    }
    /* instances */
    uint32_t cc = r_u30(&r);
    for (uint32_t i = 0; i < cc && !r.err; i++) {
        r_u30(&r); r_u30(&r);
        uint8_t fl = r_u8(&r);
        if (fl & 0x08U) r_u30(&r);
        uint32_t ifc = r_u30(&r);
        for (uint32_t j = 0; j < ifc && !r.err; j++) r_u30(&r);
        r_u30(&r);
        if (!skip_traits(&r)) break;
    }
    /* classes */
    for (uint32_t i = 0; i < cc && !r.err; i++) {
        r_u30(&r);
        if (!skip_traits(&r)) break;
    }
    /* scripts */
    uint32_t sc = r_u30(&r);
    for (uint32_t i = 0; i < sc && !r.err; i++) {
        r_u30(&r);
        if (!skip_traits(&r)) break;
    }
    if (r.err) {
        set_err(err, err_cap, "failed parsing ABC header tables");
        abc_free(ctx);
        return 0;
    }

    ctx->bodies_start = r.p;
    uint32_t bc = r_u30(&r);
    ctx->bodies = (abc_body_t *)calloc(bc ? bc : 1, sizeof(abc_body_t));
    if (!ctx->bodies) { set_err(err, err_cap, "OOM reading ABC bodies"); abc_free(ctx); return 0; }
    ctx->body_count = bc;
    for (uint32_t i = 0; i < bc && !r.err; i++) {
        abc_body_t *b = &ctx->bodies[i];
        b->mid = r_u30(&r);
        b->ms = r_u30(&r);
        b->lc = r_u30(&r);
        b->isd = r_u30(&r);
        b->msd = r_u30(&r);
        uint32_t clen = r_u30(&r);
        if (r.err || r.len - r.p < clen) { r.err = 1; break; }
        b->code = (uint8_t *)(abc + r.p);
        b->code_len = clen;
        b->code_owned = 0;
        r.p += clen;
        size_t tail_start = r.p;
        b->ec = r_u30(&r);
        for (uint32_t j = 0; j < b->ec && !r.err; j++) {
            r_u30(&r); r_u30(&r); r_u30(&r); r_u30(&r); r_u30(&r);
        }
        if (!skip_traits(&r)) break;
        b->tail = abc + tail_start;
        b->tail_len = r.p - tail_start;
    }
    if (r.err || r.p != len) {
        set_err(err, err_cap, "ABC body parse error (pos=%zu len=%zu)", r.p, len);
        abc_free(ctx);
        return 0;
    }
    return 1;
}

static abc_body_t *abc_find_body(abc_ctx_t *ctx, uint32_t mid) {
    for (size_t i = 0; i < ctx->body_count; i++) {
        if (ctx->bodies[i].mid == mid) return &ctx->bodies[i];
    }
    return NULL;
}

static uint32_t abc_int_idx(abc_ctx_t *ctx, int32_t v, int *ok) {
    /* Match Python dict overwrite semantics: keep last index if duplicates exist */
    for (size_t i = ctx->int_count; i > 1; i--) {
        if (ctx->ints[i - 1] == v) return (uint32_t)(i - 1);
    }
    if (ctx->int_count == ctx->int_cap) {
        size_t nc = ctx->int_cap ? ctx->int_cap * 2 : 64;
        int32_t *p = (int32_t *)realloc(ctx->ints, nc * sizeof(int32_t));
        if (!p) { *ok = 0; return 0; }
        ctx->ints = p;
        ctx->int_cap = nc;
    }
    uint32_t idx = (uint32_t)ctx->int_count;
    ctx->ints[ctx->int_count++] = v;
    return idx;
}

static uint32_t abc_dbl_idx(abc_ctx_t *ctx, double v, int *ok) {
    for (size_t i = ctx->dbl_count; i > 1; i--) {
        if (ctx->dbls[i - 1] == v) return (uint32_t)(i - 1);
    }
    if (ctx->dbl_count == ctx->dbl_cap) {
        size_t nc = ctx->dbl_cap ? ctx->dbl_cap * 2 : 64;
        double *p = (double *)realloc(ctx->dbls, nc * sizeof(double));
        if (!p) { *ok = 0; return 0; }
        ctx->dbls = p;
        ctx->dbl_cap = nc;
    }
    uint32_t idx = (uint32_t)ctx->dbl_count;
    ctx->dbls[ctx->dbl_count++] = v;
    return idx;
}

static int abc_rebuild(const abc_ctx_t *ctx, buf_t *out) {
    if (!buf_append(out, ctx->orig, ctx->ints_start)) return 0;
    if (!buf_append_u30(out, (uint32_t)ctx->int_count)) return 0;
    for (size_t i = 1; i < ctx->int_count; i++) {
        if (!buf_append_s32(out, ctx->ints[i])) return 0;
    }
    if (!buf_append(out, ctx->orig + ctx->uints_start, ctx->dbls_start - ctx->uints_start)) return 0;
    if (!buf_append_u30(out, (uint32_t)ctx->dbl_count)) return 0;
    for (size_t i = 1; i < ctx->dbl_count; i++) {
        uint8_t db[8];
        memcpy(db, &ctx->dbls[i], 8);
        if (!buf_append(out, db, 8)) return 0;
    }
    if (!buf_append(out, ctx->orig + ctx->strs_start, ctx->bodies_start - ctx->strs_start)) return 0;
    if (!buf_append_u30(out, (uint32_t)ctx->body_count)) return 0;
    for (size_t i = 0; i < ctx->body_count; i++) {
        const abc_body_t *b = &ctx->bodies[i];
        if (!buf_append_u30(out, b->mid) ||
            !buf_append_u30(out, b->ms) ||
            !buf_append_u30(out, b->lc) ||
            !buf_append_u30(out, b->isd) ||
            !buf_append_u30(out, b->msd) ||
            !buf_append_u30(out, (uint32_t)b->code_len) ||
            !buf_append(out, b->code, b->code_len) ||
            !buf_append(out, b->tail, b->tail_len)) {
            return 0;
        }
    }
    return 1;
}

static int body_replace_code(abc_body_t *b, uint8_t *new_code, size_t new_len) {
    if (b->code_owned) free(b->code);
    b->code = new_code;
    b->code_len = new_len;
    b->code_owned = 1;
    return 1;
}

static int find_unique_pattern(const uint8_t *code, size_t code_len,
                               const uint8_t *pat, size_t pat_len,
                               size_t *out_off, const char *label,
                               char *err, size_t err_cap) {
    if (pat_len == 0 || pat_len > code_len) {
        set_err(err, err_cap, "signature not found: %s", label);
        return 0;
    }
    size_t found = (size_t)-1;
    for (size_t i = 0; i + pat_len <= code_len; i++) {
        if (memcmp(code + i, pat, pat_len) == 0) {
            if (found != (size_t)-1) {
                set_err(err, err_cap, "signature not unique: %s", label);
                return 0;
            }
            found = i;
        }
    }
    if (found == (size_t)-1) {
        set_err(err, err_cap, "signature not found: %s", label);
        return 0;
    }
    *out_off = found;
    return 1;
}

/* ------------------------------------------------------------------------- */
/* Tiny label-capable AVM2 assembler                                         */
/* ------------------------------------------------------------------------- */

#define MAX_ASM_OPS 192
#define MAX_ASM_LABELS 16

typedef struct {
    const char *name;
    size_t pos;
} asm_lbl_t;

typedef struct {
    abc_ctx_t *ctx;
    buf_t code;
    asm_lbl_t labels[MAX_ASM_LABELS];
    size_t nlabels;
    struct {
        size_t pos; /* offset of s24 field inside code */
        size_t base;
        const char *target;
    } fixups[MAX_ASM_LABELS * 2];
    size_t nfixups;
    int ok;
} asm_t;

static void asm_init(asm_t *a, abc_ctx_t *ctx) {
    memset(a, 0, sizeof(*a));
    a->ctx = ctx;
    a->ok = 1;
}

static void asm_free(asm_t *a) {
    buf_free(&a->code);
}

static void a_label(asm_t *a, const char *name) {
    if (!a->ok || a->nlabels >= MAX_ASM_LABELS) { a->ok = 0; return; }
    a->labels[a->nlabels].name = name;
    a->labels[a->nlabels].pos = a->code.len;
    a->nlabels++;
}

static void a_u8(asm_t *a, uint8_t b) {
    if (!a->ok || !buf_push(&a->code, b)) a->ok = 0;
}

static void a_u30(asm_t *a, uint32_t v) {
    if (!a->ok || !buf_append_u30(&a->code, v)) a->ok = 0;
}

static void a_br(asm_t *a, uint8_t op, const char *lbl) {
    if (!a->ok || a->nfixups >= MAX_ASM_LABELS * 2) { a->ok = 0; return; }
    a_u8(a, op);
    size_t fp = a->code.len;
    a_u8(a, 0); a_u8(a, 0); a_u8(a, 0);
    if (!a->ok) return;
    a->fixups[a->nfixups].pos = fp;
    a->fixups[a->nfixups].base = a->code.len;
    a->fixups[a->nfixups].target = lbl;
    a->nfixups++;
}

static void a_pushtrue(asm_t *a)  { a_u8(a, 0x26); }
static void a_pushfalse(asm_t *a) { a_u8(a, 0x27); }
static void a_dup(asm_t *a)       { a_u8(a, 0x2A); }
static void a_pushbyte(asm_t *a, uint8_t v) { a_u8(a, 0x24); a_u8(a, v); }
static void a_pushint(asm_t *a, int32_t v) {
    uint32_t idx = abc_int_idx(a->ctx, v, &a->ok);
    a_u8(a, 0x2D); a_u30(a, idx);
}
static void a_pushdbl(asm_t *a, double v) {
    uint32_t idx = abc_dbl_idx(a->ctx, v, &a->ok);
    a_u8(a, 0x2F); a_u30(a, idx);
}
static void a_convert_d(asm_t *a) { a_u8(a, 0x75); }
static void a_add(asm_t *a)       { a_u8(a, 0xA0); }
static void a_sub(asm_t *a)       { a_u8(a, 0xA1); }
static void a_mul(asm_t *a)       { a_u8(a, 0xA2); }
static void a_div(asm_t *a)       { a_u8(a, 0xA3); }
static void a_getlocal(asm_t *a, uint32_t i) {
    if (i <= 3) a_u8(a, (uint8_t)(0xD0 + i));
    else { a_u8(a, 0x62); a_u30(a, i); }
}
static void a_setlocal(asm_t *a, uint32_t i) {
    if (i <= 3) a_u8(a, (uint8_t)(0xD4 + i));
    else { a_u8(a, 0x63); a_u30(a, i); }
}
static void a_findpropstrict(asm_t *a, uint32_t mn) { a_u8(a, 0x5D); a_u30(a, mn); }
static void a_findproperty(asm_t *a, uint32_t mn)   { a_u8(a, 0x5E); a_u30(a, mn); }
static void a_getlex(asm_t *a, uint32_t mn)         { a_u8(a, 0x60); a_u30(a, mn); }
static void a_getprop(asm_t *a, uint32_t mn)        { a_u8(a, 0x66); a_u30(a, mn); }
static void a_setprop(asm_t *a, uint32_t mn)        { a_u8(a, 0x61); a_u30(a, mn); }
static void a_initprop(asm_t *a, uint32_t mn)       { a_u8(a, 0x68); a_u30(a, mn); }
static void a_coerce(asm_t *a, uint32_t mn)         { a_u8(a, 0x80); a_u30(a, mn); }
static void a_callprop(asm_t *a, uint32_t mn, uint32_t argc)     { a_u8(a, 0x46); a_u30(a, mn); a_u30(a, argc); }
static void a_callpropvoid(asm_t *a, uint32_t mn, uint32_t argc) { a_u8(a, 0x4F); a_u30(a, mn); a_u30(a, argc); }
static void a_constructprop(asm_t *a, uint32_t mn, uint32_t argc){ a_u8(a, 0x4A); a_u30(a, mn); a_u30(a, argc); }
static void a_retv(asm_t *a) { a_u8(a, 0x48); }

static int asm_finish(asm_t *a) {
    if (!a->ok) return 0;
    for (size_t i = 0; i < a->nfixups; i++) {
        size_t tgt = 0;
        int found = 0;
        for (size_t j = 0; j < a->nlabels; j++) {
            if (strcmp(a->labels[j].name, a->fixups[i].target) == 0) {
                tgt = a->labels[j].pos;
                found = 1;
                break;
            }
        }
        if (!found) { a->ok = 0; return 0; }
        int64_t rel = (int64_t)tgt - (int64_t)a->fixups[i].base;
        if (rel < -(1 << 23) || rel >= (1 << 23)) { a->ok = 0; return 0; }
        write_s24_le(a->code.data + a->fixups[i].pos, (int32_t)rel);
    }
    return 1;
}

/* ------------------------------------------------------------------------- */
/* Known multiname IDs in DoABC tag 323 ("boot_ffc6") for WF 0.0.81.81       */
/* ------------------------------------------------------------------------- */

#define MN_MATH             78
#define MN_MIN              55
#define MN_MAX              57
#define MN_CEIL             4933
#define MN_WIDTH            146
#define MN_HEIGHT           157
#define MN_X                4854
#define MN_Y                4855
#define MN_VISIBLE          4850
#define MN_SCALE            4861
#define MN_COLOR            139
#define MN_SCALEX           8829
#define MN_RIGHT            5083
#define MN_TEXTURE          7941
#define MN_TEX_SMOOTH       4910
#define MN_BILINEAR         14259
#define MN_TEXSMOOTH_CLS    4915
#define MN_IMAGE            5091
#define MN_QUAD             4764
#define MN_SET_VERTEX_COLOR 54086
#define MN_SET_VERTEX_ALPHA 54214
#define MN_ADD_CHILD        151
#define MN_ADD_CHILD_AT     27879
#define MN_GET_CHILD_AT     38107
#define MN_NUM_CHILDREN     6231
#define MN_LOCAL_LAYER      27703
#define MN_MAX_RECT         27716
#define MN_SAFE_AREA        27717
#define MN_BG_LAYER         28595
#define MN_LAYER            27779
#define MN_PX_BG_LAYER      51280
#define MN_BG_VIEW          56865
#define MN_TOWN_BG_VIEW     53066
#define MN_SIZE             6189
#define MN_TEMPLATE_VIEW    38812
#define MN_MSG_WINDOW       60463
#define MN_HEADER_MENU      32039
#define MN_SKIP_BTN_CTR     60306
#define MN_BG_ANIM          7692
#define MN_BG_BLUR_IMG      54176
#define MN_BG_OBJ           28652
#define MN_STORY_IMAGE      7727
#define MN_UI_CTR           20511
#define MN_REGION           31905
#define MN_LAYOUT           27909
#define MN_KEY_VISUAL       60833

#define LAYER_BG            0
#define LAYER_TPL_BG        1
#define LAYER_LOCAL         2

static void emit_maxrect_prop(asm_t *a, uint32_t prop) {
    a_findproperty(a, MN_MAX_RECT);
    a_getprop(a, MN_MAX_RECT);
    a_getprop(a, prop);
}

static void emit_if_widescreen(asm_t *a, const char *skip_lbl) {
    emit_maxrect_prop(a, MN_WIDTH);
    a_convert_d(a);
    a_pushdbl(a, 1200.0);
    a_br(a, 0x15, skip_lbl); /* iflt */
}

static void emit_layer(asm_t *a, int layer_kind) {
    if (layer_kind == LAYER_TPL_BG) {
        a_findproperty(a, MN_TEMPLATE_VIEW);
        a_getprop(a, MN_TEMPLATE_VIEW);
        a_getprop(a, MN_BG_LAYER);
    } else if (layer_kind == LAYER_LOCAL) {
        a_findproperty(a, MN_LOCAL_LAYER);
        a_getprop(a, MN_LOCAL_LAYER);
    } else {
        a_findproperty(a, MN_BG_LAYER);
        a_getprop(a, MN_BG_LAYER);
    }
}

static void emit_fade_to_dark(asm_t *a, uint32_t img_reg, int layer_kind,
                              uint32_t t_q, uint32_t t_left, uint32_t t_right,
                              double fade_w) {
    const int32_t dark_rgb = 0x0A0E14;

    /* Solid dark backdrop at index 0 spanning maxRect width and banner height */
    a_findpropstrict(a, MN_QUAD);
    emit_maxrect_prop(a, MN_WIDTH);
    a_getlocal(a, img_reg); a_getprop(a, MN_HEIGHT);
    a_pushint(a, dark_rgb);
    a_constructprop(a, MN_QUAD, 3); a_coerce(a, MN_QUAD); a_setlocal(a, t_q);
    a_getlocal(a, t_q); emit_maxrect_prop(a, MN_X); a_initprop(a, MN_X);
    a_getlocal(a, t_q); a_getlocal(a, img_reg); a_getprop(a, MN_Y); a_initprop(a, MN_Y);
    emit_layer(a, layer_kind); a_getlocal(a, t_q); a_pushbyte(a, 0); a_callpropvoid(a, MN_ADD_CHILD_AT, 2);

    /* Banner left/right edges */
    a_getlocal(a, img_reg); a_getprop(a, MN_X); a_convert_d(a);
    a_getlocal(a, img_reg); a_getprop(a, MN_WIDTH); a_convert_d(a); a_pushdbl(a, 0.5); a_mul(a);
    a_sub(a); a_setlocal(a, t_left);
    a_getlocal(a, img_reg); a_getprop(a, MN_X); a_convert_d(a);
    a_getlocal(a, img_reg); a_getprop(a, MN_WIDTH); a_convert_d(a); a_pushdbl(a, 0.5); a_mul(a);
    a_add(a); a_setlocal(a, t_right);

    /* Left fade: [t_left - 2 .. t_left - 2 + fade_w], alpha 1 -> 0 */
    a_getlocal(a, t_left); emit_maxrect_prop(a, MN_X); a_convert_d(a); a_br(a, 0x17, "do_left");
    a_br(a, 0x10, "right");
    a_label(a, "do_left");
    a_findpropstrict(a, MN_QUAD); a_pushdbl(a, fade_w);
    a_getlocal(a, img_reg); a_getprop(a, MN_HEIGHT);
    a_pushint(a, dark_rgb);
    a_constructprop(a, MN_QUAD, 3); a_coerce(a, MN_QUAD); a_setlocal(a, t_q);
    a_getlocal(a, t_q); a_getlocal(a, t_left); a_pushdbl(a, 2.0); a_sub(a); a_initprop(a, MN_X);
    a_getlocal(a, t_q); a_getlocal(a, img_reg); a_getprop(a, MN_Y); a_initprop(a, MN_Y);
    a_getlocal(a, t_q); a_pushbyte(a, 0); a_pushdbl(a, 1.0); a_callpropvoid(a, MN_SET_VERTEX_ALPHA, 2);
    a_getlocal(a, t_q); a_pushbyte(a, 1); a_pushdbl(a, 0.0); a_callpropvoid(a, MN_SET_VERTEX_ALPHA, 2);
    a_getlocal(a, t_q); a_pushbyte(a, 2); a_pushdbl(a, 1.0); a_callpropvoid(a, MN_SET_VERTEX_ALPHA, 2);
    a_getlocal(a, t_q); a_pushbyte(a, 3); a_pushdbl(a, 0.0); a_callpropvoid(a, MN_SET_VERTEX_ALPHA, 2);
    emit_layer(a, layer_kind); a_getlocal(a, t_q); a_callpropvoid(a, MN_ADD_CHILD, 1);

    /* Right fade: [t_right + 2 - fade_w .. t_right + 2], alpha 0 -> 1 */
    a_label(a, "right");
    emit_maxrect_prop(a, MN_X); a_convert_d(a); emit_maxrect_prop(a, MN_WIDTH); a_convert_d(a); a_add(a);
    a_getlocal(a, t_right); a_br(a, 0x17, "do_right");
    a_br(a, 0x10, "done");
    a_label(a, "do_right");
    a_findpropstrict(a, MN_QUAD); a_pushdbl(a, fade_w);
    a_getlocal(a, img_reg); a_getprop(a, MN_HEIGHT);
    a_pushint(a, dark_rgb);
    a_constructprop(a, MN_QUAD, 3); a_coerce(a, MN_QUAD); a_setlocal(a, t_q);
    a_getlocal(a, t_q); a_getlocal(a, t_right); a_pushdbl(a, fade_w - 2.0); a_sub(a); a_initprop(a, MN_X);
    a_getlocal(a, t_q); a_getlocal(a, img_reg); a_getprop(a, MN_Y); a_initprop(a, MN_Y);
    a_getlocal(a, t_q); a_pushbyte(a, 0); a_pushdbl(a, 0.0); a_callpropvoid(a, MN_SET_VERTEX_ALPHA, 2);
    a_getlocal(a, t_q); a_pushbyte(a, 1); a_pushdbl(a, 1.0); a_callpropvoid(a, MN_SET_VERTEX_ALPHA, 2);
    a_getlocal(a, t_q); a_pushbyte(a, 2); a_pushdbl(a, 0.0); a_callpropvoid(a, MN_SET_VERTEX_ALPHA, 2);
    a_getlocal(a, t_q); a_pushbyte(a, 3); a_pushdbl(a, 1.0); a_callpropvoid(a, MN_SET_VERTEX_ALPHA, 2);
    emit_layer(a, layer_kind); a_getlocal(a, t_q); a_callpropvoid(a, MN_ADD_CHILD, 1);
    a_label(a, "done");
}

static void emit_fade_to_dark_inset(asm_t *a, uint32_t img_reg, int layer_kind,
                                    uint32_t t_q, uint32_t t_left, uint32_t t_right,
                                    double inset, double fade_w) {
    const int32_t dark_rgb = 0x0A0E14;

    /* Solid dark backdrop at index 0 spanning maxRect width and image height */
    a_findpropstrict(a, MN_QUAD);
    emit_maxrect_prop(a, MN_WIDTH);
    a_getlocal(a, img_reg); a_getprop(a, MN_HEIGHT);
    a_pushint(a, dark_rgb);
    a_constructprop(a, MN_QUAD, 3); a_coerce(a, MN_QUAD); a_setlocal(a, t_q);
    a_getlocal(a, t_q); emit_maxrect_prop(a, MN_X); a_initprop(a, MN_X);
    a_getlocal(a, t_q); a_getlocal(a, img_reg); a_getprop(a, MN_Y); a_initprop(a, MN_Y);
    emit_layer(a, layer_kind); a_getlocal(a, t_q); a_pushbyte(a, 0); a_callpropvoid(a, MN_ADD_CHILD_AT, 2);

    /* Inner art edges (after inset border on each side) */
    a_getlocal(a, img_reg); a_getprop(a, MN_X); a_convert_d(a);
    a_getlocal(a, img_reg); a_getprop(a, MN_WIDTH); a_convert_d(a); a_pushdbl(a, 0.5); a_mul(a);
    a_sub(a); a_pushdbl(a, inset); a_add(a); a_setlocal(a, t_left);
    a_getlocal(a, img_reg); a_getprop(a, MN_X); a_convert_d(a);
    a_getlocal(a, img_reg); a_getprop(a, MN_WIDTH); a_convert_d(a); a_pushdbl(a, 0.5); a_mul(a);
    a_add(a); a_pushdbl(a, inset); a_sub(a); a_setlocal(a, t_right);

    /* Left solid dark mask [maxRect.x .. t_left + 2] + fade [t_left .. t_left + fade_w] */
    a_getlocal(a, t_left); emit_maxrect_prop(a, MN_X); a_convert_d(a); a_br(a, 0x17, "i_do_left");
    a_br(a, 0x10, "i_right");
    a_label(a, "i_do_left");
    a_findpropstrict(a, MN_QUAD);
    a_getlocal(a, t_left); a_pushdbl(a, 2.0); a_add(a); emit_maxrect_prop(a, MN_X); a_convert_d(a); a_sub(a);
    a_getlocal(a, img_reg); a_getprop(a, MN_HEIGHT);
    a_pushint(a, dark_rgb);
    a_constructprop(a, MN_QUAD, 3); a_coerce(a, MN_QUAD); a_setlocal(a, t_q);
    a_getlocal(a, t_q); emit_maxrect_prop(a, MN_X); a_initprop(a, MN_X);
    a_getlocal(a, t_q); a_getlocal(a, img_reg); a_getprop(a, MN_Y); a_initprop(a, MN_Y);
    emit_layer(a, layer_kind); a_getlocal(a, t_q); a_callpropvoid(a, MN_ADD_CHILD, 1);
    a_findpropstrict(a, MN_QUAD); a_pushdbl(a, fade_w);
    a_getlocal(a, img_reg); a_getprop(a, MN_HEIGHT);
    a_pushint(a, dark_rgb);
    a_constructprop(a, MN_QUAD, 3); a_coerce(a, MN_QUAD); a_setlocal(a, t_q);
    a_getlocal(a, t_q); a_getlocal(a, t_left); a_initprop(a, MN_X);
    a_getlocal(a, t_q); a_getlocal(a, img_reg); a_getprop(a, MN_Y); a_initprop(a, MN_Y);
    a_getlocal(a, t_q); a_pushbyte(a, 0); a_pushdbl(a, 1.0); a_callpropvoid(a, MN_SET_VERTEX_ALPHA, 2);
    a_getlocal(a, t_q); a_pushbyte(a, 1); a_pushdbl(a, 0.0); a_callpropvoid(a, MN_SET_VERTEX_ALPHA, 2);
    a_getlocal(a, t_q); a_pushbyte(a, 2); a_pushdbl(a, 1.0); a_callpropvoid(a, MN_SET_VERTEX_ALPHA, 2);
    a_getlocal(a, t_q); a_pushbyte(a, 3); a_pushdbl(a, 0.0); a_callpropvoid(a, MN_SET_VERTEX_ALPHA, 2);
    emit_layer(a, layer_kind); a_getlocal(a, t_q); a_callpropvoid(a, MN_ADD_CHILD, 1);

    /* Right solid dark mask [t_right - 2 .. maxRect.right] + fade [t_right - fade_w .. t_right] */
    a_label(a, "i_right");
    emit_maxrect_prop(a, MN_X); a_convert_d(a); emit_maxrect_prop(a, MN_WIDTH); a_convert_d(a); a_add(a);
    a_getlocal(a, t_right); a_br(a, 0x17, "i_do_right");
    a_br(a, 0x10, "i_done");
    a_label(a, "i_do_right");
    a_findpropstrict(a, MN_QUAD);
    emit_maxrect_prop(a, MN_X); a_convert_d(a); emit_maxrect_prop(a, MN_WIDTH); a_convert_d(a); a_add(a);
    a_getlocal(a, t_right); a_pushdbl(a, 2.0); a_sub(a); a_sub(a);
    a_getlocal(a, img_reg); a_getprop(a, MN_HEIGHT);
    a_pushint(a, dark_rgb);
    a_constructprop(a, MN_QUAD, 3); a_coerce(a, MN_QUAD); a_setlocal(a, t_q);
    a_getlocal(a, t_q); a_getlocal(a, t_right); a_pushdbl(a, 2.0); a_sub(a); a_initprop(a, MN_X);
    a_getlocal(a, t_q); a_getlocal(a, img_reg); a_getprop(a, MN_Y); a_initprop(a, MN_Y);
    emit_layer(a, layer_kind); a_getlocal(a, t_q); a_callpropvoid(a, MN_ADD_CHILD, 1);
    a_findpropstrict(a, MN_QUAD); a_pushdbl(a, fade_w);
    a_getlocal(a, img_reg); a_getprop(a, MN_HEIGHT);
    a_pushint(a, dark_rgb);
    a_constructprop(a, MN_QUAD, 3); a_coerce(a, MN_QUAD); a_setlocal(a, t_q);
    a_getlocal(a, t_q); a_getlocal(a, t_right); a_pushdbl(a, fade_w); a_sub(a); a_initprop(a, MN_X);
    a_getlocal(a, t_q); a_getlocal(a, img_reg); a_getprop(a, MN_Y); a_initprop(a, MN_Y);
    a_getlocal(a, t_q); a_pushbyte(a, 0); a_pushdbl(a, 0.0); a_callpropvoid(a, MN_SET_VERTEX_ALPHA, 2);
    a_getlocal(a, t_q); a_pushbyte(a, 1); a_pushdbl(a, 1.0); a_callpropvoid(a, MN_SET_VERTEX_ALPHA, 2);
    a_getlocal(a, t_q); a_pushbyte(a, 2); a_pushdbl(a, 0.0); a_callpropvoid(a, MN_SET_VERTEX_ALPHA, 2);
    a_getlocal(a, t_q); a_pushbyte(a, 3); a_pushdbl(a, 1.0); a_callpropvoid(a, MN_SET_VERTEX_ALPHA, 2);
    emit_layer(a, layer_kind); a_getlocal(a, t_q); a_callpropvoid(a, MN_ADD_CHILD, 1);
    a_label(a, "i_done");
}

static void emit_quad_vgrad(asm_t *a, uint32_t t_q, int32_t top_rgb, int32_t bot_rgb) {
    if (bot_rgb != top_rgb) {
        a_getlocal(a, t_q); a_pushbyte(a, 0); a_pushint(a, top_rgb); a_callpropvoid(a, MN_SET_VERTEX_COLOR, 2);
        a_getlocal(a, t_q); a_pushbyte(a, 1); a_pushint(a, top_rgb); a_callpropvoid(a, MN_SET_VERTEX_COLOR, 2);
        a_getlocal(a, t_q); a_pushbyte(a, 2); a_pushint(a, bot_rgb); a_callpropvoid(a, MN_SET_VERTEX_COLOR, 2);
        a_getlocal(a, t_q); a_pushbyte(a, 3); a_pushint(a, bot_rgb); a_callpropvoid(a, MN_SET_VERTEX_COLOR, 2);
    }
}

static void emit_fade_to_dark_rect_grad(asm_t *a, double left_x, double right_x,
                                        int layer_kind, uint32_t t_q, double fade_w,
                                        int32_t top_rgb, int32_t bot_rgb) {
    a_findpropstrict(a, MN_QUAD);
    emit_maxrect_prop(a, MN_WIDTH);
    emit_maxrect_prop(a, MN_HEIGHT);
    a_pushint(a, top_rgb);
    a_constructprop(a, MN_QUAD, 3); a_coerce(a, MN_QUAD); a_setlocal(a, t_q);
    a_getlocal(a, t_q); emit_maxrect_prop(a, MN_X); a_initprop(a, MN_X);
    a_getlocal(a, t_q); emit_maxrect_prop(a, MN_Y); a_initprop(a, MN_Y);
    emit_quad_vgrad(a, t_q, top_rgb, bot_rgb);
    emit_layer(a, layer_kind); a_getlocal(a, t_q); a_pushbyte(a, 0); a_callpropvoid(a, MN_ADD_CHILD_AT, 2);

    /* Left solid dark mask [maxRect.x .. left_x + 2] + fade [left_x .. left_x + fade_w] */
    a_pushdbl(a, left_x); emit_maxrect_prop(a, MN_X); a_convert_d(a); a_br(a, 0x17, "r_do_left");
    a_br(a, 0x10, "r_right");
    a_label(a, "r_do_left");
    a_findpropstrict(a, MN_QUAD);
    a_pushdbl(a, left_x + 2.0); emit_maxrect_prop(a, MN_X); a_convert_d(a); a_sub(a);
    emit_maxrect_prop(a, MN_HEIGHT);
    a_pushint(a, top_rgb);
    a_constructprop(a, MN_QUAD, 3); a_coerce(a, MN_QUAD); a_setlocal(a, t_q);
    a_getlocal(a, t_q); emit_maxrect_prop(a, MN_X); a_initprop(a, MN_X);
    a_getlocal(a, t_q); emit_maxrect_prop(a, MN_Y); a_initprop(a, MN_Y);
    emit_quad_vgrad(a, t_q, top_rgb, bot_rgb);
    emit_layer(a, layer_kind); a_getlocal(a, t_q); a_callpropvoid(a, MN_ADD_CHILD, 1);
    a_findpropstrict(a, MN_QUAD); a_pushdbl(a, fade_w);
    emit_maxrect_prop(a, MN_HEIGHT);
    a_pushint(a, top_rgb);
    a_constructprop(a, MN_QUAD, 3); a_coerce(a, MN_QUAD); a_setlocal(a, t_q);
    a_getlocal(a, t_q); a_pushdbl(a, left_x); a_initprop(a, MN_X);
    a_getlocal(a, t_q); emit_maxrect_prop(a, MN_Y); a_initprop(a, MN_Y);
    emit_quad_vgrad(a, t_q, top_rgb, bot_rgb);
    a_getlocal(a, t_q); a_pushbyte(a, 0); a_pushdbl(a, 1.0); a_callpropvoid(a, MN_SET_VERTEX_ALPHA, 2);
    a_getlocal(a, t_q); a_pushbyte(a, 1); a_pushdbl(a, 0.0); a_callpropvoid(a, MN_SET_VERTEX_ALPHA, 2);
    a_getlocal(a, t_q); a_pushbyte(a, 2); a_pushdbl(a, 1.0); a_callpropvoid(a, MN_SET_VERTEX_ALPHA, 2);
    a_getlocal(a, t_q); a_pushbyte(a, 3); a_pushdbl(a, 0.0); a_callpropvoid(a, MN_SET_VERTEX_ALPHA, 2);
    emit_layer(a, layer_kind); a_getlocal(a, t_q); a_callpropvoid(a, MN_ADD_CHILD, 1);

    /* Right solid dark mask [right_x - 2 .. maxRect.right] + fade [right_x - fade_w .. right_x] */
    a_label(a, "r_right");
    emit_maxrect_prop(a, MN_X); a_convert_d(a); emit_maxrect_prop(a, MN_WIDTH); a_convert_d(a); a_add(a);
    a_pushdbl(a, right_x); a_br(a, 0x17, "r_do_right");
    a_br(a, 0x10, "r_done");
    a_label(a, "r_do_right");
    a_findpropstrict(a, MN_QUAD);
    emit_maxrect_prop(a, MN_X); a_convert_d(a); emit_maxrect_prop(a, MN_WIDTH); a_convert_d(a); a_add(a);
    a_pushdbl(a, right_x - 2.0); a_sub(a);
    emit_maxrect_prop(a, MN_HEIGHT);
    a_pushint(a, top_rgb);
    a_constructprop(a, MN_QUAD, 3); a_coerce(a, MN_QUAD); a_setlocal(a, t_q);
    a_getlocal(a, t_q); a_pushdbl(a, right_x - 2.0); a_initprop(a, MN_X);
    a_getlocal(a, t_q); emit_maxrect_prop(a, MN_Y); a_initprop(a, MN_Y);
    emit_quad_vgrad(a, t_q, top_rgb, bot_rgb);
    emit_layer(a, layer_kind); a_getlocal(a, t_q); a_callpropvoid(a, MN_ADD_CHILD, 1);
    a_findpropstrict(a, MN_QUAD); a_pushdbl(a, fade_w);
    emit_maxrect_prop(a, MN_HEIGHT);
    a_pushint(a, top_rgb);
    a_constructprop(a, MN_QUAD, 3); a_coerce(a, MN_QUAD); a_setlocal(a, t_q);
    a_getlocal(a, t_q); a_pushdbl(a, right_x - fade_w); a_initprop(a, MN_X);
    a_getlocal(a, t_q); emit_maxrect_prop(a, MN_Y); a_initprop(a, MN_Y);
    emit_quad_vgrad(a, t_q, top_rgb, bot_rgb);
    a_getlocal(a, t_q); a_pushbyte(a, 0); a_pushdbl(a, 0.0); a_callpropvoid(a, MN_SET_VERTEX_ALPHA, 2);
    a_getlocal(a, t_q); a_pushbyte(a, 1); a_pushdbl(a, 1.0); a_callpropvoid(a, MN_SET_VERTEX_ALPHA, 2);
    a_getlocal(a, t_q); a_pushbyte(a, 2); a_pushdbl(a, 0.0); a_callpropvoid(a, MN_SET_VERTEX_ALPHA, 2);
    a_getlocal(a, t_q); a_pushbyte(a, 3); a_pushdbl(a, 1.0); a_callpropvoid(a, MN_SET_VERTEX_ALPHA, 2);
    emit_layer(a, layer_kind); a_getlocal(a, t_q); a_callpropvoid(a, MN_ADD_CHILD, 1);
    a_label(a, "r_done");
}

static void emit_fade_to_dark_rect(asm_t *a, double left_x, double right_x,
                                   int layer_kind, uint32_t t_q, double fade_w) {
    emit_fade_to_dark_rect_grad(a, left_x, right_x, layer_kind, t_q, fade_w, 0x0A0E14, 0x0A0E14);
}

static void emit_scale_right_anchored_local(asm_t *a, uint32_t obj_reg, double scale_val, uint32_t t_w) {
    a_getlocal(a, obj_reg); a_getprop(a, MN_WIDTH); a_convert_d(a); a_setlocal(a, t_w);
    a_getlocal(a, obj_reg); a_getlocal(a, obj_reg); a_getprop(a, MN_X); a_convert_d(a);
    a_getlocal(a, t_w); a_pushdbl(a, scale_val - 1.0); a_mul(a); a_sub(a); a_initprop(a, MN_X);
    a_getlocal(a, obj_reg); a_pushdbl(a, scale_val); a_initprop(a, MN_SCALE);
}

static int apply_splice(abc_body_t *b, size_t at, size_t del_len, asm_t *a,
                        char *err, size_t err_cap) {
    if (!asm_finish(a)) {
        set_err(err, err_cap, "assembler error patching method %u", b->mid);
        return 0;
    }
    uint8_t *nc = NULL;
    size_t nl = 0;
    if (!splice_and_relocate(b->code, b->code_len, at, del_len, a->code.data, a->code.len,
                             &nc, &nl, err, err_cap)) {
        return 0;
    }
    return body_replace_code(b, nc, nl);
}

static int patch_widescreen_abc(const uint8_t *raw, size_t raw_len,
                                uint8_t **out_raw, size_t *out_len,
                                char *err, size_t err_cap) {
    if (raw_len < 16) { set_err(err, err_cap, "SWF too short"); return 0; }
    uint32_t nbits = (uint32_t)(raw[8] >> 3);
    size_t rect_bytes = (5U + nbits * 4U + 7U) / 8U;
    size_t pos = 8 + rect_bytes + 4;

    uint32_t abc_idx = 0;
    size_t tag_start = 0, hdr_end = 0, tag_end = 0, abc_start = 0;
    int found = 0;
    while (pos + 2 <= raw_len) {
        size_t ts = pos;
        uint16_t hdr = read_u16_le(raw + pos); pos += 2;
        uint16_t code_t = hdr >> 6;
        uint32_t length = hdr & 0x3FU;
        if (length == 0x3FU) {
            if (pos + 4 > raw_len) break;
            length = read_u32_le(raw + pos); pos += 4;
        }
        if (pos + length > raw_len) break;
        if (code_t == 82) {
            if (abc_idx == 323) {
                if (length < 5) { set_err(err, err_cap, "DoABC tag 323 too short"); return 0; }
                const uint8_t *p = raw + pos + 4;
                const uint8_t *end = raw + pos + length;
                const uint8_t *nul = (const uint8_t *)memchr(p, 0, (size_t)(end - p));
                if (!nul || (size_t)(nul - p) != 9 || memcmp(p, "boot_ffc6", 9) != 0) {
                    set_err(err, err_cap, "DoABC tag 323 is not boot_ffc6");
                    return 0;
                }
                tag_start = ts;
                hdr_end = pos;
                tag_end = pos + length;
                abc_start = (size_t)(nul - raw) + 1;
                found = 1;
                break;
            }
            abc_idx++;
        } else if (code_t == 0) {
            break;
        }
        pos += length;
    }
    if (!found) { set_err(err, err_cap, "DoABC boot_ffc6 (idx 323) not found"); return 0; }

    abc_ctx_t ctx;
    if (!abc_parse(&ctx, raw + abc_start, tag_end - abc_start, err, err_cap)) return 0;

    int ok = 0;
    asm_t a;
    asm_init(&a, &ctx);

    abc_body_t *b = NULL;
    size_t off = 0;

    /* 1. FillImage.iinit (#86607): widen baseWidth >= 700 to 4800.0 */
    b = abc_find_body(&ctx, 86607);
    if (!b || b->ec != 0 || b->code_len < 15 ||
        memcmp(b->code + 11, "\xd0\xd1\x49\x01", 4) != 0) {
        set_err(err, err_cap, "FillImage.iinit signature mismatch");
        goto cleanup;
    }
    asm_free(&a); asm_init(&a, &ctx);
    a_getlocal(&a, 2); a_convert_d(&a); a_pushdbl(&a, 700.0); a_br(&a, 0x15, "skip_widen");
    a_getlocal(&a, 2); a_convert_d(&a); a_pushdbl(&a, 4800.0); a_br(&a, 0x18, "skip_widen");
    a_pushdbl(&a, 4800.0); a_setlocal(&a, 2);
    a_label(&a, "skip_widen");
    if (!apply_splice(b, 15, 0, &a, err, err_cap)) goto cleanup;
    if (b->ms < 4) b->ms = 4;

    /* 2. MinigameView.readyForeground (#74229): replace pushint 1440 with clamp(ceil(maxRect.width), 1440, 4096) */
    b = abc_find_body(&ctx, 74229);
    if (!b || b->ec != 0) { set_err(err, err_cap, "MinigameView.readyForeground missing"); goto cleanup; }
    {
        int iok = 1;
        uint32_t i1440 = abc_int_idx(&ctx, 1440, &iok);
        if (!iok) { set_err(err, err_cap, "OOM"); goto cleanup; }
        buf_t pat = {0};
        buf_push(&pat, 0xD1); buf_push(&pat, 0x2D); buf_append_u30(&pat, i1440);
        buf_push(&pat, 0x68); buf_append_u30(&pat, MN_WIDTH);
        int f = find_unique_pattern(b->code, b->code_len, pat.data, pat.len, &off,
                                    "MinigameView.readyForeground 1440", err, err_cap);
        size_t plen = pat.len;
        buf_free(&pat);
        if (!f) goto cleanup;

        asm_free(&a); asm_init(&a, &ctx);
        a_getlocal(&a, 1);
        a_getlex(&a, MN_MATH); a_pushdbl(&a, 4096.0);
        a_getlex(&a, MN_MATH); a_pushdbl(&a, 1440.0);
        a_getlex(&a, MN_MATH); emit_maxrect_prop(&a, MN_WIDTH);
        a_callprop(&a, MN_CEIL, 1);
        a_callprop(&a, MN_MAX, 2);
        a_callprop(&a, MN_MIN, 2);
        a_initprop(&a, MN_WIDTH);
        if (!apply_splice(b, off, plen, &a, err, err_cap)) goto cleanup;
        if (b->ms < 12) b->ms = 12;
    }

    /* 3. MinigameView.run (#74228): widen backgroundView children 0 & 1 to maxRect */
    b = abc_find_body(&ctx, 74228);
    if (!b || b->ec != 0) { set_err(err, err_cap, "MinigameView.run missing"); goto cleanup; }
    {
        buf_t pat = {0};
        buf_push(&pat, 0x5E); buf_append_u30(&pat, MN_BG_LAYER);
        buf_push(&pat, 0x66); buf_append_u30(&pat, MN_BG_LAYER);
        buf_push(&pat, 0x5E); buf_append_u30(&pat, MN_BG_VIEW);
        buf_push(&pat, 0x66); buf_append_u30(&pat, MN_BG_VIEW);
        buf_push(&pat, 0x4F); buf_append_u30(&pat, MN_ADD_CHILD); buf_push(&pat, 0x01);
        int f = find_unique_pattern(b->code, b->code_len, pat.data, pat.len, &off,
                                    "MinigameView.run bgLayer.addChild", err, err_cap);
        size_t plen = pat.len;
        buf_free(&pat);
        if (!f) goto cleanup;

        uint32_t tmp = b->lc++;
        asm_free(&a); asm_init(&a, &ctx);
        a_findproperty(&a, MN_BG_VIEW); a_getprop(&a, MN_BG_VIEW);
        a_getprop(&a, MN_NUM_CHILDREN); a_pushbyte(&a, 2); a_br(&a, 0x15, "mg_done");
        for (uint8_t ci = 0; ci < 2; ci++) {
            a_findproperty(&a, MN_BG_VIEW); a_getprop(&a, MN_BG_VIEW);
            a_pushbyte(&a, ci); a_callprop(&a, MN_GET_CHILD_AT, 1); a_setlocal(&a, tmp);
            a_getlocal(&a, tmp); emit_maxrect_prop(&a, MN_X); a_initprop(&a, MN_X);
            a_getlocal(&a, tmp); emit_maxrect_prop(&a, MN_WIDTH); a_initprop(&a, MN_WIDTH);
        }
        a_label(&a, "mg_done");
        if (!apply_splice(b, off + plen, 0, &a, err, err_cap)) goto cleanup;
        if (b->ms < 8) b->ms = 8;
    }

    /* 4. CharacterScene.setupBackground (#63434) */
    b = abc_find_body(&ctx, 63434);
    if (!b || b->ec != 0) { set_err(err, err_cap, "CharacterScene.setupBackground missing"); goto cleanup; }
    {
        buf_t pat = {0};
        buf_push(&pat, 0xD1); buf_push(&pat, 0x24); buf_push(&pat, 0x00);
        buf_push(&pat, 0x4F); buf_append_u30(&pat, MN_ADD_CHILD_AT);
        buf_push(&pat, 0x02); buf_push(&pat, 0x47);
        int f = find_unique_pattern(b->code, b->code_len, pat.data, pat.len, &off,
                                    "CharacterScene.setupBackground end", err, err_cap);
        buf_free(&pat);
        if (!f) goto cleanup;

        uint32_t tmp_c = b->lc;
        uint32_t tmp_e = b->lc + 1;
        b->lc += 2;
        asm_free(&a); asm_init(&a, &ctx);
        a_dup(&a); a_setlocal(&a, tmp_c);
        a_getlocal(&a, tmp_c); a_getprop(&a, MN_NUM_CHILDREN); a_pushbyte(&a, 1); a_br(&a, 0x15, "cs_skip_mask");
        a_getlocal(&a, tmp_c); a_pushbyte(&a, 0); a_callprop(&a, MN_GET_CHILD_AT, 1); a_setlocal(&a, tmp_e);
        a_getlocal(&a, tmp_e); a_getlocal(&a, tmp_e); a_getprop(&a, MN_X); a_pushdbl(&a, 2704.6); a_sub(&a); a_setprop(&a, MN_X);
        a_getlocal(&a, tmp_e); a_getlocal(&a, tmp_e); a_getprop(&a, MN_Y); a_pushdbl(&a, 724.7); a_add(&a); a_setprop(&a, MN_Y);
        a_getlocal(&a, tmp_e); a_getlocal(&a, tmp_e); a_getprop(&a, MN_SCALEX); a_pushdbl(&a, 3.0); a_mul(&a); a_setprop(&a, MN_SCALEX);
        a_label(&a, "cs_skip_mask");
        a_getlocal(&a, tmp_c); a_getprop(&a, MN_NUM_CHILDREN); a_pushbyte(&a, 2); a_br(&a, 0x15, "cs_skip_shadow");
        a_getlocal(&a, tmp_c); a_pushbyte(&a, 1); a_callprop(&a, MN_GET_CHILD_AT, 1); a_setlocal(&a, tmp_e);
        a_getlocal(&a, tmp_e); a_getlocal(&a, tmp_e); a_getprop(&a, MN_X); a_pushdbl(&a, 2816.6); a_add(&a); a_setprop(&a, MN_X);
        a_getlocal(&a, tmp_e); a_getlocal(&a, tmp_e); a_getprop(&a, MN_Y); a_pushdbl(&a, 754.7); a_sub(&a); a_setprop(&a, MN_Y);
        a_getlocal(&a, tmp_e); a_getlocal(&a, tmp_e); a_getprop(&a, MN_SCALEX); a_pushdbl(&a, 3.0); a_mul(&a); a_setprop(&a, MN_SCALEX);
        a_label(&a, "cs_skip_shadow");
        if (!apply_splice(b, off, 0, &a, err, err_cap)) goto cleanup;
        if (b->ms < 11) b->ms = 11;
    }

    /* 5. CharacterSceneBackgroundView.run (#62725) */
    b = abc_find_body(&ctx, 62725);
    if (!b || b->ec != 0) { set_err(err, err_cap, "CharacterSceneBackgroundView.run missing"); goto cleanup; }
    {
        buf_t pat = {0};
        buf_push(&pat, 0x5E); buf_append_u30(&pat, 51321);
        int f = find_unique_pattern(b->code, b->code_len, pat.data, pat.len, &off,
                                    "CharacterSceneBackgroundView.run commandDeliver", err, err_cap);
        buf_free(&pat);
        if (!f) goto cleanup;

        uint32_t t_q = b->lc++;
        asm_free(&a); asm_init(&a, &ctx);
        a_findpropstrict(&a, MN_QUAD);
        emit_maxrect_prop(&a, MN_WIDTH); a_convert_d(&a); a_pushdbl(&a, 6.0); a_div(&a);
        emit_maxrect_prop(&a, MN_HEIGHT); a_convert_d(&a); a_pushdbl(&a, 6.0); a_div(&a);
        a_pushint(&a, 0xE0E2DC);
        a_constructprop(&a, MN_QUAD, 3); a_coerce(&a, MN_QUAD); a_setlocal(&a, t_q);
        a_getlocal(&a, t_q); emit_maxrect_prop(&a, MN_X); a_convert_d(&a); a_pushdbl(&a, 6.0); a_div(&a); a_initprop(&a, MN_X);
        a_getlocal(&a, t_q); emit_maxrect_prop(&a, MN_Y); a_convert_d(&a); a_pushdbl(&a, 6.0); a_div(&a); a_initprop(&a, MN_Y);
        a_getlocal(&a, t_q); a_pushbyte(&a, 0); a_pushint(&a, 0xCFD2CE); a_callpropvoid(&a, MN_SET_VERTEX_COLOR, 2);
        a_getlocal(&a, t_q); a_pushbyte(&a, 1); a_pushint(&a, 0xCFD2CE); a_callpropvoid(&a, MN_SET_VERTEX_COLOR, 2);
        a_getlocal(&a, t_q); a_pushbyte(&a, 2); a_pushint(&a, 0xE7E7E1); a_callpropvoid(&a, MN_SET_VERTEX_COLOR, 2);
        a_getlocal(&a, t_q); a_pushbyte(&a, 3); a_pushint(&a, 0xE7E7E1); a_callpropvoid(&a, MN_SET_VERTEX_COLOR, 2);
        a_findproperty(&a, MN_PX_BG_LAYER); a_getprop(&a, MN_PX_BG_LAYER);
        a_getlocal(&a, t_q); a_pushbyte(&a, 0); a_callpropvoid(&a, MN_ADD_CHILD_AT, 2);
        if (!apply_splice(b, off, 0, &a, err, err_cap)) goto cleanup;
        if (b->ms < 11) b->ms = 11;
    }

    /* 6. ComicListView.getTownBackgroundAreaX (#65033) */
    b = abc_find_body(&ctx, 65033);
    if (!b || b->ec != 0) { set_err(err, err_cap, "ComicListView.getTownBackgroundAreaX missing"); goto cleanup; }
    {
        asm_free(&a); asm_init(&a, &ctx);
        a_getlocal(&a, 0); a_u8(&a, 0x30); /* pushscope */
        emit_maxrect_prop(&a, MN_X);
        a_findproperty(&a, MN_TOWN_BG_VIEW); a_getprop(&a, MN_TOWN_BG_VIEW);
        a_getprop(&a, MN_SIZE); a_getprop(&a, MN_WIDTH);
        a_pushdbl(&a, 1080.0); a_sub(&a); a_pushdbl(&a, 2.0); a_div(&a);
        a_add(&a); a_convert_d(&a); a_retv(&a);
        if (!asm_finish(&a)) { set_err(err, err_cap, "assembler error patching 65033"); goto cleanup; }
        uint8_t *nc = (uint8_t *)malloc(a.code.len);
        if (!nc) { set_err(err, err_cap, "OOM"); goto cleanup; }
        memcpy(nc, a.code.data, a.code.len);
        body_replace_code(b, nc, a.code.len);
        if (b->ms < 4) b->ms = 4;
    }

    /* 7. MessageWindowView.run (#78521) */
    b = abc_find_body(&ctx, 78521);
    if (!b || b->ec != 0) { set_err(err, err_cap, "MessageWindowView.run missing"); goto cleanup; }
    {
        buf_t pat = {0};
        buf_push(&pat, 0x5E); buf_append_u30(&pat, MN_BG_LAYER);
        buf_push(&pat, 0x66); buf_append_u30(&pat, MN_BG_LAYER);
        buf_push(&pat, 0x5E); buf_append_u30(&pat, MN_MSG_WINDOW);
        buf_push(&pat, 0x66); buf_append_u30(&pat, MN_MSG_WINDOW);
        buf_push(&pat, 0x4F); buf_append_u30(&pat, MN_ADD_CHILD); buf_push(&pat, 0x01);
        int f = find_unique_pattern(b->code, b->code_len, pat.data, pat.len, &off,
                                    "MessageWindowView.run addChild", err, err_cap);
        size_t plen = pat.len;
        buf_free(&pat);
        if (!f) goto cleanup;

        uint32_t tmp = b->lc++;
        asm_free(&a); asm_init(&a, &ctx);
        a_findproperty(&a, MN_MSG_WINDOW); a_getprop(&a, MN_MSG_WINDOW);
        a_getprop(&a, MN_NUM_CHILDREN); a_pushbyte(&a, 1); a_br(&a, 0x15, "mw_done");
        a_findproperty(&a, MN_MSG_WINDOW); a_getprop(&a, MN_MSG_WINDOW);
        a_pushbyte(&a, 0); a_callprop(&a, MN_GET_CHILD_AT, 1); a_setlocal(&a, tmp);
        a_getlocal(&a, tmp); emit_maxrect_prop(&a, MN_X); a_initprop(&a, MN_X);
        a_getlocal(&a, tmp); emit_maxrect_prop(&a, MN_WIDTH); a_initprop(&a, MN_WIDTH);
        a_label(&a, "mw_done");
        if (!apply_splice(b, off + plen, 0, &a, err, err_cap)) goto cleanup;
        if (b->ms < 11) b->ms = 11;
    }

    /* 8. StoryBackgroundView.change (#78260): fill outer backdrop with dark and fade crisp 6x bg edges to dark */
    b = abc_find_body(&ctx, 78260);
    if (!b || b->ec != 0 || b->code_len == 0 || b->code[b->code_len - 1] != 0x47) {
        set_err(err, err_cap, "StoryBackgroundView.change signature mismatch");
        goto cleanup;
    }
    {
        uint32_t t_img = b->lc, t_q = b->lc + 1, t_left = b->lc + 2, t_right = b->lc + 3;
        b->lc += 4;
        asm_free(&a); asm_init(&a, &ctx);
        a_getlocal(&a, 4); a_getprop(&a, 41); a_pushbyte(&a, 0); a_br(&a, 0x14, "sb_hide");
        a_findproperty(&a, MN_STORY_IMAGE); a_getprop(&a, MN_STORY_IMAGE); a_setlocal(&a, t_img);
        a_findproperty(&a, MN_LAYER); a_getprop(&a, MN_LAYER);
        a_getprop(&a, MN_NUM_CHILDREN); a_pushbyte(&a, 4); a_br(&a, 0x18, "sb_reuse");
        a_findpropstrict(&a, MN_QUAD); a_pushdbl(&a, 100.0); a_pushdbl(&a, 100.0); a_pushint(&a, 0x0A0E14);
        a_constructprop(&a, MN_QUAD, 3); a_coerce(&a, MN_QUAD); a_setlocal(&a, t_q);
        a_findproperty(&a, MN_LAYER); a_getprop(&a, MN_LAYER); a_getlocal(&a, t_q); a_pushbyte(&a, 0); a_callpropvoid(&a, MN_ADD_CHILD_AT, 2);
        a_findpropstrict(&a, MN_QUAD); a_pushdbl(&a, 220.0); a_pushdbl(&a, 100.0); a_pushint(&a, 0x0A0E14);
        a_constructprop(&a, MN_QUAD, 3); a_coerce(&a, MN_QUAD); a_setlocal(&a, t_q);
        a_getlocal(&a, t_q); a_pushbyte(&a, 0); a_pushdbl(&a, 1.0); a_callpropvoid(&a, MN_SET_VERTEX_ALPHA, 2);
        a_getlocal(&a, t_q); a_pushbyte(&a, 1); a_pushdbl(&a, 0.0); a_callpropvoid(&a, MN_SET_VERTEX_ALPHA, 2);
        a_getlocal(&a, t_q); a_pushbyte(&a, 2); a_pushdbl(&a, 1.0); a_callpropvoid(&a, MN_SET_VERTEX_ALPHA, 2);
        a_getlocal(&a, t_q); a_pushbyte(&a, 3); a_pushdbl(&a, 0.0); a_callpropvoid(&a, MN_SET_VERTEX_ALPHA, 2);
        a_findproperty(&a, MN_LAYER); a_getprop(&a, MN_LAYER); a_getlocal(&a, t_q); a_callpropvoid(&a, MN_ADD_CHILD, 1);
        a_findpropstrict(&a, MN_QUAD); a_pushdbl(&a, 220.0); a_pushdbl(&a, 100.0); a_pushint(&a, 0x0A0E14);
        a_constructprop(&a, MN_QUAD, 3); a_coerce(&a, MN_QUAD); a_setlocal(&a, t_q);
        a_getlocal(&a, t_q); a_pushbyte(&a, 0); a_pushdbl(&a, 0.0); a_callpropvoid(&a, MN_SET_VERTEX_ALPHA, 2);
        a_getlocal(&a, t_q); a_pushbyte(&a, 1); a_pushdbl(&a, 1.0); a_callpropvoid(&a, MN_SET_VERTEX_ALPHA, 2);
        a_getlocal(&a, t_q); a_pushbyte(&a, 2); a_pushdbl(&a, 0.0); a_callpropvoid(&a, MN_SET_VERTEX_ALPHA, 2);
        a_getlocal(&a, t_q); a_pushbyte(&a, 3); a_pushdbl(&a, 1.0); a_callpropvoid(&a, MN_SET_VERTEX_ALPHA, 2);
        a_findproperty(&a, MN_LAYER); a_getprop(&a, MN_LAYER); a_getlocal(&a, t_q); a_callpropvoid(&a, MN_ADD_CHILD, 1);
        a_label(&a, "sb_reuse");
        a_findproperty(&a, MN_LAYER); a_getprop(&a, MN_LAYER); a_pushbyte(&a, 0); a_callprop(&a, MN_GET_CHILD_AT, 1); a_setlocal(&a, t_q);
        a_getlocal(&a, t_q); emit_maxrect_prop(&a, MN_X); a_initprop(&a, MN_X);
        a_getlocal(&a, t_q); emit_maxrect_prop(&a, MN_Y); a_initprop(&a, MN_Y);
        a_getlocal(&a, t_q); emit_maxrect_prop(&a, MN_WIDTH); a_initprop(&a, MN_WIDTH);
        a_getlocal(&a, t_q); emit_maxrect_prop(&a, MN_HEIGHT); a_initprop(&a, MN_HEIGHT);
        a_getlocal(&a, t_q); a_pushtrue(&a); a_initprop(&a, MN_VISIBLE);
        a_getlocal(&a, t_img); a_getprop(&a, MN_X); a_convert_d(&a);
        a_getlocal(&a, t_img); a_getprop(&a, MN_WIDTH); a_convert_d(&a); a_pushdbl(&a, 0.5); a_mul(&a); a_sub(&a); a_setlocal(&a, t_left);
        a_getlocal(&a, t_img); a_getprop(&a, MN_X); a_convert_d(&a);
        a_getlocal(&a, t_img); a_getprop(&a, MN_WIDTH); a_convert_d(&a); a_pushdbl(&a, 0.5); a_mul(&a); a_add(&a); a_setlocal(&a, t_right);
        a_findproperty(&a, MN_LAYER); a_getprop(&a, MN_LAYER); a_pushbyte(&a, 2); a_callprop(&a, MN_GET_CHILD_AT, 1); a_setlocal(&a, t_q);
        a_getlocal(&a, t_left); emit_maxrect_prop(&a, MN_X); a_convert_d(&a); a_br(&a, 0x17, "sb_show_l");
        a_getlocal(&a, t_q); a_pushfalse(&a); a_initprop(&a, MN_VISIBLE);
        a_br(&a, 0x10, "sb_check_r");
        a_label(&a, "sb_show_l");
        a_getlocal(&a, t_q); a_getlocal(&a, t_left); a_pushdbl(&a, 2.0); a_sub(&a); a_initprop(&a, MN_X);
        a_getlocal(&a, t_q); a_getlocal(&a, t_img); a_getprop(&a, MN_Y); a_initprop(&a, MN_Y);
        a_getlocal(&a, t_q); a_pushdbl(&a, 220.0); a_initprop(&a, MN_WIDTH);
        a_getlocal(&a, t_q); a_getlocal(&a, t_img); a_getprop(&a, MN_HEIGHT); a_initprop(&a, MN_HEIGHT);
        a_getlocal(&a, t_q); a_pushtrue(&a); a_initprop(&a, MN_VISIBLE);
        a_label(&a, "sb_check_r");
        a_findproperty(&a, MN_LAYER); a_getprop(&a, MN_LAYER); a_pushbyte(&a, 3); a_callprop(&a, MN_GET_CHILD_AT, 1); a_setlocal(&a, t_q);
        emit_maxrect_prop(&a, MN_X); a_convert_d(&a); emit_maxrect_prop(&a, MN_WIDTH); a_convert_d(&a); a_add(&a);
        a_getlocal(&a, t_right); a_br(&a, 0x17, "sb_show_r");
        a_getlocal(&a, t_q); a_pushfalse(&a); a_initprop(&a, MN_VISIBLE);
        a_br(&a, 0x10, "sb_done");
        a_label(&a, "sb_show_r");
        a_getlocal(&a, t_q); a_getlocal(&a, t_right); a_pushdbl(&a, 218.0); a_sub(&a); a_initprop(&a, MN_X);
        a_getlocal(&a, t_q); a_getlocal(&a, t_img); a_getprop(&a, MN_Y); a_initprop(&a, MN_Y);
        a_getlocal(&a, t_q); a_pushdbl(&a, 220.0); a_initprop(&a, MN_WIDTH);
        a_getlocal(&a, t_q); a_getlocal(&a, t_img); a_getprop(&a, MN_HEIGHT); a_initprop(&a, MN_HEIGHT);
        a_getlocal(&a, t_q); a_pushtrue(&a); a_initprop(&a, MN_VISIBLE);
        a_br(&a, 0x10, "sb_done");
        a_label(&a, "sb_hide");
        a_findproperty(&a, MN_LAYER); a_getprop(&a, MN_LAYER);
        a_getprop(&a, MN_NUM_CHILDREN); a_pushbyte(&a, 4); a_br(&a, 0x15, "sb_done");
        a_findproperty(&a, MN_LAYER); a_getprop(&a, MN_LAYER); a_pushbyte(&a, 0); a_callprop(&a, MN_GET_CHILD_AT, 1); a_pushfalse(&a); a_initprop(&a, MN_VISIBLE);
        a_findproperty(&a, MN_LAYER); a_getprop(&a, MN_LAYER); a_pushbyte(&a, 2); a_callprop(&a, MN_GET_CHILD_AT, 1); a_pushfalse(&a); a_initprop(&a, MN_VISIBLE);
        a_findproperty(&a, MN_LAYER); a_getprop(&a, MN_LAYER); a_pushbyte(&a, 3); a_callprop(&a, MN_GET_CHILD_AT, 1); a_pushfalse(&a); a_initprop(&a, MN_VISIBLE);
        a_label(&a, "sb_done");
        if (!apply_splice(b, b->code_len - 1, 0, &a, err, err_cap)) goto cleanup;
        if (b->ms < 8) b->ms = 8;
    }

    /* 9. EncyclopediaTopView.run (#65466) */
    b = abc_find_body(&ctx, 65466);
    if (!b || b->ec != 0) { set_err(err, err_cap, "EncyclopediaTopView.run missing"); goto cleanup; }
    {
        buf_t pat = {0};
        buf_push(&pat, 0x5E); buf_append_u30(&pat, MN_TEMPLATE_VIEW);
        buf_push(&pat, 0x66); buf_append_u30(&pat, MN_TEMPLATE_VIEW);
        buf_push(&pat, 0x66); buf_append_u30(&pat, MN_BG_LAYER);
        buf_push(&pat, 0xD1); buf_push(&pat, 0x24); buf_push(&pat, 0x00);
        buf_push(&pat, 0x4F); buf_append_u30(&pat, MN_ADD_CHILD_AT); buf_push(&pat, 0x02);
        int f = find_unique_pattern(b->code, b->code_len, pat.data, pat.len, &off,
                                    "EncyclopediaTopView.run top_background addChildAt", err, err_cap);
        size_t plen = pat.len;
        buf_free(&pat);
        if (!f) goto cleanup;

        uint32_t base = b->lc;
        b->lc += 3;
        asm_free(&a); asm_init(&a, &ctx);
        emit_fade_to_dark(&a, 1, LAYER_TPL_BG, base, base + 1, base + 2, 180.0);
        if (!apply_splice(b, off + plen, 0, &a, err, err_cap)) goto cleanup;
        if (b->ms < 13) b->ms = 13;
    }

    /* 10. QuestLikeSceneTemplateView.backgroundImageLoaded (#85216) */
    b = abc_find_body(&ctx, 85216);
    if (!b || b->ec != 0 || b->code_len == 0 || b->code[b->code_len - 1] != 0x47) {
        set_err(err, err_cap, "QuestLikeSceneTemplateView.backgroundImageLoaded signature mismatch");
        goto cleanup;
    }
    {
        uint32_t base = b->lc;
        b->lc += 3;
        asm_free(&a); asm_init(&a, &ctx);
        emit_fade_to_dark(&a, 2, LAYER_BG, base, base + 1, base + 2, 180.0);
        if (!apply_splice(b, b->code_len - 1, 0, &a, err, err_cap)) goto cleanup;
        if (b->ms < 8) b->ms = 8;
    }

    /* 11. TitleView.run (#79080): dark backdrop + fade 1440px keyVisualAnimation edges to dark */
    b = abc_find_body(&ctx, 79080);
    if (!b || b->ec != 0) { set_err(err, err_cap, "TitleView.run missing"); goto cleanup; }
    {
        buf_t pat = {0};
        buf_push(&pat, 0x5E); buf_append_u30(&pat, MN_BG_LAYER);
        buf_push(&pat, 0x66); buf_append_u30(&pat, MN_BG_LAYER);
        buf_push(&pat, 0x5E); buf_append_u30(&pat, MN_KEY_VISUAL);
        buf_push(&pat, 0x66); buf_append_u30(&pat, MN_KEY_VISUAL);
        buf_push(&pat, 0x4F); buf_append_u30(&pat, MN_ADD_CHILD); buf_push(&pat, 0x01);
        int f = find_unique_pattern(b->code, b->code_len, pat.data, pat.len, &off,
                                    "TitleView.run keyVisualAnimation addChild", err, err_cap);
        size_t plen = pat.len;
        buf_free(&pat);
        if (!f) goto cleanup;

        uint32_t t_q = b->lc++;
        asm_free(&a); asm_init(&a, &ctx);
        emit_fade_to_dark_rect_grad(&a, -180.0, 1260.0, LAYER_BG, t_q, 110.0, 0x114A82, 0x2B385C);
        if (!apply_splice(b, off + plen, 0, &a, err, err_cap)) goto cleanup;
        if (b->ms < 10) b->ms = 10;
    }

    /* 12. QuestLikeSceneTemplateView.pixelArtBackgroundLoaded (#85218) */
    b = abc_find_body(&ctx, 85218);
    if (!b || b->ec != 0 || b->code_len == 0 || b->code[b->code_len - 1] != 0x47) {
        set_err(err, err_cap, "QuestLikeSceneTemplateView.pixelArtBackgroundLoaded signature mismatch");
        goto cleanup;
    }
    {
        uint32_t base = b->lc; b->lc += 3;
        asm_free(&a); asm_init(&a, &ctx);
        emit_fade_to_dark(&a, 2, LAYER_BG, base, base + 1, base + 2, 220.0);
        if (!apply_splice(b, b->code_len - 1, 0, &a, err, err_cap)) goto cleanup;
        if (b->ms < 8) b->ms = 8;
    }

    /* 13. ShopLikeSceneTemplateView.backgroundImageLoaded (#85256) */
    b = abc_find_body(&ctx, 85256);
    if (!b || b->ec != 0 || b->code_len == 0 || b->code[b->code_len - 1] != 0x47) {
        set_err(err, err_cap, "ShopLikeSceneTemplateView.backgroundImageLoaded signature mismatch");
        goto cleanup;
    }
    {
        uint32_t base = b->lc; b->lc += 3;
        asm_free(&a); asm_init(&a, &ctx);
        emit_fade_to_dark(&a, 2, LAYER_TPL_BG, base, base + 1, base + 2, 220.0);
        if (!apply_splice(b, b->code_len - 1, 0, &a, err, err_cap)) goto cleanup;
        if (b->ms < 8) b->ms = 8;
    }

    /* 14. RichShopBackgroundView.backgroundAnimationLoaded (#85266) */
    b = abc_find_body(&ctx, 85266);
    if (!b || b->ec != 0) { set_err(err, err_cap, "RichShopBackgroundView missing"); goto cleanup; }
    {
        buf_t pat = {0};
        buf_push(&pat, 0x5E); buf_append_u30(&pat, MN_BG_LAYER);
        buf_push(&pat, 0x66); buf_append_u30(&pat, MN_BG_LAYER);
        buf_push(&pat, 0xD1); buf_push(&pat, 0x24); buf_push(&pat, 0x00);
        buf_push(&pat, 0x4F); buf_append_u30(&pat, MN_ADD_CHILD_AT); buf_push(&pat, 0x02);
        int f = find_unique_pattern(b->code, b->code_len, pat.data, pat.len, &off,
                                    "RichShopBackgroundView addChildAt", err, err_cap);
        size_t plen = pat.len; buf_free(&pat); if (!f) goto cleanup;
        uint32_t t_q = b->lc++;
        asm_free(&a); asm_init(&a, &ctx);
        emit_fade_to_dark_rect(&a, -180.0, 1260.0, LAYER_BG, t_q, 220.0);
        if (!apply_splice(b, off + plen, 0, &a, err, err_cap)) goto cleanup;
        if (b->ms < 10) b->ms = 10;
    }

    /* 15. ShopLikeSceneTemplateView.run (#85242) */
    b = abc_find_body(&ctx, 85242);
    if (!b || b->ec != 0) { set_err(err, err_cap, "ShopLikeSceneTemplateView.run missing"); goto cleanup; }
    {
        buf_t pat = {0};
        buf_push(&pat, 0x5E); buf_append_u30(&pat, MN_TEMPLATE_VIEW);
        buf_push(&pat, 0x66); buf_append_u30(&pat, MN_TEMPLATE_VIEW);
        buf_push(&pat, 0x66); buf_append_u30(&pat, MN_BG_LAYER);
        buf_push(&pat, 0x62); buf_push(&pat, 0x0B);
        buf_push(&pat, 0x4F); buf_append_u30(&pat, MN_ADD_CHILD); buf_push(&pat, 0x01);
        int f = find_unique_pattern(b->code, b->code_len, pat.data, pat.len, &off,
                                    "ShopLikeSceneTemplateView.run bg addChild", err, err_cap);
        size_t plen = pat.len; buf_free(&pat); if (!f) goto cleanup;
        uint32_t t_q = b->lc++;
        asm_free(&a); asm_init(&a, &ctx);
        emit_fade_to_dark_rect(&a, -180.0, 1260.0, LAYER_TPL_BG, t_q, 220.0);
        if (!apply_splice(b, off + plen, 0, &a, err, err_cap)) goto cleanup;
        if (b->ms < 10) b->ms = 10;
    }

    /* 16 & 17. Centered templateView.backgroundLayer images in local1 */
    {
        static const struct { uint32_t mid; const char *lbl; double inset; double fade_w; } specs[] = {
            { 68243, "EventTopSceneView.run",          180.0, 200.0 },
            { 68048, "SideStoryEventSelectView.run",   180.0, 200.0 },
            { 63377, "EpisodeCharacterSelectView.run",   0.0, 220.0 },
            { 64797, "CharacterQuestSelectView.run",     0.0, 220.0 },
            { 64843, "CharacterVoiceSceneView.run",      0.0, 220.0 },
        };
        buf_t pat = {0};
        buf_push(&pat, 0x5E); buf_append_u30(&pat, MN_TEMPLATE_VIEW);
        buf_push(&pat, 0x66); buf_append_u30(&pat, MN_TEMPLATE_VIEW);
        buf_push(&pat, 0x66); buf_append_u30(&pat, MN_BG_LAYER);
        buf_push(&pat, 0xD1);
        buf_push(&pat, 0x4F); buf_append_u30(&pat, MN_ADD_CHILD); buf_push(&pat, 0x01);
        for (size_t i = 0; i < sizeof(specs) / sizeof(specs[0]); i++) {
            b = abc_find_body(&ctx, specs[i].mid);
            if (!b || b->ec != 0) { buf_free(&pat); set_err(err, err_cap, "%s missing", specs[i].lbl); goto cleanup; }
            int f = find_unique_pattern(b->code, b->code_len, pat.data, pat.len, &off, specs[i].lbl, err, err_cap);
            if (!f) { buf_free(&pat); goto cleanup; }
            uint32_t base = b->lc; b->lc += 3;
            asm_free(&a); asm_init(&a, &ctx);
            if (specs[i].inset > 0.0)
                emit_fade_to_dark_inset(&a, 1, LAYER_TPL_BG, base, base + 1, base + 2, specs[i].inset, specs[i].fade_w);
            else
                emit_fade_to_dark(&a, 1, LAYER_TPL_BG, base, base + 1, base + 2, specs[i].fade_w);
            if (!apply_splice(b, off + pat.len, 0, &a, err, err_cap)) { buf_free(&pat); goto cleanup; }
            if (b->ms < 11) b->ms = 11;
        }
        buf_free(&pat);
    }

    /* 18. MultiBattleRoomView.run (#61247) & PartySelectView.run (#74913) */
    {
        static const struct { uint32_t mid; const char *lbl; } specs[] = {
            { 61247, "MultiBattleRoomView.run" },
            { 74913, "PartySelectView.run" },
        };
        buf_t pat = {0};
        buf_push(&pat, 0x5E); buf_append_u30(&pat, MN_LOCAL_LAYER);
        buf_push(&pat, 0x66); buf_append_u30(&pat, MN_LOCAL_LAYER);
        buf_push(&pat, 0xD1); buf_push(&pat, 0x24); buf_push(&pat, 0x00);
        buf_push(&pat, 0x4F); buf_append_u30(&pat, MN_ADD_CHILD_AT); buf_push(&pat, 0x02);
        for (size_t i = 0; i < sizeof(specs) / sizeof(specs[0]); i++) {
            b = abc_find_body(&ctx, specs[i].mid);
            if (!b || b->ec != 0) { buf_free(&pat); set_err(err, err_cap, "%s missing", specs[i].lbl); goto cleanup; }
            int f = find_unique_pattern(b->code, b->code_len, pat.data, pat.len, &off, specs[i].lbl, err, err_cap);
            if (!f) { buf_free(&pat); goto cleanup; }
            uint32_t base = b->lc; b->lc += 3;
            asm_free(&a); asm_init(&a, &ctx);
            emit_fade_to_dark(&a, 1, LAYER_LOCAL, base, base + 1, base + 2, 220.0);
            if (!apply_splice(b, off + pat.len, 0, &a, err, err_cap)) { buf_free(&pat); goto cleanup; }
            if (b->ms < 13) b->ms = 13;
        }
        buf_free(&pat);
    }

    /* 19. CharacterInformationView.run (#64759) */
    b = abc_find_body(&ctx, 64759);
    if (!b || b->ec != 0) { set_err(err, err_cap, "CharacterInformationView missing"); goto cleanup; }
    {
        buf_t pat = {0};
        buf_push(&pat, 0x5E); buf_append_u30(&pat, MN_LOCAL_LAYER);
        buf_push(&pat, 0x66); buf_append_u30(&pat, MN_LOCAL_LAYER);
        buf_push(&pat, 0xD1);
        buf_push(&pat, 0x4F); buf_append_u30(&pat, MN_ADD_CHILD); buf_push(&pat, 0x01);
        int f = find_unique_pattern(b->code, b->code_len, pat.data, pat.len, &off,
                                    "CharacterInformationView.run bg", err, err_cap);
        size_t plen = pat.len; buf_free(&pat); if (!f) goto cleanup;
        uint32_t t_q = b->lc++;
        asm_free(&a); asm_init(&a, &ctx);
        emit_fade_to_dark_rect(&a, -180.0, 1260.0, LAYER_LOCAL, t_q, 220.0);
        if (!apply_splice(b, off + plen, 0, &a, err, err_cap)) goto cleanup;
        if (b->ms < 10) b->ms = 10;
    }

    /* 20. PlayerProfileView.run (#75447) */
    b = abc_find_body(&ctx, 75447);
    if (!b || b->ec != 0) { set_err(err, err_cap, "PlayerProfileView missing"); goto cleanup; }
    {
        buf_t pat = {0};
        buf_push(&pat, 0x5E); buf_append_u30(&pat, MN_BG_LAYER);
        buf_push(&pat, 0x66); buf_append_u30(&pat, MN_BG_LAYER);
        buf_push(&pat, 0x5E); buf_append_u30(&pat, MN_BG_OBJ);
        buf_push(&pat, 0x66); buf_append_u30(&pat, MN_BG_OBJ);
        buf_push(&pat, 0x4F); buf_append_u30(&pat, MN_ADD_CHILD); buf_push(&pat, 0x01);
        int f = find_unique_pattern(b->code, b->code_len, pat.data, pat.len, &off,
                                    "PlayerProfileView.run bg", err, err_cap);
        size_t plen = pat.len; buf_free(&pat); if (!f) goto cleanup;
        uint32_t t_img = b->lc, t_b = b->lc + 1; b->lc += 4;
        asm_free(&a); asm_init(&a, &ctx);
        a_findproperty(&a, MN_BG_OBJ); a_getprop(&a, MN_BG_OBJ); a_setlocal(&a, t_img);
        emit_fade_to_dark(&a, t_img, LAYER_BG, t_b, t_b + 1, t_b + 2, 220.0);
        if (!apply_splice(b, off + plen, 0, &a, err, err_cap)) goto cleanup;
        if (b->ms < 12) b->ms = 12;
    }

    /* 21. 1440px (x=-180) event top/quest select views on templateView.backgroundLayer */
    {
        static const struct { uint32_t mid; int kind; uint32_t prop; uint8_t reg; const char *lbl; } evs[] = {
            { 66624, 0, 0,              0,    "AdventEventQuestSelectView" },
            { 66683, 1, MN_BG_ANIM,     0,    "CarnivalEventFolderSelectView" },
            { 66807, 1, MN_BG_ANIM,     0,    "CarnivalEventQuestSelectView" },
            { 67358, 2, 0,              0xD2, "RaidEventTopView" },
            { 67428, 1, MN_BG_BLUR_IMG, 0,    "RankingEventQuestSelectView" },
            { 67532, 3, MN_BG_ANIM,     0xD3, "RushEventQuestSelectView" },
            { 67800, 3, MN_BG_ANIM,     0xD2, "RushEventTopView" },
            { 67970, 3, MN_BG_ANIM,     0xD2, "ScoreAttackEventQuestSelectView" },
            { 68106, 1, MN_BG_ANIM,     0,    "SoloTimeAttackEventQuestSelectView" },
            { 68333, 1, MN_BG_ANIM,     0,    "WorldStoryEventQuestSelectBaseView" },
        };
        for (size_t i = 0; i < sizeof(evs) / sizeof(evs[0]); i++) {
            b = abc_find_body(&ctx, evs[i].mid);
            if (!b || b->ec != 0) { set_err(err, err_cap, "%s missing", evs[i].lbl); goto cleanup; }
            buf_t pat = {0};
            if (evs[i].kind == 0) {
                buf_push(&pat, 0x5E); buf_append_u30(&pat, MN_TEMPLATE_VIEW);
                buf_push(&pat, 0x66); buf_append_u30(&pat, MN_TEMPLATE_VIEW);
                buf_push(&pat, 0x66); buf_append_u30(&pat, MN_BG_LAYER);
                buf_push(&pat, 0xD3); buf_push(&pat, 0x4F); buf_append_u30(&pat, MN_ADD_CHILD); buf_push(&pat, 0x01);
            } else if (evs[i].kind == 1) {
                buf_push(&pat, 0x5E); buf_append_u30(&pat, MN_TEMPLATE_VIEW);
                buf_push(&pat, 0x66); buf_append_u30(&pat, MN_TEMPLATE_VIEW);
                buf_push(&pat, 0x66); buf_append_u30(&pat, MN_BG_LAYER);
                buf_push(&pat, 0x5E); buf_append_u30(&pat, evs[i].prop);
                buf_push(&pat, 0x66); buf_append_u30(&pat, evs[i].prop);
                buf_push(&pat, 0x4F); buf_append_u30(&pat, MN_ADD_CHILD); buf_push(&pat, 0x01);
            } else if (evs[i].kind == 2) {
                buf_push(&pat, evs[i].reg);
                buf_push(&pat, 0x66); buf_append_u30(&pat, MN_BG_LAYER);
                buf_push(&pat, 0x62); buf_push(&pat, 0x04);
                buf_push(&pat, 0x4F); buf_append_u30(&pat, MN_ADD_CHILD); buf_push(&pat, 0x01);
            } else {
                buf_push(&pat, evs[i].reg);
                buf_push(&pat, 0x66); buf_append_u30(&pat, MN_BG_LAYER);
                buf_push(&pat, 0x5E); buf_append_u30(&pat, evs[i].prop);
                buf_push(&pat, 0x66); buf_append_u30(&pat, evs[i].prop);
                buf_push(&pat, 0x4F); buf_append_u30(&pat, MN_ADD_CHILD); buf_push(&pat, 0x01);
            }
            int f = find_unique_pattern(b->code, b->code_len, pat.data, pat.len, &off, evs[i].lbl, err, err_cap);
            size_t plen = pat.len; buf_free(&pat); if (!f) goto cleanup;
            uint32_t t_q = b->lc++;
            asm_free(&a); asm_init(&a, &ctx);
            emit_fade_to_dark_rect(&a, -180.0, 1260.0, LAYER_TPL_BG, t_q, 220.0);
            if (!apply_splice(b, off + plen, 0, &a, err, err_cap)) goto cleanup;
            if (b->ms < 10) b->ms = 10;
        }
    }

    /* 22. Widescreen UI scaling (applied when maxRect.width > 1200) */
    const double ui_scale = 1.45;

    /* 23. HomeRankPointGaugeView.run (#72312): scale rank circle + name 1.45x */
    b = abc_find_body(&ctx, 72312);
    if (!b || b->ec != 0 || b->code_len == 0 || b->code[b->code_len - 1] != 0x47) {
        set_err(err, err_cap, "HomeRankPointGaugeView.run signature mismatch");
        goto cleanup;
    }
    {
        asm_free(&a); asm_init(&a, &ctx);
        emit_if_widescreen(&a, "hrpg_skip");
        a_findproperty(&a, MN_LAYOUT); a_getprop(&a, MN_LAYOUT); a_pushdbl(&a, ui_scale); a_initprop(&a, MN_SCALE);
        a_label(&a, "hrpg_skip");
        if (!apply_splice(b, b->code_len - 1, 0, &a, err, err_cap)) goto cleanup;
        if (b->ms < 10) b->ms = 10;
    }

    /* 25. PauseButtonView (#60892): scale in-game pause button 1.5x
       Note: PauseButtonView has no this.maxRect field; local 6 holds param1.globalLogic.getMaxRect(). */
    b = abc_find_body(&ctx, 60892);
    if (!b || b->ec != 0) { set_err(err, err_cap, "PauseButtonView missing"); goto cleanup; }
    {
        const double pause_scale = 1.5;
        buf_t pat = {0};
        buf_push(&pat, 0x5E); buf_append_u30(&pat, 49865);
        buf_push(&pat, 0x62); buf_push(&pat, 0x07);
        buf_push(&pat, 0x68); buf_append_u30(&pat, 49865);
        int f = find_unique_pattern(b->code, b->code_len, pat.data, pat.len, &off,
                                    "PauseButtonView buttonAnimation", err, err_cap);
        size_t plen = pat.len; buf_free(&pat); if (!f) goto cleanup;
        asm_free(&a); asm_init(&a, &ctx);
        a_getlocal(&a, 6); a_getprop(&a, MN_WIDTH); a_convert_d(&a); a_pushdbl(&a, 1200.0); a_br(&a, 0x15, "pb_skip"); /* iflt */
        a_findproperty(&a, MN_LAYER); a_getprop(&a, MN_LAYER); a_pushdbl(&a, pause_scale); a_initprop(&a, MN_SCALE);
        a_findproperty(&a, MN_LAYER); a_getprop(&a, MN_LAYER);
        a_getlocal(&a, 6); a_getprop(&a, MN_X); a_convert_d(&a); a_pushdbl(&a, 1.0 - pause_scale); a_mul(&a); a_initprop(&a, MN_X);
        a_findproperty(&a, MN_LAYER); a_getprop(&a, MN_LAYER);
        a_pushdbl(&a, 113.0 * (1.0 - pause_scale) + 18.0); a_initprop(&a, MN_Y);
        a_label(&a, "pb_skip");
        if (!apply_splice(b, off + plen, 0, &a, err, err_cap)) goto cleanup;
        if (b->ms < 8) b->ms = 8;
    }

    /* 26. StoryQuestView.run (#78246): scale Skip button 1.45x right-aligned */
    b = abc_find_body(&ctx, 78246);
    if (!b || b->ec != 0) { set_err(err, err_cap, "StoryQuestView.run missing"); goto cleanup; }
    {
        buf_t pat = {0};
        buf_push(&pat, 0x46); buf_append_u30(&pat, 60320); buf_push(&pat, 0x02);
        buf_push(&pat, 0x80); buf_append_u30(&pat, 60317);
        buf_push(&pat, 0x4F); buf_append_u30(&pat, 60321); buf_push(&pat, 0x02);
        size_t found_at = SIZE_MAX;
        for (size_t i = 0; i + pat.len <= b->code_len; i++) {
            if (memcmp(b->code + i, pat.data, pat.len) == 0) { found_at = i; break; }
        }
        size_t plen = pat.len; buf_free(&pat);
        if (found_at == SIZE_MAX) { set_err(err, err_cap, "StoryQuestView skip_button constraint missing"); goto cleanup; }
        uint32_t t_obj = b->lc, t_w = b->lc + 1; b->lc += 2;
        asm_free(&a); asm_init(&a, &ctx);
        emit_if_widescreen(&a, "sqsk_skip");
        a_findproperty(&a, MN_SKIP_BTN_CTR); a_getprop(&a, MN_SKIP_BTN_CTR); a_setlocal(&a, t_obj);
        emit_scale_right_anchored_local(&a, t_obj, ui_scale, t_w);
        a_label(&a, "sqsk_skip");
        if (!apply_splice(b, found_at + plen, 0, &a, err, err_cap)) goto cleanup;
        if (b->ms < 13) b->ms = 13;
    }

    /* 27. GachaBallMovieView.run (#70442) & TutorialGachaBallMovieView.run (#79132) */
    {
        int iok = 1;
        uint32_t i1080 = abc_int_idx(&ctx, 1080, &iok);
        if (!iok) { set_err(err, err_cap, "OOM"); goto cleanup; }
        buf_t pat = {0};
        buf_push(&pat, 0xD2); buf_push(&pat, 0xD2);
        buf_push(&pat, 0x66); buf_append_u30(&pat, MN_X);
        buf_push(&pat, 0x5E); buf_append_u30(&pat, MN_MAX_RECT);
        buf_push(&pat, 0x66); buf_append_u30(&pat, MN_MAX_RECT);
        buf_push(&pat, 0x66); buf_append_u30(&pat, MN_RIGHT);
        buf_push(&pat, 0x2D); buf_append_u30(&pat, i1080);
        buf_push(&pat, 0xA1); buf_push(&pat, 0xA0); buf_push(&pat, 0x75);
        buf_push(&pat, 0x68); buf_append_u30(&pat, MN_X);

        static const struct { uint32_t mid; int count; const char *lbl; } gs[] = {
            { 70442, 2, "GachaBallMovieView" },
            { 79132, 1, "TutorialGachaBallMovieView" },
        };
        for (size_t g = 0; g < sizeof(gs) / sizeof(gs[0]); g++) {
            b = abc_find_body(&ctx, gs[g].mid);
            if (!b || b->ec != 0) { buf_free(&pat); set_err(err, err_cap, "%s missing", gs[g].lbl); goto cleanup; }
            uint32_t t_w = b->lc++;
            size_t sfrom = 0;
            for (int k = 0; k < gs[g].count; k++) {
                size_t found_at = SIZE_MAX;
                for (size_t i = sfrom; i + pat.len <= b->code_len; i++) {
                    if (memcmp(b->code + i, pat.data, pat.len) == 0) { found_at = i; break; }
                }
                if (found_at == SIZE_MAX) { buf_free(&pat); set_err(err, err_cap, "%s skip #%d missing", gs[g].lbl, k); goto cleanup; }
                asm_free(&a); asm_init(&a, &ctx);
                emit_if_widescreen(&a, "gcsk_skip");
                emit_scale_right_anchored_local(&a, 2, ui_scale, t_w);
                a_label(&a, "gcsk_skip");
                if (!apply_splice(b, found_at + pat.len, 0, &a, err, err_cap)) { buf_free(&pat); goto cleanup; }
                sfrom = found_at + pat.len + a.code.len;
            }
            if (b->ms < 10) b->ms = 10;
        }
        buf_free(&pat);
    }

    /* 28. Optimize uncached multi-pass BlurFilter in QuestResultView.run (#75914) & HomeView.run (#71788) */
    {
        static const uint32_t MN_BLUR_FILTER = 56856;
        int dok = 1;
        uint32_t d08 = abc_dbl_idx(&ctx, 0.8, &dok);
        if (!dok) { set_err(err, err_cap, "OOM"); goto cleanup; }
        static const struct { uint32_t mid; uint8_t blur_val; const char *lbl; } bfs[] = {
            { 75914, 5, "QuestResultView" },
            { 71788, 8, "HomeView" },
        };
        for (size_t g = 0; g < sizeof(bfs) / sizeof(bfs[0]); g++) {
            b = abc_find_body(&ctx, bfs[g].mid);
            if (!b || b->ec != 0) { set_err(err, err_cap, "%s missing", bfs[g].lbl); goto cleanup; }
            buf_t pat = {0};
            buf_push(&pat, 0x5D); buf_append_u30(&pat, MN_BLUR_FILTER);
            buf_push(&pat, 0x24); buf_push(&pat, bfs[g].blur_val);
            buf_push(&pat, 0x24); buf_push(&pat, bfs[g].blur_val);
            buf_push(&pat, 0x2F); buf_append_u30(&pat, d08);
            buf_push(&pat, 0x4A); buf_append_u30(&pat, MN_BLUR_FILTER); buf_push(&pat, 0x03);
            size_t found_at = SIZE_MAX;
            for (size_t i = 0; i + pat.len <= b->code_len; i++) {
                if (memcmp(b->code + i, pat.data, pat.len) == 0) { found_at = i; break; }
            }
            if (found_at == SIZE_MAX) {
                buf_free(&pat);
                set_err(err, err_cap, "%s BlurFilter missing", bfs[g].lbl);
                goto cleanup;
            }
            asm_free(&a); asm_init(&a, &ctx);
            a_findpropstrict(&a, MN_BLUR_FILTER);
            a_pushdbl(&a, 1.75);
            a_pushdbl(&a, 1.75);
            a_pushdbl(&a, 0.25);
            a_constructprop(&a, MN_BLUR_FILTER, 3);
            if (!apply_splice(b, found_at, pat.len, &a, err, err_cap)) {
                buf_free(&pat);
                goto cleanup;
            }
            if (b->ms < 6) b->ms = 6;
            buf_free(&pat);
        }
    }

    /* 29. Unlock UpdateTransmission.applyFrameRate (#44500) to 240.0 FPS.
     *     Top.frame (#27699) already uses a getTimer()-based 60 Hz fixed-timestep accumulator. */
    {
        b = abc_find_body(&ctx, 44500);
        if (!b || b->ec != 0 || b->code_len < 62 ||
            b->code[0] != 0xD0 || b->code[1] != 0x30 ||
            b->code[60] != 0x60 || b->code[b->code_len - 1] != 0x47) {
            set_err(err, err_cap, "UpdateTransmission.applyFrameRate signature mismatch");
            goto cleanup;
        }
        asm_free(&a); asm_init(&a, &ctx);
        a_pushdbl(&a, 240.0);
        a_setlocal(&a, 1);
        if (!asm_finish(&a)) { set_err(err, err_cap, "assembler error patching #44500"); goto cleanup; }
        {
            size_t tail_len = b->code_len - 60;
            size_t new_len = 2 + a.code.len + tail_len;
            uint8_t *nc = (uint8_t *)malloc(new_len);
            if (!nc) { set_err(err, err_cap, "OOM"); goto cleanup; }
            memcpy(nc, b->code, 2);
            memcpy(nc + 2, a.code.data, a.code.len);
            memcpy(nc + 2 + a.code.len, b->code + 60, tail_len);
            if (!body_replace_code(b, nc, new_len)) {
                free(nc);
                set_err(err, err_cap, "OOM");
                goto cleanup;
            }
        }
        if (b->ms < 2) b->ms = 2;
    }

    /* 30. Disable Starling.skipUnchangedFrames (#44844) so Starling presents every frame
     *     at 240 FPS instead of skipping frames between Top.frame's 60 Hz logic ticks. */
    {
        static const uint8_t pat_skip[5] = { 0x26, 0x68, 0xD4, 0xA9, 0x02 };
        size_t off = 0;
        b = abc_find_body(&ctx, 44844);
        if (!b || !find_unique_pattern(b->code, b->code_len, pat_skip, sizeof(pat_skip),
                                       &off, "skipUnchangedFrames", err, err_cap)) {
            if (!b) set_err(err, err_cap, "method #44844 not found for skipUnchangedFrames");
            goto cleanup;
        }
        b->code[off] = 0x27; /* pushfalse */
    }

    /* 31. Allow true on-demand streaming in shortened mode:
     *     AssetDownloader.isDownloaded (#28152) normally forces false whenever
     *     getAssetShortenedMode() is shortened, which triggers the 6.9 GB
     *     post-tutorial download dialog. Keep the partial-download check, but
     *     skip the shortened-mode branch so Title/applyLoad accept the starter
     *     install while FileReader stays in shortened (on-demand) mode. */
    {
        static const uint8_t pat_short[12] = {
            0x29, 0x60, 0xBF, 0x19, 0x5E, 0xA4, 0x13, 0x66, 0xA4, 0x13, 0x46, 0xF0
        };
        static const uint8_t pat_tail[6] = {
            0x12, 0x02, 0x00, 0x00, 0x27, 0x48
        };
        b = abc_find_body(&ctx, 28152);
        if (!b || b->code_len < 60 ||
            memcmp(b->code + 26, pat_short, sizeof(pat_short)) != 0 ||
            memcmp(b->code + 54, pat_tail, sizeof(pat_tail)) != 0) {
            set_err(err, err_cap, "AssetDownloader.isDownloaded (#28152) signature mismatch");
            goto cleanup;
        }
        b->code[26] = 0x29; /* pop */
        b->code[27] = 0x27; /* pushfalse */
        memset(b->code + 28, 0x02, 54 - 28); /* nop */
    }

    /* 32. Prevent pausing/slowing down when the window loses focus:
     *     - devConfig.iinit (#4792): set disableApplicationDeactivate = true
     *     - Activity.application_deactivate (#28006) & application_activate (#28007):
     *       return immediately so focus changes don't toggle marker files, call
     *       KGSESSION_PAUSE/RESUME, or trigger ClockInput verification. */
    {
        static const uint8_t pat_deact[7] = { 0x5E, 0xEF, 0x35, 0x27, 0x68, 0xEF, 0x35 };
        size_t off = 0;
        b = abc_find_body(&ctx, 4792);
        if (!b || !find_unique_pattern(b->code, b->code_len, pat_deact, sizeof(pat_deact),
                                       &off, "disableApplicationDeactivate", err, err_cap)) {
            if (!b) set_err(err, err_cap, "method #4792 not found for disableApplicationDeactivate");
            goto cleanup;
        }
        b->code[off + 3] = 0x26; /* pushtrue */
    }
    {
        const uint32_t act_mids[2] = { 28006, 28007 };
        for (int i = 0; i < 2; i++) {
            uint8_t *nc;
            b = abc_find_body(&ctx, act_mids[i]);
            if (!b || b->ec != 0 || b->code_len < 3 ||
                b->code[0] != 0xD0 || b->code[1] != 0x30 ||
                b->code[b->code_len - 1] != 0x47) {
                set_err(err, err_cap, "Activity focus handler signature mismatch");
                goto cleanup;
            }
            nc = (uint8_t *)malloc(1);
            if (!nc) { set_err(err, err_cap, "OOM"); goto cleanup; }
            nc[0] = 0x47; /* returnvoid */
            if (!body_replace_code(b, nc, 1)) {
                free(nc);
                set_err(err, err_cap, "OOM");
                goto cleanup;
            }
        }
    }

    /* Rebuild DoABC tag 323 and splice back into SWF */
    {
        buf_t new_abc = {0};
        if (!abc_rebuild(&ctx, &new_abc)) {
            buf_free(&new_abc);
            set_err(err, err_cap, "OOM rebuilding ABC");
            goto cleanup;
        }
        size_t prefix_len = abc_start - hdr_end;
        size_t new_body_len = prefix_len + new_abc.len;
        size_t new_swf_len = tag_start + 6 + new_body_len + (raw_len - tag_end);
        uint8_t *nr = (uint8_t *)malloc(new_swf_len);
        if (!nr) {
            buf_free(&new_abc);
            set_err(err, err_cap, "OOM allocating patched SWF");
            goto cleanup;
        }
        size_t w = 0;
        memcpy(nr + w, raw, tag_start); w += tag_start;
        write_u16_le(nr + w, (uint16_t)((82U << 6) | 0x3FU)); w += 2;
        write_u32_le(nr + w, (uint32_t)new_body_len); w += 4;
        memcpy(nr + w, raw + hdr_end, prefix_len); w += prefix_len;
        memcpy(nr + w, new_abc.data, new_abc.len); w += new_abc.len;
        memcpy(nr + w, raw + tag_end, raw_len - tag_end); w += (raw_len - tag_end);
        write_u32_le(nr + 4, (uint32_t)new_swf_len);
        buf_free(&new_abc);
        *out_raw = nr;
        *out_len = new_swf_len;
        ok = 1;
    }

cleanup:
    asm_free(&a);
    abc_free(&ctx);
    return ok;
}

/* ------------------------------------------------------------------------- */
/* Public entry points                                                       */
/* ------------------------------------------------------------------------- */

int wf_patch_swf_raw(const uint8_t *src_raw, size_t src_len,
                     uint8_t **out_raw, size_t *out_len,
                     char *err_buf, size_t err_cap) {
    static const uint8_t sig_scale[] = {
        0xd0,0x30,0x5e,0xc7,0xd5,0x01,0x66,0xc7,0xd5,0x01,0x2f,0xa2,0x01,0x0c,0x0b,0x00,0x00,
        0x60,0xf4,0x3e,0x66,0xb0,0x6a,0x48,0x10,0x07,0x00,0x00,0x60,0xf4,0x3e,0x66,0xaf,0x6a,0x48
    };
    static const uint8_t sig_noswap[] = {
        0xd1,0xd2,0xaf,0x12,0x09,0x00,0x00,0xd2,0x74,0xd7,0xd1,0x74,0xd6,0xd3,0x74,0xd5
    };
    static const uint8_t sig_story_char[] = {
        0x5e,0xc8,0xb8,0x01,0x66,0xc8,0xb8,0x01,0x66,0x84,0xd4,0x01,0x75,
        0x5e,0xc8,0xb8,0x01,0x66,0xc8,0xb8,0x01,0x66,0xfd,0x25,0x75,0xa3,0x75
    };
    static const uint8_t sig_story_balloon[] = {
        0x5e,0xc8,0xb8,0x01,0x66,0xc8,0xb8,0x01,0x66,0x84,0xd4,0x01,0x75,
        0x5e,0xc8,0xb8,0x01,0x66,0xc8,0xb8,0x01,0x66,0xfd,0x25,0x75,0xa3,0x68,0xfd,0x32
    };
    const size_t off_scale = 24243365;
    const size_t off_noswap = 24243814;
    const size_t off_story_char = 30797372;
    const size_t off_story_balloon = 30805269;

    if (!src_raw || !out_raw || !out_len || src_len < off_story_balloon + sizeof(sig_story_balloon)) {
        set_err(err_buf, err_cap, "unexpected SWF size (requires World Flipper 0.0.81.81)");
        return 0;
    }

    if (memcmp(src_raw + off_scale, sig_scale, sizeof(sig_scale)) != 0) {
        set_err(err_buf, err_cap, "get_imageScale signature mismatch (requires 0.0.81.81)");
        return 0;
    }
    if (memcmp(src_raw + off_noswap, sig_noswap, sizeof(sig_noswap)) != 0) {
        set_err(err_buf, err_cap, "getNativeScreenSize signature mismatch");
        return 0;
    }
    if (memcmp(src_raw + off_story_char, sig_story_char, sizeof(sig_story_char)) != 0) {
        set_err(err_buf, err_cap, "story char signature mismatch");
        return 0;
    }
    if (memcmp(src_raw + off_story_balloon, sig_story_balloon, sizeof(sig_story_balloon)) != 0) {
        set_err(err_buf, err_cap, "story balloon signature mismatch");
        return 0;
    }

    uint8_t *raw = (uint8_t *)malloc(src_len);
    if (!raw) { set_err(err_buf, err_cap, "out of memory"); return 0; }
    memcpy(raw, src_raw, src_len);

    /* 1. Force ImageScale.Medium */
    raw[off_scale + 21] = 0xaf;
    /* 2. Disable width/height swap for widescreen */
    memset(raw + off_noswap, 0x02, sizeof(sig_noswap));
    /* 3. Center story portrait offset */
    raw[off_story_char] = 0x24; raw[off_story_char + 1] = 0x00; raw[off_story_char + 2] = 0x75;
    memset(raw + off_story_char + 3, 0x02, sizeof(sig_story_char) - 3);
    /* 4. Center story dialogue balloon offset */
    raw[off_story_balloon] = 0x24; raw[off_story_balloon + 1] = 0x00; raw[off_story_balloon + 2] = 0x75;
    memset(raw + off_story_balloon + 3, 0x02, 23);

    /* 5. Unlock SWF header FrameRate (8.8 fixed point) from 60.0 to 240.0 FPS */
    {
        uint32_t nbits = raw[8] >> 3;
        size_t fps_off = 8 + (5 + nbits * 4 + 7) / 8;
        if (fps_off + 2 <= src_len && raw[fps_off] == 0x00 && raw[fps_off + 1] == 0x3C) {
            raw[fps_off] = 0x00;
            raw[fps_off + 1] = 0xF0;
        } else {
            free(raw);
            set_err(err_buf, err_cap, "unexpected SWF header frame rate");
            return 0;
        }
    }

    /* 6. Keep Starling's SystemUtil.sApplicationActive true on deactivate so
     *    executeWhenApplicationIsActive calls don't stall while unfocused. */
    {
        static const uint8_t sig_sysutil_deact[9] = {
            0xD0, 0x30, 0x27, 0x5E, 0x03, 0x2B, 0x61, 0x03, 0x47
        };
        size_t off = 0;
        if (!find_unique_pattern(raw, src_len, sig_sysutil_deact, sizeof(sig_sysutil_deact),
                                 &off, "SystemUtil.onDeactivate", err_buf, err_cap)) {
            free(raw);
            return 0;
        }
        raw[off + 2] = 0x26; /* pushfalse -> pushtrue */
    }

    int ok = patch_widescreen_abc(raw, src_len, out_raw, out_len, err_buf, err_cap);
    free(raw);
    return ok;
}

int wf_patch_swf_cws(const uint8_t *src_cws, size_t src_len,
                     uint8_t **out_cws, size_t *out_len,
                     char *err_buf, size_t err_cap) {
    if (!src_cws || !out_cws || !out_len || src_len < 16 ||
        src_cws[0] != 'C' || src_cws[1] != 'W' || src_cws[2] != 'S') {
        set_err(err_buf, err_cap, "expected CWS-compressed SWF");
        return 0;
    }
    uint32_t raw_len = read_u32_le(src_cws + 4);
    if (raw_len < 30805300 || raw_len > 128U * 1024U * 1024U) {
        set_err(err_buf, err_cap, "unexpected SWF size (requires World Flipper 0.0.81.81)");
        return 0;
    }
    uint8_t *raw = (uint8_t *)malloc(raw_len);
    if (!raw) { set_err(err_buf, err_cap, "out of memory"); return 0; }
    memcpy(raw, src_cws, 8);
    mz_ulong dst_len = (mz_ulong)(raw_len - 8);
    int zrc = mz_uncompress(raw + 8, &dst_len, src_cws + 8, (mz_ulong)(src_len - 8));
    if (zrc != MZ_OK || dst_len != (mz_ulong)(raw_len - 8)) {
        free(raw);
        set_err(err_buf, err_cap, "SWF decompress failed (err %d)", zrc);
        return 0;
    }

    uint8_t *patched_raw = NULL;
    size_t patched_len = 0;
    int ok = wf_patch_swf_raw(raw, raw_len, &patched_raw, &patched_len, err_buf, err_cap);
    free(raw);
    if (!ok) return 0;

    mz_ulong comp_cap = mz_compressBound((mz_ulong)(patched_len - 8));
    uint8_t *out = (uint8_t *)malloc(8 + comp_cap);
    if (!out) {
        free(patched_raw);
        set_err(err_buf, err_cap, "out of memory");
        return 0;
    }
    memcpy(out, patched_raw, 8);
    mz_ulong comp_len = comp_cap;
    zrc = mz_compress2(out + 8, &comp_len, patched_raw + 8, (mz_ulong)(patched_len - 8), 6);
    free(patched_raw);
    if (zrc != MZ_OK) {
        free(out);
        set_err(err_buf, err_cap, "SWF compress failed (err %d)", zrc);
        return 0;
    }
    *out_cws = out;
    *out_len = (size_t)(8 + comp_len);
    return 1;
}
