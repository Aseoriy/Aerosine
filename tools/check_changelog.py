"""Check CHANGELOG.md's newest release before it ships, the way the website reads it (kerosene.gg/changelog).

The website shows each release collapsed: its headline (the bold sentence the release starts with) and one line per
bullet under Added (or Fixed / Changed when there's nothing added), taken from the bullet's bold lead. A bullet without
a bold lead, two bullets about the same thing, or a lead that only makes sense next to its details ("Snow") made that
summary unreadable in 0.10.1's first draft. So, for the newest release (or the one named):
  - it starts with a **bold headline**, a sentence;
  - every top-level bullet under Added, Fixed and Changed starts with a **bold lead**, at most 90 characters;
  - no two bullets of a section have the same lead;
  - its sections are ones the website knows: Added, Fixed, Changed, Removed, Known issues, Known limits, Not done,
    Research notes, Developer notes, Addon API 1.4 (any number), Pull requests in this release.
Developer notes and research notes are exempt (the website folds them away).

usage: python tools/check_changelog.py [CHANGELOG.md] [--version 0.10.1-alpha] [--all]
Exit code 0: fine. 1: problems (listed).
"""
import re
import sys

SECTIONS = ['Added', 'Fixed', 'Changed', 'Removed', 'Known issues', 'Known limits', 'Not done', 'Research notes',
            'Developer notes', 'Pull requests in this release', r'Addon API \d+\.\d+']
CHECKED = ['Added', 'Fixed', 'Changed', 'Removed']
MAX_LEAD = 90


def releases(text):
    out = []
    for chunk in re.split(r'^## ', text, flags=re.M)[1:]:
        head, _, body = chunk.partition('\n')
        out.append((head.split()[0], body))
    return out


def bullets(block):
    """Top-level bullets: '- ' at the start of a line, with their indented continuation lines."""
    items, cur = [], None
    for line in block.split('\n'):
        if line.startswith('- '):
            if cur is not None:
                items.append(cur)
            cur = line[2:]
        elif cur is not None and line.startswith('  '):
            cur += ' ' + line.strip()
        elif line.strip() == '':
            continue
        else:
            if cur is not None:
                items.append(cur)
            cur = None
    if cur is not None:
        items.append(cur)
    return items


def check(version, body):
    problems = []
    lines = body.strip('\n').split('\n')
    headings = [l.strip() for l in lines if re.fullmatch(r'[A-Z][A-Za-z ]+', l.strip()) and not l.startswith(('-', ' '))]
    headings += [l[4:].strip() for l in lines if l.startswith('### ')]  # since 0.12.0
    for h in headings:
        if not any(re.fullmatch(s, h) for s in SECTIONS):
            problems.append(f'unknown section "{h}" (the website knows: {", ".join(SECTIONS)})')
    parts = re.split(r'^(?:### )?(' + '|'.join(SECTIONS) + r')\s*$', body, flags=re.M)
    intro = parts[0].strip()
    if not re.match(r'^\*\*[\s\S]+?\*\*', intro):
        problems.append('the release doesn\'t start with a **bold headline** sentence')
    for i in range(1, len(parts), 2):
        title, block = parts[i], parts[i + 1]
        if title not in CHECKED and not title.startswith('Addon API'):
            continue
        seen = {}
        for n, item in enumerate(bullets(block), 1):
            m = re.match(r'\*\*(.+?)\*\*', item)
            where = f'{title}, bullet {n} ("{item[:60]}...")'
            if not m:
                problems.append(f'{where}: no **bold lead** at its start (the website would show a cut sentence)')
                continue
            lead = m.group(1).strip().rstrip('.:')
            if len(lead) > MAX_LEAD:
                problems.append(f'{where}: the bold lead is {len(lead)} characters (at most {MAX_LEAD})')
            if len(lead) < 4:
                problems.append(f'{where}: the bold lead "{lead}" is too short to stand on its own')
            key = lead.lower()
            if key in seen:
                problems.append(f'{where}: same lead as bullet {seen[key]} ("{lead}")')
            seen[key] = n
    return problems


def main(argv):
    path, version, every = 'CHANGELOG.md', None, False
    args = iter(argv)
    for a in args:
        if a == '--version':
            version = next(args)
        elif a == '--all':
            every = True
        else:
            path = a
    rels = releases(open(path, encoding='utf-8').read())
    if not rels:
        print('no releases found (## headings)')
        return 1
    if version:
        rels = [r for r in rels if r[0] == version]
        if not rels:
            print(f'release {version} not found')
            return 1
    elif not every:
        rels = rels[:1]
    bad = 0
    for v, body in rels:
        problems = check(v, body)
        if problems:
            bad += 1
            print(f'{v}: {len(problems)} problem(s)')
            for p in problems:
                print('  - ' + p)
        else:
            print(f'{v}: OK')
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
