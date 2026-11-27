"""Heuristic pre-publication check. Outputs locations/rule names, never matched values."""
import argparse
from pathlib import Path, PurePosixPath
import re
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
RULES = {
    'private-key': r'-----BEGIN (?:RSA |EC |OPENSSH |DSA )?PRIVATE KEY-----',
    'openai-style-key': r'\bsk-(?:proj-|svcacct-)?[A-Za-z0-9_-]{20,}',
    'github-token': r'\b(?:gh[pousr]_[A-Za-z0-9]{30,}|github_pat_[A-Za-z0-9_]{30,})',
    'aws-access-key': r'\b(?:AKIA|ASIA)[A-Z0-9]{16}\b',
    'google-api-key': r'\bAIza[A-Za-z0-9_-]{30,}',
    'bearer-token': r'(?i)\bBearer\s+[A-Za-z0-9._~-]{20,}',
    'assigned-secret': r'''(?i)["']?(?:api[_-]?key|access[_-]?token|password|passwd|client[_-]?secret)["']?\s*[:=]\s*["'][^"'\r\n]{8,}["']''',
    'credential-url': r'https?://[^\s/@:]+:[^\s/@]+@',
    'private-user-path': r'(?i)(?:[a-z]:[/\\]+Users[/\\]+[^/\\\s"\']+|/(?:Users|home)/[^/\s"\']+)',
}
PATTERNS = {name: re.compile(pattern) for name, pattern in RULES.items()}
BLOCK_DIRS = {'.venv', '.labelme', '.aws', '.ssh', '.codex', '.agents', '.claude',
              '.vscode', '.idea', 'datasets', 'data', 'cache', 'runs', 'evidence', 'bin', 'outputs'}
BLOCK_SUFFIX = {'.pem', '.key', '.p12', '.pfx', '.pt', '.pth', '.onnx', '.exe', '.dll',
                '.zip', '.7z', '.jpg', '.jpeg', '.png', '.webp', '.mp4', '.avi', '.xls', '.xlsx',
                '.engine', '.tflite', '.keystore', '.log', '.jsonl'}


def findings(name, data):
    path = PurePosixPath(name)
    if (any(p.lower() in BLOCK_DIRS or p.lower().startswith('build') for p in path.parts[:-1])
            or path.suffix.lower() in BLOCK_SUFFIX
            or (path.name.startswith('.env') and path.name != '.env.example')
            or path.name.lower().startswith(('credentials', 'secrets'))):
        yield (name, 0, 'private-or-generated-file')
    if len(data) > 2_000_000:
        yield (name, 0, 'large-file-needs-review')
    if b'\x00' in data:
        yield (name, 0, 'binary-needs-review')
        return
    text = data.decode('utf-8-sig', errors='replace')
    for num, line in enumerate(text.splitlines(), 1):
        for label, pattern in PATTERNS.items():
            if pattern.search(line):
                yield (name, num, label)
        # Third-party copyright notices must keep original attribution.
        if not name.startswith('LICENSES/') and re.search(r'[\w.+-]+@[\w.-]+\.[A-Za-z]{2,}', line):
            if '@users.noreply.github.com' not in line and 'example.com' not in line:
                yield (name, num, 'email-needs-review')


def git(*args):
    return subprocess.check_output(['git', '-C', str(ROOT), *args])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--staged', action='store_true', help='Read exact staged blobs, not working files')
    args = parser.parse_args()
    if args.staged:
        names = git('diff', '--cached', '--name-only', '--diff-filter=ACMR', '-z')
    else:
        names = git('ls-files', '--cached', '--others', '--exclude-standard', '-z')
    count, issues = 0, []
    for raw in sorted(set(names.split(b'\0')) - {b''}):
        name = raw.decode('utf-8')
        data = git('show', ':' + name) if args.staged else (ROOT / name).read_bytes()
        issues.extend(findings(name, data))
        count += 1
    for name, line, rule in issues:
        print(f'{name}:{line}: {rule}')
    print(f'Checked {count} files; {len(issues)} findings. Heuristic check, not a guarantee.')
    return 1 if issues else 0


if __name__ == '__main__':
    sys.exit(main())
