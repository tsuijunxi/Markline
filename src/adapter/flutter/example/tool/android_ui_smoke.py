#!/usr/bin/env python3
#
#  android_ui_smoke.py
#  Markline
#
#  Created on 12/20/2026.
#

"""Exercise the installed Flutter example on an explicitly selected emulator.

Requires Pillow. Captures real device frames; elapsed time is test duration, not
an engine performance measurement. Does not install packages or restart ADB.
"""
import argparse
import io
import json
from pathlib import Path
import re
import subprocess
import time
import xml.etree.ElementTree as ET

from PIL import Image


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--adb', default='adb')
    parser.add_argument('--serial', default='emulator-5554')
    parser.add_argument('--output', required=True, type=Path)
    parser.add_argument('--require-images', action='store_true')
    parser.add_argument('--require-links', action='store_true')
    parser.add_argument('--require-queries', action='store_true')
    parser.add_argument('--require-navigation', action='store_true')
    parser.add_argument('--require-playback', action='store_true')
    parser.add_argument('--require-selection', action='store_true')
    parser.add_argument('--selection-only', action='store_true', help='Isolate long press, selection pixels and copy menu')
    parser.add_argument('--playback-only', action='store_true', help='Isolate glyph reveal without repeating search/drag checks')
    args = parser.parse_args()
    if not re.fullmatch(r'emulator-\d+', args.serial):
        parser.error('This smoke test requires an emulator serial, not a USB phone.')
    if args.selection_only:
        if args.playback_only or args.require_navigation or args.require_links or args.require_queries or args.require_playback:
            parser.error('--selection-only cannot claim unrelated checks')
        args.require_selection = True
    if args.playback_only:
        if args.require_navigation or args.require_links or args.require_queries or args.require_selection:
            parser.error('--playback-only cannot claim unrelated checks')
        args.require_playback = True
    args.output.mkdir(parents=True, exist_ok=True)
    adb = [args.adb, '-s', args.serial]
    package = 'com.tsuijunxi.markline_example'

    def run(*command, timeout=20):
        return subprocess.run(adb + list(command), check=True, capture_output=True,
                              timeout=timeout).stdout

    def capture():
        return Image.open(io.BytesIO(run('exec-out', 'screencap', '-p'))).convert('RGB')

    def hierarchy():
        # UIAutomator may return success without producing XML while a cold
        # application has no idle window. Never reuse a previous hierarchy.
        path = '/data/local/tmp/markline-flutter-ui-smoke.xml'
        run('shell', 'rm', '-f', path)
        status = run('shell', 'uiautomator', 'dump', path)
        if b'dumped to:' not in status:
            (args.output / 'hierarchy-diagnostic.txt').write_bytes(status)
            return []
        data = run('exec-out', 'cat', path)
        if not data.lstrip().startswith(b'<?xml'):
            (args.output / 'hierarchy-diagnostic.txt').write_bytes(data)
            return []
        (args.output / 'hierarchy.xml').write_bytes(data)
        return list(ET.fromstring(data).iter('node'))

    def bounds(node):
        values = tuple(map(int, re.findall(r'\d+', node.attrib['bounds'])))
        assert len(values) == 4 and values[2] > values[0] and values[3] > values[1]
        return values

    def tap_node(node):
        rect = bounds(node)
        run('shell', 'input', 'tap', str((rect[0]+rect[2])//2), str((rect[1]+rect[3])//2))

    def selection_check():
        print('Checking real long press, select-all pixels and copy menu', flush=True)
        nodes = hierarchy()
        tap_node(next(n for n in nodes if n.get('content-desc') == 'Whole document'))
        deadline = time.monotonic() + 20
        while time.monotonic() < deadline:
            nodes = hierarchy()
            heading = next((n for n in nodes if n.get('content-desc') == 'Direct C++ rendering'), None)
            table = next((n for n in nodes if n.get('content-desc') == 'Shared C++'), None)
            if heading is not None and table is not None: break
            time.sleep(.1)
        else: raise AssertionError('Whole document was not ready for selection')
        before = capture()
        rect = bounds(heading); x, y = (rect[0]+rect[2])//2, (rect[1]+rect[3])//2
        run('shell','input','swipe',str(x),str(y),str(x),str(y),'800')
        nodes = hierarchy()
        select_all = next(n for n in nodes if n.get('resource-id') == 'markline-selection-all')
        word = capture(); word.save(args.output/'selection-word.png')
        assert pixels(word,rect) != pixels(before,rect), 'Long press did not paint the selected word'
        tap_node(select_all)
        nodes = hierarchy()
        copy = next(n for n in nodes if n.get('resource-id') == 'markline-selection-copy')
        all_selected = capture(); all_selected.save(args.output/'selection-all.png')
        assert pixels(all_selected,bounds(table)) != pixels(before,bounds(table)), 'Select-all did not highlight hosted table text'
        tap_node(copy)
        nodes = hierarchy()
        assert not any(n.get('resource-id','').startswith('markline-selection-') for n in nodes), 'Copy did not dismiss selection'
        capture().save(args.output/'selection-copied.png')
        # This checks real UI dispatch and painted geometry. Clipboard payload
        # is covered by native-backed widget tests, not shell pasteboard access.

    def pixels(image, rect):
        return image.crop(rect).tobytes()

    print('Checking emulator and starting example', flush=True)
    assert run('get-state').strip() == b'device'
    run('shell', 'am', 'force-stop', package)
    run('shell', 'am', 'start', '-n', package + '/.MainActivity')
    deadline = time.monotonic() + 60
    nodes = []
    while time.monotonic() < deadline:
        nodes = hierarchy()
        ready = any(n.get('content-desc') == 'The final paragraph appears after the code block.' for n in nodes)
        if args.require_images:
            photos = [n for n in nodes if n.get('resource-id', '').startswith('markline-image-')]
            inline = next((n for n in photos if n.get('content-desc') == 'Inline photo'), None)
            ready = ready and len(photos) >= 2 and inline is not None
            if ready:
                rect = bounds(inline)
                ready = abs((rect[2] - rect[0]) / (rect[3] - rect[1]) - 3) < 0.05
        if ready:
            break
        time.sleep(0.2)
    else:
        raise AssertionError('Example did not publish its complete document')

    document = next(n for n in nodes if n.get('resource-id') == 'markline-document')
    code = next(n for n in nodes if n.get('resource-id', '').startswith('markline-code-block-'))
    streaming = next(n for n in nodes if n.get('content-desc') == 'Streaming')
    document_rect, code_rect = bounds(document), bounds(code)
    print('Complete document and image layout ready', flush=True)
    baseline = capture()
    baseline.save(args.output / 'whole-document.png')
    if args.require_images:
        for photo in photos:
            sample = baseline.crop(bounds(photo))
            data = sample.tobytes()
            blue = sum(1 for i in range(0, len(data), 3) if data[i] < 80 and data[i + 1] < 120 and data[i + 2] > 180)
            assert blue > 500, 'A visible image is missing its decoded PNG pixels'
    if args.selection_only:
        selection_check()
        report = {'serial': args.serial, 'whole_document_visible': True,
                  'decoded_inline_and_table_images': args.require_images,
                  'long_press_select_all_copy_menu': True,
                  'word_and_hosted_selection_pixels_changed': True,
                  'os_clipboard_payload_checked': False}
        (args.output/'result.json').write_text(json.dumps(report,indent=2)+'\n')
        print(json.dumps(report,indent=2)); return
    expected = pixels(baseline, document_rect)
    button = bounds(streaming)
    run('shell', 'input', 'tap', str((button[0] + button[2]) // 2), str((button[1] + button[3]) // 2))

    changed = False
    if not args.playback_only:
        print('Checking intermediate and final streaming frames', flush=True)
        started = time.monotonic()
        changed = False
        matches = 0
        deadline = started + 45
        while time.monotonic() < deadline:
            frame = capture()
            same = pixels(frame, document_rect) == expected
            if not same and not changed:
                changed = True
                frame.save(args.output / 'stream-intermediate.png')
            matches = matches + 1 if changed and same else 0
            if matches >= 2:
                frame.save(args.output / 'stream-finished.png')
                break
            time.sleep(0.15)
        else:
            frame.save(args.output / 'stream-timeout.png')
            raise AssertionError('No intermediate change followed by two exact final document frames')

        if args.require_links:
            print('Checking link host callback', flush=True)
            nodes = hierarchy()
            link = next(n for n in nodes if n.get('content-desc') == 'Flutter')
            rect = bounds(link)
            run('shell', 'input', 'tap', str((rect[0] + rect[2]) // 2), str((rect[1] + rect[3]) // 2))
            deadline = time.monotonic() + 10
            while time.monotonic() < deadline:
                if any(n.get('content-desc') == 'Opened https://flutter.dev' for n in hierarchy()):
                    break
                time.sleep(0.15)
            else:
                raise AssertionError('Link did not invoke the host callback')

        if args.require_queries:
            print('Checking native headings and text search', flush=True)
            query = next(n for n in hierarchy() if n.get('content-desc') == 'Query')
            rect = bounds(query)
            run('shell', 'input', 'tap', str((rect[0] + rect[2]) // 2), str((rect[1] + rect[3]) // 2))
            deadline = time.monotonic() + 10
            while time.monotonic() < deadline:
                if any(n.get('content-desc') == '1 heading, 2 matches' for n in hierarchy()):
                    break
                time.sleep(0.15)
            else:
                raise AssertionError('Native document query results did not reach the host')

        print('Checking horizontal code scrolling and pinned gutter', flush=True)
        left, top, right, bottom = code_rect
        before = capture()
        run('shell', 'input', 'swipe', str(right - 25), str((top + bottom) // 2),
            str(left + (right - left) // 3), str((top + bottom) // 2), '450')
        deadline = time.monotonic() + 5
        while time.monotonic() < deadline:
            after = capture()
            if pixels(after, code_rect) != pixels(before, code_rect):
                break
            time.sleep(0.15)
        else:
            raise AssertionError('Horizontal code gesture did not change its actual image')
        # The example's single line number occupies the first 16 logical pixels.
        scale = (document_rect[2] - document_rect[0]) / 320
        gutter = (left, top, min(right, left + round(16 * scale)), bottom)
        assert pixels(before, gutter) == pixels(after, gutter), 'Pinned line number moved with code'
        after.save(args.output / 'code-scrolled.png')
        if args.require_navigation:
            print('Checking deep table search reveal and return to top', flush=True)

            def wait_label(label):
                deadline = time.monotonic() + 15
                while time.monotonic() < deadline:
                    nodes = hierarchy()
                    node = next((n for n in nodes if n.get('content-desc') == label), None)
                    if node is not None:
                        return node, nodes
                    time.sleep(0.15)
                raise AssertionError('Missing UI label: ' + label)

            def tap(node):
                rect = bounds(node)
                run('shell', 'input', 'tap', str((rect[0] + rect[2]) // 2),
                    str((rect[1] + rect[3]) // 2))

            long_search, _ = wait_label('Long search')
            tap(long_search)
            for label, address, frame_name in [('deep needle', 'deep', 'search-deep'),
                                                ('top needle', 'top', 'search-top')]:
                current = '2 matches, current ' + ('2' if address == 'deep' else '1')
                wait_label(current)
                node, nodes = wait_label(label)
                viewport = bounds(next(n for n in nodes if n.get('resource-id') == 'markline-document'))
                rect = bounds(node)
                assert (viewport[0] <= rect[0] < rect[2] <= viewport[2] and
                        viewport[1] <= rect[1] < rect[3] <= viewport[3]), (label, rect, viewport)
                capture().save(args.output / (frame_name + '.png'))
                tap(node)
                wait_label('Opened https://example.test/' + address)
                if address == 'deep':
                    query, _ = wait_label('Query')
                    tap(query)

    if args.require_playback:
        print('Checking native glyph playback pause/resume and final pixels', flush=True)
        nodes = hierarchy()
        tap_node(next(n for n in nodes if n.get('content-desc') == 'Whole document'))
        deadline = time.monotonic()+20
        while time.monotonic()<deadline:
            nodes = hierarchy()
            if any(n.get('content-desc') == 'The final paragraph appears after the code block.' for n in nodes):
                break
            time.sleep(0.1)
        else:
            raise AssertionError('Whole publication did not become ready for playback comparison')
        viewport = bounds(next(n for n in nodes if n.get('resource-id') == 'markline-document'))
        whole = capture()
        whole.save(args.output / 'playback-reference.png')
        play = next(n for n in nodes if n.get('content-desc') == 'Play')
        tap_node(play)
        deadline = time.monotonic()+8
        while time.monotonic()<deadline:
            partial = capture()
            region = partial.crop(viewport)
            rgb = region.tobytes()
            ink = sum(1 for i in range(0, len(rgb), 3) if rgb[i]<180 and rgb[i+1]<180 and rgb[i+2]<180)
            if ink>20 and pixels(partial,viewport)!=pixels(whole,viewport):
                break
            time.sleep(0.03)
        else:
            raise AssertionError('Native playback did not draw a nonempty intermediate frame')
        partial.save(args.output / 'playback-intermediate.png')
        # The same top-row action becomes Pause/Resume; no idle hierarchy query
        # is inserted into the timed reveal window. Its right anchor is fixed.
        tap_node(play)
        time.sleep(0.2)
        frozen = capture()
        time.sleep(0.6)
        paused = capture()
        frozen.save(args.output / 'playback-paused.png')
        paused.save(args.output / 'playback-paused-later.png')
        assert pixels(frozen,viewport)==pixels(paused,viewport), 'Paused glyph picture changed'
        assert pixels(paused,viewport)!=pixels(whole,viewport), 'Playback completed before the pause check'
        tap_node(play)
        deadline=time.monotonic()+20
        equal=0
        while time.monotonic()<deadline:
            final=capture()
            equal=equal+1 if pixels(final,viewport)==pixels(whole,viewport) else 0
            if equal>=2:
                final.save(args.output / 'playback-finished.png')
                break
            time.sleep(0.1)
        else:
            final.save(args.output / 'playback-final-timeout.png')
            raise AssertionError('Resumed playback did not reach whole-document pixels')

    if args.require_selection:
        selection_check()

    report = {'serial': args.serial, 'whole_document_visible': True,
              'intermediate_frame_changed': changed, 'final_document_pixels_equal': not args.playback_only,
              'code_image_changed': not args.playback_only, 'line_number_pixels_unchanged': not args.playback_only,
              'decoded_inline_and_table_images': args.require_images,
              'link_host_callback': args.require_links,
              'native_document_queries': args.require_queries,
              'deep_table_and_top_search_navigation': args.require_navigation,
              'native_playback_pause_resume_final_pixels': args.require_playback,
              'long_press_select_all_copy_menu': args.require_selection,
              'document_rect': document_rect, 'code_rect': code_rect}
    (args.output / 'result.json').write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps(report, indent=2))


if __name__ == '__main__':
    main()
