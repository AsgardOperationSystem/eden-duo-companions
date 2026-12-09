#!/usr/bin/env python3
"""Check the Link's Awakening base-game (v0, main build AE16F71E002AF8CB) address table against the game's code.

usage: check_v0_addresses.py <main image> [<AE16F71E002AF8CB.json>] [<909E904AF78AC1B8.json>]

<main image> is the uncompressed memory image of the base game's `main` (text at 0, as Horizon maps it), e.g. what
peanuts-native's dm/tools/nso.py loads from the NSO. Only numpy is needed. The script reads the code, never runs it.

What it checks, from the code alone:
  1. The save-data constructor: the function that takes the save blob R in x1 and stores R+0x53E0 (PlayerStatus),
     R+0x5540 (map pins) and R+0x5CE0 (global flags) into the bookkeeping object O, and pushes the ten dungeon records
     R+0x20*i into O's vector. R and O are read from that code, so PS, flags and pins follow from it.
  2. Every point's base address, by region: PS fields need a load/store of the point's width through the PS slot
     [O+0x248]; flags must fall inside the flag bitset; dungeon records inside the ten records; the other globals need
     direct references of the right width.
  3. The two symbols: InstrumentCount reads [PS slot]+0xAC, GetMaxHealth pop-counts PS+0x90 and PS+0x98.
It prints one line per point base and exits 1 if any check fails. What only the running game can show (that the
values mean what the 1.0.1 table says, flag numbering, heap object layouts behind the transform chain) is not checked.
"""
import json, struct, sys
from collections import Counter, defaultdict
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent
PKG = HERE.parent.parent / 'packages' / 'LinksAwakening' / 'dualscreen'


def sx(v, bits):
    return v - (1 << bits) if v >> (bits - 1) & 1 else v


class Code:
    def __init__(self, path):
        self.b = open(path, 'rb').read()
        m0 = struct.unpack_from('<I', self.b, 4)[0]
        assert self.b[m0:m0 + 4] == b'MOD0', 'not a module image (no MOD0 at the offset in word 1)'
        self.bss = (m0 + struct.unpack_from('<i', self.b, m0 + 8)[0], m0 + struct.unpack_from('<i', self.b, m0 + 12)[0])
        text_end = self.text_end()
        self.w = np.frombuffer(self.b[:text_end], dtype='<u4')
        self.refs = self.scan()

    def text_end(self):
        """The text ends before rodata; the eh_frame_hdr (MOD0 +0x10) is in rodata, so its page bounds the scan."""
        m0 = struct.unpack_from('<I', self.b, 4)[0]
        return (m0 + struct.unpack_from('<i', self.b, m0 + 16)[0]) & ~0xFFF

    def u32(self, off):
        return struct.unpack_from('<I', self.b, off)[0]

    def scan(self, tags=None):
        """adrp-rooted constant propagation. Returns (pc, address, kind, size). A load of 8 bytes from an address in
        tags gives the loaded register the tag's base (tag << 48), so fields reached through a global pointer are
        recorded as tag<<48 | offset."""
        tags = tags or {}
        w = self.w
        out = []
        for i in np.nonzero((w & 0x9F000000) == 0x90000000)[0]:
            ins = int(w[i])
            imm = sx(((ins >> 29) & 3) | (((ins >> 5) & 0x7FFFF) << 2), 21) << 12
            regs = {ins & 31: ((i * 4) & ~0xFFF) + imm}
            for j in range(i + 1, min(i + 48, len(w))):
                if not regs:
                    break
                x = int(w[j]); pc = j * 4
                if (x & 0xFF800000) in (0x91000000, 0xD1000000):  # add/sub xd, xn, #imm
                    rn, rd = (x >> 5) & 31, x & 31
                    im = ((x >> 10) & 0xFFF) << (12 if (x >> 22) & 1 else 0)
                    if (x & 0xFF800000) == 0xD1000000:
                        im = -im
                    if rn in regs:
                        regs[rd] = regs[rn] + im; out.append((pc, regs[rd], 'add', 8))
                    else:
                        regs.pop(rd, None)
                    continue
                if (x & 0x3B000000) == 0x39000000:  # ldr/str unsigned offset
                    size, vr, opc, rn, rt = (x >> 30) & 3, (x >> 26) & 1, (x >> 22) & 3, (x >> 5) & 31, x & 31
                    sc = 4 if vr and opc & 2 else size
                    off = ((x >> 10) & 0xFFF) << sc
                    if rn in regs:
                        ea = regs[rn] + off
                        kind = ('fst' if opc & 1 == 0 else 'fld') if vr else ('st' if opc == 0 else 'ld')
                        out.append((pc, ea, kind, 1 << sc))
                    if not vr and opc != 0:
                        loaded = regs.get(rn)
                        regs.pop(rt, None)
                        if loaded is not None and opc == 1 and size == 3 and loaded + off in tags:
                            regs[rt] = tags[loaded + off] << 48
                    continue
                if (x & 0x3E000000) in (0x28000000, 0x2C000000):  # ldp/stp
                    opc, vr, L, rn, rt, rt2, mode = (x >> 30) & 3, (x >> 26) & 1, (x >> 22) & 1, (x >> 5) & 31, x & 31, (x >> 10) & 31, (x >> 23) & 3
                    sc = (2 + opc) if vr else (3 if opc == 2 else 2)
                    if rn in regs and mode == 2:
                        out.append((pc, regs[rn] + (sx((x >> 15) & 0x7F, 7) << sc), 'ldp' if L else 'stp', 1 << sc))
                    if L and not vr:
                        regs.pop(rt, None); regs.pop(rt2, None)
                    if mode in (1, 3):
                        regs.pop(rn, None)
                    continue
                if (x & 0x0A000000) == 0x08000000:  # other loads/stores
                    if (x >> 22) & 1:
                        regs.pop(x & 31, None)
                    continue
                if (x & 0xFC000000) == 0x94000000 or (x & 0xFFFFFC1F) == 0xD63F0000:  # bl / blr
                    for r in range(19):
                        regs.pop(r, None)
                    continue
                if (x & 0xFC000000) == 0x14000000 or (x & 0xFFFFFC1F) in (0xD61F0000, 0xD65F0000):
                    break
                if (x & 0x7E000000) in (0x34000000, 0x36000000) or (x & 0xFF000010) == 0x54000000:
                    continue
                if (x & 0xFFE0FFE0) == 0xAA0003E0:  # mov xd, xm
                    rm, rd = (x >> 16) & 31, x & 31
                    if rm in regs:
                        regs[rd] = regs[rm]
                    else:
                        regs.pop(rd, None)
                    continue
                regs.pop(x & 31, None)
        return out

    def movz(self, value):
        w = self.w
        return [int(i) * 4 for i in np.nonzero(((w & 0x7F800000) == 0x52800000) & (((w >> 5) & 0xFFFF) == value) & (((w >> 21) & 3) == 0))[0]]


