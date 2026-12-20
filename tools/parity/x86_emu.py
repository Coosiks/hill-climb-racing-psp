#!/usr/bin/env python3
"""
Lightweight 32-bit x86 concrete emulator over Capstone for extracting
exact physics, Box2D, skeleton, stage, and sprite contracts from libgame.so (x86).
"""

import math
import struct
from capstone import Cs, CS_ARCH_X86, CS_MODE_32
from capstone.x86 import (
    X86_OP_REG, X86_OP_IMM, X86_OP_MEM,
    X86_REG_EAX, X86_REG_ECX, X86_REG_EDX, X86_REG_EBX,
    X86_REG_ESP, X86_REG_EBP, X86_REG_ESI, X86_REG_EDI,
    X86_REG_AX, X86_REG_CX, X86_REG_DX, X86_REG_BX,
    X86_REG_SP, X86_REG_BP, X86_REG_SI, X86_REG_DI,
    X86_REG_AL, X86_REG_CL, X86_REG_DL, X86_REG_BL,
    X86_REG_AH, X86_REG_CH, X86_REG_DH, X86_REG_BH,
    X86_REG_XMM0, X86_REG_XMM1, X86_REG_XMM2, X86_REG_XMM3,
    X86_REG_XMM4, X86_REG_XMM5, X86_REG_XMM6, X86_REG_XMM7,
)

REG32_NAMES = {
    X86_REG_EAX: 'eax', X86_REG_ECX: 'ecx', X86_REG_EDX: 'edx', X86_REG_EBX: 'ebx',
    X86_REG_ESP: 'esp', X86_REG_EBP: 'ebp', X86_REG_ESI: 'esi', X86_REG_EDI: 'edi',
}
REG16_MAP = {
    X86_REG_AX: ('eax', 0), X86_REG_CX: ('ecx', 0), X86_REG_DX: ('edx', 0), X86_REG_BX: ('ebx', 0),
    X86_REG_SP: ('esp', 0), X86_REG_BP: ('ebp', 0), X86_REG_SI: ('esi', 0), X86_REG_DI: ('edi', 0),
}
REG8_MAP = {
    X86_REG_AL: ('eax', 0), X86_REG_CL: ('ecx', 0), X86_REG_DL: ('edx', 0), X86_REG_BL: ('ebx', 0),
    X86_REG_AH: ('eax', 8), X86_REG_CH: ('ecx', 8), X86_REG_DH: ('edx', 8), X86_REG_BH: ('ebx', 8),
}
XMM_MAP = {
    X86_REG_XMM0: 0, X86_REG_XMM1: 1, X86_REG_XMM2: 2, X86_REG_XMM3: 3,
    X86_REG_XMM4: 4, X86_REG_XMM5: 5, X86_REG_XMM6: 6, X86_REG_XMM7: 7,
}


def f32_to_u32(v):
    return struct.unpack('<I', struct.pack('<f', float(v)))[0]


def u32_to_f32(v):
    return struct.unpack('<f', struct.pack('<I', v & 0xFFFFFFFF))[0]


def f64_to_u64(v):
    return struct.unpack('<Q', struct.pack('<d', float(v)))[0]


def u64_to_f64(v):
    return struct.unpack('<d', struct.pack('<Q', v & 0xFFFFFFFFFFFFFFFF))[0]


class ElfImage:
    """Minimal ELF32 reader for mapping sections and virtual addresses."""

    def __init__(self, elf_bytes):
        self.data = elf_bytes
        e_shoff = struct.unpack_from('<I', elf_bytes, 0x20)[0]
        e_shentsize, e_shnum, e_shstrndx = struct.unpack_from('<HHH', elf_bytes, 0x2e)
        shstr_off = struct.unpack_from('<I', elf_bytes, e_shoff + e_shstrndx * e_shentsize + 0x10)[0]
        self.sections = {}
        self.segments = []
        for i in range(e_shnum):
            off = e_shoff + i * e_shentsize
            sh_name, sh_type, sh_flags, sh_addr, sh_offset, sh_size, *_ = struct.unpack_from('<IIIIIIIIII', elf_bytes, off)
            end = elf_bytes.find(b'\x00', shstr_off + sh_name)
            name = elf_bytes[shstr_off + sh_name:end].decode('ascii', 'replace')
            self.sections[name] = (sh_addr, sh_offset, sh_size, sh_type)
            if sh_addr != 0 and sh_size > 0:
                self.segments.append((name, sh_addr, sh_offset, sh_size, sh_type))

    def va_to_off(self, va):
        for _, addr, off, sz, stype in self.segments:
            if stype != 8 and addr <= va < addr + sz:
                return off + (va - addr)
        return None


