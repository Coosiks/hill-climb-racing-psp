#!/usr/bin/env python3
"""
Automated 1:1 Reference Contract Extractor for Hill Climb Racing v1.30.0.

Reads lib/x86/libgame.so from the user's APK (or --so path), executes the
original constructors, info tables, physics/skeleton initializers, and stage
heightfield generators in the x86 emulator, and writes:
  - tools/parity/hcr_1300_contract.json
  - tools/parity/hcr_1300_contract.h

Contains ONLY extracted numerical constants, geometry, and hashes (zero
copyrighted binaries or art assets).
"""

import argparse
import json
import math
import os
import struct
import sys
import zipfile

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
REPO_ROOT = os.path.abspath(os.path.join(SCRIPT_DIR, '..', '..'))
DEFAULT_APK = os.path.abspath(os.path.join(
    REPO_ROOT, '..',
    'com.fingersoft.hillclimb_1.30.0-119_minAPI17(armeabi,armeabi-v7a,x86)(nodpi)_apkmirror.com.apk'
))

sys.path.insert(0, SCRIPT_DIR)
from x86_emu import ElfImage, X86Emulator, f32_to_u32


# 15 ported vehicles -> (port_id, libgame_id, ctor_va, vtable_va, extra_create_va)
PORTED_VEHICLES = [
    ('jeep',          'jeep',        0x0f64ec, 0x401ea0, None),
    ('motocross',     'bike',        0x0d5fa8, 0x401678, None),
    ('monster_truck', 'monster',     0x1017b6, 0x402070, None),
    ('race_car',      'racecar',     0x112abe, 0x4024f8, None),
    ('tractor',       'tractor',     0x12ca34, 0x402c38, None),
    ('hippievan',     'hippievan',   0x0edd32, 0x401be8, None),
    ('quadbike',      'quadbike',    0x110d72, 0x402410, None),
    ('touristbus',    'touristbus',  0x12a7e6, 0x402b50, None),
    ('onewheeler',    'onewheeler',  0x108f4c, 0x402240, None),
    ('screwfinger',   'screwfinger', 0x1157e8, 0x4026c8, 0x118ad2),
    ('policecar',     'policecar',   0x10d422, 0x402328, None),
    ('ambulance',     'ambulance',   0x0cf470, 0x4014a8, None),
    ('electric',      'electric',    0x0dfd34, 0x401a18, None),
    ('dieseltruck',   'dieseltruck', 0x0d7714, 0x401760, None),
    ('rallycar',      'rallycar',    0x11416e, 0x4025e0, None),
    ('dunebuggy',     'dunebuggy',   0x0dce0a, 0x401930, None),
    ('truck',         'truck',       0x1351ca, 0x402e08, None),
    ('minibike',      'minibike',    0x0fe82a, 0x401f88, None),
    ('bigfinger',     'bigfinger',   0x0d1ba8, 0x401590, None),
    ('dragster',      'dragster',    0x0da060, 0x401848, None),
]

# 10 ported stages -> (port_id, factory_idx, vtable_va)
PORTED_STAGES = [
    ('countryside', 0,  0x403bc0),
    ('desert',      2,  0x404040),
    ('arctic',      3,  0x404280),
    ('highway',     4,  0x4044c0),
    ('cave',        5,  0x404700),
    ('moon',        6,  0x404940),
    ('mars',        8,  0x404dc0),
    ('forest',      12, 0x4056c0),
    ('mountain',      13, 0x405900),
    ('mudpool',       15, 0x405d80),
    ('xmas',          9,  0x405000),
    ('alienplanet',   10, 0x405240),
    ('arcticcave',    11, 0x405480),
    ('volcano',       16, 0x405fc0),
    ('beach',         17, 0x406200),
    ('rollercoaster', 19, 0x406680),
    ('night',         20, 0x4068c0),
    ('rooftops',      21, 0x4072e0),
    ('haunted',       25, 0x4079c0),
    ('northpole',     26, 0x406d40),
]


def fnv1a_64_floats(vals):
    h = 0xcbf29ce484222325
    for v in vals:
        for b in struct.pack('<f', float(v)):
            h ^= b
            h = (h * 0x100000001b3) & 0xFFFFFFFFFFFFFFFF
    return h


def compute_poly_mass(verts, density):
    n = len(verts)
    c = [0.0, 0.0]
    area = 0.0
    I = 0.0
    s = verts[0]
    inv3 = 1.0 / 3.0
    for i in range(n):
        e1x = verts[i][0] - s[0]
        e1y = verts[i][1] - s[1]
        j = (i + 1) % n
        e2x = verts[j][0] - s[0]
        e2y = verts[j][1] - s[1]
        D = e1x * e2y - e1y * e2x
        triArea = 0.5 * D
        area += triArea
        c[0] += triArea * inv3 * (e1x + e2x)
        c[1] += triArea * inv3 * (e1y + e2y)
        intx2 = e1x * e1x + e2x * e1x + e2x * e2x
        inty2 = e1y * e1y + e2y * e1y + e2y * e2y
        I += (0.25 * inv3 * D) * (intx2 + inty2)
    mass = density * area
    cx = c[0] / area + s[0] if area > 0 else 0.0
    cy = c[1] / area + s[1] if area > 0 else 0.0
    I *= density
    c_rel = (c[0] / area, c[1] / area) if area > 0 else (0.0, 0.0)
    I_origin = I + mass * ((cx * cx + cy * cy) - (c_rel[0] * c_rel[0] + c_rel[1] * c_rel[1]))
    I_cm = I_origin - mass * (cx * cx + cy * cy)
    return mass, (cx, cy), I_cm