def save_ctor(code):
    """Find the constructor that stores R+k into [O+slot] (mov wK,#k; add xK, xR, xK; str xK, [xO, #slot]).
    Returns (pc, {slot: k}, pushes) where pushes are the record offsets it pushes (add x1, x9, #0x20*i)."""
    for pc in code.movz(0x53E0):
        i = pc // 4
        slots = {}
        for j in range(i - 12, i + 40):
            x = int(code.w[j])
            if (x & 0xFFE00000) == 0x52800000 and ((x >> 21) & 3) == 0:  # movz w
                k, rk = (x >> 5) & 0xFFFF, x & 31
                a, s = int(code.w[j + 1]), int(code.w[j + 2])
                if (a & 0xFFE0FC00) == 0x8B000000 and ((a >> 16) & 31) == rk and (s & 0xFFC00000) == 0xF9000000 and (s & 31) == (a & 31):
                    slots[((s >> 10) & 0xFFF) * 8] = k
        if 0x248 in slots and slots[0x248] == 0x53E0:
            pushes = [0]
            for j in range(i, i + 200):
                x = int(code.w[j])
                if (x & 0xFFC003FF) == 0x91000121:  # add x1, x9, #imm
                    pushes.append((x >> 10) & 0xFFF)
                if x == 0xD65F03C0:
                    break
            return pc, slots, pushes
    return None


