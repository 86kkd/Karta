#!/usr/bin/env python3
"""Verify pointer focus preserves the monitor lane viewport while keyboard
move_focus reveals overflowing active stacks first in isolated Hyprland 0.57.

Covers:
  1. Landscape Row mode: [Half A, Fullsize B, Half C], right-peeking B:
     - FFM hover onto B activates B without moving any window's coordinates.
     - Clicking B keeps B active without moving any window's coordinates.
     - First move_focus("r") keeps focus on B and reveals fullsize B [0, W].
     - Second move_focus("r") advances focus to C.
     - From right-peeking B, move_focus("l") moves immediately back to A.
  2. Symmetric left-peeking fullsize B:
     - Hover onto B activates B with zero movement.
     - First move_focus("l") reveals fullsize B; second moves to A.
     - From left-peeking B, move_focus("r") moves immediately back to C.
  3. Click-to-focus (follow_mouse=0) on peeking fullsize B preserves viewport.
  4. Right-peeking fullsize edge stack with adjacent monitor:
     - First move_focus("r") reveals B instead of crossing monitors.
     - Second move_focus("r") crosses to the adjacent monitor.
  5. Portrait Column mode (Down / Up overflow reveal + pointer hover no scroll).
  6. Peeking 3-window fullsize card deck:
     - Hovering a background card strip activates & fans that card to front
       without moving the lane viewport; move_focus("r") then reveals the deck.

Requires Hyprland, hyprctl, kitty, cc, and wayland-client headers.
"""
import argparse
import json
import os
from pathlib import Path
import subprocess
import tempfile
import time

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--plugin', type=Path, default=Path(__file__).resolve().parents[1] / 'Debug/karta.so')
args = parser.parse_args()
plugin = args.plugin.resolve()
assert plugin.is_file(), f'Missing plugin: {plugin}'

run = Path(tempfile.mkdtemp(prefix='karta-mouse-focus-'))
print(f'Artifacts: {run}', flush=True)

pointer = run / 'virtual-pointer-click'
subprocess.run(
    ['cc', '-Wall', '-Wextra', str(Path(__file__).parent / 'lib/virtual-pointer-click.c'),
     '-o', str(pointer),
     *subprocess.check_output(['pkg-config', '--cflags', '--libs', 'wayland-client'], text=True).split()],
    check=True,
)

config = run / 'hyprland.lua'
config.write_text(
    'hl.plugin.load(' + json.dumps(str(plugin)) + ')\n'
    'hl.config({\n'
    '  general={layout="karta", gaps_in=0, gaps_out=0, border_size=2},\n'
    '  input={follow_mouse=1},\n'
    '  animations={enabled=false},\n'
    '  misc={disable_hyprland_logo=true, disable_splash_rendering=true},\n'
    '})\n'
)

env = dict(os.environ)
env.pop('HYPRLAND_INSTANCE_SIGNATURE', None)
instance = None
socket = None
spawned_procs = []
failures = []


def ctl(*words):
    assert instance and instance != os.environ.get('HYPRLAND_INSTANCE_SIGNATURE')
    result = subprocess.check_output(['hyprctl', '-i', instance, *words], text=True)
    if result.startswith('error'):
        raise RuntimeError(result)
    return result


def lua(code, delay=0.15):
    result = ctl('eval', code)
    if result.lower().startswith('error'):
        raise RuntimeError(result)
    if delay > 0:
        time.sleep(delay)
    return result


def command(expr, delay=0.22):
    lua('hl.plugin.karta.' + expr, delay=delay)


def check(condition, description):
    print(('PASS ' if condition else 'FAIL ') + description, flush=True)
    if not condition:
        failures.append(description)


def clients():
    return json.loads(ctl('clients', '-j'))


def client_map():
    return {c['class']: c for c in clients()}


def active_class():
    data = json.loads(ctl('activewindow', '-j'))
    return data.get('class', '')


def snapshot_geom(names):
    cmap = client_map()
    return {name: (tuple(cmap[name]['at']), tuple(cmap[name]['size'])) for name in names}


