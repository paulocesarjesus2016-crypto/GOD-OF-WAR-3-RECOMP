#!/usr/bin/env python3
"""Extra SPU lifts for God of War III (gow3-recomp), run after lib/spu lift.

Generates, from the user's own EBOOT.ELF (no game data is shipped with this
repository):

  * the 20 WWS job modules embedded as raw blobs in the EBOOT, lifted at
    LS 0x4000 and registered by rawmods_register.c (images 110..129);
  * the WwsJob policy module (PM, image 90, FNV-1a-64 fingerprint) and
    jobmods_register.c;
  * the position-independent SPU template at EBOOT EA 0x52B3E0, lifted once
    at canonical base 0x10000 with --reloc and registered through
    spu_overlay_register_region_reloc (image 130, tmpl_register.c);
  * extra function entries for the SPU images 5/6/8 already lifted by the SDK
    build_spu_workloads.py, plus the extra entries of the raw modules and PM.

The extra entry addresses below are LS addresses that the GoW3 runtime used
through indirect branches without a lifted entry (observed on the lift logs);
they are layout metadata, not executable data.
"""
import argparse
import json
import os
import re
import shutil
import struct
import subprocess
import sys

MODULES = [
    (0x41E380, 0x8DC0, 0x8928),
    (0x427180, 0x0A10, 0x0350),
    (0x427C00, 0x15AF0, 0x12208),
    (0x43D700, 0x0790, 0x0538),
    (0x43DF00, 0x3220, 0x2EB0),
    (0x441180, 0x3A30, 0x36E8),
    (0x444C00, 0xF000, 0x9200),
    (0x453380, 0x1E10, 0x1B38),
    (0x455200, 0xA140, 0x9D70),
    (0x45F380, 0x4C00, 0x3F90),
    (0x464000, 0x26B0, 0x2370),
    (0x466780, 0x2F10, 0x2B10),
    (0x469700, 0xE000, 0x9860),
    (0x477180, 0x50A0, 0x4BA0),
    (0x47C300, 0x0400, 0x00E8),
    (0x47C600, 0x2A10, 0x2650),
    (0x47F080, 0x1AB0, 0x16C0),
    (0x480B80, 0x0F10, 0x0C48),
    (0x49FD00, 0x0C00, 0x0270),
    (0x52BF80, 0xA190, 0x9428),
]

PM_EA = 0x4A0580
PM_LEN = 0x2F00
PM_BASE = 0xA00
PM_FNV = 0x7AE3FE49074DF128

TMPL_EA = 0x52B3E0
TMPL_LEN = 0x600
TMPL_BASE = 0x10000
TMPL_EXTRAS = [0x10338, 0x10398, 0x103B8, 0x103F8, 0x10410, 0x10430, 0x1044C, 0x10478]

IMG_JOBS = [
    ("spu_0004_at_00493700", "img5", []),
    ("spu_0005_at_004A6180", "img6", [0x16410, 0x19658, 0x19668, 0x1F9D8]),
    ("spu_0007_at_004E0000", "img8", []),
]

