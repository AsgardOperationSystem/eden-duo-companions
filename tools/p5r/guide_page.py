#!/usr/bin/env python3
"""guide_page.py <dualscreen dir>: add the GUIDE page (the player's own walkthrough for the in-game
day) to the P5R manifest, with its buttons on the field page and the START MENU hub. Idempotent:
running it again replaces what it added before.

The package ships no walkthrough. The module (p5r_reader_guide.cpp, p5r_guide.h) reads
user:p5r_walkthrough.txt, a plain-text file the player puts in the companion's user folder, and
publishes the rows of the entry for the in-game day; this page only draws them. The geometry
below must match the constants at the top of p5r_reader_guide.cpp (row height, text scale, the
scroll region's height and the usable row width).
"""
import json
import sys
from pathlib import Path

RED, WHITE, GREY, DARK = '#FFE5191C', '#FFFFFFFF', '#FFAAA0A5', '#FF3A3236'
ROWS, ROW_H, BODY = 400, 38, [24, 196, 1192, 772]  # p5r_guide::MaxRows, GuideRowH, GuideViewH
PAGE = 30  # Reader::PageGuide
TAG = '_guide'  # marks the widgets this script adds to other pages

# row kind (p5r_guide::Kind) -> text colour
KIND_COLOURS = {0: '#FFE6ECF2', 1: WHITE, 2: '#FF3FE0E8', 3: '#FFFFC21A', 4: '#FF66FDDC', 6: WHITE}


def row(widget, kind_min, kind_max):
    """A repeated row template shown for rows whose kind is in [kind_min, kind_max]."""
    return dict(widget, hide_bind='guide.line.{i}.kind', keep_min=kind_min, keep_max=kind_max,
                repeat=ROWS, repeat_bind='guide.count', repeat_dy=ROW_H, scroll='guide.body')


def button(x, label, tap, payload, need=None, grey_unless=None):
    """A footer button in the field page's style (module:p5r:1UB, 292 x 84)."""
    out = []
    if grey_unless:
        out.append({'type': 'image', 'src': 'module:p5r:1UB', 'rect': [x, 982, 292, 84],
                    'color': DARK})
    img = {'type': 'image', 'src': 'module:p5r:1UB', 'rect': [x, 982, 292, 84], 'color': RED,
           'on_tap': tap, 'payload': payload}
    if grey_unless or need:
        img['need_bind'] = grey_unless or need
    out.append(img)
    lab = {'type': 'label', 'rect': [x + 146, 1009, 0, 48], 'text': label, 'text_scale': 6,
           'color': WHITE, 'align': 'center', 'on_tap': tap, 'payload': payload}
    if need:
        lab['need_bind'] = need
    out.append(lab)
    return out


def guide_page():
    w = [
        {'type': 'image', 'src': 'module:p5r:Q', 'rect': [0, 0, 1240, 10], 'color': RED},
        {'type': 'image', 'src': 'module:p5r:R', 'rect': [0, 24, 760, 92], 'color': RED},
        {'type': 'label', 'rect': [36, 53, 0, 56], 'text': 'GUIDE', 'text_scale': 7,
         'color': WHITE, 'align': 'left'},
        {'type': 'label', 'rect': [1208, 34, 0, 48], 'text': '', 'bind_text': 'guide.title',
         'text_scale': 6, 'color': WHITE, 'align': 'right', 'need_bind': 'guide.count'},
        {'type': 'label', 'rect': [1208, 88, 0, 28], 'text': '', 'bind_text': 'guide.sub',
         'text_scale': 4, 'color': RED, 'align': 'right', 'need_bind': 'guide.count'},
        {'type': 'label', 'rect': [36, 142, 0, 32], 'text': '', 'bind_text': 'live.date',
         'text_scale': 4, 'color': GREY, 'align': 'left', 'need_bind': 'date.ready'},
        {'type': 'image', 'src': 'module:p5r:1L', 'rect': [780, 132, 204, 44], 'color': RED,
         'on_tap': 'ui.open', 'payload': '1'},
        {'type': 'label', 'rect': [882, 144, 0, 32], 'text': 'MENU', 'text_scale': 4,
         'color': WHITE, 'align': 'center', 'on_tap': 'ui.open', 'payload': '1'},
        {'type': 'image', 'src': 'module:p5r:1L', 'rect': [1004, 132, 204, 44], 'color': RED,
         'on_tap': 'guide.now', 'payload': '0', 'need_bind': 'guide.count'},
        {'type': 'label', 'rect': [1106, 144, 0, 32], 'text': 'NOW', 'text_scale': 4,
         'color': WHITE, 'align': 'center', 'on_tap': 'guide.now', 'payload': '0',
         'need_bind': 'guide.count'},
        {'type': 'image', 'src': 'module:p5r:1I', 'rect': [32, 186, 1176, 4], 'color': RED},
        # rows: bars behind the time slots (the current one red), then the text in its colour
        row({'type': 'rect', 'rect': [24, 197, 1176, 36], 'bg': DARK, 'color': '#00000000',
             'frame': 0}, 1, 1),
        row({'type': 'rect', 'rect': [24, 197, 1176, 36], 'bg': RED, 'color': '#00000000',
             'frame': 0}, 6, 6),
        row({'type': 'label', 'rect': [1188, 205, 0, 24], 'text': 'NOW', 'text_scale': 4,
             'color': WHITE, 'align': 'right'}, 6, 6),
    ]
    for kind, colour in KIND_COLOURS.items():
        w.append(row({'type': 'label', 'rect': [40, 202, 0, 26], 'text': '',
                      'bind_text': 'guide.line.{i}.text', 'text_scale': 5, 'color': colour,
                      'align': 'left'}, kind, kind))
    # no file yet: where it goes
    help_lines = [
        ('No walkthrough yet', 7, RED, 360),
        ('Put your walkthrough, as plain text, in a file named', 5, GREY, 450),
        ('p5r_walkthrough.txt', 6, WHITE, 500),
        ("in this companion's user folder:", 5, GREY, 570),
        ('Peanuts Native: data/peanuts-rt/dualscreen/user/01005CA01580E000/', 4, WHITE, 620),
        ('Eden: <Eden data>/dualscreen/user/01005CA01580E000/', 4, WHITE, 660),
        ('Each day starts with a line like ~April 12th~ on its own.', 4, GREY, 730),
        ('The page checks for the file every few seconds.', 4, GREY, 770),
    ]
    for text, scale, colour, y in help_lines:
        w.append({'type': 'label', 'rect': [620, y, 0, scale * 8], 'text': text,
                  'text_scale': scale, 'color': colour, 'align': 'center',
                  'need_bind': 'guide.missing'})
    w += button(16, 'BACK', 'ui.open', '20')
    w += button(320, 'PREV DAY', 'guide.day', '-1', grey_unless='guide.has_prev')
    w += button(624, 'TODAY', 'guide.day', '0', need='guide.count')
    w += button(928, 'NEXT DAY', 'guide.day', '1', grey_unless='guide.has_next')
    return {'id': 'guide', 'title': 'GUIDE', 'widgets': w,
            'scrolls': [{'id': 'guide.body', 'rect': BODY, 'count_bind': 'guide.count',
                         'row_h': ROW_H, 'bar': RED, 'bar_track': '#33FFFFFF', 'bar_w': 6,
                         'show_bind': 'guide.count', 'reset_bind': 'guide.key',
                         'follow_bind': 'guide.follow'}]}


