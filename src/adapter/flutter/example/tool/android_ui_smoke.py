#!/usr/bin/env python3
#
#  android_ui_smoke.py
#  Markline
#
#  Created by tsuijunxi on 12/20/2026.
#  Copyright © 2026 tsuijunxi. All rights reserved.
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
    parser.add_argument('--package', default='com.tsuijunxi.markline_example',
                        help='Application ID of a host using the example screen')
    parser.add_argument('--output', required=True, type=Path)
    parser.add_argument('--require-images', action='store_true')
    parser.add_argument('--require-links', action='store_true')
    parser.add_argument('--require-queries', action='store_true')
    parser.add_argument('--require-navigation', action='store_true')
    parser.add_argument('--require-playback', action='store_true')
    parser.add_argument('--require-selection', action='store_true')
    parser.add_argument('--custom-view-only', action='store_true', help='Check inline/table business attachments, clicks and relayout')
    parser.add_argument('--host-selection-only', action='store_true', help='Isolate public controller buttons, highlights and clearing')
    parser.add_argument('--selection-only', action='store_true', help='Isolate long press, selection pixels and copy menu')
    parser.add_argument('--require-selection-actions', action='store_true', help='Require business selection action dispatch on Cards')
    parser.add_argument('--container-only', action='store_true', help='Check the mixed business card example')
    parser.add_argument('--playback-only', action='store_true', help='Isolate glyph reveal without repeating search/drag checks')
    args = parser.parse_args()
    if not re.fullmatch(r'[A-Za-z_][A-Za-z0-9_]*(?:\.[A-Za-z_][A-Za-z0-9_]*)+', args.package):
        parser.error('--package must be an Android application ID')
    if not re.fullmatch(r'emulator-\d+', args.serial):
        parser.error('This smoke test requires an emulator serial, not a USB phone.')
    if args.custom_view_only and any([args.container_only,args.host_selection_only,args.selection_only,args.playback_only,
                                     args.require_images,args.require_links,args.require_queries,args.require_navigation,
                                     args.require_playback,args.require_selection,args.require_selection_actions]):
        parser.error('--custom-view-only cannot claim unrelated checks')
    if args.host_selection_only and any([args.container_only, args.selection_only, args.playback_only,
                                        args.require_links, args.require_queries, args.require_navigation,
                                        args.require_playback, args.require_selection, args.require_selection_actions]):
        parser.error('--host-selection-only cannot claim unrelated checks')
    if args.container_only and any([args.selection_only, args.playback_only, args.require_images,
                                    args.require_links, args.require_queries, args.require_navigation,
                                    args.require_playback, args.require_selection]):
        parser.error('--container-only cannot claim unrelated checks')
    if args.selection_only:
        if args.playback_only or args.require_navigation or args.require_links or args.require_queries or args.require_playback:
            parser.error('--selection-only cannot claim unrelated checks')
        args.require_selection = True
    if args.playback_only:
        if args.require_navigation or args.require_links or args.require_queries or args.require_selection:
            parser.error('--playback-only cannot claim unrelated checks')
        args.require_playback = True
    if args.require_selection_actions and not args.container_only:
        parser.error('--require-selection-actions requires --container-only')
    args.output.mkdir(parents=True, exist_ok=True)
    adb = [args.adb, '-s', args.serial]
    package = args.package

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
        nodes = list(ET.fromstring(data).iter('node'))
        blocked = [node.get('text', '') for node in nodes
                   if node.get('resource-id') == 'android:id/alertTitle'
                   and any(message in node.get('text', '')
                           for message in ("isn't responding", 'keeps stopping'))]
        if blocked:
            (args.output / 'blocking-android-dialog.json').write_text(
                json.dumps({'titles': blocked, 'application_verified': False}, indent=2))
            raise AssertionError('Android dialog blocks UI verification: ' + blocked[0])
        return nodes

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
        if not args.container_only and not args.selection_only:
            ready = ready and any(n.get('resource-id', '').startswith('markline-code-block-') for n in nodes)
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
    streaming = next(n for n in nodes if n.get('content-desc') == 'Streaming')
    document_rect = bounds(document)
    print('Complete document and image layout ready', flush=True)
    baseline = capture()
    baseline.save(args.output / 'whole-document.png')
    if args.require_images:
        for photo in photos:
            sample = baseline.crop(bounds(photo))
            data = sample.tobytes()
            blue = sum(1 for i in range(0, len(data), 3) if data[i] < 80 and data[i + 1] < 120 and data[i + 2] > 180)
            assert blue > 500, 'A visible image is missing its decoded PNG pixels'
    if args.container_only:
        def wait_card(label=None, identifier=None):
            deadline = time.monotonic() + 25
            while time.monotonic() < deadline:
                for node in hierarchy():
                    if ((label is not None and node.get('content-desc') == label) or
                            (identifier is not None and node.get('resource-id') == identifier)):
                        rect = tuple(map(int, re.findall(r'-?\d+', node.get('bounds', ''))))
                        if len(rect) == 4 and rect[2] > rect[0] and rect[3] > rect[1]:
                            return node, rect
                time.sleep(.15)
            raise AssertionError('Missing card control: ' + str(label or identifier))

        def tap_card(label=None, identifier=None):
            _, rect = wait_card(label=label, identifier=identifier)
            run('shell', 'input', 'tap', str((rect[0] + rect[2]) // 2), str((rect[1] + rect[3]) // 2))

        print('Checking same-document business card', flush=True)
        tap_card('Cards')
        wait_card(label='Card description')
        tap_card('Details'); wait_card(label='Card details')
        tap_card('Save'); wait_card(label='Card saved')
        tap_card('card link'); wait_card(label='Opened https://example.test/card')
        _, gallery = wait_card(identifier='markline-business-gallery')
        before_gallery = capture(); before_gallery.save(args.output / 'card-before-scroll.png')
        run('shell', 'input', 'swipe', str(gallery[2] - 10), str((gallery[1]+gallery[3])//2),
            str(gallery[0]+10), str((gallery[1]+gallery[3])//2), '350')
        time.sleep(.3)
        after_gallery = capture(); after_gallery.save(args.output / 'card-after-scroll.png')
        assert pixels(before_gallery, gallery) != pixels(after_gallery, gallery), 'Business gallery did not scroll'
        _, title = wait_card(label='Card description')
        run('shell', 'input', 'swipe', str((title[0]+title[2])//2), str((title[1]+title[3])//2),
            str((title[0]+title[2])//2), str((title[1]+title[3])//2), '800')
        wait_card(identifier='markline-selection-copy')
        _, before_rect = wait_card(label='Before card.')
        _, after_rect = wait_card(label='After card.')
        before_all = capture()
        tap_card(identifier='markline-selection-all'); wait_card(identifier='markline-selection-copy')
        selected_all = capture()
        selected_all.save(args.output / 'card-selected-all.png')
        assert pixels(before_all, before_rect) != pixels(selected_all, before_rect), 'Selection did not reach content before card'
        assert pixels(before_all, after_rect) != pixels(selected_all, after_rect), 'Selection did not reach content after card'
        tap_card('Copy')
        assert not any(n.get('resource-id') == 'markline-selection-copy' for n in hierarchy()), 'Copy did not close selection menu'
        if args.require_selection_actions:
            run('shell', 'input', 'swipe', str((title[0]+title[2])//2), str((title[1]+title[3])//2),
                str((title[0]+title[2])//2), str((title[1]+title[3])//2), '800')
            wait_card(label='Review')
            tap_card(identifier='markline-selection-all'); wait_card(label='Review')
            tap_card('Review'); wait_card(label='Reviewed selection: Before card.')
            assert not any(n.get('resource-id') == 'markline-selection-copy' for n in hierarchy()), 'Host action did not clear selection'
        report = {'serial': args.serial, 'package': package, 'business_buttons': True, 'body_link': True,
                  'gallery_scrolled_pixels': True, 'cross_card_selection_pixels': True,
                  'body_long_press_select_all_copy_menu': True,
                  'system_clipboard_payload_checked': False, 'selection_host_action': args.require_selection_actions}
        (args.output / 'result.json').write_text(json.dumps(report, indent=2))
        print(json.dumps(report, indent=2), flush=True)
        return

    if args.custom_view_only:
        def custom_node(label=None,identifier=None,timeout=25):
            deadline=time.monotonic()+timeout
            while time.monotonic()<deadline:
                for node in hierarchy():
                    if ((label is not None and node.get('content-desc')==label) or
                        (identifier is not None and node.get('resource-id')==identifier)):
                        values=tuple(map(int,re.findall(r'-?\d+',node.get('bounds',''))))
                        if len(values)==4 and values[2]>values[0] and values[3]>values[1]: return node
                time.sleep(.1)
            raise AssertionError('Missing custom view control: '+str(label or identifier))
        print('Checking inline and hosted custom views',flush=True)
        tap_node(custom_node(label='Attachments'));custom_node(label='Custom attachments')
        inline=custom_node(identifier='markline-business-attachment-inline')
        original=capture();original.save(args.output/'custom-view-inline.png')
        chip=pixels(original,bounds(inline));tap_node(inline);custom_node(label='Custom view: Inline offer')
        nodes=hierarchy();table=next(n for n in nodes if n.get('resource-id','').startswith('markline-table-block-'))
        rect=bounds(table);before=capture()
        found=None
        for attempt in range(8):
            nodes=hierarchy()
            for candidate in nodes:
                if candidate.get('resource-id')!='markline-business-attachment-table': continue
                candidate_rect=tuple(map(int,re.findall(r'-?\d+',candidate.get('bounds',''))))
                if (len(candidate_rect)==4 and candidate_rect[0]>=rect[0] and candidate_rect[2]<=rect[2]
                    and candidate_rect[2]-candidate_rect[0]>=bounds(inline)[2]-bounds(inline)[0]-1):
                    found=candidate;break
            if found is not None: break
            y=(rect[1]+3*rect[3])//4
            run('shell','input','swipe',str(rect[2]-20),str(y),str(rect[0]+20),str(y),'350')
        assert found is not None,'Hosted attachment did not enter the table viewport'
        shifted=capture();shifted.save(args.output/'custom-view-table-scrolled.png')
        assert pixels(shifted,rect)!=pixels(before,rect),'Hosted table did not scroll'
        tap_node(found);custom_node(label='Custom view: Table offer')
        tap_node(custom_node(label='Reflow'));custom_node(label='Width 240')
        tap_node(custom_node(identifier='markline-business-attachment-inline'));custom_node(label='Custom view: Inline offer')
        # A new playback publication resets width and hosted offsets; wait until
        # its semantics become interactive rather than assuming a frame rate.
        tap_node(custom_node(label='Play'))
        final_inline=custom_node(identifier='markline-business-attachment-inline',timeout=30)
        final=capture();final.save(args.output/'custom-view-playback-finished.png')
        assert pixels(final,bounds(final_inline))==chip,'Playback did not restore the complete attachment pixels'
        tap_node(final_inline);custom_node(label='Custom view: Inline offer')
        report={'serial':args.serial,'package':package,'inline_host_callback':True,
                'hosted_scroll_and_callback':True,'relayout_retains_attachment':True,
                'playback_restores_attachment_pixels_and_interaction':True}
        (args.output/'result.json').write_text(json.dumps(report,indent=2)+'\n');print(json.dumps(report,indent=2),flush=True);return

    if args.host_selection_only:
        print('Checking public selection-controller buttons and native highlights', flush=True)
        heading = next(n for n in nodes if n.get('content-desc') == 'Direct C++ rendering')
        table = next(n for n in nodes if n.get('content-desc') == 'Shared C++')
        tap_node(next(n for n in nodes if n.get('resource-id') == 'markline-host-select-all'))
        deadline = time.monotonic() + 20
        while time.monotonic() < deadline:
            nodes = hierarchy()
            if any(n.get('content-desc') == 'Selected: Direct C++ rendering' for n in nodes): break
            time.sleep(.1)
        else: raise AssertionError('Host did not receive native selected text')
        assert any(n.get('resource-id') == 'markline-selection-copy' for n in nodes), 'Programmatic selection did not show the menu'
        selected = capture(); selected.save(args.output/'host-selection-all.png')
        assert pixels(selected,bounds(heading)) != pixels(baseline,bounds(heading)), 'Programmatic selection did not highlight the heading'
        assert pixels(selected,bounds(table)) != pixels(baseline,bounds(table)), 'Programmatic selection missed hosted table text'
        tap_node(next(n for n in nodes if n.get('resource-id') == 'markline-host-clear-selection'))
        deadline = time.monotonic() + 10
        while time.monotonic() < deadline:
            nodes = hierarchy()
            if any(n.get('content-desc') == 'Selection cleared' for n in nodes): break
            time.sleep(.1)
        else: raise AssertionError('Host clear command did not complete')
        assert not any(n.get('resource-id') == 'markline-selection-copy' for n in nodes), 'Clear left the menu open'
        cleared = capture(); cleared.save(args.output/'host-selection-cleared.png')
        assert pixels(cleared,bounds(heading)) == pixels(baseline,bounds(heading)), 'Clear did not restore heading pixels'
        assert pixels(cleared,bounds(table)) == pixels(baseline,bounds(table)), 'Clear did not restore hosted table pixels'
        report = {'serial':args.serial,'package':package,'host_selected_text':True,
                  'programmatic_heading_and_hosted_highlights':True,'clear_restores_pixels_and_menu':True,
                  'decoded_inline_and_table_images':args.require_images,'system_clipboard_checked':False}
        (args.output/'result.json').write_text(json.dumps(report,indent=2)+'\n')
        print(json.dumps(report,indent=2),flush=True);return

    if args.selection_only:
        selection_check()
        report = {'serial': args.serial, 'package': package, 'whole_document_visible': True,
                  'decoded_inline_and_table_images': args.require_images,
                  'long_press_select_all_copy_menu': True,
                  'word_and_hosted_selection_pixels_changed': True,
                  'os_clipboard_payload_checked': False}
        (args.output/'result.json').write_text(json.dumps(report,indent=2)+'\n')
        print(json.dumps(report,indent=2)); return
    code = next(n for n in nodes if n.get('resource-id', '').startswith('markline-code-block-'))
    code_rect = bounds(code)
    expected = pixels(baseline, document_rect)
    changed = False
    if not args.playback_only:
        button = bounds(streaming)
        run('shell', 'input', 'tap', str((button[0] + button[2]) // 2), str((button[1] + button[3]) // 2))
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
                (args.output / (frame_name + '-hierarchy.xml')).write_bytes((args.output / 'hierarchy.xml').read_bytes())
                (args.output / (frame_name + '-hit.json')).write_text(json.dumps({'label': label, 'bounds': rect, 'viewport': viewport}))
                print('Navigation hit ' + label + ': ' + str(rect), flush=True)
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

    report = {'serial': args.serial, 'package': package, 'whole_document_visible': True,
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