def caller_args(code, fn):
    """Constant x1 (R) at the bl to fn, from the adrp scan: the 'add' recorded in the 4 instructions before the bl."""
    bl = [int(i) * 4 for i in np.nonzero((code.w & 0xFC000000) == 0x94000000)[0] if int(i) * 4 + (sx(int(code.w[i]) & 0x3FFFFFF, 26) << 2) == fn]
    found = []
    by_pc = defaultdict(list)
    for pc, ea, kind, size in code.refs:
        if kind == 'add':
            by_pc[pc].append(ea)
    for b in bl:
        for pc in range(b - 16, b, 4):
            x = int(code.w[pc // 4])
            if (x & 0xFF800000) == 0x91000000 and (x & 31) == 1 and by_pc.get(pc):
                found.append(by_pc[pc][-1])
    return bl, found


def main():
    if len(sys.argv) < 2:
        print(__doc__); return 2
    img = sys.argv[1]
    new = json.load(open(sys.argv[2] if len(sys.argv) > 2 else PKG / 'AE16F71E002AF8CB.json'))
    old = json.load(open(sys.argv[3] if len(sys.argv) > 3 else PKG / '909E904AF78AC1B8.json'))
    code = Code(img)
    fails = 0

    def report(ok, what, why):
        nonlocal fails
        fails += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {what}: {why}")

    # 1. the save-data constructor
    ctor = save_ctor(code)
    if not ctor:
        print('FAIL the save-data constructor (mov #0x53e0 ... str [O,#0x248]) was not found'); return 1
    pc, slots, pushes = ctor
    fn = pc  # the function starts after the padding (udf #0) or the ret before it
    while code.u32(fn - 4) not in (0, 0xD65F03C0) and pc - fn < 0x400:
        fn -= 4
    bls, rs = caller_args(code, fn)
    R = rs[0] if rs and len(set(rs)) == 1 else None
    report(R is not None, 'save blob R', f'constructor {fn:#x} called from {[hex(b) for b in bls]} with x1 = {R and hex(R)}')
    if R is None:
        return 1
    PS, PINS, FLAGS = R + slots[0x248], R + slots[0x250], R + slots[0x268]
    report(len(pushes) == 10 and pushes == [0x20 * i for i in range(10)], 'dungeon records', f'{len(pushes)} pushed: R+0x20*i, i < {len(pushes)}')
    print(f'     R = {R:#x}  PS = R+{slots[0x248]:#x} = {PS:#x}  pins = R+{slots[0x250]:#x} = {PINS:#x}  flags = R+{slots[0x268]:#x} = {FLAGS:#x}')

    # the bookkeeping object O: the PS slot, the record vector, the flag pointer
    cnt = Counter((ea, kind, size) for pc_, ea, kind, size in code.refs)
    def refs(addr, kinds=('ld', 'st'), size=None):
        return sum(v for (ea, k, s), v in cnt.items() if ea == addr and k in kinds and (size is None or s == size))
    # O is where the slots live: find the slot global whose 8-byte loads are most frequent among candidates O+0x248
    O = None
    for (ea, k, s), v in cnt.most_common():
        if k == 'ld' and s == 8 and v > 100 and refs(ea - 0x248 + 0x268, ('ld',), 8) and refs(ea - 0x248 + 0x90, ('ld',), 8) and refs(ea - 0x248 + 0x2A8, ('ld',), 1):
            O = ea - 0x248; break
    report(O is not None, 'bookkeeping object O', f'{O and hex(O)}: PS slot O+0x248, record vector O+0x90, flag pointer O+0x268, dungeon O+0x2A8')
    if O is None:
        return 1

    tags = {O + 0x248: 2, 0x1C97188: 3}
    tagged = Counter((ea, kind, size) for pc_, ea, kind, size in code.scan(tags))

    # flag bit set/test: [O+0x268] with a byte index N>>3
    flag_ptr_loads = refs(O + 0x268, ('ld',), 8)
    report(flag_ptr_loads > 0 and slots.get(0x268) is not None, 'flag bitset', f'[O+0x268] = R+{slots[0x268]:#x}, loaded {flag_ptr_loads} times; 0x800 bits (str w, [O,#0x278] in the constructor)')

    W = {'u8': 1, 's8': 1, 'u16': 2, 's16': 2, 'u32': 4, 's32': 4, 'f32': 4, 'u64': 8, 's64': 8, 'cstring': 1}

    def ps_field(off, width):
        hits = {k: v for (ea, k, s), v in tagged.items() if ea == (2 << 48) + off and s == width}
        if hits:
            return True, f'PS+{off:#x}: {hits} of width {width} through [O+0x248]'
        # loose: ldr x,[x,#0x368-in-page] then any byte/half/word access at off on that register within 40 instructions
        n = loose_ps(off, width)
        return n > 0, f'PS+{off:#x}: {n} accesses of width {width} after a load of the PS slot (loose window)'

    def loose_ps(off, width):
        page_off = (O + 0x248) & 0xFFF
        w = code.w
        idx = np.nonzero(((w & 0xFFC00000) == 0xF9400000) & (((w >> 10) & 0xFFF) == page_off // 8))[0]
        ops = {1: (0x39400000, 0x39000000), 2: (0x79400000, 0x79000000, 0x79800000, 0x79C00000), 4: (0xB9400000, 0xB9000000, 0xBD400000, 0xBD000000), 8: (0xF9400000, 0xF9000000)}[width]
        n = 0
        for i in idx:
            rt = int(w[i]) & 31
            for j in range(i + 1, min(i + 40, len(w))):
                x = int(w[j])
                if (x & 0xFFC00000) in ops and ((x >> 5) & 31) == rt and ((x >> 10) & 0xFFF) * width == off:
                    n += 1; break
        return n

    # 2. every point base
    seen = {}
    for name, p in new['points'].items():
        base = int(p['ptr'][0].split('+')[1], 16)
        rest = json.dumps(p['ptr'][1:])
        key = (base, rest, p['offset'], p['type'])
        seen.setdefault(key, []).append(name)
    olds = {(int(p['ptr'][0].split('+')[1], 16), json.dumps(p['ptr'][1:]), p['offset'], p['type']) for p in old['points'].values()}
    for key, names in sorted(seen.items()):
        base, rest, off, typ = key
        width = W[typ]
        label = f'main+{base:#X} {typ}{" " + rest if rest != "[]" else ""} ({len(names)}: {names[0]}{", ..." if len(names) > 1 else ""})'
        if key not in olds:
            report(False, label, 'not in the 1.0.1 table'); continue
        if PS <= base < PS + 0x100 and rest == '[]':
            ok, why = ps_field(base - PS, width)
            report(ok, label, why)
        elif rest == '[]' and base == O + 0x248:
            report(refs(base, ('ld',), 8) > 100, label, f'PS slot O+0x248, {refs(base, ("ld",), 8)} 8-byte loads; [slot] = PS (string at PS+0)')
        elif FLAGS <= base < FLAGS + 0x100:
            bits = [p_.get('bit') for n_ in names for p_ in [new['points'][n_]]]
            report(True, label, f'flag byte {base - FLAGS:#x} of the bitset (flags {(base - FLAGS) * 8}..{(base - FLAGS) * 8 + 7}), bits {sorted(set(b for b in bits if b is not None))}')
        elif R <= base < R + 0x20 * len(pushes):
            rec, fo = divmod(base - R, 0x20)
            report(fo in (0, 1, 8), label, f'dungeon record {rec} (R+{rec * 0x20:#x}) +{fo:#x}' + ('' if fo in (0, 1, 8) else ' (unknown field)'))
        elif base == O + 0x90:
            report(refs(base, ('ld',), 8) > 0, label, f'record vector begin O+0x90, {refs(base, ("ld",), 8)} 8-byte loads; elements = R+0x20*i (constructor)')
        elif base == O + 0x2A8:
            report(refs(base, ('ld',), 1) > 0, label, f'O+0x2A8, {refs(base, ("ld",), 1)} byte loads; set to 0xFF in the constructor')
        elif base == O + 0xE8:
            report(refs(base, ('ld',), 8) > 0 and refs(base + 8, ('ld',), 4) > 0, label, f'bitset {{ptr O+0xE8, bit count O+0xF0}}: {refs(base, ("ld",), 8)} / {refs(base + 8, ("ld",), 4)} loads')
        elif PINS <= base < PINS + 0x780:
            po = base - PINS
            if po in (0, 4):
                report(True, label, f'pins O+0x250 -> R+{slots[0x250]:#x}, +{po:#x}: inside the pin block (layout of x/y pairs not seen in code)')
            else:
                hits = [i * 4 for i in np.nonzero(((code.w & 0xFFC00000) == 0x39000000) & (((code.w >> 10) & 0xFFF) == po))[0]]
                report(bool(hits), label, f'pin block +{po:#x}: strb [x+idx, #{po:#x}] at {[hex(h) for h in hits[:3]]}')
        elif base == 0x1C97188:
            first = json.loads(rest)[0] if rest != '[]' else None
            fo = int(first, 16)
            hits = {k: v for (ea, k, s), v in tagged.items() if ea == (3 << 48) + fo}
            report(bool(hits) and refs(base, ('ld',), 8) > 100, label, f'{refs(base, ("ld",), 8)} 8-byte loads of the global; [g]+{fo:#x}: {hits}')
        elif base == 0x1C971C0 + 0x2938:
            ok = bool(code.movz(0x2938)) and refs(0x1C971C0, ('add',)) > 100
            report(ok, label, f'UiMgr main+0x1C971C0 ({refs(0x1C971C0, ("add",))} adrp+add) +0x2938 (mov #0x2938 at {[hex(h) for h in code.movz(0x2938)[:2]]}), slots 8 + 0x408 bytes')
        else:
            report(False, label, 'no rule for this address')

    # the transform chain's heap layout: [[g]+0x4B8] = player, [player+0x80] = actor, actor+0xB0 = position and the
    # rotation after it. Counted where ldr xP,[x,#0x4B8] is followed by ldr xA,[xP,#0x80] and ldrb [xA,#0xE0]
    w = code.w
    sites, used = 0, Counter()
    for i in np.nonzero(((w & 0xFFC00000) == 0xF9400000) & (((w >> 10) & 0xFFF) == 0x4B8 // 8))[0]:
        rp = int(w[i]) & 31
        for j in range(i + 1, min(i + 40, len(w))):
            x = int(w[j])
            if (x & 0xFFC00000) == 0xF9400000 and ((x >> 5) & 31) == rp and ((x >> 10) & 0xFFF) == 0x80 // 8:
                ra = x & 31
                if not any((int(w[k]) & 0xFFC003E0) == (0x39400000 | ra << 5) and ((int(w[k]) >> 10) & 0xFFF) == 0xE0 for k in range(j + 1, j + 4)):
                    break
                sites += 1
                for k in range(j + 1, min(j + 30, len(w))):
                    y = int(w[k])
                    if (y & 0xFF8003E0) == (0x91000000 | ra << 5):  # add x, xA, #imm
                        used['add+%#x' % ((y >> 10) & 0xFFF)] += 1
                    elif ((y >> 5) & 31) == ra and (y & 0x3B000000) == 0x39000000 and (y >> 26) & 1:  # SIMD/FP ldr/str
                        sc = 4 if (y >> 23) & 1 else (y >> 30) & 3
                        used['fp+%#x' % (((y >> 10) & 0xFFF) << sc)] += 1
                    writes = ((y & 0x3B000000) == 0x39000000 and not (y >> 26) & 1 and (y >> 22) & 3) or (y & 0x1F000000) in (0x11000000, 0x0A000000, 0x0B000000)
                    if (y & 31) == ra and writes:
                        break
                break
    report(sites > 0 and used['add+0xb0'] > 0, 'transform chain', f'{sites} sites load [[g]+0x4B8]+0x80 and test actor+0xE0; uses of the actor: {dict(used.most_common(6))}')

    # the rotation (quat_y at +0xC4, quat_w at +0xCC): a 16-byte value at actor+0xC0, read or passed next to the
    # position, wherever an actor (ldrb [xA,#0xE0] and add x,xA,#0xB0 in one window) is handled
    rot = Counter()
    for i in np.nonzero(((w & 0xFFC00000) == 0x39400000) & (((w >> 10) & 0xFFF) == 0xE0))[0]:
        ra = (int(w[i]) >> 5) & 31
        win = range(max(0, i - 20), min(len(w), i + 30))
        if not any((int(w[k]) & 0xFFFFFFE0) == (0x9102C000 | ra << 5) for k in win):
            continue
        for k in win:
            y = int(w[k])
            if (y & 0xFFFFFFE0) == (0x3DC00000 | (0xC0 // 16) << 10 | ra << 5):
                rot['ldr q,[actor,#0xC0]'] += 1
            if (y & 0xFFFFFFE0) == (0x91000000 | 0xC0 << 10 | ra << 5):
                rot['add x,actor,#0xC0'] += 1
    report(sum(rot.values()) > 0, 'actor rotation +0xC0', f'{dict(rot)}')

    # 3. symbols
    for sym in ('InstrumentCount', 'GetMaxHealth'):
        a = int(new['symbols'][sym].split('+')[1], 16)
        if sym == 'InstrumentCount':
            ok = (code.u32(a) & 0x9F00001F) == 0x90000008 and code.u32(a + 4) == 0xF9400108 | (((O + 0x248) & 0xFFF) // 8) << 10 and code.u32(a + 8) == 0xB940AD08
            report(ok, f'symbol {sym} main+{a:#X}', 'adrp; ldr x8,[x8,#PS slot]; ldr w8,[x8,#0xAC]' if ok else 'code differs')
        else:
            body = [code.u32(a + 4 * k) for k in range(64)]
            ok = (body[0] & 0xFF0003FF) == 0xD10003FF and 0x79413109 in body and 0xF9404908 in body
            report(ok, f'symbol {sym} main+{a:#X}', 'ldrh w9,[x8,#0x98]; ldr x8,[x8,#0x90] then popcounts' if ok else 'code differs')

    print(f'{fails} failed')
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