EXTRA_ENTRIES = {
    "img5": [32352, 40520, 40816, 42320, 42496, 48896, 68456, 68464, 68944, 68948],
    "img6": [62056, 64808, 87600, 87680, 87816, 90200, 95664, 95800, 95816, 95840,
             96040, 96192, 96240, 96400, 97768, 97896, 97912, 97936, 98096, 98272,
             98320, 98480, 98528, 98696, 98744, 98896, 98944, 99120, 99168, 99336,
             99384, 99544, 99592, 99760, 99808, 99976, 106592, 106672, 106792,
             106816, 106840, 106864, 106888, 106912, 106940, 106984, 129000,
             129008, 129488, 129492],
    "img8": [19072, 19144, 19824, 19968, 20024, 20184, 20232, 35688, 35696, 36176, 36180],
    "pm": [11512, 12976, 12984, 12992],
    "gow3_raw_00_0041E380": [22968, 23176, 24860, 25244, 25336, 27516, 30096, 43148,
                             46124, 49316, 51668],
    "gow3_raw_01_00427180": [17404],
    "gow3_raw_02_00427C00": [18764, 19188, 20696, 33052, 33256, 33380, 33428, 33472,
                             33512, 33516, 33560, 33564, 33608, 33612, 33656, 33660,
                             33704, 33708, 33752, 33756, 33896, 34032, 34168, 34344,
                             34512, 34652, 34868, 35944, 37260, 37304, 40988, 48168,
                             49944, 50192, 50940, 54428, 54440, 56180, 57196, 58212,
                             59228, 60244, 72064, 74020, 75036, 76052, 77036, 78020,
                             80064, 80972, 82704, 83344, 83400, 83424, 83536, 87484,
                             90040, 90248, 90804],
    "gow3_raw_03_0043D700": [],
    "gow3_raw_04_0043DF00": [16440, 20368, 24384, 24584, 24784, 24980, 25008, 25032,
                             25056, 25080, 25104, 25176, 25200, 25224, 25248, 25272,
                             25344, 25368, 25392, 25416, 25440, 25512, 25536, 25560,
                             25584, 26260, 26920, 28508],
    "gow3_raw_05_00441180": [16740, 17764, 19336, 30612],
    "gow3_raw_06_00444C00": [16440, 16860, 17740, 17744, 17752, 17976, 21432, 21536,
                             21544, 21560, 21568, 21576, 21584, 21768, 21816, 21864,
                             21908, 21948, 22000, 22044, 22312, 22360, 22408, 22452,
                             22496, 22544, 22592, 22636, 22648, 22696, 22744, 22788,
                             22832, 22880, 22924, 23088, 23136, 23180, 23352, 23728,
                             24232, 26352, 28216, 30584, 31040, 31176, 31680, 32280,
                             32688, 33216, 34640, 35748, 35904, 43760, 44608, 44656,
                             44704, 44752, 45056, 45104, 45152, 45200, 45248, 45296,
                             45344, 47936, 47948, 53932, 58780, 0x41DC, 0x454C, 0x4550,
                             0x4558],
    "gow3_raw_07_00453380": [],
    "gow3_raw_08_00455200": [30568, 30780, 30860, 31072, 32612, 32704, 32772, 32828,
                             33044, 34180, 34460, 35532, 35828, 35988, 39160, 39892,
                             40288, 41040, 41348, 41740, 41856, 42148, 42404, 42708,
                             42740, 43020, 43052, 43388, 43668, 43900, 44132, 44280,
                             44500, 44560, 44784, 47616, 47908, 49996, 50800, 51076,
                             51960, 52148, 52260, 52552, 52588, 52904, 53436, 53584,
                             53852, 55824, 56144, 56364, 56384, 56860],
    "gow3_raw_09_0045F380": [],
    "gow3_raw_10_00464000": [16440, 25628],
    "gow3_raw_11_00466780": [23228, 23344, 24396, 24456, 24472, 26720, 26804, 26896,
                             26980, 27144, 27240, 27580],
    "gow3_raw_12_00469700": [],
    "gow3_raw_13_00477180": [17008, 22848, 23056, 24108, 35916],
    "gow3_raw_14_0047C300": [16788],
    "gow3_raw_15_0047C600": [24708, 26364],
    "gow3_raw_16_0047F080": [16440, 16712, 16768, 16784, 18196, 20648, 20756, 22380],
    "gow3_raw_17_00480B80": [17200, 17820, 18224, 18492, 19700],
    "gow3_raw_18_0049FD00": [17180],
    "gow3_raw_19_0052BF80": [],
}

INC_RE = re.compile(r'#include\s+"(?:\.\./)+runtime/spu/([A-Za-z0-9_]+\.h)"')