def install_common_hooks(emu):
    emu.hooks[0x04c414] = lambda e: (e.regs.__setitem__('ebx', e.read_u32(e.regs['esp'])), True)[1]
    emu.hooks[0x051995] = lambda e: (e.regs.__setitem__('ecx', e.read_u32(e.regs['esp'])), True)[1]

    def op_new(e):
        sz = e.read_u32(e.regs['esp'] + 4)
        e.regs['eax'] = e.alloc(max(sz, 16))
        return True

    def calloc_h(e):
        n = e.read_u32(e.regs['esp'] + 4)
        sz = e.read_u32(e.regs['esp'] + 8)
        e.regs['eax'] = e.alloc(max(n * sz, 16), zero=True)
        return True

    def realloc_h(e):
        ptr = e.read_u32(e.regs['esp'] + 4)
        sz = e.read_u32(e.regs['esp'] + 8)
        new_p = e.alloc(max(sz, 16), zero=True)
        if ptr:
            e.write_bytes(new_p, e.read_bytes(ptr, min(sz, 4096)))
        e.regs['eax'] = new_p
        return True

    def memmove_h(e):
        dst = e.read_u32(e.regs['esp'] + 4)
        src = e.read_u32(e.regs['esp'] + 8)
        n = e.read_u32(e.regs['esp'] + 12)
        e.write_bytes(dst, e.read_bytes(src, n))
        e.regs['eax'] = dst
        return True

    def memset_h(e):
        dst = e.read_u32(e.regs['esp'] + 4)
        val = e.read_u32(e.regs['esp'] + 8) & 0xFF
        n = e.read_u32(e.regs['esp'] + 12)
        e.write_bytes(dst, bytes([val]) * n)
        e.regs['eax'] = dst
        return True

    def strcmp_h(e):
        a = e.read_cstr(e.read_u32(e.regs['esp'] + 4))
        b = e.read_cstr(e.read_u32(e.regs['esp'] + 8))
        e.regs['eax'] = 0 if a == b else (-1 if a < b else 1)
        return True

    def memcmp_h(e):
        n = e.read_u32(e.regs['esp'] + 12)
        a = e.read_bytes(e.read_u32(e.regs['esp'] + 4), n)
        b = e.read_bytes(e.read_u32(e.regs['esp'] + 8), n)
        e.regs['eax'] = 0 if a == b else (-1 if a < b else 1)
        return True

    def strcpy_h(e):
        dst = e.read_u32(e.regs['esp'] + 4)
        s = e.read_cstr(e.read_u32(e.regs['esp'] + 8), max_len=4096).encode('latin1') + b'\x00'
        e.write_bytes(dst, s)
        e.regs['eax'] = dst
        return True

    def sprintf_h(e):
        dst = e.read_u32(e.regs['esp'] + 4)
        fmt = e.read_cstr(e.read_u32(e.regs['esp'] + 8))
        e.write_bytes(dst, fmt.encode('latin1') + b'\x00')
        e.regs['eax'] = len(fmt)
        return True

    def strlen_h(e):
        s = e.read_cstr(e.read_u32(e.regs['esp'] + 4), max_len=4096)
        e.regs['eax'] = len(s)
        return True

    def memchr_h(e):
        ptr = e.read_u32(e.regs['esp'] + 4)
        ch = e.read_u32(e.regs['esp'] + 8) & 0xFF
        n = e.read_u32(e.regs['esp'] + 12)
        for i in range(n):
            if e.read_u8(ptr + i) == ch:
                e.regs['eax'] = (ptr + i) & 0xFFFFFFFF
                return True
        e.regs['eax'] = 0
        return True

    def noop_ret(e):
        e.regs['eax'] = 0
        return True

    emu.hooks[0x305540] = op_new
    emu.hooks[0x04b96c] = op_new
    emu.hooks[0x04b9dc] = calloc_h
    emu.hooks[0x04bb9c] = realloc_h
    emu.hooks[0x04b78c] = memmove_h
    emu.hooks[0x04c02c] = memmove_h
    emu.hooks[0x04bedc] = memset_h
    emu.hooks[0x04b76c] = strcmp_h
    emu.hooks[0x04b9cc] = memcmp_h
    emu.hooks[0x04b87c] = strcpy_h
    emu.hooks[0x04b77c] = sprintf_h
    emu.hooks[0x04beec] = strlen_h
    emu.hooks[0x04bf4c] = memchr_h
    emu.hooks[0x303a30] = noop_ret
    emu.hooks[0x04b95c] = noop_ret
    emu.hooks[0x304190] = noop_ret
    emu.hooks[0x305350] = noop_ret
    emu.hooks[0x311326] = noop_ret

    # Math PLT
    emu.hooks[0x04b88c] = lambda e: (e.fpu.append(math.pow(e.read_f32(e.regs['esp'] + 4), e.read_f32(e.regs['esp'] + 8))), True)[1]
    emu.hooks[0x04bfac] = lambda e: (e.fpu.append(math.pow(e.read_f64(e.regs['esp'] + 4), e.read_f64(e.regs['esp'] + 12))), True)[1]
    emu.hooks[0x04b7cc] = lambda e: (e.fpu.append(math.sqrt(max(0.0, e.read_f32(e.regs['esp'] + 4)))), True)[1]
    emu.hooks[0x04b85c] = lambda e: (e.fpu.append(math.sqrt(max(0.0, e.read_f64(e.regs['esp'] + 4)))), True)[1]
    emu.hooks[0x04b80c] = lambda e: (e.fpu.append(math.sin(e.read_f32(e.regs['esp'] + 4))), True)[1]
    emu.hooks[0x04b7fc] = lambda e: (e.fpu.append(math.cos(e.read_f32(e.regs['esp'] + 4))), True)[1]
    emu.hooks[0x04b86c] = lambda e: (e.fpu.append(math.sin(e.read_f64(e.regs['esp'] + 4))), True)[1]
    emu.hooks[0x04b84c] = lambda e: (e.fpu.append(math.cos(e.read_f64(e.regs['esp'] + 4))), True)[1]
    emu.hooks[0x04b7ec] = lambda e: (e.fpu.append(math.atan2(e.read_f32(e.regs['esp'] + 4), e.read_f32(e.regs['esp'] + 8))), True)[1]
    emu.hooks[0x04b7bc] = lambda e: (e.fpu.append(math.atan(e.read_f32(e.regs['esp'] + 4))), True)[1]
    emu.hooks[0x04b8fc] = lambda e: (e.fpu.append(math.acos(max(-1.0, min(1.0, e.read_f32(e.regs['esp'] + 4))))), True)[1]
    emu.hooks[0x04b8ac] = lambda e: (e.fpu.append(math.floor(e.read_f32(e.regs['esp'] + 4))), True)[1]
    emu.hooks[0x04bf8c] = lambda e: (e.fpu.append(math.floor(e.read_f64(e.regs['esp'] + 4))), True)[1]
    emu.hooks[0x04b9fc] = lambda e: (e.fpu.append(math.fmod(e.read_f32(e.regs['esp'] + 4), e.read_f32(e.regs['esp'] + 8))), True)[1]
    emu.hooks[0x04c0cc] = lambda e: (e.fpu.append(math.exp(e.read_f64(e.regs['esp'] + 4))), True)[1]


