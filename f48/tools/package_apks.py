#!/usr/bin/env python3
"""Apply Git file dates before zipalign and (optionally) sign both release APKs."""
import argparse
import datetime
import hashlib
from pathlib import Path
import os
import struct
import subprocess
import sys
import tempfile
import zipfile

ROOT = Path(__file__).resolve().parents[1]

def git_dates():
    log = subprocess.check_output(['git','log','--format=@%ct','--name-only','HEAD'],cwd=ROOT,text=True)
    dates = {}
    for line in log.splitlines():
        if line.startswith('@') and line[1:].isdigit():
            timestamp = int(line[1:])
        elif line:
            dates.setdefault(line,timestamp)
    # Preserve the Windows packaging history for byte-identical imported skins.
    for line in (ROOT/'tools/skin-origins.tsv').read_text().splitlines():
        path, digest, epoch = line.split('\t')
        if (ROOT/path).is_file() and hashlib.sha256((ROOT/path).read_bytes()).hexdigest() == digest:
            dates[path] = int(epoch)
    return dates

def timestamp(name, module, dates):
    module_root = module + '/src/main/'
    if name.startswith('assets/') and module_root + name in dates:
        return dates[module_root + name]
    build_inputs = ['build.gradle','gradle/libs.versions.toml','gradle.properties',module+'/build.gradle']
    if name.startswith('lib/'):
        prefixes = ('vendor/','app/src/main/cpp/','app/CMakeLists.txt','common/cpp/')
    elif name.endswith('.dex'):
        prefixes = (module_root+'java/',) + (('common/java/',) if module == 'app' else ())
    elif name == 'AndroidManifest.xml':
        prefixes = (module_root+'AndroidManifest.xml', 'vendor/emu48plus/PLUSVER.H', 'android-release.properties')
    elif name.startswith('res/') or name == 'resources.arsc':
        prefixes = (module_root+'res/',) + (('common/res/',) if module == 'app' else ())
    else:
        prefixes = ()
    notes = ('vendor/emu48plus/UPSTREAM.sha256','vendor/emu48plus/UPSTREAM-COMMIT','vendor/emu48plus/ANDROID-PATCHES.md')
    return max(t for path,t in dates.items()
               if path not in notes and (path in build_inputs or path.startswith(prefixes)))

def package(module, archives, name, output, dates, bt, sign):
    src = ROOT/module/'build/outputs/apk/release'/(archives+'-release-unsigned.apk')
    if not src.is_file():
        raise SystemExit(f'{src} is missing; run ./gradlew :{module}:packageRelease first')
    with tempfile.TemporaryDirectory() as tmp:
        raw = Path(tmp)/'dated.apk'
        with zipfile.ZipFile(src) as original, zipfile.ZipFile(raw,'w') as new:
            for entry in sorted(original.infolist(),key=lambda e:e.filename):
                epoch = timestamp(entry.filename,module,dates)
                info = zipfile.ZipInfo(entry.filename, datetime.datetime.fromtimestamp(epoch,datetime.timezone.utc).timetuple()[:6])
                info.create_system = 3
                info.external_attr = (0o100755 if entry.filename.startswith('lib/') else 0o100644) << 16
                info.extra = struct.pack('<HHBI',0x5455,5,1,epoch)
                new.writestr(info,original.read(entry),compress_type=entry.compress_type,compresslevel=9)
        target = output/(name+'.apk')
        aligned = Path(tmp)/'aligned.apk' if sign else target
        subprocess.run([bt/'zipalign','-f','-P','16','4',raw,aligned],check=True)
        if sign:
            subprocess.run([bt/'apksigner','sign','--ks',os.environ['HPPLUS_KEYSTORE'],
                            '--ks-key-alias','hpplus','--ks-pass','env:HPPLUS_PASSWORD',
                            '--key-pass','env:HPPLUS_PASSWORD','--v4-signing-enabled','false',
                            '--out',target,aligned],check=True)
            subprocess.run([bt/'apksigner','verify','--verbose',target],check=True)
        subprocess.run([bt/'zipalign','-c','-P','16','4',target],check=True)
        subprocess.run([sys.executable,str(ROOT/'common/tools/check-16k-pages'),target],check=True)
        with zipfile.ZipFile(target) as apk:
            for entry in apk.infolist():
                if entry.filename.startswith('META-INF/') and entry.filename.rsplit('/',1)[-1] in ('HPPLUS.RSA','HPPLUS.SF','MANIFEST.MF'):
                    continue
                t = timestamp(entry.filename,module,dates)
                assert struct.pack('<HHBI',0x5455,5,1,t) in entry.extra, entry.filename
                expected = datetime.datetime.fromtimestamp(t-t%2,datetime.timezone.utc).timetuple()[:6]
                assert entry.date_time == expected, entry.filename

if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output',type=Path)
    parser.add_argument('--sign',action='store_true')
    args = parser.parse_args()
    args.output.mkdir(parents=True,exist_ok=True)
    bt = Path(os.environ['ANDROID_HOME'])/'build-tools/35.0.0'
    dates = git_dates()
    version = subprocess.check_output([sys.executable,str(ROOT/'tools/version.py'),'name'],text=True).strip()
    for module,archives,name in [('app','Emu48Plus',f'emu48plus-{version}'),
                                 ('photofaces','Emu48PlusPhotoFaceplates',f'emu48plus-{version}-photo-faceplates')]:
        package(module,archives,name,args.output,dates,bt,args.sign)