def debase(path):
    txt = open(path, encoding='utf-8', errors='replace').read()
    new = INC_RE.sub(r'#include "\1"', txt)
    if new != txt:
        open(path, 'w', encoding='utf-8', newline='\n').write(new)


def vaddr_to_off(elf, ea):
    if elf[:4] != b'\x7fELF' or elf[4] != 2 or elf[5] != 2:
        sys.exit('EBOOT is not a 64-bit big-endian ELF')
    phoff = struct.unpack_from('>Q', elf, 0x20)[0]
    phentsize, phnum = struct.unpack_from('>HH', elf, 0x36)
    for i in range(phnum):
        off = phoff + i * phentsize
        p_type, _flags, p_offset, p_vaddr, _paddr, p_filesz = struct.unpack_from('>IIQQQQ', elf, off)
        if p_type == 1 and p_vaddr <= ea < p_vaddr + p_filesz:
            return p_offset + (ea - p_vaddr)
    sys.exit('EBOOT: EA 0x%08X not in a PT_LOAD segment' % ea)


def fnv1a64(data):
    # Same basis as spu_workload_fingerprint() in the SDK runtime
    # (1469598103934665603, not the RFC offset 14695981039346656037).
    h = 1469598103934665603
    for b in data:
        h = ((h ^ b) * 1099511628211) & 0xFFFFFFFFFFFFFFFF
    return h


def run_lifter(python, tools, args, outdir):
    cmd = [python, os.path.join(tools, 'spu_lifter.py')] + args + ['-o', outdir]
    r = subprocess.run(cmd, capture_output=True, text=True)
    c = os.path.join(outdir, 'spu_recomp.c')
    if r.returncode != 0 or not os.path.exists(c):
        sys.stderr.write('spu_lifter failed: %s\n' % ' '.join(cmd))
        sys.stderr.write((r.stderr or '')[-1500:] + '\n')
        sys.exit(1)
    return c


def lift_entries(cpath, prefix):
    t = open(cpath, encoding='utf-8', errors='replace').read()
    return sorted(set(int(x, 16) for x in
                      re.findall(r'\{\s*0x([0-9A-Fa-f]+)u,\s*' + re.escape(prefix) + r'spu_func_', t)))


def lift_elf_image(python, tools, spu, dirname, key, extra_orig, log):
    elf = os.path.join(spu, 'images', dirname + '.elf')
    if not os.path.exists(elf):
        sys.exit('missing embedded SPU image: %s (run extract_spu_images first)' % elf)
    outdir = os.path.join(spu, 'lifted', dirname)
    tmp = outdir + '.new'
    if os.path.exists(tmp):
        shutil.rmtree(tmp)
    os.makedirs(tmp)
    extras = sorted(set(EXTRA_ENTRIES.get(key, [])) | set(extra_orig))
    args = [elf, '--symbol-prefix', dirname + '_', '--auto-functions', elf,
            '--extra-funcs', ','.join('0x%X' % a for a in extras)]
    c = run_lifter(python, tools, args, tmp)
    debase(c)
    debase(os.path.join(tmp, 'spu_recomp.h'))
    ents = lift_entries(c, dirname + '_')
    if os.path.exists(outdir):
        shutil.rmtree(outdir)
    os.rename(tmp, outdir)
    log.append((dirname, len(ents), len(extras)))
    print('[gow3-spu] %-24s entries=%d extras=%d' % (dirname, len(ents), len(extras)))