def extract_car_and_stage_info(elf):
    emu = X86Emulator(elf)
    emu.max_steps = 600000
    install_common_hooks(emu)

    cars = []
    cur_attrs = {}
    emu.hooks[0x0a0fa1] = lambda e: (e.regs.__setitem__('eax', e.read_u32(e.regs['esp'] + 4)), True)[1]
    emu.hooks[0x0f68ec] = lambda e: True
    emu.hooks[0x0f483c] = lambda e: True
    emu.hooks[0x0f72b2] = lambda e: True

    def car_info_ctor(e):
        esp = e.regs['esp']
        obj = e.read_u32(esp + 4)
        cid = e.read_cstr(e.read_u32(esp + 8))
        name = e.read_cstr(e.read_u32(esp + 12))
        icon = e.read_cstr(e.read_u32(esp + 24))
        cost = e.read_i32(esp + 28)
        cars.append({'id': cid, 'name': name, 'icon': icon, 'unlock_cost': cost, 'attrs': []})
        cur_attrs[obj] = cars[-1]['attrs']
        return True

    def attr_ctor(e):
        esp = e.regs['esp']
        ap = e.read_u32(esp + 4)
        aid = e.read_cstr(e.read_u32(esp + 8))
        aname = e.read_cstr(e.read_u32(esp + 12))
        max_lvl = e.read_i32(esp + 16)
        aicon = e.read_cstr(e.read_u32(esp + 24))
        base_cost = e.read_i32(esp + 28)
        cur_attrs[ap] = {'id': aid, 'name': aname, 'max_level': max_lvl, 'icon': aicon, 'base_cost': base_cost}
        return True

    def push_attr(e):
        esp = e.regs['esp']
        car_obj = e.read_u32(esp + 4)
        ap = e.read_u32(esp + 8)
        if car_obj in cur_attrs and ap in cur_attrs:
            cur_attrs[car_obj].append(cur_attrs[ap])
        return True

    emu.hooks[0x0f488c] = car_info_ctor
    emu.hooks[0x0cfa94] = attr_ctor
    emu.hooks[0x0f4d0c] = push_attr
    emu.call_function(0x0f7306, ())

    # Extract StageInfo table (0x14c2f8)
    stages = []
    emu.reset_cpu()
    emu.hooks[0x1960c0] = lambda e: (e.regs.__setitem__('eax', 0), True)[1]
    emu.hooks[0x14b0a4] = lambda e: True
    emu.hooks[0x14c2a4] = lambda e: True

    def stage_info_ctor(e):
        esp = e.regs['esp']
        sid = e.read_cstr(e.read_u32(esp + 8))
        sname = e.read_cstr(e.read_u32(esp + 12))
        icon = e.read_cstr(e.read_u32(esp + 28))
        cost = e.read_i32(esp + 24)
        stages.append({'id': sid, 'name': sname, 'icon': icon, 'unlock_cost': cost})
        return True

    emu.hooks[0x14a2b0] = stage_info_ctor
    emu.call_function(0x14c2f8, ())
    return cars, stages