def assert_geom_unchanged(before, names, description):
    after = snapshot_geom(names)
    same = before == after
    if not same:
        print(f'  BEFORE: {before}', flush=True)
        print(f'  AFTER:  {after}', flush=True)
    check(same, description)


def move_cursor(x, y, total_w, total_h, delay=0.22):
    subprocess.run(
        [str(pointer), socket, str(int(round(x))), str(int(round(y))),
         str(int(round(total_w))), str(int(round(total_h))), 'move'],
        check=True,
    )
    time.sleep(delay)


def click_cursor(x, y, total_w, total_h, delay=0.22):
    subprocess.run(
        [str(pointer), socket, str(int(round(x))), str(int(round(y))),
         str(int(round(total_w))), str(int(round(total_h)))],
        check=True,
    )
    time.sleep(delay)


def spawn_kitty(cls_name, bg='#223344'):
    client_env = dict(env, WAYLAND_DISPLAY=socket, HYPRLAND_INSTANCE_SIGNATURE=instance)
    proc = subprocess.Popen(
        ['kitty', '--class', cls_name, '--title', cls_name,
         '-o', f'background={bg}', '-o', 'confirm_os_window_close=0',
         'sh', '-c', 'sleep 240'],
        env=client_env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
    )
    spawned_procs.append((cls_name, proc))
    for _ in range(80):
        if any(c['class'] == cls_name for c in clients()):
            time.sleep(0.25)
            return proc
        time.sleep(0.1)
    raise RuntimeError(f'Window failed to map: {cls_name}')


def close_kitty(cls_name):
    for name, proc in list(spawned_procs):
        if name == cls_name:
            proc.terminate()
            try:
                proc.wait(timeout=4)
            except subprocess.TimeoutExpired:
                proc.kill()
            spawned_procs.remove((name, proc))
    for _ in range(50):
        if all(c['class'] != cls_name for c in clients()):
            time.sleep(0.2)
            return
        time.sleep(0.1)


def close_all_kitties():
    for name, proc in list(spawned_procs):
        proc.terminate()
    for name, proc in list(spawned_procs):
        try:
            proc.wait(timeout=4)
        except subprocess.TimeoutExpired:
            proc.kill()
    spawned_procs.clear()
    if not instance or process.poll() is not None:
        return
    for _ in range(50):
        if not clients():
            time.sleep(0.2)
            return
        time.sleep(0.1)