def lift_raw_modules(python, tools, spu, elf, log, only):
    raw = os.path.join(spu, 'raw')
    os.makedirs(raw, exist_ok=True)
    sys.path.insert(0, tools)
    from find_spu_functions import detect_functions
    meta = []
    for i, (ea, ln, a) in enumerate(MODULES):
        tag = '%02d_%08X' % (i, ea)
        name = 'gow3_raw_%s' % tag
        meta.append(dict(i=i, ea=ea, len=ln, entry=0x4000 + a, a=a, name=name,
                         bin=name + '.bin', image=110 + i))
    json.dump(meta, open(os.path.join(raw, 'modules.json'), 'w'), indent=1)
    for m in meta:
        name = m['name']
        if only and 'raw' not in only and name not in only:
            continue
        off = vaddr_to_off(elf, m['ea'])
        blob = elf[off:off + m['len']]
        if len(blob) != m['len']:
            sys.exit('short read for %s' % name)
        binp = os.path.join(raw, m['bin'])
        open(binp, 'wb').write(blob)
        funcs, _ = detect_functions(blob, 0x4000, verbose=False, raw=True)
        fj = os.path.join(raw, name + '.functions.json')
        json.dump([{'start': s, 'end': e} for s, e in funcs], open(fj, 'w'))
        extras = sorted(set(EXTRA_ENTRIES.get(name, [])) | {m['entry']})
        outdir = os.path.join(spu, 'lifted', name)
        if os.path.exists(outdir):
            shutil.rmtree(outdir)
        os.makedirs(outdir)
        args = [binp, '--base', '0x4000', '--functions', fj,
                '--symbol-prefix', name + '_',
                '--extra-funcs', ','.join('0x%X' % x for x in extras)]
        c = run_lifter(python, tools, args, outdir)
        ents = lift_entries(c, name + '_')
        log.append((name, len(ents), len(extras)))
        print('[gow3-spu] %-24s entries=%d extras=%d' % (name, len(ents), len(extras)))
    lines = []
    lines.append('/* rawmods_register.c -- GENERATED (gow3-recomp): raw SPU job modules embedded in EBOOT. */')
    lines.append('#include <stdint.h>')
    lines.append('#include "spu_workload.h"')
    lines.append('')
    lines.append('extern void spu_begin_image(int image_id);')
    lines.append('extern void spu_overlay_register_region(uint32_t content_ea, uint32_t span, int image_id);')
    for m in meta:
        lines.append('extern void %s_spu_recomp_register(void);' % m['name'])
    lines.append('')
    lines.append('void gow3_rawmods_register_all(void)')
    lines.append('{')
    for m in meta:
        lines.append('    spu_overlay_register_region(0x%08Xu, 0x%05Xu, %d); /* %s */' %
                     (m['ea'], m['len'], m['image'], m['name']))
    for m in meta:
        lines.append('    spu_begin_image(%d); %s_spu_recomp_register();' % (m['image'], m['name']))
    lines.append('    spu_begin_image(0);')
    lines.append('}')
    lines.append('')
    lines.append('__attribute__((constructor)) static void gow3_rawmods_register_ctor(void)')
    lines.append('{')
    lines.append('    gow3_rawmods_register_all();')
    lines.append('}')
    lines.append('')
    p = os.path.join(spu, 'lifted', 'rawmods_register.c')
    open(p, 'w', encoding='utf-8', newline='\n').write('\n'.join(lines))
    print('[gow3-spu] wrote', p)