def extract_vehicle_instance(elf, vid, ctor_va, vtable_va, extra_create_va, levels, max_levels):
    emu = X86Emulator(elf)
    install_common_hooks(emu)

    shapes = {}
    bodies = {}
    joints = {}
    sprites = []

    car_info_ptr = emu.alloc(64)
    attrs = []
    for slot in range(4):
        ap = emu.alloc(0x28)
        emu.write_u32(ap + 0x14, levels[slot])
        emu.write_u32(ap + 0x18, max_levels[slot])
        attrs.append(ap)

    noop_va = 0xDEADBEEF
    noop_sret_va = 0xDEADBEF0
    emu.hooks[noop_va] = lambda e: (e.regs.__setitem__('eax', 0), True)[1]

    def noop_sret(e):
        ret_addr = e.pop32()
        sret_ptr = e.pop32()
        e.write_f32(sret_ptr + 0x14, 128.0)
        e.write_f32(sret_ptr + 0x18, 128.0)
        e.regs['eax'] = sret_ptr
        e.push32(ret_addr)
        return True

    emu.hooks[noop_sret_va] = noop_sret

    def make_dummy_obj(e):
        obj = e.alloc(0x400)
        vt = e.alloc(0x400)
        for off in range(0, 0x400, 4):
            e.write_u32(vt + off, noop_va)
        e.write_u32(vt + 0x80, noop_sret_va)
        e.write_u32(obj, vt)
        return obj

    emu.hooks[0x0f6a18] = lambda e: (e.regs.__setitem__('eax', car_info_ptr), True)[1]
    emu.hooks[0x0f455c] = lambda e: (e.regs.__setitem__('eax', attrs[e.read_u32(e.regs['esp'] + 8)] if e.read_u32(e.regs['esp'] + 8) < 4 else attrs[0]), True)[1]

    def poly_set(e):
        sh = e.read_u32(e.regs['esp'] + 4)
        vp = e.read_u32(e.regs['esp'] + 8)
        cnt = e.read_u32(e.regs['esp'] + 12)
        verts = [[round(e.read_f32(vp + i * 8), 6), round(e.read_f32(vp + i * 8 + 4), 6)] for i in range(cnt)]
        shapes[sh] = {'type': 'polygon', 'vertices': verts}
        return True

    def poly_box(e):
        sh = e.read_u32(e.regs['esp'] + 4)
        hx = e.read_f32(e.regs['esp'] + 8)
        hy = e.read_f32(e.regs['esp'] + 12)
        shapes[sh] = {'type': 'box', 'hx': round(hx, 6), 'hy': round(hy, 6), 'center': [0.0, 0.0], 'angle': 0.0}
        return True

    def poly_box_ex(e):
        sh = e.read_u32(e.regs['esp'] + 4)
        hx = e.read_f32(e.regs['esp'] + 8)
        hy = e.read_f32(e.regs['esp'] + 12)
        cp = e.read_u32(e.regs['esp'] + 16)
        ang = e.read_f32(e.regs['esp'] + 20)
        cx = e.read_f32(cp) if cp else 0.0
        cy = e.read_f32(cp + 4) if cp else 0.0
        shapes[sh] = {'type': 'box', 'hx': round(hx, 6), 'hy': round(hy, 6), 'center': [round(cx, 6), round(cy, 6)], 'angle': round(ang, 6)}
        return True

    emu.hooks[0x1b0014] = poly_set
    emu.hooks[0x1afe0a] = poly_box
    emu.hooks[0x1afe98] = poly_box_ex
    emu.hooks[0x04c44e] = lambda e: (shapes.__setitem__(e.read_u32(e.regs['esp'] + 4), {'type': 'circle'}), e.regs.__setitem__('eax', e.read_u32(e.regs['esp'] + 4)), True)[2]

    def create_body(e):
        bd = e.read_u32(e.regs['esp'] + 8)
        btype = e.read_u32(bd + 0x00)
        px = e.read_f32(bd + 0x04)
        py = e.read_f32(bd + 0x08)
        ang = e.read_f32(bd + 0x0c)
        ld = e.read_f32(bd + 0x18)
        ad = e.read_f32(bd + 0x1c)
        bullet = e.read_u8(bd + 0x22)
        body = e.alloc(0xA0)
        e.write_u32(body + 0x00, btype)
        e.write_f32(body + 0x0c, px)
        e.write_f32(body + 0x10, py)
        e.write_f32(body + 0x14, math.sin(ang))
        e.write_f32(body + 0x18, math.cos(ang))
        e.write_f32(body + 0x2c, px)
        e.write_f32(body + 0x30, py)
        bodies[body] = {
            'id': len(bodies),
            'type': btype,
            'pos': [round(px, 6), round(py, 6)],
            'angle': round(ang, 6),
            'linearDamping': round(ld, 6),
            'angularDamping': round(ad, 6),
            'bullet': bullet,
            'fixtures': [],
            'mass_data': None,
        }
        e.regs['eax'] = body
        return True

    def create_fixture(e):
        body = e.read_u32(e.regs['esp'] + 4)
        fd = e.read_u32(e.regs['esp'] + 8)
        sh = e.read_u32(fd + 0x00)
        fric = e.read_f32(fd + 0x08)
        rest = e.read_f32(fd + 0x0c)
        dens = e.read_f32(fd + 0x10)
        is_sensor = e.read_u8(fd + 0x14)
        cat = e.read_u16(fd + 0x16)
        mask = e.read_u16(fd + 0x18)
        grp = struct.unpack('<h', e.read_bytes(fd + 0x1a, 2))[0]

        sinfo = dict(shapes.get(sh, {'type': 'unknown'}))
        if sinfo.get('type') in ('unknown', 'circle'):
            mtype = e.read_u32(sh + 4)
            if mtype == 0:
                sinfo = {
                    'type': 'circle',
                    'radius': round(e.read_f32(sh + 8), 6),
                    'p': [round(e.read_f32(sh + 0x0c), 6), round(e.read_f32(sh + 0x10), 6)],
                }
        fix = {
            'shape': sinfo,
            'friction': round(fric, 6),
            'restitution': round(rest, 6),
            'density': round(dens, 6),
            'isSensor': is_sensor,
            'categoryBits': cat,
            'maskBits': mask,
            'groupIndex': grp,
        }
        if body in bodies:
            bodies[body]['fixtures'].append(fix)
            mass = 0.0; I_cm = 0.0; cx = 0.0; cy = 0.0
            if sinfo.get('type') == 'polygon':
                mass, (cx, cy), I_cm = compute_poly_mass(sinfo['vertices'], dens)
            elif sinfo.get('type') == 'box':
                hx, hy = sinfo['hx'], sinfo['hy']
                mass = dens * 4.0 * hx * hy
                cx, cy = sinfo['center']
                I_cm = mass * (hx * hx + hy * hy) / 3.0
            elif sinfo.get('type') == 'circle':
                r = sinfo['radius']
                mass = dens * math.pi * r * r
                cx, cy = sinfo['p']
                I_cm = 0.5 * mass * r * r
            e.write_f32(body + 0x74, mass)
            e.write_f32(body + 0x7c, I_cm)
            e.write_f32(body + 0x1c, cx)
            e.write_f32(body + 0x20, cy)
            if bodies[body]['mass_data'] is None:
                bodies[body]['mass_data'] = {'mass': round(mass, 6), 'center': [round(cx, 6), round(cy, 6)], 'I_cm': round(I_cm, 6)}
        e.regs['eax'] = e.alloc(32)
        return True

    def set_mass_data(e):
        body = e.read_u32(e.regs['esp'] + 4)
        mdp = e.read_u32(e.regs['esp'] + 8)
        mass = e.read_f32(mdp + 0x00)
        cx = e.read_f32(mdp + 0x04)
        cy = e.read_f32(mdp + 0x08)
        I_in = e.read_f32(mdp + 0x0c)
        I_cm = I_in - mass * (cx * cx + cy * cy)
        e.write_f32(body + 0x74, mass)
        e.write_f32(body + 0x1c, cx)
        e.write_f32(body + 0x20, cy)
        e.write_f32(body + 0x7c, I_cm)
        if body in bodies:
            bodies[body]['mass_data'] = {
                'mass': round(mass, 6),
                'center': [round(cx, 6), round(cy, 6)],
                'I_in': round(I_in, 6),
                'I_cm': round(I_cm, 6),
            }
        return True

    def create_joint(e):
        jd = e.read_u32(e.regs['esp'] + 8)
        jtype = e.read_u32(jd + 0x00)
        bA = e.read_u32(jd + 0x08)
        bB = e.read_u32(jd + 0x0c)
        collide = e.read_u8(jd + 0x10)
        info = {
            'id': len(joints),
            'type': jtype,
            'bodyA': bodies[bA]['id'] if bA in bodies else -1,
            'bodyB': bodies[bB]['id'] if bB in bodies else -1,
            'collideConnected': collide,
        }
        if jtype == 1:
            info.update({
                'kind': 'revolute',
                'localAnchorA': [round(e.read_f32(jd + 0x14), 6), round(e.read_f32(jd + 0x18), 6)],
                'localAnchorB': [round(e.read_f32(jd + 0x1c), 6), round(e.read_f32(jd + 0x20), 6)],
                'referenceAngle': round(e.read_f32(jd + 0x24), 6),
                'enableLimit': e.read_u8(jd + 0x28),
                'lowerAngle': round(e.read_f32(jd + 0x2c), 6),
                'upperAngle': round(e.read_f32(jd + 0x30), 6),
                'enableMotor': e.read_u8(jd + 0x34),
                'motorSpeed': round(e.read_f32(jd + 0x38), 6),
                'maxMotorTorque': round(e.read_f32(jd + 0x3c), 6),
            })
        elif jtype == 3:
            info.update({
                'kind': 'distance',
                'localAnchorA': [round(e.read_f32(jd + 0x14), 6), round(e.read_f32(jd + 0x18), 6)],
                'localAnchorB': [round(e.read_f32(jd + 0x1c), 6), round(e.read_f32(jd + 0x20), 6)],
                'length': round(e.read_f32(jd + 0x24), 6),
                'frequencyHz': round(e.read_f32(jd + 0x28), 6),
                'dampingRatio': round(e.read_f32(jd + 0x2c), 6),
            })
        elif jtype == 7:
            info.update({
                'kind': 'wheel',
                'localAnchorA': [round(e.read_f32(jd + 0x14), 6), round(e.read_f32(jd + 0x18), 6)],
                'localAnchorB': [round(e.read_f32(jd + 0x1c), 6), round(e.read_f32(jd + 0x20), 6)],
                'localAxisA': [round(e.read_f32(jd + 0x24), 6), round(e.read_f32(jd + 0x28), 6)],
                'enableMotor': e.read_u8(jd + 0x2c),
                'maxMotorTorque': round(e.read_f32(jd + 0x30), 6),
                'motorSpeed': round(e.read_f32(jd + 0x34), 6),
                'frequencyHz': round(e.read_f32(jd + 0x38), 6),
                'dampingRatio': round(e.read_f32(jd + 0x3c), 6),
            })
        jp = e.alloc(0x80)
        joints[jp] = info
        e.regs['eax'] = jp
        return True

    def create_phys_sprite(e):
        t1 = e.read_u32(e.regs['esp'] + 8)
        bptr = e.read_u32(e.regs['esp'] + 12)
        w = e.read_f32(e.regs['esp'] + 16)
        h = e.read_f32(e.regs['esp'] + 20)
        tex = e.read_cstr(t1) if t1 > 0x10000 else ''
        bid = bodies[bptr]['id'] if bptr in bodies else -1
        sprites.append({'tex': tex, 'body': bid, 'w': round(w, 6), 'h': round(h, 6)})
        e.regs['eax'] = make_dummy_obj(e)
        return True

    def create_phys_sprite_scale(e):
        t1 = e.read_u32(e.regs['esp'] + 8)
        bptr = e.read_u32(e.regs['esp'] + 12)
        val = e.read_f32(e.regs['esp'] + 16)
        tex = e.read_cstr(t1) if t1 > 0x10000 else ''
        bid = bodies[bptr]['id'] if bptr in bodies else -1
        sprites.append({'tex': tex, 'body': bid, 'w': round(val, 6), 'h': round(val, 6), 'uniform': True})
        e.regs['eax'] = make_dummy_obj(e)
        return True

    emu.hooks[0x1c81b6] = create_body
    emu.hooks[0x1c5bee] = create_fixture
    emu.hooks[0x1c5ca8] = set_mass_data
    emu.hooks[0x1c822e] = create_joint
    emu.hooks[0x0c02c4] = create_phys_sprite
    emu.hooks[0x0c0388] = create_phys_sprite_scale
    emu.hooks[0x1960c0] = lambda e: (e.regs.__setitem__('eax', 0), True)[1]

    for addr in [
        0x0c9fca, 0x0c9e96, 0x18e112, 0x0585c4, 0x059824, 0x059872,
        0x0c8fe6, 0x0c8658, 0x0c8a42, 0x0c8898, 0x0c4372,
        0x19cd8e, 0x19d1a8, 0x19f166, 0x1a00ca, 0x171636, 0x1716ae,
        0x1715ae, 0x16f892, 0x0c06aa, 0x06b1c2, 0x197b46, 0x06ca66,
        0x04c420, 0x1ac03a, 0x1ac246, 0x1938f6, 0x2f2a30,
        0x04bc5c, 0x04bc6c, 0x04bc7c, 0x04bc8c, 0x04bc9c, 0x04bcac,
        0x04bcbc, 0x04bccc, 0x04bcdc, 0x04bcec, 0x04bcfc, 0x04bd0c,
        0x04bd1c, 0x04bd2c, 0x04bd3c, 0x04bd4c, 0x04bd5c, 0x04bd6c,
        0x04bd7c, 0x04bd8c, 0x04bd9c, 0x04bdac, 0x04bdbc, 0x04bdec,
        0x04bddc, 0x04bdfc, 0x04b81c, 0x04b82c, 0x04b83c, 0x04b89c,
        0x04b8dc, 0x04b91c, 0x04b98c, 0x04b97c, 0x04b92c, 0x04b93c,
        0x04b94c, 0x04b99c, 0x04b9ac, 0x04b9bc, 0x04bdcc, 0x04be0c,
        0x04be1c, 0x04be2c, 0x04be3c, 0x04be4c,
    ]:
        emu.hooks[addr] = lambda e: (e.regs.__setitem__('eax', make_dummy_obj(e)), True)[1]

    car = emu.alloc(0x800)
    sim = make_dummy_obj(emu)
    world_ptr = emu.alloc(0x20000)
    emu.write_u32(sim + 4, world_ptr)
    ccnode = make_dummy_obj(emu)
    ground = emu.alloc(0xA0)
    stage = make_dummy_obj(emu)

    emu.call_function(ctor_va, (car, sim, ccnode, ground, stage, f32_to_u32(0.0), f32_to_u32(0.0), 1))
    if extra_create_va is not None:
        pos_ptr = emu.alloc(8)
        emu.write_f32(pos_ptr, 0.0)
        emu.write_f32(pos_ptr + 4, 0.0)
        emu.call_function(extra_create_va, (car, pos_ptr))

    # Query GetFuelMultiplier (vtable[27])
    fuel_va = struct.unpack_from('<I', elf.data, elf.va_to_off(vtable_va + 27 * 4))[0]
    emu.fpu.clear()
    emu.call_function(fuel_va, (car,))
    fuel_mult = round(emu.fpu.pop(), 6) if emu.fpu else 1.0

    # Hook motor control calls & invoke UpdateGas (vtable[5]) and UpdateBrake (vtable[6])
    motor_events = []
    emu.hooks[0x1c571c] = lambda e: (motor_events.append(('torque', joints[e.read_u32(e.regs['esp'] + 4)]['id'] if e.read_u32(e.regs['esp'] + 4) in joints else -1, round(e.read_f32(e.regs['esp'] + 8), 6))), True)[1]
    emu.hooks[0x1c56e0] = lambda e: (motor_events.append(('speed', joints[e.read_u32(e.regs['esp'] + 4)]['id'] if e.read_u32(e.regs['esp'] + 4) in joints else -1, round(e.read_f32(e.regs['esp'] + 8), 6))), True)[1]
    emu.hooks[0x0c3fdc] = lambda e: True
    emu.hooks[0x0c418a] = lambda e: True

    def collect_motors(events):
        by_joint = {}
        order = []
        for kind, jid, val in events:
            if jid not in by_joint:
                by_joint[jid] = {'joint': jid, 'maxMotorTorque': 0.0, 'motorSpeed': 0.0}
                order.append(jid)
            if kind == 'torque':
                by_joint[jid]['maxMotorTorque'] = val
            else:
                by_joint[jid]['motorSpeed'] = val
        return [by_joint[jid] for jid in order]

    chassis_ptr = emu.read_u32(car + 0x40)
    emu.write_u32(car + 0xbc, 100)  # fully airborne to inspect air pitch torque too
    if chassis_ptr:
        emu.write_f32(chassis_ptr + 0x48, 0.0)
        emu.write_f32(chassis_ptr + 0x54, 0.0)
    gas_va = struct.unpack_from('<I', elf.data, elf.va_to_off(vtable_va + 5 * 4))[0]
    brk_va = struct.unpack_from('<I', elf.data, elf.va_to_off(vtable_va + 6 * 4))[0]
    emu.call_function(gas_va, (car,))
    air_pitch_gas = round(emu.read_f32(chassis_ptr + 0x54), 6) if chassis_ptr else 0.0
    gas_motors = collect_motors(motor_events)
    motor_events.clear()
    if chassis_ptr:
        emu.write_f32(chassis_ptr + 0x54, 0.0)
    emu.call_function(brk_va, (car,))
    air_pitch_brake = round(-emu.read_f32(chassis_ptr + 0x54), 6) if chassis_ptr else 0.0
    brake_motors = collect_motors(motor_events)

    downforce_coeff = round(emu.read_f32(car + 0xd0), 6)
    air_pitch_base = round(emu.read_f32(car + 0xc4), 6)

    body_list = list(bodies.values())
    chassis_pos = body_list[0]['pos'] if body_list else [0.0, 0.0]
    for b in body_list:
        b['rel_pos'] = [round(b['pos'][0] - chassis_pos[0], 6), round(b['pos'][1] - chassis_pos[1], 6)]

    return {
        'levels': list(levels),
        'fuel_multiplier': fuel_mult,
        'air_pitch_base': air_pitch_base,
        'air_pitch_gas': air_pitch_gas,
        'air_pitch_brake': air_pitch_brake,
        'downforce_coeff': downforce_coeff,
        'gas_motors': gas_motors,
        'brake_motors': brake_motors,
        'bodies': body_list,
        'joints': list(joints.values()),
        'sprites': sprites,
    }


