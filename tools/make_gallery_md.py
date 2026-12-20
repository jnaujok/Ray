#!/usr/bin/env python3
"""Writes the gallery as Markdown that GitHub renders: docs/gallery/README.md
(the torture test, the versions and the coming releases, from index.html's
TORTURE, VERSIONS and PLANNED) and docs/gallery/versions/<version>.md (each
version's releases, from the JSON in versions/<version>.html).

    tools/make_gallery_md.py [docs/gallery]
"""
import json, os, re, sys


def stage(v):
    """A version as the gallery names it: "alpha 0.39" before 1.0, "1.0" from 1.0 on."""
    return v if not v.startswith('0.') else 'alpha ' + v

def js_array(text, name):
    """The JavaScript array literal `const NAME = [...]` as Python data."""
    start = text.index('const %s = [' % name) + len('const %s = ' % name)
    depth, i = 0, start
    while True:
        c = text[i]
        if c == '"':
            i += 1
            while text[i] != '"':
                i += 2 if text[i] == '\\' else 1
        elif c == '[' or c == '{':
            depth += 1
        elif c == ']' or c == '}':
            depth -= 1
            if depth == 0:
                break
        i += 1
    src = text[start:i + 1]
    src = re.sub(r'(?<!:)//[^\n]*', '', src)                  # comments (not URLs)
    src = re.sub(r'([{,]\s*)([A-Za-z_]\w*)\s*:', r'\1"\2":', src)   # bare keys
    src = re.sub(r',(\s*[\]}])', r'\1', src)                 # trailing commas
    return json.loads(src)

REPO = 'https://github.com/jnaujok/Ray'

def read_releases(path):
    """The releases a version page holds, from its <script id="releases-data">."""
    text = open(path, encoding='utf-8').read()
    m = re.search(r'<script type="application/json" id="releases-data">(.*?)</script>', text, re.S)
    return json.loads(m.group(1))

def release_md(r, base):
    """A release as Markdown; base goes before its image paths."""
    v = r['v']
    tag = ('v' + v) if v.startswith('0.') else v
    title = v.replace('2026-alpha-', 'alpha ') if v.startswith('2026') else v.capitalize()
    out = ['### %s (%s)' % (title, r['date']), '']
    if v.startswith('2026') or v.startswith('0.'):
        out += ['[Code at this tag](%s/tree/%s) · [Changelog](%s/blob/%s/CHANGELOG.md)' % (REPO, tag, REPO, tag), '']
    out += [r['summary'], '']
    if not r['shots'] and r.get('none'):
        out += ['*' + r['none'] + '*', '']
    for s in r['shots']:
        width = 720 if s.get('wide') else 360
        link = ''
        if s.get('link'):
            url = s['link']['url']
            link = ' [%s](%s%s)' % (s['link']['text'], '' if re.match(r'[a-z]+:', url, re.I) else base, url)
        if s.get('video'):
            # Markdown shows no video: its poster, linked to the film.
            out += ['[<img src="%s%s" width="%d" alt="%s (a film: click to play)">](%s%s)' %
                    (base, s.get('poster', s['src']), width, s['title'], base, s['src']), '',
                    '**%s** (a film). %s%s' % (s['title'], s['cap'], link), '']
            continue
        out += ['<img src="%s%s" width="%d" alt="%s">' % (base, s['src'], width, s['title']), '',
                '**%s.** %s%s' % (s['title'], s['cap'], link), '']
    return out

def main():
    gallery = sys.argv[1] if len(sys.argv) > 1 else 'docs/gallery'
    text = open(os.path.join(gallery, 'index.html'), encoding='utf-8').read()
    torture, versions, planned = (js_array(text, n) for n in ('TORTURE', 'VERSIONS', 'PLANNED'))
    count = 0
    for ver in versions:
        releases = read_releases(os.path.join(gallery, 'versions', ver['v'] + '.html'))
        count += len(releases)
        out = ['# Ray %s releases' % ver['v'], '',
               'Written by `tools/make_gallery_md.py` from [`%s.html`](%s.html). Back to the' % (ver['v'], ver['v']),
               '[gallery](../README.md).', '']
        for r in releases:
            out += release_md(r, '../')
        open(os.path.join(gallery, 'versions', ver['v'] + '.md'), 'w', encoding='utf-8').write('\n'.join(out))
    out = ['# Ray release gallery', '',
           'Every release, rendered: what each one changed in the pictures Ray makes, from the 1997',
           'code to today. This page and the version pages are written by `tools/make_gallery_md.py`',
           'from [`index.html`](index.html) and `versions/`, the same gallery as an interactive page with',
           'a slider that compares any two versions of the torture test and a menu of versions (open it',
           'in a browser, or through GitHub Pages).', '',
           '## The torture test, version by version', '',
           '| Version | Image | What changed |', '|---|---|---|']
    for t in torture:
        out.append('| %s | <img src="%s" width="320" alt="Torture test at %s"> | %s |' % (stage(t['v']), t['src'], t['v'], t['note']))
    out += ['', '## Releases, version by version', '', '| Version | Releases | Dates |', '|---|---:|---|']
    for ver in versions:
        span = ver['to'] if ver['from'] == ver['to'] else '%s to %s' % (ver['from'], ver['to'])
        out.append('| [%s](versions/%s.md) | %d | %s |' % (stage(ver['v']), ver['v'], ver['releases'], span))
    out += ['', '## Coming releases', '', '| Version | Plan | State |', '|---|---|---|']
    for p in planned:
        out.append('| %s | %s | %s |' % (stage(p['v']), p['what'], p['state']))
    out.append('')
    open(os.path.join(gallery, 'README.md'), 'w', encoding='utf-8').write('\n'.join(out))
    print('wrote', os.path.join(gallery, 'README.md'), 'and', len(versions), 'version pages,', count, 'releases,', len(torture), 'torture versions')

if __name__ == '__main__':
    main()