def lift_pm(python, tools, spu, elf, log, only):
    if only and 'pm' not in only and 'gow3_pm' not in only and 'jobmods' not in only:
        return
    pmdir = os.path.join(spu, 'pm')
    os.makedirs(pmdir, exist_ok=True)
    off = vaddr_to_off(elf, PM_EA)
    blob = elf[off:off + PM_LEN]
    if len(blob) != PM_LEN:
        sys.exit('short read for PM')
    fnv = fnv1a64(blob)
    if fnv != PM_FNV:
        sys.exit('PM fingerprint mismatch: got 0x%016X expected 0x%016X '
                 '(EBOOT not the expected 1.03 build?)' % (fnv, PM_FNV))
    binp = os.path.join(pmdir, 'gow3_pm_wwsjob.bin')
    open(binp, 'wb').write(blob)
    sys.path.insert(0, tools)
    from find_spu_functions import detect_functions
    funcs, _ = detect_functions(blob, PM_BASE, verbose=False, raw=True)
    fj = os.path.join(pmdir, 'gow3_pm_wwsjob.functions.json')
    json.dump([{'start': s, 'end': e} for s, e in funcs], open(fj, 'w'))
    extras = sorted(set(EXTRA_ENTRIES['pm']) | {0xA2C})
    outdir = os.path.join(spu, 'lifted', 'gow3_pm')
    if os.path.exists(outdir):
        shutil.rmtree(outdir)
    os.makedirs(outdir)
    args = [binp, '--base', hex(PM_BASE), '--functions', fj,
            '--symbol-prefix', 'gow3_pm_',
            '--extra-funcs', ','.join('0x%X' % x for x in extras)]
    c = run_lifter(python, tools, args, outdir)
    ents = lift_entries(c, 'gow3_pm_')
    log.append(('gow3_pm', len(ents), len(extras)))
    print('[gow3-spu] %-24s entries=%d extras=%d' % ('gow3_pm', len(ents), len(extras)))
    if PM_BASE not in ents:
        sys.exit('PM lift is missing entry 0x%X' % PM_BASE)
    lines = [
        '/* jobmods_register.c -- GENERATED by scripts/gow3_spu_extra.py.',
        ' * Registers the lifted SPURS policy module (WwsJob, image 90). The PM',
        ' * is the %d-byte blob at EBOOT EA 0x%08X (FNV-1a-64 0x%016X), loaded at' % (PM_LEN, PM_EA, PM_FNV),
        ' * LS 0x%X (cellSpursModuleEntry ABI) and dispatched by fingerprint. */' % PM_BASE,
        '#include <stdint.h>',
        '#include "spu_workload.h"',
        '',
        'extern void spu_begin_image(int image_id);',
        'extern void gow3_pm_spu_func_00000A00(spu_context*);',
        'extern void gow3_pm_spu_recomp_register(void);',
        '',
        'void gow3_jobmods_register_all(void)',
        '{',
        '    spu_begin_image(90);',
        '    gow3_pm_spu_recomp_register();',
        '    spu_workload_register_img(0x%016XULL, gow3_pm_spu_func_00000A00,' % PM_FNV,
        '                              90, "gow3_pm_wwsjob");',
        '    spu_begin_image(0);',
        '}',
        '',
        '__attribute__((constructor)) static void gow3_pm_register_ctor(void)',
        '{',
        '    gow3_jobmods_register_all();',
        '}',
        '',
    ]
    p = os.path.join(spu, 'lifted', 'jobmods_register.c')
    open(p, 'w', encoding='utf-8', newline='\n').write('\n'.join(lines))
    print('[gow3-spu] wrote', p)