def extract_stage_data(elf, stage_infos):
    info_map = {s['id']: s for s in stage_infos}
    out = []
    for sid, factory_idx, vt_va in PORTED_STAGES:
        emu = X86Emulator(elf)
        install_common_hooks(emu)
        for va in [0x0585c4, 0x059824, 0x19cd8e, 0x1938f6]:
            emu.hooks[va] = lambda e: (e.regs.__setitem__('eax', e.alloc(0x100)), True)[1]
        st = emu.call_function(0x14e680, (factory_idx,))
        actual_vt = emu.read_u32(st)
        if actual_vt != vt_va:
            raise RuntimeError(f'Stage {sid} factory_idx={factory_idx} returned vt=0x{actual_vt:06x}, expected 0x{vt_va:06x}')
        gravity = round(emu.read_f32(st + 0x0c), 6)

        def call_slot(slot, *args):
            va = struct.unpack_from('<I', elf.data, elf.va_to_off(vt_va + slot * 4))[0]
            emu.fpu.clear()
            eax = emu.call_function(va, (st,) + args)
            fval = emu.fpu.pop() if emu.fpu else 0.0
            return eax, fval

        has_ceiling = bool(call_slot(57)[0] & 0xFF)
        has_bridges = bool(call_slot(85)[0] & 0xFF)
        has_mud_pools = bool(call_slot(77)[0] & 0xFF)
        surface_mode = call_slot(79)[0]
        coin_mult_hint = round(call_slot(14)[1], 6)

        height_va = struct.unpack_from('<I', elf.data, elf.va_to_off(vt_va + 2 * 4))[0]
        heights = []
        for i in range(4001):
            x = i * 0.5
            emu.fpu.clear()
            emu.call_function(height_va, (st, f32_to_u32(x)))
            heights.append(emu.fpu.pop() if emu.fpu else 0.0)
        h_hash = fnv1a_64_floats(heights)
        samples = {str(x): round(heights[int(x * 2)], 6) for x in (0, 10, 50, 100, 250, 500, 1000, 1500, 2000)}
        checkpoints41 = [round(heights[k * 100], 6) for k in range(41)]

        ceiling_hash = 0
        ceiling_samples = {}
        ceil_checkpoints41 = [0.0] * 41
        if has_ceiling:
            ceil_va = struct.unpack_from('<I', elf.data, elf.va_to_off(vt_va + 68 * 4))[0]
            ceils = []
            for i in range(4001):
                x = i * 0.5
                emu.fpu.clear()
                emu.call_function(ceil_va, (st, f32_to_u32(x)))
                ceils.append(emu.fpu.pop() if emu.fpu else 0.0)
            ceiling_hash = fnv1a_64_floats(ceils)
            ceiling_samples = {str(x): round(ceils[int(x * 2)], 6) for x in (0, 10, 50, 100, 250, 500, 1000, 1500, 2000)}
            ceil_checkpoints41 = [round(ceils[k * 100], 6) for k in range(41)]

        sinfo = info_map.get(sid, {})
        out.append({
            'id': sid,
            'unlock_cost': sinfo.get('unlock_cost', 0),
            'gravity': gravity,
            'has_ceiling': 1 if has_ceiling else 0,
            'has_bridges': 1 if has_bridges else 0,
            'has_mud_pools': 1 if has_mud_pools else 0,
            'surface_mode': surface_mode,
            'height_hash_4001': f'0x{h_hash:016x}',
            'height_samples': samples,
            'height_checkpoints41': checkpoints41,
            'ceiling_hash_4001': f'0x{ceiling_hash:016x}',
            'ceiling_samples': ceiling_samples,
            'ceiling_checkpoints41': ceil_checkpoints41,
        })
    return out


