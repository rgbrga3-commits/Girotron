#!/usr/bin/env python3
"""Analisa o pcap do filter-dump do QEMU (S47): DHCP + checksums.

Mostra, por pacote: tamanho, ethertype, IP src/dst, UDP portas, o campo do
checksum UDP, se o checksum confere (pseudo-cabecalho + UDP) e o tipo DHCP
(1=DISCOVER 2=OFFER 3=REQUEST 5=ACK 6=NAK 7=RELEASE).

Uso:
    python tmp-s47-pcap.py _tools/tmp-s46/qwin-s46c/net.pcap
"""
import struct
import sys


def csum(data):
    if len(data) & 1:
        data += b"\0"
    total = 0
    for i in range(0, len(data), 2):
        total += (data[i] << 8) | data[i + 1]
        total = (total & 0xFFFF) + (total >> 16)
    return total & 0xFFFF


def main():
    path = sys.argv[1]
    data = open(path, "rb").read()
    print("ficheiro: %s (%d bytes)" % (path, len(data)))
    off = 24
    n = 0
    while off + 16 <= len(data):
        _ts, _tu, incl, _orig = struct.unpack("<IIII", data[off:off + 16])
        pkt = data[off + 16:off + 16 + incl]
        off += 16 + incl
        n += 1
        if len(pkt) < 14:
            print("%3d len=%d (curto)" % (n, incl))
            continue
        dst = ":".join("%02x" % b for b in pkt[0:6])
        src = ":".join("%02x" % b for b in pkt[6:12])
        et = struct.unpack(">H", pkt[12:14])[0]
        if et != 0x0800 or len(pkt) < 34:
            print("%3d len=%d %s -> %s ethertype=0x%04x"
                  % (n, incl, src, dst, et))
            continue
        ihl = (pkt[14] & 0x0F) * 4
        total = struct.unpack(">H", pkt[16:18])[0]
        proto = pkt[23]
        ip_src = ".".join(str(b) for b in pkt[26:30])
        ip_dst = ".".join(str(b) for b in pkt[30:34])
        ip_ok = csum(pkt[14:14 + ihl]) == 0xFFFF
        if proto != 17 or len(pkt) < 14 + ihl + 8:
            print("%3d len=%d %s->%s proto=%d ihl_ok=%s"
                  % (n, incl, ip_src, ip_dst, proto, ip_ok))
            continue
        udp = 14 + ihl
        sport, dport, ulen, uck = struct.unpack(">HHHH", pkt[udp:udp + 8])
        pseudo = (pkt[26:34] + bytes([0, 17])
                  + struct.pack(">H", ulen))
        udp_bytes = pkt[udp:udp + ulen]
        uck_ok = (uck == 0) or (csum(pseudo + udp_bytes) == 0xFFFF)
        extra = ""
        if dport == 68 or sport == 68:
            dhcp = pkt[udp + 8:]
            if len(dhcp) >= 240:
                xid = struct.unpack(">I", dhcp[4:8])[0]
                chaddr = ":".join("%02x" % b for b in dhcp[28:34])
                opts = dhcp[240:]
                mtype = "?"
                i = 0
                while i + 2 <= len(opts):
                    code = opts[i]
                    if code == 0:
                        i += 1
                        continue
                    if code == 255:
                        break
                    ln = opts[i + 1]
                    if code == 53 and ln >= 1:
                        mtype = opts[i + 2]
                    i += 2 + ln
                extra = (" dhcp=%d xid=%08x chaddr=%s yiaddr=%s"
                         % (mtype, xid, chaddr,
                            ".".join(str(b) for b in dhcp[16:20])))
        print("%3d len=%3d %s:%d -> %s:%d ulen=%d uck=0x%04x ok=%s ip_ok=%s%s"
              % (n, incl, ip_src, sport, ip_dst, dport, ulen, uck,
                 uck_ok, ip_ok, extra))
    print("total: %d pacotes" % n)


if __name__ == "__main__":
    main()
