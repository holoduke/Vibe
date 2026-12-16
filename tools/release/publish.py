"""Publish a completed release.sh build. Re-run to finish an interrupted draft."""
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys


def run(*args):
    return subprocess.check_output(args, text=True).strip()


def digest(path):
    h = hashlib.sha256()
    with path.open('rb') as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b''):
            h.update(block)
    return h.hexdigest()


def inventory(tag, folder):
    expected = {f'Vibe-{tag[1:]}-{part}.zip' for part in
                ('windows-x64', 'people', 'motionbricks', 'startup')}
    sums = folder / 'SHA256SUMS'
    files = {}
    for line in sums.read_text(encoding='ascii').splitlines():
        sha, name = line.split()
        if name not in expected or name in files:
            raise ValueError(f'Unexpected checksum entry: {name}')
        path = folder / name
        if not 0 < path.stat().st_size < 2**31 or digest(path) != sha.lower():
            raise ValueError(f'Invalid archive: {name}')
        files[name] = (path.stat().st_size, 'sha256:' + sha.lower())
    if files.keys() != expected:
        raise ValueError('Incomplete archive set')
    files[sums.name] = (sums.stat().st_size, 'sha256:' + digest(sums))
    return files


def missing(release, files):
    pending = set(files)
    for item in release['assets']:
        name = item['name']
        if (name not in pending or item['state'] != 'uploaded' or
                files[name] != (item['size'], item.get('digest'))):
            raise ValueError(f'Check existing GitHub asset: {name}')
        pending.remove(name)
    return sorted(pending, key=lambda n: files[n][0])


def publish(tag, folder):
    if not re.fullmatch(r'v\d+\.\d+\.\d+(-[A-Za-z0-9.]+)?', tag) or folder.name != tag:
        raise ValueError('Expected a versioned release directory')
    remote = run('git', 'remote', 'get-url', '--push', 'origin')
    match = re.fullmatch(r'(?:https://github\.com/|git@github\.com:)([\w.-]+/[\w.-]+)', remote)
    if not match:
        raise ValueError('Expected a GitHub origin')
    repo = match[1].removesuffix('.git')
    ref = 'refs/tags/' + tag
    revision = (folder / 'REVISION').read_text().strip()
    if run('git', 'rev-parse', ref + '^{commit}') != revision:
        raise ValueError('The local tag does not match the staged build')
    files = inventory(tag, folder)
    notes = folder / 'NOTES.md'
    if not notes.read_text(encoding='utf-8').strip():
        raise ValueError('Missing release notes')
    run('git', 'push', 'origin', ref)

    def gh(*args):
        return run('gh', 'release', *args, '--repo', repo)

    def view():
        return json.loads(gh('view', tag, '--json', 'assets,isDraft,url'))

    try:
        release = view()
    except subprocess.CalledProcessError:
        gh('create', tag, '--draft', '--verify-tag', '--title', 'Vibe ' + tag[1:],
           '--notes-file', notes)
        release = view()
    # One stream per archive. Never overwrite an existing asset on retry.
    for name in missing(release, files):
        if not release['isDraft']:
            raise ValueError('Published release is incomplete')
        print('Uploading', name, flush=True)
        gh('upload', tag, folder / name)
    release = view()
    if missing(release, files):
        raise ValueError('GitHub has not received every file')
    if release['isDraft']:
        flags = ['--prerelease'] if '-' in tag else []
        gh('edit', tag, '--draft=false', *flags)
        release = view()
    if release['isDraft'] or missing(release, files):
        raise ValueError('Publication could not be verified')
    print(release['url'])


if __name__ == '__main__':
    os.environ['GODEBUG'] = 'http2client=0'
    publish(sys.argv[1], Path(sys.argv[2]))