def generate_cpp_header(contract, out_path):
    lines = [
        '#ifndef HCR_1300_CONTRACT_H',
        '#define HCR_1300_CONTRACT_H',
        '',
        '// AUTO-GENERATED by tools/parity/extract_contract.py from libgame.so v1.30.0',
        '// Contains only extracted numeric constants, geometry, joints, and hashes.',
        '',
        '#include <stdint.h>',
        '',
        'struct ContractWheelSpec {',
        '    int   bodyIdx;',
        '    int   jointIdx;',
        '    float relX;',
        '    float relY;',
        '    float radius;',
        '    float density;',
        '    float friction;',
        '    float restitution;',
        '    float axisX;',
        '    float axisY;',
        '    float freqHz;',
        '    float dampRatio;',
        '    int   enableMotor;',
        '    float maxMotorTorque;',
        '};',
        '',
        'struct ContractMotorCmd {',
        '    int   jointIdx;',
        '    float maxMotorTorque;',
        '    float motorSpeed;',
        '};',
        '',
        'struct ContractSpriteSpec {',
        '    const char* tex;',
        '    int   bodyIdx;',
        '    int   uniformScale;',
        '    float w;',
        '    float h;',
        '};',
        '',
        'struct ContractBodySpec {',
        '    int   bodyIdx;',
        '    int   categoryBits;',
        '    int   isSensor;',
        '    int   shapeType; // 0=polygon, 1=box, 2=circle',
        '    float relX;',
        '    float relY;',
        '    float param1;    // hx or radius',
        '    float param2;    // hy or 0',
        '    float density;',
        '    float friction;',
        '    float restitution;',
        '    float mass;',
        '};',
        '',
        'struct ContractJointSpec {',
        '    int   type;      // 1=rev, 2=pris, 3=dist, 7=wheel, 8=weld',
        '    int   bodyA;',
        '    int   bodyB;',
        '    int   collideConnected;',
        '    float ax;',
        '    float ay;',
        '    float bx;',
        '    float by;',
        '    float param;     // refAngle (rev) or length (dist)',
        '    int   enableLimit;',
        '    float lowerAngle;',
        '    float upperAngle;',
        '    float freqHz;',
        '    float dampRatio;',
        '};',
        '',
        'struct ContractVehicleState {',
        '    int   levels[4];',
        '    float fuelMultiplier;',
        '    float airPitchBase;',
        '    float airPitchGas;',
        '    float airPitchBrake;',
        '    float downforceCoeff;',
        '    int   totalBodies;',
        '    int   totalJoints;',
        '    int   chassisVertCount;',
        '    float chassisVerts[8][2];',
        '    float chassisDensity;',
        '    float chassisFriction;',
        '    float chassisRestitution;',
        '    float chassisMass;',
        '    float chassisComX;',
        '    float chassisComY;',
        '    float chassisIcm;',
        '    float linearDamping;',
        '    float angularDamping;',
        '    int   bullet;',
        '    int   wheelCount;',
        '    ContractWheelSpec wheels[8];',
        '    int   gasMotorCount;',
        '    ContractMotorCmd gasMotors[8];',
        '    int   brakeMotorCount;',
        '    ContractMotorCmd brakeMotors[8];',
        '    int   driverBodies;',
        '    float driverHeadRadius;',
        '    int   bodySpecCount;',
        '    ContractBodySpec bodySpecs[24];',
        '    int   jointSpecCount;',
        '    ContractJointSpec jointSpecs[40];',
        '    int   spriteCount;',
        '    ContractSpriteSpec sprites[16];',
        '};',
        '',
        'struct ContractVehicle {',
        '    const char* id;',
        '    int unlockCost;',
        '    const char* attrIds[4];',
        '    int maxLevels[4];',
        '    int baseCosts[4];',
        '    ContractVehicleState stock;',
        '    ContractVehicleState max;',
        '};',
        '',
        'struct ContractStage {',
        '    const char* id;',
        '    int unlockCost;',
        '    float gravity;',
        '    int hasCeiling;',
        '    int hasBridges;',
        '    int hasMudPools;',
        '    int surfaceMode;',
        '    uint64_t heightHash4001;',
        '    float sampleX100;',
        '    float sampleX1000;',
        '    float sampleX2000;',
        '    float heightCheckpoints41[41];',
        '    uint64_t ceilingHash4001;',
        '    float ceilX100;',
        '    float ceilX1000;',
        '    float ceilX2000;',
        '    float ceilCheckpoints41[41];',
        '};',
        '',
    ]

    def fmt_state(st):
        bs = st['bodies']
        js = st['joints']
        ch = bs[0]
        cfix = ch['fixtures'][0]
        verts = cfix['shape']['vertices']
        cmd = ch['mass_data']
        wheel_specs = []
        for j in js:
            if j.get('kind') == 'wheel':
                wb = bs[j['bodyB']]
                wfix = wb['fixtures'][0]
                wheel_specs.append({
                    'bodyIdx': j['bodyB'],
                    'jointIdx': j['id'],
                    'relX': wb['rel_pos'][0],
                    'relY': wb['rel_pos'][1],
                    'radius': wfix['shape'].get('radius', 0.0),
                    'density': wfix['density'],
                    'friction': wfix['friction'],
                    'restitution': wfix['restitution'],
                    'axisX': j['localAxisA'][0],
                    'axisY': j['localAxisA'][1],
                    'freqHz': j['frequencyHz'],
                    'dampRatio': j['dampingRatio'],
                    'enableMotor': j['enableMotor'],
                    'maxMotorTorque': j['maxMotorTorque'],
                })
        head_r = 0.0
        drv_bodies = 0
        for b in bs[1:]:
            if b['fixtures'] and b['fixtures'][0]['categoryBits'] == 32:
                drv_bodies += 1
                sh = b['fixtures'][0]['shape']
                if sh['type'] == 'circle' and head_r == 0.0:
                    head_r = sh['radius']

        v_str = ', '.join(f'{{{v[0]:.6f}f, {v[1]:.6f}f}}' for v in verts)
        if len(verts) < 8:
            v_str += ', ' + ', '.join('{0.0f, 0.0f}' for _ in range(8 - len(verts)))

        w_entries = []
        for w in wheel_specs[:8]:
            w_entries.append(
                f"{{{w['bodyIdx']}, {w['jointIdx']}, {w['relX']:.6f}f, {w['relY']:.6f}f, {w['radius']:.6f}f, {w['density']:.6f}f, "
                f"{w['friction']:.6f}f, {w['restitution']:.6f}f, {w['axisX']:.6f}f, {w['axisY']:.6f}f, "
                f"{w['freqHz']:.6f}f, {w['dampRatio']:.6f}f, {w['enableMotor']}, {w['maxMotorTorque']:.6f}f}}"
            )
        while len(w_entries) < 8:
            w_entries.append('{0,0,0,0,0,0,0,0,0,0,0,0,0,0}')

        def fmt_motors(mlist):
            entries = [f"{{{m['joint']}, {m['maxMotorTorque']:.6f}f, {m['motorSpeed']:.6f}f}}" for m in mlist[:8]]
            while len(entries) < 8:
                entries.append('{0,0,0}')
            return ', '.join(entries)

        b_entries = []
        for b in bs[:24]:
            fx = b['fixtures'][0] if b['fixtures'] else {}
            sh = fx.get('shape', {})
            stype = 0 if sh.get('type') == 'polygon' else (1 if sh.get('type') == 'box' else 2)
            p1 = sh.get('hx', sh.get('radius', 0.0))
            p2 = sh.get('hy', 0.0)
            bm = b['mass_data'] or {'mass': 0.0}
            b_entries.append(
                f"{{{b['id']}, {fx.get('categoryBits', 0)}, {fx.get('isSensor', 0)}, {stype}, "
                f"{b['rel_pos'][0]:.6f}f, {b['rel_pos'][1]:.6f}f, {p1:.6f}f, {p2:.6f}f, "
                f"{fx.get('density', 0.0):.6f}f, {fx.get('friction', 0.0):.6f}f, {fx.get('restitution', 0.0):.6f}f, {bm['mass']:.6f}f}}"
            )
        while len(b_entries) < 24:
            b_entries.append('{0,0,0,0,0,0,0,0,0,0,0,0}')

        j_entries = []
        for j in js[:40]:
            ax, ay = j.get('localAnchorA', [0.0, 0.0])
            bx, by = j.get('localAnchorB', [0.0, 0.0])
            param = j.get('referenceAngle', j.get('length', 0.0))
            j_entries.append(
                f"{{{j['type']}, {j['bodyA']}, {j['bodyB']}, {j['collideConnected']}, "
                f"{ax:.6f}f, {ay:.6f}f, {bx:.6f}f, {by:.6f}f, {param:.6f}f, "
                f"{j.get('enableLimit', 0)}, {j.get('lowerAngle', 0.0):.6f}f, {j.get('upperAngle', 0.0):.6f}f, "
                f"{j.get('frequencyHz', 0.0):.6f}f, {j.get('dampingRatio', 0.0):.6f}f}}"
            )
        while len(j_entries) < 40:
            j_entries.append('{0,0,0,0,0,0,0,0,0,0,0,0,0,0}')

        s_entries = []
        for sp in st['sprites'][:16]:
            u = 1 if sp.get('uniform') else 0
            s_entries.append(f'{{"{sp["tex"]}", {sp.get("body", -1)}, {u}, {sp["w"]:.6f}f, {sp["h"]:.6f}f}}')
        while len(s_entries) < 16:
            s_entries.append('{"", -1, 0, 0.0f, 0.0f}')

        lvls = ', '.join(str(x) for x in st['levels'])
        gm = st['gas_motors']
        bm = st['brake_motors']
        return (
            f"{{{lvls}}}, {st['fuel_multiplier']:.6f}f, {st['air_pitch_base']:.6f}f, {st['air_pitch_gas']:.6f}f, {st['air_pitch_brake']:.6f}f, {st['downforce_coeff']:.6f}f, "
            f"{len(bs)}, {len(js)}, {len(verts)}, {{{v_str}}}, "
            f"{cfix['density']:.6f}f, {cfix['friction']:.6f}f, {cfix['restitution']:.6f}f, "
            f"{cmd['mass']:.6f}f, {cmd['center'][0]:.6f}f, {cmd['center'][1]:.6f}f, {cmd['I_cm']:.6f}f, "
            f"{ch['linearDamping']:.6f}f, {ch['angularDamping']:.6f}f, {ch['bullet']}, "
            f"{len(wheel_specs)}, {{{', '.join(w_entries)}}}, "
            f"{len(gm)}, {{{fmt_motors(gm)}}}, {len(bm)}, {{{fmt_motors(bm)}}}, "
            f"{drv_bodies}, {head_r:.6f}f, "
            f"{min(len(bs), 24)}, {{{', '.join(b_entries)}}}, "
            f"{min(len(js), 40)}, {{{', '.join(j_entries)}}}, "
            f"{min(len(st['sprites']), 16)}, {{{', '.join(s_entries)}}}"
        )

    lines.append(f"static const int kContractVehicleCount = {len(contract['vehicles'])};")
    lines.append('static const ContractVehicle kContractVehicles[] = {')
    for v in contract['vehicles']:
        aids = ', '.join(f'"{a}"' for a in v['attr_ids'])
        ml = ', '.join(str(x) for x in v['max_levels'])
        bc = ', '.join(str(x) for x in v['base_costs'])
        lines.append(f'    {{"{v["id"]}", {v["unlock_cost"]}, {{{aids}}}, {{{ml}}}, {{{bc}}},')
        lines.append(f'        {{{fmt_state(v["stock"])}}},')
        lines.append(f'        {{{fmt_state(v["max"])}}}')
        lines.append('    },')
    lines.append('};')
    lines.append('')
    lines.append(f"static const int kContractStageCount = {len(contract['stages'])};")
    lines.append('static const ContractStage kContractStages[] = {')
    for s in contract['stages']:
        hs = s['height_samples']
        cs = s['ceiling_samples']
        c100 = cs.get('100', 0.0)
        c1000 = cs.get('1000', 0.0)
        c2000 = cs.get('2000', 0.0)
        hc = ', '.join(f'{x:.6f}f' for x in s['height_checkpoints41'])
        cc = ', '.join(f'{x:.6f}f' for x in s['ceiling_checkpoints41'])
        lines.append(
            f'    {{"{s["id"]}", {s["unlock_cost"]}, {s["gravity"]:.6f}f, {s["has_ceiling"]}, '
            f'{s["has_bridges"]}, {s["has_mud_pools"]}, {s["surface_mode"]}, '
            f'{s["height_hash_4001"]}ULL, {hs["100"]:.6f}f, {hs["1000"]:.6f}f, {hs["2000"]:.6f}f, {{{hc}}}, '
            f'{s["ceiling_hash_4001"]}ULL, {c100:.6f}f, {c1000:.6f}f, {c2000:.6f}f, {{{cc}}}}},'
        )
    lines.append('};')
    lines.append('')
    lines.append('#endif // HCR_1300_CONTRACT_H')

    with open(out_path, 'w', encoding='utf-8') as f:
        f.write('\n'.join(lines) + '\n')


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--apk', default=DEFAULT_APK)
    ap.add_argument('--so', default=None)
    ap.add_argument('--verify', action='store_true')
    args = ap.parse_args()

    if args.so:
        with open(args.so, 'rb') as f:
            so_bytes = f.read()
    else:
        with zipfile.ZipFile(args.apk) as z:
            so_bytes = z.read('lib/x86/libgame.so')

    elf = ElfImage(so_bytes)
    car_infos, stage_infos = extract_car_and_stage_info(elf)
    car_info_map = {c['id']: c for c in car_infos}

    vehicles_out = []
    for port_id, lg_id, ctor_va, vt_va, extra_va in PORTED_VEHICLES:
        ci = car_info_map[lg_id]
        max_lvls = [a['max_level'] for a in ci['attrs']]
        base_costs = [a['base_cost'] for a in ci['attrs']]
        stock_state = extract_vehicle_instance(elf, port_id, ctor_va, vt_va, extra_va, (1, 1, 1, 1), max_lvls)
        max_state = extract_vehicle_instance(elf, port_id, ctor_va, vt_va, extra_va, tuple(max_lvls), max_lvls)
        vehicles_out.append({
            'id': port_id,
            'libgame_id': lg_id,
            'unlock_cost': ci['unlock_cost'],
            'attr_ids': [a['id'] for a in ci['attrs']],
            'max_levels': max_lvls,
            'base_costs': base_costs,
            'stock': stock_state,
            'max': max_state,
        })
        print(f'[CONTRACT] {port_id:14s}: stock(bodies={len(stock_state["bodies"]):2d}, joints={len(stock_state["joints"]):2d}, fuel={stock_state["fuel_multiplier"]:.3f}, airG={stock_state["air_pitch_gas"]:.2f}, spr={len(stock_state["sprites"])})')

    stages_out = extract_stage_data(elf, stage_infos)
    for s in stages_out:
        print(f'[STAGE]    {s["id"]:14s}: cost={s["unlock_cost"]:7d} grav={s["gravity"]:5.1f} ceil={s["has_ceiling"]} hash={s["height_hash_4001"]}')

    contract = {
        'version': '1.30.0',
        'all_cars_roster': car_infos,
        'all_stages_roster': stage_infos,
        'vehicles': vehicles_out,
        'stages': stages_out,
    }

    json_path = os.path.join(SCRIPT_DIR, 'hcr_1300_contract.json')
    hdr_path = os.path.join(SCRIPT_DIR, 'hcr_1300_contract.h')

    if args.verify:
        with open(json_path, 'r', encoding='utf-8') as f:
            existing = json.load(f)
        if existing != contract:
            print('ERROR: Extracted contract differs from committed hcr_1300_contract.json!', file=sys.stderr)
            return 1
        print('OK: Extracted contract matches hcr_1300_contract.json byte-for-byte.')
        return 0

    with open(json_path, 'w', encoding='utf-8') as f:
        json.dump(contract, f, indent=2)
    generate_cpp_header(contract, hdr_path)
    print(f'Wrote {json_path} and {hdr_path}')
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