with (run / 'hyprland.log').open('w') as log:
    process = subprocess.Popen(['Hyprland', '-c', str(config)], env=env, stdout=log, stderr=subprocess.STDOUT)
    try:
        for _ in range(100):
            instances = json.loads(subprocess.check_output(['hyprctl', 'instances', '-j'], text=True))
            found = next((i for i in instances if i['pid'] == process.pid), None)
            if found:
                instance, socket = found['instance'], found['wl_socket']
                break
            if process.poll() is not None:
                raise RuntimeError(f'Nested Hyprland exited during startup; check {run / "hyprland.log"}')
            time.sleep(0.1)
        assert instance and socket
        time.sleep(0.8)
        check(not ctl('configerrors').strip(), 'configuration loads cleanly')

        # Setup landscape 1200x800 headless output.
        ctl('output', 'create', 'headless', 'MOUSE-A')
        lua('hl.monitor({output="MOUSE-A",mode="1200x800@60",position="0x0",scale=1})', delay=0.4)
        for mon in json.loads(ctl('monitors', '-j')):
            if mon['name'] != 'MOUSE-A':
                ctl('output', 'remove', mon['name'])
        lua('hl.dispatch(hl.dsp.focus({monitor="MOUSE-A"}))', delay=0.2)
        move_cursor(50, 50, 1200, 800, delay=0.15)

        # ------------------------------------------------------------------
        # Scenario 1: Landscape Row mode [Half A, Fullsize B, Half C]
        # ------------------------------------------------------------------
        spawn_kitty('win-a', '#334466')
        spawn_kitty('win-b', '#663344')
        command('toggle_fullscreen()')
        spawn_kitty('win-c', '#336644')

        # Navigate to A so layout is A=[0,600], B=[600,1800] (right-peeking fullsize), C=[1800,2400].
        command('move_focus("l")')  # B pinned [0,1200]
        command('move_focus("l")')  # A=[0,600], B=[600,1800]
        cm = client_map()
        check(active_class() == 'win-a', 'scenario 1 starts focused on win-a')
        check(abs(cm['win-a']['at'][0] - 2) <= 2 and abs(cm['win-a']['size'][0] + 4 - 600) <= 4,
              f'win-a occupies left half (at={cm["win-a"]["at"]}, size={cm["win-a"]["size"]})')
        check(abs(cm['win-b']['at'][0] - 602) <= 2 and abs(cm['win-b']['size'][0] + 4 - 1200) <= 4,
              f'fullsize win-b peeks on right half (at={cm["win-b"]["at"]}, size={cm["win-b"]["size"]})')

        before_hover = snapshot_geom(['win-a', 'win-b', 'win-c'])
        # Hover onto win-b's visible right-half region (FFM).
        move_cursor(900, 400, 1200, 800)
        check(active_class() == 'win-b', 'FFM hover activates peeking fullsize win-b')
        assert_geom_unchanged(before_hover, ['win-a', 'win-b', 'win-c'],
                              'FFM hover onto peeking fullsize win-b does NOT move viewport')

        # Click inside win-b's visible half.
        click_cursor(920, 420, 1200, 800)
        check(active_class() == 'win-b', 'click on peeking fullsize win-b keeps win-b active')
        assert_geom_unchanged(before_hover, ['win-a', 'win-b', 'win-c'],
                              'click on peeking fullsize win-b does NOT move viewport')

        # First move_focus("r"): MUST stay on win-b and reveal fullsize win-b [0, 1200]!
        command('move_focus("r")')
        cm = client_map()
        check(active_class() == 'win-b', 'first move_focus("r") stays on win-b instead of skipping to win-c')
        check(abs(cm['win-b']['at'][0] - 2) <= 2 and abs(cm['win-b']['size'][0] + 4 - 1200) <= 4,
              f'first move_focus("r") pins fullsize win-b into viewport (at={cm["win-b"]["at"]}, size={cm["win-b"]["size"]})')

        # Second move_focus("r"): now advances cleanly to win-c!
        command('move_focus("r")')
        check(active_class() == 'win-c', 'second move_focus("r") advances focus to win-c')

        # ------------------------------------------------------------------
        # Scenario 2: Opposite direction from right-peeking B (move_focus("l") -> A)
        # ------------------------------------------------------------------
        command('move_focus("l")')  # B
        command('move_focus("l")')  # A=[0,600], B=[600,1800]
        before_rev = snapshot_geom(['win-a', 'win-b', 'win-c'])
        move_cursor(900, 400, 1200, 800)
        check(active_class() == 'win-b', 'reverse test: hover activates right-peeking win-b')
        assert_geom_unchanged(before_rev, ['win-a', 'win-b', 'win-c'],
                              'reverse test: hover preserves viewport')
        command('move_focus("l")')
        check(active_class() == 'win-a', 'move_focus("l") from right-peeking win-b returns immediately to win-a')

        # ------------------------------------------------------------------
        # Scenario 3: Symmetric LEFT-peeking fullsize B ([-600, 600], C=[600, 1200])
        # ------------------------------------------------------------------
        command('move_focus("r")')  # B=[0,1200]
        command('move_focus("r")')  # C=[600,1200], B=[-600,600]
        cm = client_map()
        check(active_class() == 'win-c', 'left-overflow test starts focused on win-c')
        check(cm['win-b']['at'][0] < 0 and abs(cm['win-b']['at'][0] + cm['win-b']['size'][0] + 2 - 600) <= 4,
              f'fullsize win-b peeks on left half (at={cm["win-b"]["at"]}, size={cm["win-b"]["size"]})')

        before_left_hover = snapshot_geom(['win-a', 'win-b', 'win-c'])
        move_cursor(300, 400, 1200, 800)
        check(active_class() == 'win-b', 'hover activates left-peeking fullsize win-b')
        assert_geom_unchanged(before_left_hover, ['win-a', 'win-b', 'win-c'],
                              'hover onto left-peeking fullsize win-b does NOT move viewport')

        command('move_focus("l")')
        cm = client_map()
        check(active_class() == 'win-b', 'first move_focus("l") stays on win-b instead of skipping to win-a')
        check(abs(cm['win-b']['at'][0] - 2) <= 2 and abs(cm['win-b']['size'][0] + 4 - 1200) <= 4,
              f'first move_focus("l") pins fullsize win-b into viewport (at={cm["win-b"]["at"]}, size={cm["win-b"]["size"]})')

        command('move_focus("l")')
        check(active_class() == 'win-a', 'second move_focus("l") advances focus to win-a')

        # Reverse from left-peeking B: move_focus("r") goes straight to win-c.
        command('move_focus("r")')  # B
        command('move_focus("r")')  # C, B left-peeking
        before_left_rev = snapshot_geom(['win-a', 'win-b', 'win-c'])
        # Travel from win-c's region across into left-peeking win-b (real pointer path).
        move_cursor(850, 400, 1200, 800, delay=0.10)
        move_cursor(300, 400, 1200, 800)
        check(active_class() == 'win-b', 'left-peeking reverse test: hover activates win-b')
        assert_geom_unchanged(before_left_rev, ['win-a', 'win-b', 'win-c'],
                              'left-peeking reverse test: hover preserves viewport')
        command('move_focus("r")')
        check(active_class() == 'win-c', 'move_focus("r") from left-peeking win-b returns immediately to win-c')

        # ------------------------------------------------------------------
        # Scenario 4: Click-to-focus (follow_mouse=0) preserves viewport
        # ------------------------------------------------------------------
        lua('hl.config({input={follow_mouse=0}})', delay=0.15)
        command('move_focus("l")')  # B
        command('move_focus("l")')  # A=[0,600], B=[600,1800]
        before_click = snapshot_geom(['win-a', 'win-b', 'win-c'])
        move_cursor(900, 400, 1200, 800)
        check(active_class() == 'win-a', 'follow_mouse=0 hover does not change focus')
        click_cursor(900, 400, 1200, 800)
        check(active_class() == 'win-b', 'follow_mouse=0 click activates peeking fullsize win-b')
        assert_geom_unchanged(before_click, ['win-a', 'win-b', 'win-c'],
                              'follow_mouse=0 click on peeking fullsize win-b does NOT move viewport')
        command('move_focus("r")')
        cm = client_map()
        check(active_class() == 'win-b' and abs(cm['win-b']['at'][0] - 2) <= 2,
              'follow_mouse=0: move_focus("r") reveals clicked fullsize win-b')
        lua('hl.config({input={follow_mouse=1}})', delay=0.15)

        # ------------------------------------------------------------------
        # Scenario 5: Right-peeking fullsize edge stack MUST reveal before
        # crossing to an adjacent monitor on the right.
        # ------------------------------------------------------------------
        close_kitty('win-c')
        ctl('output', 'create', 'headless', 'MOUSE-B')
        lua('hl.monitor({output="MOUSE-B",mode="800x800@60",position="1200x0",scale=1})', delay=0.4)
        lua('hl.dispatch(hl.dsp.focus({monitor="MOUSE-B"}))', delay=0.2)
        spawn_kitty('win-m2', '#555522')
        lua('hl.dispatch(hl.dsp.focus({monitor="MOUSE-A"}))', delay=0.2)
        command('move_focus("l")')  # ensure win-a [0,600], win-b [600,1800]
        if active_class() != 'win-a':
            command('move_focus("l")')
        before_edge = snapshot_geom(['win-a', 'win-b'])
        move_cursor(900, 400, 2000, 800)
        check(active_class() == 'win-b', 'edge-monitor test: hover activates right-peeking edge fullsize win-b')
        assert_geom_unchanged(before_edge, ['win-a', 'win-b'],
                              'edge-monitor test: hover preserves viewport')
        command('move_focus("r")')
        cm = client_map()
        check(active_class() == 'win-b' and abs(cm['win-b']['at'][0] - 2) <= 2,
              'first move_focus("r") reveals edge fullsize win-b instead of crossing monitor')
        command('move_focus("r")')
        check(active_class() == 'win-m2', 'second move_focus("r") crosses to adjacent monitor win-m2')

        close_all_kitties()
        ctl('output', 'remove', 'MOUSE-B')
        time.sleep(0.3)

        # ------------------------------------------------------------------
        # Scenario 6: Peeking fullsize 3-window card deck hover fans card
        # WITHOUT shifting the lane viewport!
        # ------------------------------------------------------------------
        lua('hl.dispatch(hl.dsp.focus({monitor="MOUSE-A"}))', delay=0.2)
        move_cursor(50, 50, 1200, 800, delay=0.15)
        spawn_kitty('deck-left', '#224466')
        spawn_kitty('deck-0', '#662222')
        spawn_kitty('deck-1', '#226622')
        command('move_window("l")')  # join deck-0
        spawn_kitty('deck-2', '#222266')
        command('move_window("l")')  # join deck-0/deck-1 -> 3-card deck, deck-2 active at bottom
        command('toggle_fullscreen()')  # fullsize 3-card deck [0, 1200]
        command('move_focus("l")')  # deck-left=[0,600], fullsize deck=[600,1800]

        cm = client_map()
        check(active_class() == 'deck-left', 'deck test starts focused on deck-left')
        check(abs(cm['deck-left']['at'][0] - 2) <= 2 and abs(cm['deck-left']['size'][0] + 4 - 600) <= 4,
              'deck-left occupies left half before deck hover')
        check(cm['deck-2']['at'][0] >= 595 and cm['deck-2']['size'][0] + 4 >= 1190,
              f'fullsize 3-card deck peeks on right (deck-2 at={cm["deck-2"]["at"]}, size={cm["deck-2"]["size"]})')

        deck_left_before = (tuple(cm['deck-left']['at']), tuple(cm['deck-left']['size']))
        deck_x_before = cm['deck-2']['at'][0]
        # Hover top exposed strip of deck-0 inside the visible half [600, 1200].
        # Fullsize 3-card deck: deck-0 is top background strip (5% of 800 = 40px, y in [0..40]).
        move_cursor(900, 18, 1200, 800, delay=0.30)
        cm = client_map()
        check(active_class() == 'deck-0', 'hovering top strip of peeking fullsize deck activates deck-0')
        check((tuple(cm['deck-left']['at']), tuple(cm['deck-left']['size'])) == deck_left_before,
              'hovering card in peeking deck does NOT shift deck-left')
        check(abs(cm['deck-0']['at'][0] - deck_x_before) <= 2 and abs(cm['deck-0']['size'][0] + 4 - 1200) <= 4,
              f'deck-0 stays at peeking x without shifting lane viewport (at={cm["deck-0"]["at"]}, size={cm["deck-0"]["size"]})')
        check(abs(cm['deck-0']['size'][1] + 4 - 800 * 0.9) <= 6,
              f'hovered deck-0 fans to front 90% height (size={cm["deck-0"]["size"]})')

        # Now move_focus("r") reveals the fullsize deck [0, 1200] with deck-0 still active!
        command('move_focus("r")')
        cm = client_map()
        check(active_class() == 'deck-0' and abs(cm['deck-0']['at'][0] - 2) <= 2,
              f'move_focus("r") reveals peeking fullsize deck with deck-0 active (at={cm["deck-0"]["at"]})')

        close_all_kitties()

        # ------------------------------------------------------------------
        # Scenario 7: Portrait Mode::Column (Down / Up overflow reveal)
        # ------------------------------------------------------------------
        ctl('output', 'create', 'headless', 'PORTRAIT-A')
        lua('hl.monitor({output="PORTRAIT-A",mode="800x1200@60",position="0x0",scale=1})', delay=0.4)
        ctl('output', 'remove', 'MOUSE-A')
        time.sleep(0.3)
        lua('hl.dispatch(hl.dsp.focus({monitor="PORTRAIT-A"}))', delay=0.2)
        move_cursor(50, 50, 800, 1200, delay=0.15)

        spawn_kitty('col-a', '#334466')
        spawn_kitty('col-b', '#663344')
        command('toggle_fullscreen()')
        spawn_kitty('col-c', '#336644')

        # Move up twice to col-a: col-a=[0,600], col-b=[600,1800] (bottom-peeking fullsize).
        command('move_focus("u")')
        command('move_focus("u")')
        cm = client_map()
        check(active_class() == 'col-a', 'portrait test starts focused on col-a')
        check(abs(cm['col-a']['at'][1] - 2) <= 2 and abs(cm['col-a']['size'][1] + 4 - 600) <= 4,
              f'col-a occupies top half (at={cm["col-a"]["at"]}, size={cm["col-a"]["size"]})')
        check(abs(cm['col-b']['at'][1] - 602) <= 2 and abs(cm['col-b']['size'][1] + 4 - 1200) <= 4,
              f'fullsize col-b peeks on bottom half (at={cm["col-b"]["at"]}, size={cm["col-b"]["size"]})')

        before_col_hover = snapshot_geom(['col-a', 'col-b', 'col-c'])
        move_cursor(400, 900, 800, 1200)
        check(active_class() == 'col-b', 'portrait FFM hover activates bottom-peeking fullsize col-b')
        assert_geom_unchanged(before_col_hover, ['col-a', 'col-b', 'col-c'],
                              'portrait hover onto bottom-peeking fullsize col-b does NOT move viewport')

        command('move_focus("d")')
        cm = client_map()
        check(active_class() == 'col-b' and abs(cm['col-b']['at'][1] - 2) <= 2 and abs(cm['col-b']['size'][1] + 4 - 1200) <= 4,
              f'portrait first move_focus("d") stays on col-b and reveals full height (at={cm["col-b"]["at"]}, size={cm["col-b"]["size"]})')

        command('move_focus("d")')
        check(active_class() == 'col-c', 'portrait second move_focus("d") advances to col-c')

        # Now col-b is top-peeking [-600, 600] above col-c [600, 1200].
        before_col_top_hover = snapshot_geom(['col-a', 'col-b', 'col-c'])
        move_cursor(400, 300, 800, 1200)
        check(active_class() == 'col-b', 'portrait FFM hover activates top-peeking fullsize col-b')
        assert_geom_unchanged(before_col_top_hover, ['col-a', 'col-b', 'col-c'],
                              'portrait hover onto top-peeking fullsize col-b does NOT move viewport')

        command('move_focus("u")')
        cm = client_map()
        check(active_class() == 'col-b' and abs(cm['col-b']['at'][1] - 2) <= 2 and abs(cm['col-b']['size'][1] + 4 - 1200) <= 4,
              f'portrait first move_focus("u") reveals top-peeking col-b (at={cm["col-b"]["at"]}, size={cm["col-b"]["size"]})')

        command('move_focus("u")')
        check(active_class() == 'col-a', 'portrait second move_focus("u") advances to col-a')

        close_all_kitties()
        lua('hl.config({general={layout="dwindle"}})', delay=0.2)
        ctl('plugin', 'unload', str(plugin))
        check(process.poll() is None, 'plugin unload succeeds and compositor stays healthy')
        (run / 'result.json').write_text(json.dumps({'failures': failures}, indent=2))
    finally:
        close_all_kitties()
        if instance and process.poll() is None:
            try:
                lua('hl.dispatch(hl.dsp.exit())', delay=0.1)
            except Exception:
                pass
        try:
            process.wait(timeout=10)
        except subprocess.TimeoutExpired:
            process.terminate()
            process.wait(timeout=10)

if failures:
    print(f'FAILED ({len(failures)}): {failures}', flush=True)
    raise SystemExit(1)
print('ALL CHECKS PASSED', flush=True)
