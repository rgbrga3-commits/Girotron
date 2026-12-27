#!/usr/bin/env python3
"""Descodificador JPEG baseline de referencia (so' entropia) para comparar
com o descodificador C do Eolita. Le um .jpg e escreve, por componente,
os coeficientes quantizados (ficheiro .coef). Uso de ensaio, 2026-12-19."""
import sys

ZZ = [0, 1, 8, 16, 9, 2, 3, 10, 17, 24, 32, 25, 18, 11, 4, 5,
      12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6, 7, 14, 21, 28,
      35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51,
      58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63]


class Bits:
    def __init__(self, data, pos):
        self.d = data
        self.pos = pos
        self.buf = 0
        self.cnt = 0

    def byte(self):
        if self.pos >= len(self.d):
            return 0
        b = self.d[self.pos]
        self.pos += 1
        if b != 0xff:
            return b
        while self.pos < len(self.d) and self.d[self.pos] == 0xff:
            self.pos += 1
        b2 = self.d[self.pos]
        self.pos += 1
        if b2 == 0x00:
            return 0xff
        raise SystemExit('marcador %02x dentro do scan em %d' % (b2, self.pos))

    def bit(self):
        if self.cnt == 0:
            self.buf = self.byte()
            self.cnt = 8
        self.cnt -= 1
        return (self.buf >> self.cnt) & 1

    def bits(self, n):
        v = 0
        for _ in range(n):
            v = (v << 1) | self.bit()
        return v


def build_huff(bits, vals):
    codes = {}
    code = 0
    k = 0
    for ln in range(1, 17):
        for _ in range(bits[ln]):
            codes[(ln, code)] = vals[k]
            k += 1
            code += 1
        code <<= 1
    return codes


def decode_huff(bs, codes):
    code = 0
    for ln in range(1, 17):
        code = (code << 1) | bs.bit()
        if (ln, code) in codes:
            return codes[(ln, code)]
    raise SystemExit('codigo huffman invalido')


def extend(v, n):
    if n == 0:
        return 0
    if v < (1 << (n - 1)):
        v += 1 - (1 << n)
    return v


def main(path, out):
    d = open(path, 'rb').read()
    i = 2
    qt = {}
    dc = {}
    ac = {}
    comps = []
    width = height = 0
    restart = 0
    while i + 4 <= len(d):
        if d[i] != 0xff:
            i += 1
            continue
        while d[i] == 0xff:
            i += 1
        m = d[i]
        i += 1
        if m in (0xd8, 0x01) or 0xd0 <= m <= 0xd7:
            continue
        if m == 0xd9:
            break
        L = (d[i] << 8) | d[i + 1]
        seg = d[i + 2:i + L]
        if m == 0xdb:
            p = 0
            while p < len(seg):
                pq, tq = seg[p] >> 4, seg[p] & 15
                p += 1
                t = [0] * 64
                for k in range(64):
                    if pq:
                        t[ZZ[k]] = (seg[p] << 8) | seg[p + 1]
                        p += 2
                    else:
                        t[ZZ[k]] = seg[p]
                        p += 1
                qt[tq] = t
        elif m == 0xc0:
            height = (seg[1] << 8) | seg[2]
            width = (seg[3] << 8) | seg[4]
            n = seg[5]
            for k in range(n):
                comps.append({'id': seg[6 + 3 * k], 'h': seg[7 + 3 * k] >> 4,
                              'v': seg[7 + 3 * k] & 15, 'tq': seg[8 + 3 * k],
                              'pred': 0, 'dc': 0, 'ac': 0})
        elif m == 0xc4:
            p = 0
            while p < len(seg):
                tc, th = seg[p] >> 4, seg[p] & 15
                bits = [0] + list(seg[p + 1:p + 17])
                cnt = sum(bits)
                vals = list(seg[p + 17:p + 17 + cnt])
                p += 17 + cnt
                if tc == 0:
                    dc[th] = build_huff(bits, vals)
                else:
                    ac[th] = build_huff(bits, vals)
        elif m == 0xdd:
            restart = (seg[0] << 8) | seg[1]
        elif m == 0xda:
            ns = seg[0]
            comp_of = []
            for k in range(ns):
                cs, tdta = seg[1 + 2 * k], seg[2 + 2 * k]
                for c in comps:
                    if c['id'] == cs:
                        c['dc'] = tdta >> 4
                        c['ac'] = tdta & 15
                        comp_of.append(c)
            bs = Bits(d, i + L)
            max_h = max(c['h'] for c in comps)
            max_v = max(c['v'] for c in comps)
            cols = (width + 8 * max_h - 1) // (8 * max_h)
            rows = (height + 8 * max_v - 1) // (8 * max_v)
            out_f = open(out, 'w')
            mcu = 0
            for my in range(rows):
                for mx in range(cols):
                    if restart and mcu and mcu % restart == 0:
                        bs.cnt = 0
                        while True:
                            if d[bs.pos] == 0xff and \
                                    0xd0 <= d[bs.pos + 1] <= 0xd7:
                                bs.pos += 2
                                break
                            bs.pos += 1
                        for c in comps:
                            c['pred'] = 0
                    for c in comp_of:
                        for bv in range(c['v'] if ns > 1 else 1):
                            for bh in range(c['h'] if ns > 1 else 1):
                                if ns > 1:
                                    bx = mx * c['h'] + bh
                                    by = my * c['v'] + bv
                                else:
                                    bx, by = mx, my
                                s = decode_huff(bs, dc[c['dc']])
                                c['pred'] += extend(bs.bits(s), s)
                                acs = []
                                k = 1
                                while k < 64:
                                    rs = decode_huff(bs, ac[c['ac']])
                                    r, s = rs >> 4, rs & 15
                                    if s == 0:
                                        if r == 15:
                                            k += 16
                                            continue
                                        break
                                    k += r
                                    if k > 63:
                                        break
                                    jv = extend(bs.bits(s), s)
                                    acs.append((ZZ[k], jv * qt[c['tq']][ZZ[k]]))
                                    k += 1
                                out_f.write('%s %d %d dc=%d nz=%d %s\n' % (
                                    c['id'], bx, by,
                                    c['pred'] * qt[c['tq']][0], len(acs),
                                    ' '.join('%d:%d' % a for a in acs)))
                    mcu += 1
            out_f.close()
            print('largura=%d altura=%d mcus=%dx%d' % (width, height, cols, rows))
            return 0
        i += L
    return 1


if __name__ == '__main__':
    raise SystemExit(main(sys.argv[1], sys.argv[2]))
