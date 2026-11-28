#!/usr/bin/env python3
"""Prepare pinned PAF headers/stubs locally; never overwrite the user's SDK."""
import argparse
import hashlib
import os
from pathlib import Path
import re
import shutil
import subprocess

COMPONENT_REV = '9a68b07aa2d7247a756765bf154f292cda20aed3'
HEADERS_REV = 'b76d6ae00516b107d37e7e8a1a16211e3b729a07'


def run(*args, cwd=None):
    subprocess.run([str(x) for x in args], cwd=cwd, check=True)


def checkout(url, rev, dest):
    if not (dest / '.git').exists():
        run('git', 'clone', '--no-checkout', url, dest)
    run('git', 'checkout', '--detach', rev, cwd=dest)


def emd_yaml(directory, symbols=None):
    """Sony EMD NIDs: first SHA1 word, little endian, including nidsuffix.

    Equivalent to paf-component's emd2yml; requires no host C++ compiler.
    Explicit nidvalue overrides must apply to the immediately preceding symbol.
    """
    output = ['version: 2', 'firmware: 3.60', 'modules:',
              '  ScePaf:', '    libraries:']
    emd_files = sorted(directory.glob('ScePaf*.emd'))
    for name in ('SceAppSettings.emd', 'SceCommonGuiDialog.emd'):
        extra_emd = directory / name
        if extra_emd.exists():
            emd_files.append(extra_emd)
    for path in emd_files:
        libraries = {}
        last = None
        for line in path.read_text(encoding='utf-8-sig').splitlines():
            line = line.split('//', 1)[0].strip()
            match = re.match(r'Library:\s+(\S+)\s+(.+)', line)
            if not match:
                continue
            name, attributes = match.groups()
            lib = libraries.setdefault(name, {'functions': {}, 'variables': {}, 'suffix': ''})
            for attribute in re.finditer(r'(\w+):\s*(?:"([^"]*)"|(\S+))', attributes):
                key, quoted, bare = attribute.groups()
                value = quoted if quoted is not None else bare
                if key == 'libnamenid':
                    lib['nid'] = value
                elif key == 'nidsuffix':
                    lib['suffix'] = value
                elif key in ('function', 'variable'):
                    group = lib[key + 's']
                    group[value] = int.from_bytes(hashlib.sha1(
                        (value + lib['suffix']).encode()).digest()[:4], 'little')
                    last = (group, value, name)
                elif key == 'nidvalue':
                    if last is None or last[2] != name:
                        raise ValueError(f'{path}: nidvalue without symbol')
                    last[0][last[1]] = int(value, 0)
        for name, lib in libraries.items():
            if name == 'ScePafStdc':
                # The frontend loads PAF from main(). Its plain libc/C++ ABI
                # exports must not interpose on crt0 or newlib before that call.
                lib['functions'] = {key: value for key, value in lib['functions'].items()
                    if key.startswith(('sce_paf_', '_ZN3paf', '_ZNK3paf', '_ZTVN3paf'))}
            if symbols is not None:
                for group in ('functions', 'variables'):
                    lib[group] = {key: value for key, value in lib[group].items() if key in symbols}
                if not lib['functions'] and not lib['variables']:
                    continue
            output += [f'      {name}:', '        kernel: false', f"        nid: {lib['nid']}"]
            for key in ('functions', 'variables'):
                if lib[key]:
                    output.append(f'        {key}:')
                    output += [f'          {symbol}: 0x{nid:08X}' for symbol, nid in lib[key].items()]
    return '\n'.join(output) + '\n'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, default=Path(__file__).resolve().parents[1] / 'build/paf')
    parser.add_argument('--sdk', type=Path, default=os.environ.get('VITASDK'))
    parser.add_argument('--probe', action='store_true',
                        help='Generate only imports used by the offline layout probe')
    args = parser.parse_args()
    if not args.sdk:
        parser.error('set VITASDK or pass --sdk')
    sdk, root = args.sdk.resolve(), args.root.resolve()
    root.mkdir(parents=True, exist_ok=True)
    component, headers = root / 'component', root / 'headers'
    checkout('https://github.com/Princess-of-Sleeping/vitasdk-paf-component.git', COMPONENT_REV, component)
    checkout('https://github.com/GrapheneCt/ScePaf-RE.git', HEADERS_REV, headers)
    patch = component / 'vitasdk_2.patch'
    # Idempotent without resetting or removing an existing checkout.
    applied = subprocess.run(['git', 'apply', '-p1', '--reverse', '--check', str(patch)],
                             cwd=headers, capture_output=True).returncode == 0
    if not applied:
        run('git', 'apply', '-p1', '--check', patch, cwd=headers)
        run('git', 'apply', '-p1', patch, cwd=headers)
    include = root / 'include'
    shutil.copytree(headers / 'include', include, dirs_exist_ok=True)
    shutil.copyfile(component / 'include/math.h', include / 'paf/math/math.h')
    shutil.copyfile(component / 'include/map', include / 'paf/std/map')
    settings_header = include / 'app_settings.h'
    if settings_header.exists():
        settings_header.write_text(settings_header.read_text(encoding='utf-8-sig').replace(
            '#include <scetypes.h>', '#include <psp2/types.h>'), encoding='utf-8')
    dialog_header = include / 'common_gui_dialog.h'
    if dialog_header.exists():
        dialog_header.write_text(dialog_header.read_text(encoding='utf-8-sig').replace(
            '#include <kernel.h>', '#include <psp2/types.h>').replace(
            '#include <appmgr.h>', '#include <psp2/appmgr.h>').replace(
            'faulty_app_id = SCE_APPMGR_APP_ID_THIS;', 'faulty_app_id = -2;'), encoding='utf-8')
    # GCC 15 diagnoses this missing dependency while parsing the template.
    vector = include / 'paf/std/vector'
    vector_text = vector.read_text(encoding='utf-8-sig')
    if '#include <limits>' not in vector_text:
        vector.write_text('#include <limits>\n' + vector_text, encoding='utf-8')
    symbols = None
    if args.probe:
        project = Path(__file__).resolve().parents[1]
        obj = root / 'probe-imports.o'
        exe = '.exe' if os.name == 'nt' else ''
        symbols = set()
        for source in sorted((project / 'src/paf_ui').glob('*.cpp')):
            run(sdk / 'bin' / ('arm-vita-eabi-g++' + exe), '-std=gnu++11',
                '-fshort-wchar', '-fno-short-enums', '-fno-rtti', '-fno-exceptions', '-fno-builtin',
                '-fno-sized-deallocation', '-D__declspec(x)=', f'-I{include}',
                f'-I{project / "src"}', '-c', source, '-o', obj)
            undefined = subprocess.check_output(
                [str(sdk / 'bin' / ('arm-vita-eabi-nm' + exe)), '-u', str(obj)], text=True)
            symbols.update(line.split()[-1] for line in undefined.splitlines() if line.split())
    # Some headers use Sony's import decoration, unnecessary for Vita stubs.
    generated = root / 'stubs'
    generated.mkdir(exist_ok=True)
    database = root / 'ScePaf.yml'
    database.write_text(emd_yaml(headers / 'lib', symbols), encoding='utf-8')
    generator = sdk / 'bin' / ('vita-libs-gen-2.exe' if os.name == 'nt' else 'vita-libs-gen-2')
    run(generator, f'-yml={database}', f'-output={generated}', '-cmake=true')
    run('cmake', '-S', generated, '-B', root / 'stub-build', '-G', 'Ninja',
        f'-DCMAKE_TOOLCHAIN_FILE={sdk / "share/vita.toolchain.cmake"}')
    # ar's replace mode keeps members removed from its input list. In
    # particular, changing a full import build to --probe left libc stubs in
    # the archive and redirected crt0's memset to an unloaded module (PC=0).
    archive = root / 'stub-build/libScePaf_stub_weak.a'
    archive.unlink(missing_ok=True)
    run('cmake', '--build', root / 'stub-build', '--target', 'ScePaf_stub_weak', '--parallel', '8')
    lib = root / 'lib'
    lib.mkdir(exist_ok=True)
    if not archive.exists() or archive.stat().st_size <= 8:
        raise RuntimeError('vita-libs-gen-2 did not produce the PAF weak import library')
    shutil.copyfile(archive, lib / archive.name)
    (root / 'revision.txt').write_text(f'component {COMPONENT_REV}\nheaders {HEADERS_REV}\n', encoding='utf-8')
    print(f'PAF prepared at {root}; SDK files were not changed.')


if __name__ == '__main__':
    main()