def lift_template(python, tools, spu, elf, log, only):
    if only and 'tmpl' not in only and 'gow3_tmpl' not in only and 'gow3_tmpl_52B3E0' not in only:
        return
    tdir = os.path.join(spu, 'tmpl')
    os.makedirs(tdir, exist_ok=True)
    off = vaddr_to_off(elf, TMPL_EA)
    blob = elf[off:off + TMPL_LEN]
    if len(blob) != TMPL_LEN:
        sys.exit('short read for template')
    binp = os.path.join(tdir, 'gow3_tmpl_52B3E0.bin')
    open(binp, 'wb').write(blob)
    sys.path.insert(0, tools)
    from find_spu_functions import detect_functions
    funcs, _ = detect_functions(blob, TMPL_BASE, verbose=False, raw=True)
    fj = os.path.join(tdir, 'gow3_tmpl_52B3E0.functions.json')
    json.dump([{'start': s, 'end': e} for s, e in funcs], open(fj, 'w'))
    outdir = os.path.join(spu, 'lifted', 'gow3_tmpl_52B3E0')
    if os.path.exists(outdir):
        shutil.rmtree(outdir)
    os.makedirs(outdir)
    args = [binp, '--base', hex(TMPL_BASE), '--functions', fj, '--reloc',
            '--symbol-prefix', 'gow3_tmpl_',
            '--extra-funcs', ','.join('0x%X' % a for a in TMPL_EXTRAS)]
    c = run_lifter(python, tools, args, outdir)
    debase(c)
    debase(os.path.join(outdir, 'spu_recomp.h'))
    ents = lift_entries(c, 'gow3_tmpl_')
    log.append(('gow3_tmpl_52B3E0', len(ents), len(TMPL_EXTRAS)))
    print('[gow3-spu] %-24s entries=%d extras=%d' % ('gow3_tmpl_52B3E0', len(ents), len(TMPL_EXTRAS)))
    lines = [
        '/* tmpl_register.c -- GENERATED by scripts/gow3_spu_extra.py: position-independent',
        ' * SPU template from EBOOT.elf EA 0x%08X (0x%X bytes), copied by the policy' % (TMPL_EA, TMPL_LEN),
        ' * module into LS via MFC GETs. Lifted once at canonical base 0x%X with' % TMPL_BASE,
        ' * spu_lifter.py --reloc; spu_overlay_register_region_reloc lets dispatch map',
        ' * any verified copy placement back to the canonical lift and set reloc_delta. */',
        '#include <stdint.h>',
        '#include "spu_workload.h"',
        '',
        'extern void spu_begin_image(int image_id);',
        'extern void spu_overlay_register_region_reloc(uint32_t content_ea, uint32_t span, uint32_t canon, int image_id);',
        'extern void gow3_tmpl_spu_recomp_register(void);',
        '',
        'void gow3_tmpl_register_all(void)',
        '{',
        '    spu_begin_image(130);',
        '    gow3_tmpl_spu_recomp_register();',
        '    spu_begin_image(0);',
        '    spu_overlay_register_region_reloc(0x%08Xu, 0x%Xu, 0x%Xu, 130);' % (TMPL_EA, TMPL_LEN, TMPL_BASE),
        '}',
        '',
        '__attribute__((constructor)) static void gow3_tmpl_register_ctor(void)',
        '{',
        '    gow3_tmpl_register_all();',
        '}',
        '',
    ]
    p = os.path.join(spu, 'lifted', 'tmpl_register.c')
    open(p, 'w', encoding='utf-8', newline='\n').write('\n'.join(lines))
    print('[gow3-spu] wrote', p)


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--elf', required=True, help='EBOOT.ELF (ELF64 big-endian PS3)')
    ap.add_argument('--spu', required=True, help='work/spu directory')
    ap.add_argument('--tools', required=True, help='sdk ps3recomp tools directory')
    ap.add_argument('--only', default='', help='comma-separated subset for testing')
    a = ap.parse_args()
    if not os.path.exists(os.path.join(a.tools, 'spu_lifter.py')):
        sys.exit('spu_lifter.py not found in %s' % a.tools)
    only = set(x.strip() for x in a.only.split(',') if x.strip())
    elf = open(a.elf, 'rb').read()
    log = []
    if not only or any(k in only for k in ('img5', 'img6', 'img8')):
        for dirname, key, orig in IMG_JOBS:
            if only and key not in only and dirname not in only:
                continue
            lift_elf_image(sys.executable, a.tools, a.spu, dirname, key, orig, log)
    if not only or 'raw' in only or any(n.startswith('gow3_raw_') for n in only):
        lift_raw_modules(sys.executable, a.tools, a.spu, elf, log, only)
    if not only or 'pm' in only or 'gow3_pm' in only or 'jobmods' in only:
        lift_pm(sys.executable, a.tools, a.spu, elf, log, only)
    if not only or 'tmpl' in only or 'gow3_tmpl' in only or 'gow3_tmpl_52B3E0' in only:
        lift_template(sys.executable, a.tools, a.spu, elf, log, only)
    print('[gow3-spu] done: %d lifts, total entries=%d' % (len(log), sum(x[1] for x in log)))


if __name__ == '__main__':
    main()