class X86Emulator:
    """Concrete 32-bit x86 emulator with SSE/x87 support and function hooks."""

    def __init__(self, elf: ElfImage):
        self.elf = elf
        self.md = Cs(CS_ARCH_X86, CS_MODE_32)
        self.md.detail = True
        self.ins_cache = {}
        self.mem = {}
        self.hooks = {}
        self.heap_ptr = 0x50000000
        self.trace = []
        self.max_steps = 400000
        self.ro_ranges = []
        for _, addr, off, sz, stype in elf.segments:
            if stype != 8:
                self.ro_ranges.append((addr, addr + sz, off))
        self.reset_cpu()

    def reset_cpu(self):
        self.regs = {n: 0 for n in ('eax', 'ecx', 'edx', 'ebx', 'esp', 'ebp', 'esi', 'edi')}
        self.regs['esp'] = 0x7FFF0000
        self.xmm = [0] * 8
        self.fpu = []
        self.zf = self.cf = self.sf = self.of = self.pf = 0
        self.eip = 0

    def alloc(self, size, zero=True):
        addr = self.heap_ptr
        aligned = (size + 15) & ~15
        self.heap_ptr += max(aligned, 16)
        if zero:
            for i in range(size):
                self.mem[addr + i] = 0
        return addr

    def read_u8(self, addr):
        addr &= 0xFFFFFFFF
        if addr in self.mem:
            return self.mem[addr]
        for s, e, off in self.ro_ranges:
            if s <= addr < e:
                return self.elf.data[off + (addr - s)]
        return 0

    def write_u8(self, addr, val):
        self.mem[addr & 0xFFFFFFFF] = val & 0xFF

    def read_bytes(self, addr, n):
        return bytes(self.read_u8(addr + i) for i in range(n))

    def write_bytes(self, addr, b):
        for i, v in enumerate(b):
            self.mem[(addr + i) & 0xFFFFFFFF] = v

    def read_u16(self, addr):
        return struct.unpack('<H', self.read_bytes(addr, 2))[0]

    def read_u32(self, addr):
        return struct.unpack('<I', self.read_bytes(addr, 4))[0]

    def read_i32(self, addr):
        return struct.unpack('<i', self.read_bytes(addr, 4))[0]

    def read_u64(self, addr):
        return struct.unpack('<Q', self.read_bytes(addr, 8))[0]

    def read_f32(self, addr):
        return struct.unpack('<f', self.read_bytes(addr, 4))[0]

    def read_f64(self, addr):
        return struct.unpack('<d', self.read_bytes(addr, 8))[0]

    def write_u16(self, addr, val):
        self.write_bytes(addr, struct.pack('<H', val & 0xFFFF))

    def write_u32(self, addr, val):
        self.write_bytes(addr, struct.pack('<I', val & 0xFFFFFFFF))

    def write_u64(self, addr, val):
        self.write_bytes(addr, struct.pack('<Q', val & 0xFFFFFFFFFFFFFFFF))

    def write_f32(self, addr, val):
        self.write_bytes(addr, struct.pack('<f', float(val)))

    def read_cstr(self, addr, max_len=256):
        out = []
        for i in range(max_len):
            b = self.read_u8(addr + i)
            if b == 0:
                break
            out.append(b)
        return bytes(out).decode('ascii', 'replace')

    def push32(self, val):
        self.regs['esp'] = (self.regs['esp'] - 4) & 0xFFFFFFFF
        self.write_u32(self.regs['esp'], val)

    def pop32(self):
        v = self.read_u32(self.regs['esp'])
        self.regs['esp'] = (self.regs['esp'] + 4) & 0xFFFFFFFF
        return v

    def get_reg(self, r):
        if r in REG32_NAMES:
            return self.regs[REG32_NAMES[r]]
        if r in REG16_MAP:
            return self.regs[REG16_MAP[r][0]] & 0xFFFF
        if r in REG8_MAP:
            n, sh = REG8_MAP[r]
            return (self.regs[n] >> sh) & 0xFF
        if r in XMM_MAP:
            return self.xmm[XMM_MAP[r]]
        raise ValueError(f'Unsupported reg id {r}')

    def set_reg(self, r, val):
        if r in REG32_NAMES:
            self.regs[REG32_NAMES[r]] = val & 0xFFFFFFFF
        elif r in REG16_MAP:
            n = REG16_MAP[r][0]
            self.regs[n] = (self.regs[n] & 0xFFFF0000) | (val & 0xFFFF)
        elif r in REG8_MAP:
            n, sh = REG8_MAP[r]
            mask = ~(0xFF << sh) & 0xFFFFFFFF
            self.regs[n] = (self.regs[n] & mask) | ((val & 0xFF) << sh)
        elif r in XMM_MAP:
            self.xmm[XMM_MAP[r]] = val & ((1 << 128) - 1)
        else:
            raise ValueError(f'Unsupported reg id {r}')

    def eff_addr(self, op):
        m = op.mem
        base = self.get_reg(m.base) if m.base else 0
        idx = self.get_reg(m.index) if m.index else 0
        return (base + idx * m.scale + m.disp) & 0xFFFFFFFF

    def read_op(self, op):
        if op.type == X86_OP_REG:
            return self.get_reg(op.reg)
        if op.type == X86_OP_IMM:
            return op.imm & ((1 << (op.size * 8)) - 1)
        if op.type == X86_OP_MEM:
            addr = self.eff_addr(op)
            if op.size == 1: return self.read_u8(addr)
            if op.size == 2: return self.read_u16(addr)
            if op.size == 4: return self.read_u32(addr)
            if op.size == 8: return self.read_u64(addr)
            if op.size == 16: return self.read_u64(addr) | (self.read_u64(addr + 8) << 64)
        raise ValueError(f'Unhandled read_op {op.type} size={op.size}')

    def write_op(self, op, val):
        if op.type == X86_OP_REG:
            self.set_reg(op.reg, val)
        elif op.type == X86_OP_MEM:
            addr = self.eff_addr(op)
            if op.size == 1: self.write_u8(addr, val)
            elif op.size == 2: self.write_u16(addr, val)
            elif op.size == 4: self.write_u32(addr, val)
            elif op.size == 8: self.write_u64(addr, val)
            elif op.size == 16:
                self.write_u64(addr, val & 0xFFFFFFFFFFFFFFFF)
                self.write_u64(addr + 8, (val >> 64) & 0xFFFFFFFFFFFFFFFF)
        else:
            raise ValueError(f'Unhandled write_op {op.type}')

    def update_flags_int(self, res, size, cf=0, of=0):
        bits = size * 8
        mask = (1 << bits) - 1
        r = res & mask
        self.zf = 1 if r == 0 else 0
        self.sf = 1 if (r >> (bits - 1)) & 1 else 0
        self.cf = 1 if cf else 0
        self.of = 1 if of else 0
        self.pf = 1 if bin(r & 0xFF).count('1') % 2 == 0 else 0

    def disasm_at(self, va):
        if va not in self.ins_cache:
            off = self.elf.va_to_off(va)
            if off is None:
                raise RuntimeError(f'No section at VA 0x{va:08x}')
            chunk = self.elf.data[off:off + 64]
            for ins in self.md.disasm(chunk, va, count=8):
                self.ins_cache[ins.address] = ins
        return self.ins_cache[va]

    def cond(self, m):
        if m in ('je', 'jz', 'cmove', 'sete'): return self.zf == 1
        if m in ('jne', 'jnz', 'cmovne', 'setne'): return self.zf == 0
        if m in ('jl', 'jnge', 'cmovl', 'setl'): return self.sf != self.of
        if m in ('jge', 'jnl', 'cmovge', 'setge'): return self.sf == self.of
        if m in ('jle', 'jng', 'cmovle', 'setle'): return self.zf == 1 or (self.sf != self.of)
        if m in ('jg', 'jnle', 'cmovg', 'setg'): return self.zf == 0 and (self.sf == self.of)
        if m in ('jb', 'jc', 'jnae', 'cmovb', 'setb'): return self.cf == 1
        if m in ('jae', 'jnc', 'jnb', 'cmovae', 'setae'): return self.cf == 0
        if m in ('jbe', 'jna', 'cmovbe', 'setbe'): return self.cf == 1 or self.zf == 1
        if m in ('ja', 'jnbe', 'cmova', 'seta'): return self.cf == 0 and self.zf == 0
        if m in ('js', 'sets'): return self.sf == 1
        if m in ('jns', 'setns'): return self.sf == 0
        if m in ('jp', 'jpe', 'setp'): return self.pf == 1
        if m in ('jnp', 'jpo', 'setnp'): return self.pf == 0
        raise ValueError(f'Unhandled condition {m}')

    def call_function(self, entry_va, args=()):
        self.trace = []
        sentinel = 0xDEADC0DE
        for a in reversed(args):
            self.push32(a)
        self.push32(sentinel)
        self.eip = entry_va
        steps = 0
        while self.eip != sentinel:
            if steps >= self.max_steps:
                raise RuntimeError(f'Max steps exceeded at 0x{self.eip:08x}')
            steps += 1
            if self.eip in self.hooks:
                self.trace.append(f'HOOK 0x{self.eip:08x}')
                if len(self.trace) > 30: self.trace.pop(0)
                if self.hooks[self.eip](self):
                    self.eip = self.pop32()
                    continue
            try:
                ins = self.disasm_at(self.eip)
            except Exception as ex:
                raise RuntimeError(f'{ex}\nRecent trace:\n' + '\n'.join(self.trace))
            self.trace.append(f'0x{ins.address:06x}: {ins.mnemonic} {ins.op_str}')
            if len(self.trace) > 30: self.trace.pop(0)
            self.step_insn(ins)
        self.regs['esp'] = (self.regs['esp'] + 4 * len(args)) & 0xFFFFFFFF
        return self.regs['eax']

    def step_insn(self, ins):
        m = ins.mnemonic
        ops = ins.operands
        next_eip = ins.address + ins.size

        if m.startswith('lock '):
            m = m[5:]
        if m in ('nop', 'endbr32'):
            self.eip = next_eip
            return

        if m == 'repne scasb':
            al = self.regs['eax'] & 0xFF
            edi = self.regs['edi']
            ecx = self.regs['ecx']
            while ecx != 0:
                b = self.read_u8(edi)
                edi = (edi + 1) & 0xFFFFFFFF
                ecx = (ecx - 1) & 0xFFFFFFFF
                self.zf = 1 if ((al - b) & 0xFF) == 0 else 0
                if b == al:
                    break
            self.regs['edi'] = edi
            self.regs['ecx'] = ecx
            self.eip = next_eip
            return

        if m == 'push':
            self.push32(self.read_op(ops[0]))
        elif m == 'pop':
            self.write_op(ops[0], self.pop32())
        elif m == 'ret':
            imm = self.read_op(ops[0]) if ops else 0
            ret_addr = self.pop32()
            self.regs['esp'] = (self.regs['esp'] + imm) & 0xFFFFFFFF
            self.eip = ret_addr
            return
        elif m == 'call':
            target = self.read_op(ops[0])
            self.push32(next_eip)
            self.eip = target
            return
        elif m == 'jmp':
            self.eip = self.read_op(ops[0])
            return
        elif m.startswith('j'):
            if self.cond(m):
                self.eip = self.read_op(ops[0])
                return
        elif m.startswith('cmov'):
            if self.cond(m):
                self.write_op(ops[0], self.read_op(ops[1]))
        elif m.startswith('set'):
            self.write_op(ops[0], 1 if self.cond(m) else 0)
        elif m in ('mov', 'movaps', 'movups', 'movdqa', 'movdqu'):
            self.write_op(ops[0], self.read_op(ops[1]))
        elif m == 'movzx':
            self.write_op(ops[0], self.read_op(ops[1]))
        elif m == 'movsx':
            v = self.read_op(ops[1])
            bits = ops[1].size * 8
            if v & (1 << (bits - 1)):
                v |= (~((1 << bits) - 1)) & 0xFFFFFFFF
            self.write_op(ops[0], v)
        elif m == 'movss':
            if ops[0].type == X86_OP_REG and ops[1].type == X86_OP_MEM:
                self.set_reg(ops[0].reg, self.read_op(ops[1]) & 0xFFFFFFFF)
            elif ops[0].type == X86_OP_REG and ops[1].type == X86_OP_REG:
                cur = self.get_reg(ops[0].reg)
                self.set_reg(ops[0].reg, (cur & ~0xFFFFFFFF) | (self.get_reg(ops[1].reg) & 0xFFFFFFFF))
            elif ops[0].type == X86_OP_MEM and ops[1].type == X86_OP_REG:
                self.write_u32(self.eff_addr(ops[0]), self.get_reg(ops[1].reg) & 0xFFFFFFFF)
        elif m == 'movsd':
            if ops[0].type == X86_OP_REG and ops[1].type == X86_OP_MEM:
                self.set_reg(ops[0].reg, self.read_u64(self.eff_addr(ops[1])))
            elif ops[0].type == X86_OP_REG and ops[1].type == X86_OP_REG:
                cur = self.get_reg(ops[0].reg)
                self.set_reg(ops[0].reg, (cur & ~0xFFFFFFFFFFFFFFFF) | (self.get_reg(ops[1].reg) & 0xFFFFFFFFFFFFFFFF))
            elif ops[0].type == X86_OP_MEM and ops[1].type == X86_OP_REG:
                self.write_u64(self.eff_addr(ops[0]), self.get_reg(ops[1].reg) & 0xFFFFFFFFFFFFFFFF)
        elif m == 'movd':
            if ops[0].type == X86_OP_REG and ops[0].reg in XMM_MAP:
                self.set_reg(ops[0].reg, self.read_op(ops[1]) & 0xFFFFFFFF)
            else:
                self.write_op(ops[0], self.read_op(ops[1]) & 0xFFFFFFFF)
        elif m == 'movq':
            if ops[0].type == X86_OP_REG and ops[0].reg in XMM_MAP:
                self.set_reg(ops[0].reg, self.read_op(ops[1]) & 0xFFFFFFFFFFFFFFFF)
            else:
                self.write_op(ops[0], self.read_op(ops[1]) & 0xFFFFFFFFFFFFFFFF)
        elif m == 'lea':
            self.write_op(ops[0], self.eff_addr(ops[1]))
        elif m == 'rep movsb':
            cnt, src, dst = self.regs['ecx'], self.regs['esi'], self.regs['edi']
            for _ in range(cnt):
                self.write_u8(dst, self.read_u8(src))
                src = (src + 1) & 0xFFFFFFFF
                dst = (dst + 1) & 0xFFFFFFFF
            self.regs['ecx'] = 0; self.regs['esi'] = src; self.regs['edi'] = dst
        elif m == 'rep movsd':
            cnt, src, dst = self.regs['ecx'], self.regs['esi'], self.regs['edi']
            for _ in range(cnt):
                self.write_u32(dst, self.read_u32(src))
                src = (src + 4) & 0xFFFFFFFF
                dst = (dst + 4) & 0xFFFFFFFF
            self.regs['ecx'] = 0; self.regs['esi'] = src; self.regs['edi'] = dst
        elif m == 'rep stosb':
            cnt, val, dst = self.regs['ecx'], self.regs['eax'] & 0xFF, self.regs['edi']
            for _ in range(cnt):
                self.write_u8(dst, val)
                dst = (dst + 1) & 0xFFFFFFFF
            self.regs['ecx'] = 0; self.regs['edi'] = dst
        elif m == 'rep stosd':
            cnt, val, dst = self.regs['ecx'], self.regs['eax'], self.regs['edi']
            for _ in range(cnt):
                self.write_u32(dst, val)
                dst = (dst + 4) & 0xFFFFFFFF
            self.regs['ecx'] = 0; self.regs['edi'] = dst
        elif m == 'add':
            a = self.read_op(ops[0]); b = self.read_op(ops[1])
            sz = ops[0].size; bits = sz * 8; mask = (1 << bits) - 1
            if ops[1].type == X86_OP_IMM and ops[1].size == 1 and sz > 1 and (b & 0x80):
                b |= (~0xFF) & mask
            res = a + b
            sa = (a >> (bits - 1)) & 1; sb = (b >> (bits - 1)) & 1; sr = ((res & mask) >> (bits - 1)) & 1
            self.write_op(ops[0], res & mask)
            self.update_flags_int(res, sz, res > mask, 1 if (sa == sb and sr != sa) else 0)
        elif m == 'sub':
            a = self.read_op(ops[0]); b = self.read_op(ops[1])
            sz = ops[0].size; bits = sz * 8; mask = (1 << bits) - 1
            if ops[1].type == X86_OP_IMM and ops[1].size == 1 and sz > 1 and (b & 0x80):
                b |= (~0xFF) & mask
            res = (a - b) & mask
            sa = (a >> (bits - 1)) & 1; sb = (b >> (bits - 1)) & 1; sr = (res >> (bits - 1)) & 1
            self.write_op(ops[0], res)
            self.update_flags_int(res, sz, a < b, 1 if (sa != sb and sr != sa) else 0)
        elif m == 'cmp':
            a = self.read_op(ops[0]); b = self.read_op(ops[1])
            sz = ops[0].size; bits = sz * 8; mask = (1 << bits) - 1
            if ops[1].type == X86_OP_IMM and ops[1].size == 1 and sz > 1 and (b & 0x80):
                b |= (~0xFF) & mask
            res = (a - b) & mask
            sa = (a >> (bits - 1)) & 1; sb = (b >> (bits - 1)) & 1; sr = (res >> (bits - 1)) & 1
            self.update_flags_int(res, sz, a < b, 1 if (sa != sb and sr != sa) else 0)
        elif m == 'inc':
            a = self.read_op(ops[0]); sz = ops[0].size; bits = sz * 8; mask = (1 << bits) - 1
            res = (a + 1) & mask
            self.write_op(ops[0], res)
            self.update_flags_int(res, sz, self.cf, 1 if res == (1 << (bits - 1)) else 0)
        elif m == 'dec':
            a = self.read_op(ops[0]); sz = ops[0].size; bits = sz * 8; mask = (1 << bits) - 1
            res = (a - 1) & mask
            self.write_op(ops[0], res)
            self.update_flags_int(res, sz, self.cf, 1 if a == (1 << (bits - 1)) else 0)
        elif m == 'xadd':
            a = self.read_op(ops[0]); b = self.read_op(ops[1])
            sz = ops[0].size; mask = (1 << (sz * 8)) - 1
            res = (a + b) & mask
            self.write_op(ops[0], res)
            self.write_op(ops[1], a)
            self.update_flags_int(res, sz, (a + b) > mask, 0)
        elif m == 'not':
            sz = ops[0].size; mask = (1 << (sz * 8)) - 1
            self.write_op(ops[0], (~self.read_op(ops[0])) & mask)
        elif m == 'neg':
            a = self.read_op(ops[0]); sz = ops[0].size; bits = sz * 8; mask = (1 << bits) - 1
            res = (-a) & mask
            self.write_op(ops[0], res)
            self.update_flags_int(res, sz, a != 0, a == (1 << (bits - 1)))
        elif m == 'xor':
            res = self.read_op(ops[0]) ^ self.read_op(ops[1])
            self.write_op(ops[0], res)
            self.update_flags_int(res, ops[0].size, 0, 0)
        elif m == 'or':
            res = self.read_op(ops[0]) | self.read_op(ops[1])
            self.write_op(ops[0], res)
            self.update_flags_int(res, ops[0].size, 0, 0)
        elif m == 'and':
            a = self.read_op(ops[0]); b = self.read_op(ops[1])
            sz = ops[0].size; mask = (1 << (sz * 8)) - 1
            if ops[1].type == X86_OP_IMM and ops[1].size == 1 and sz > 1 and (b & 0x80):
                b |= (~0xFF) & mask
            res = a & b
            self.write_op(ops[0], res)
            self.update_flags_int(res, sz, 0, 0)
        elif m == 'test':
            res = self.read_op(ops[0]) & self.read_op(ops[1])
            self.update_flags_int(res, ops[0].size, 0, 0)
        elif m in ('shl', 'sal'):
            a = self.read_op(ops[0]); c = self.read_op(ops[1]) & 0x1F
            sz = ops[0].size; mask = (1 << (sz * 8)) - 1
            res = (a << c) & mask
            self.write_op(ops[0], res)
            if c: self.update_flags_int(res, sz, (a >> (sz * 8 - c)) & 1 if c <= sz * 8 else 0, 0)
        elif m == 'shr':
            a = self.read_op(ops[0]); c = self.read_op(ops[1]) & 0x1F
            res = a >> c
            self.write_op(ops[0], res)
            if c: self.update_flags_int(res, ops[0].size, (a >> (c - 1)) & 1, 0)
        elif m == 'sar':
            a = self.read_op(ops[0]); c = self.read_op(ops[1]) & 0x1F
            sz = ops[0].size; bits = sz * 8; mask = (1 << bits) - 1
            sa = a - (1 << bits) if (a >> (bits - 1)) else a
            res = (sa >> c) & mask
            self.write_op(ops[0], res)
            if c: self.update_flags_int(res, sz, (sa >> (c - 1)) & 1, 0)
        elif m == 'imul':
            if len(ops) == 2:
                a = self.read_op(ops[0]); b = self.read_op(ops[1])
            else:
                a = self.read_op(ops[1]); b = self.read_op(ops[2])
            if a & 0x80000000: a -= 1 << 32
            if b & 0x80000000: b -= 1 << 32
            self.write_op(ops[0], (a * b) & 0xFFFFFFFF)
        elif m == 'cdq':
            self.regs['edx'] = 0xFFFFFFFF if (self.regs['eax'] & 0x80000000) else 0
        elif m == 'idiv':
            d = self.read_op(ops[0])
            if d & 0x80000000: d -= 1 << 32
            num = (self.regs['edx'] << 32) | self.regs['eax']
            if num & (1 << 63): num -= 1 << 64
            q = int(num / d)
            r = num - q * d
            self.regs['eax'] = q & 0xFFFFFFFF
            self.regs['edx'] = r & 0xFFFFFFFF
        elif m in ('xorps', 'xorpd'):
            if ops[0].type == X86_OP_REG and ops[1].type == X86_OP_REG and ops[0].reg == ops[1].reg:
                self.set_reg(ops[0].reg, 0)
            else:
                self.write_op(ops[0], self.read_op(ops[0]) ^ self.read_op(ops[1]))
        elif m in ('andps', 'andpd'):
            self.write_op(ops[0], self.read_op(ops[0]) & self.read_op(ops[1]))
        elif m in ('andnps', 'andnpd'):
            self.write_op(ops[0], (~self.read_op(ops[0])) & self.read_op(ops[1]))
        elif m in ('orps', 'orpd'):
            self.write_op(ops[0], self.read_op(ops[0]) | self.read_op(ops[1]))
        elif m in ('addss', 'subss', 'mulss', 'divss', 'minss', 'maxss', 'cmpnless'):
            a = u32_to_f32(self.read_op(ops[0]))
            b = u32_to_f32(self.read_op(ops[1]))
            if m == 'addss': r = a + b
            elif m == 'subss': r = a - b
            elif m == 'mulss': r = a * b
            elif m == 'divss': r = a / b if b != 0.0 else math.copysign(math.inf, a)
            elif m == 'minss': r = b if b < a else a
            elif m == 'maxss': r = b if b > a else a
            elif m == 'cmpnless':
                cur = self.get_reg(ops[0].reg)
                self.set_reg(ops[0].reg, (cur & ~0xFFFFFFFF) | (0xFFFFFFFF if (not (a <= b)) else 0))
                self.eip = next_eip
                return
            cur = self.get_reg(ops[0].reg)
            self.set_reg(ops[0].reg, (cur & ~0xFFFFFFFF) | f32_to_u32(r))
        elif m == 'sqrtss':
            b = u32_to_f32(self.read_op(ops[1]))
            cur = self.get_reg(ops[0].reg)
            self.set_reg(ops[0].reg, (cur & ~0xFFFFFFFF) | f32_to_u32(math.sqrt(b)))
        elif m in ('addsd', 'subsd', 'mulsd', 'divsd', 'minsd', 'maxsd'):
            a = u64_to_f64(self.read_op(ops[0]))
            b = u64_to_f64(self.read_op(ops[1]))
            if m == 'addsd': r = a + b
            elif m == 'subsd': r = a - b
            elif m == 'mulsd': r = a * b
            elif m == 'divsd': r = a / b
            elif m == 'minsd': r = b if b < a else a
            elif m == 'maxsd': r = b if b > a else a
            cur = self.get_reg(ops[0].reg)
            self.set_reg(ops[0].reg, (cur & ~0xFFFFFFFFFFFFFFFF) | f64_to_u64(r))
        elif m in ('ucomiss', 'comiss'):
            a = u32_to_f32(self.read_op(ops[0]))
            b = u32_to_f32(self.read_op(ops[1]))
            if math.isnan(a) or math.isnan(b): self.zf, self.pf, self.cf = 1, 1, 1
            elif a > b: self.zf, self.pf, self.cf = 0, 0, 0
            elif a < b: self.zf, self.pf, self.cf = 0, 0, 1
            else: self.zf, self.pf, self.cf = 1, 0, 0
            self.of = self.sf = 0
        elif m in ('ucomisd', 'comisd'):
            a = u64_to_f64(self.read_op(ops[0]))
            b = u64_to_f64(self.read_op(ops[1]))
            if math.isnan(a) or math.isnan(b): self.zf, self.pf, self.cf = 1, 1, 1
            elif a > b: self.zf, self.pf, self.cf = 0, 0, 0
            elif a < b: self.zf, self.pf, self.cf = 0, 0, 1
            else: self.zf, self.pf, self.cf = 1, 0, 0
            self.of = self.sf = 0
        elif m == 'cvtsi2ss':
            iv = self.read_op(ops[1])
            if iv & 0x80000000: iv -= 1 << 32
            cur = self.get_reg(ops[0].reg)
            self.set_reg(ops[0].reg, (cur & ~0xFFFFFFFF) | f32_to_u32(float(iv)))
        elif m == 'cvtsi2sd':
            iv = self.read_op(ops[1])
            if iv & 0x80000000: iv -= 1 << 32
            cur = self.get_reg(ops[0].reg)
            self.set_reg(ops[0].reg, (cur & ~0xFFFFFFFFFFFFFFFF) | f64_to_u64(float(iv)))
        elif m == 'cvtss2sd':
            fv = u32_to_f32(self.read_op(ops[1]))
            cur = self.get_reg(ops[0].reg)
            self.set_reg(ops[0].reg, (cur & ~0xFFFFFFFFFFFFFFFF) | f64_to_u64(float(fv)))
        elif m == 'cvtsd2ss':
            dv = u64_to_f64(self.read_op(ops[1]))
            cur = self.get_reg(ops[0].reg)
            self.set_reg(ops[0].reg, (cur & ~0xFFFFFFFF) | f32_to_u32(float(dv)))
        elif m in ('cvttss2si', 'cvtss2si'):
            fv = u32_to_f32(self.read_op(ops[1]))
            self.write_op(ops[0], int(fv) & 0xFFFFFFFF)
        elif m in ('cvttsd2si', 'cvtsd2si'):
            dv = u64_to_f64(self.read_op(ops[1]))
            self.write_op(ops[0], int(dv) & 0xFFFFFFFF)
        elif m == 'fld':
            if ops[0].size == 4: self.fpu.append(u32_to_f32(self.read_u32(self.eff_addr(ops[0]))))
            elif ops[0].size == 8: self.fpu.append(u64_to_f64(self.read_u64(self.eff_addr(ops[0]))))
        elif m in ('fst', 'fstp'):
            if not self.fpu:
                raise RuntimeError(f'Empty FPU stack at 0x{ins.address:06x}; trace:\n' + '\n'.join(self.trace[-15:]))
            v = self.fpu[-1] if m == 'fst' else self.fpu.pop()
            if ops[0].size == 4: self.write_u32(self.eff_addr(ops[0]), f32_to_u32(v))
            elif ops[0].size == 8: self.write_u64(self.eff_addr(ops[0]), f64_to_u64(v))
        elif m == 'fldz': self.fpu.append(0.0)
        elif m == 'fld1': self.fpu.append(1.0)
        elif m == 'fchs':
            if not self.fpu:
                raise RuntimeError(f'Empty FPU stack at 0x{ins.address:06x}')
            self.fpu[-1] = -self.fpu[-1]
        elif m == 'leave':
            self.regs['esp'] = self.regs['ebp']
            self.regs['ebp'] = self.pop32()
        else:
            raise RuntimeError(f'Unhandled instruction at 0x{ins.address:06x}: {ins.mnemonic} {ins.op_str}')

        self.eip = next_eip
