"""Build a tagged release from a clean GitHub Actions checkout on Windows."""

import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
from zipfile import ZipFile, ZIP_DEFLATED


def parse_tag(tag):
    number = r'(0|[1-9][0-9]{0,4})'
    match = re.fullmatch(rf'v{number}\.{number}\.{number}(?:-beta\.([1-9][0-9]{{0,4}}))?', tag)
    if not match:
        raise ValueError('Expected vX.Y.Z or vX.Y.Z-beta.N')
    parts = tuple(map(int, match.groups('0')))
    if max(parts) > 65535:
        raise ValueError('Windows version components must not exceed 65535')
    return parts


def build(tag, parts, work):
    # Keep generated headers, build outputs and any local INI out of the checkout.
    paths = subprocess.check_output(['git', 'ls-files', '-z', 'fancontrol']).decode().split('\0')
    for path in filter(None, paths):
        dest = work / path
        dest.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(path, dest)

    project = work / 'fancontrol'
    (project / 'res/version.h').write_text(
        f'#define TPFC_VERSION "{tag[1:]}"\n'
        f'#define TPFC_VERSION_NUMBERS {",".join(map(str, parts))}\n'
        f'#define TPFC_VERSION_FLAGS {2 if parts[3] else 0}\n', encoding='ascii')
    subprocess.run(['msbuild', 'fancontrol.sln', '/m', '/p:Configuration=Release',
                    '/p:Platform=Win32', '/v:minimal'], cwd=project, check=True)

    out = Path('dist')
    out.mkdir(exist_ok=True)
    with ZipFile(out / f'TPFanCtrl2-PawnIO-{tag}.zip', 'w', ZIP_DEFLATED) as archive:
        archive.write(project / 'Release/TPFanControl.exe', 'TPFanControl.exe')
        archive.write(project / 'TPFanControl.ini', 'TPFanControl.ini')
        archive.write('README.md')
        archive.write('LICENSE')
        archive.write(project / 'res/modules/COPYING', 'licenses/PawnIO.Modules-LGPL-2.1.txt')


def main():
    tag = os.environ['GITHUB_REF_NAME']
    parts = parse_tag(tag)
    beta = bool(parts[3])
    branch = 'testing' if beta else 'main'
    if subprocess.run(['git', 'merge-base', '--is-ancestor', 'HEAD', f'origin/{branch}']).returncode:
        raise SystemExit(f'{tag} must point to a commit on {branch}')
    with tempfile.TemporaryDirectory() as work:
        build(tag, parts, Path(work))
    with open(os.environ['GITHUB_OUTPUT'], 'a', encoding='utf-8') as output:
        print(f'prerelease={str(beta).lower()}', file=output)


if __name__ == '__main__':
    main()