def entry_buttons():
    """GUIDE on the field page header (beside GAME MAP / GAME MENU) and on the START MENU hub,
    shown only when the module publishes guide.available (an older module has no such page)."""
    field = [
        {'type': 'image', 'src': 'module:p5r:1L', 'rect': [780, 30, 204, 44], 'color': RED,
         'on_tap': 'ui.open', 'payload': str(PAGE), 'need_bind': 'guide.available', TAG: 1},
        {'type': 'label', 'rect': [882, 42, 0, 32], 'text': 'GUIDE', 'text_scale': 4,
         'color': WHITE, 'align': 'center', 'on_tap': 'ui.open', 'payload': str(PAGE),
         'need_bind': 'guide.available', TAG: 1},
    ]
    hub = [
        {'type': 'image', 'src': 'module:p5r:1UB', 'rect': [474, 79, 292, 84], 'color': RED,
         'on_tap': 'ui.open', 'payload': str(PAGE), 'need_bind': 'guide.available', TAG: 1},
        {'type': 'label', 'rect': [620, 105, 0, 48], 'text': 'GUIDE', 'text_scale': 6,
         'color': WHITE, 'align': 'center', 'on_tap': 'ui.open', 'payload': str(PAGE),
         'need_bind': 'guide.available', TAG: 1},
    ]
    return {'field': field, 'live': hub}


OUTPUTS = ['guide.available', 'guide.missing', 'guide.count', 'guide.key', 'guide.follow', 'guide.has_prev',
           'guide.has_next', 'guide.is_today', 'guide.title', 'guide.sub',
           'guide.line.{i}.text', 'guide.line.{i}.kind']


def apply(m):
    m['pages'] = [p for p in m['pages'] if p['id'] != 'guide']
    for p in m['pages']:
        p['widgets'] = [w for w in p['widgets'] if not w.get(TAG)]
    adds = entry_buttons()
    for p in m['pages']:
        if p['id'] in adds:
            # before the invisible 1x1 preload widgets, after the page's own header
            p['widgets'][4:4] = adds[p['id']]
    m['pages'].append(guide_page())
    m['page_binds'] = [b for b in m['page_binds']
                       if not (b.get('point') == 'ui.page' and b.get('equals') == PAGE)]
    m['page_binds'].append({'point': 'ui.page', 'equals': PAGE,
                            'when_equal': {'page': 'guide', 'transition': 'fade',
                                           'duration_ms': 180},
                            'ready_bind': '!ui.pb.lost'})
    m['actions']['guide.day'] = {'kind': 'module', 'action': 'guide_day', 'argument': '$payload'}
    m['actions']['guide.now'] = {'kind': 'module', 'action': 'guide_now', 'argument': '$payload'}
    m['module_outputs'] = [o for o in m['module_outputs'] if not str(o).startswith('guide.')]
    m['module_outputs'] += OUTPUTS
    return m


def main():
    path = Path(sys.argv[1]) / 'manifest.json'
    m = apply(json.loads(path.read_text()))
    path.write_text(json.dumps(m, ensure_ascii=False, separators=(',', ':')))
    print(f'guide_page: GUIDE page ({ROWS} rows) and its buttons added to {path}')


if __name__ == '__main__':
    main()
