#!/usr/bin/env python3
#
#  sync_portable_demos.py
#  Markline
#
#  Created by tsuijunxi on 12/22/2026.
#  Copyright © 2026 tsuijunxi. All rights reserved.
#

"""Export the iOS demo catalog/data for direct Flutter and Harmony examples.

Run after changing native sample resources; --check is read-only. Generated
copies contain no platform paths. Native iOS remains the source of truth.
"""
import argparse
import json
import plistlib
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
RESOURCE = ROOT / 'sample/resource'
TARGETS = [ROOT / 'src/adapter/flutter/example/assets/demo',
           ROOT / 'sample/harmonyos/entry/src/main/resources/rawfile/demo']
IDS = ['extended', 'production', 'stream', 'chat', 'large', 'benchmark', 'card', 'profile']

def objc(value):
    return json.loads('"' + value + '"')

def catalog():
    home = (ROOT / 'sample/ios/Markline/MLViewController.mm').read_text()
    array = re.search(r'self\.dataSource = @\[(.*?)\]\.mutableCopy;', home, re.S)
    if not array:
        raise ValueError('Cannot locate iOS home entries')
    titles = [objc(value) for value in re.findall(r'@"((?:\\.|[^"\\])*)"', array.group(1))]
    if len(titles) != len(IDS):
        raise ValueError('Update the portable routing when iOS entries change')
    extended = plistlib.loads((RESOURCE / 'markline_extended_grammar.plist').read_bytes())
    production = plistlib.loads((RESOURCE / 'markline_production_gallery.plist').read_bytes())
    card = (ROOT / 'sample/ios/Markline/MLBusinessCardViewController.m').read_text()
    template = re.search(r'param\.content = \[NSString stringWithFormat:@"((?:\\.|[^"\\])*)", extra\];', card)
    extra = re.search(r'NSString \*extra = expanded \? @"((?:\\.|[^"\\])*)" : @"";', card)
    if not template or not extra:
        raise ValueError('Cannot locate the iOS business-card source')
    return {
      'schemaVersion': 1,
      'entries': [{'id': key, 'title': title} for key, title in zip(IDS, titles)],
      'extended': extended,
      'production': production,
      'large': '\n\n'.join(production),
      'stream': (RESOURCE / 'markline_streaming.md').read_text(),
      'chat': json.loads((RESOURCE / 'markline_chat.json').read_text()),
      'benchmark': json.loads((RESOURCE / 'markline_text_benchmark_fixtures.json').read_text()),
      'card': {'template': objc(template.group(1)).replace('%@', '{{extra}}'),
               'extra': objc(extra.group(1)),
               'chromeInsets': {'top':156, 'left':16, 'bottom':76, 'right':16}},
      'profile': (RESOURCE / 'markline_large_message_profile.md').read_text(),
      'stability': [dict(id=entry['id'], title=entry['title'],
                          markdown=(ROOT / 'scripts/tests/render_corpus' / entry['markdown']).read_text(),
                          sentinels=entry['sentinels'])
                    for entry in json.loads((ROOT / 'scripts/tests/render_corpus/manifest.json').read_text())['cases']],
      'cardImages': json.loads((RESOURCE / 'business_card_images.json').read_text()),
    }

def outputs():
    data = (json.dumps(catalog(), ensure_ascii=False, indent=2) + '\n').encode()
    result = {path / 'catalog.json': data for path in TARGETS}
    for name in ['forest', 'river', 'mountain']:
        source = ROOT / f'sample/ios/Markline/Images.xcassets/card_{name}.imageset/image.jpg'
        for target in TARGETS:
            result[target / f'card_{name}.jpg'] = source.read_bytes()
    for file in sorted((RESOURCE / 'portable_demo_fonts').glob('*')):
        if file.is_file():
            for target in TARGETS:
                result[target / 'fonts' / file.name] = file.read_bytes()
    return result

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check', action='store_true')
    args = parser.parse_args()
    stale = []
    for path, data in outputs().items():
        if args.check:
            if not path.is_file() or path.read_bytes() != data:
                stale.append(str(path.relative_to(ROOT)))
        else:
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(data)
    if stale:
        raise SystemExit('Run python3 scripts/sync_portable_demos.py; stale: ' + ', '.join(stale))
    print('Portable demo assets ' + ('verified' if args.check else 'updated') + ': same eight iOS entries and sources')

if __name__ == '__main__':
    main()
