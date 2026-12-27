#!/usr/bin/env python3
"""Verify karta-map lifetime, dynamic overview attention, backdrop dimming,
and dual-monitor sync in isolated two-output Hyprland.

Requires Hyprland, hyprctl, grim, kitty, Pillow, cc and wayland-client headers.
Saves screenshots and never reloads or dispatches into the user's current desktop.
"""
import argparse
import json
import os
from pathlib import Path
import subprocess
import tempfile
import time
from PIL import Image, ImageChops

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--plugin', type=Path, default=Path(__file__).resolve().parents[1] / 'Release/karta.so')
args = parser.parse_args()
plugin = args.plugin.resolve()
assert plugin.is_file(), plugin
run = Path(tempfile.mkdtemp(prefix='karta-map-'))
print(f'Artifacts: {run}', flush=True)
pointer = run / 'virtual-pointer-click'
subprocess.run(['cc', '-Wall', '-Wextra', str(Path(__file__).parent / 'lib/virtual-pointer-click.c'),
                '-o', str(pointer), *subprocess.check_output(['pkg-config', '--cflags', '--libs', 'wayland-client'], text=True).split()], check=True)
config = run / 'hyprland.lua'
config.write_text('hl.plugin.load(' + json.dumps(str(plugin)) + ')\n'
                  'hl.config({general={layout="karta"},input={follow_mouse=0},'
                  'animations={enabled=false},misc={disable_hyprland_logo=true,disable_splash_rendering=true}})\n')
env = dict(os.environ)
env.pop('HYPRLAND_INSTANCE_SIGNATURE', None)
instance = socket = None
clients = []


def ctl(*args):
    assert instance and instance != os.environ.get('HYPRLAND_INSTANCE_SIGNATURE')
    return subprocess.check_output(['hyprctl', '-i', instance, *args], text=True)


def lua(code, delay=.15):
    result = ctl('eval', code)
    assert not result.lower().startswith('error'), result
    time.sleep(delay)


def command(name, argument=None, delay=.15):
    lua('hl.plugin.karta.' + name + '(' + (json.dumps(argument) if argument is not None else '') + ')', delay=delay)


def screenshot(name, output='MAP-A'):
    path = run / (name + '.png')
    subprocess.run(['grim', '-o', output, str(path)], env=dict(env, WAYLAND_DISPLAY=socket), check=True)
    return Image.open(path).convert('RGB')


def gold_metrics(image, crop_box=None):
    """Return (pixel_count, (min_x, min_y, max_x, max_y) | None) in full-image coordinates."""
    w, h = image.size
    if crop_box is not None:
        x0 = max(0, min(w, crop_box[0]))
        y0 = max(0, min(h, crop_box[1]))
        x1 = max(x0, min(w, crop_box[2]))
        y1 = max(y0, min(h, crop_box[3]))
    else:
        x0, y0, x1, y1 = 0, 0, w, h
    pixels = image.load()
    count = 0
    min_x, min_y = w, h
    max_x, max_y = -1, -1
    for y in range(y0, y1):
        for x in range(x0, x1):
            r, g, b = pixels[x, y]
            if r > 155 and g > 115 and b < 105 and r > b * 1.7:
                count += 1
                if x < min_x:
                    min_x = x
                if y < min_y:
                    min_y = y
                if x > max_x:
                    max_x = x
                if y > max_y:
                    max_y = y
    bbox = (min_x, min_y, max_x, max_y) if count > 0 else None
    return count, bbox


def gold_count(image, crop_box=None):
    return gold_metrics(image, crop_box)[0]


def mean_luma(image, crop_box):
    region = image.crop(crop_box)
    data = list(region.get_flattened_data())
    return sum((r + g + b) / 3.0 for r, g, b in data) / max(1, len(data))


def check(condition, description):
    assert condition, description
    print('PASS ' + description, flush=True)


def repository():
    path = Path(os.environ.get('XDG_RUNTIME_DIR', '/tmp')) / f'karta-{instance}.state'
    return path.read_text()


def move_cursor(global_x, global_y, delay=.28):
    subprocess.run([str(pointer), socket, str(int(round(global_x))), str(int(round(global_y))), '1600', '800', 'move'], check=True)
    time.sleep(delay)


def click_global(global_x, global_y, delay=.28):
    subprocess.run([str(pointer), socket, str(int(round(global_x))), str(int(round(global_y))), '1600', '800'], check=True)
    time.sleep(delay)


def spawn_kitty(title, bg_hex):
    client_env = dict(env, WAYLAND_DISPLAY=socket, HYPRLAND_INSTANCE_SIGNATURE=instance)
    proc = subprocess.Popen(
        ['kitty', '--class', 'karta-map-test', '--title', title,
         '-o', f'background={bg_hex}', '-o', 'foreground=#101620',
         '-o', 'confirm_os_window_close=0', 'sh', '-c', 'sleep 180'],
        env=client_env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    clients.append(proc)
    for _ in range(80):
        wins = json.loads(ctl('clients', '-j'))
        if any(w.get('title') == title for w in wins):
            time.sleep(.2)
            return proc
        time.sleep(.1)
    raise RuntimeError(f'Timed out waiting for kitty window {title}')


with (run / 'hyprland.log').open('w') as log:
    process = subprocess.Popen(['Hyprland', '-c', str(config)], env=env, stdout=log, stderr=log)
    try:
        for _ in range(100):
            instances = json.loads(subprocess.check_output(['hyprctl', 'instances', '-j'], text=True))
            found = next((i for i in instances if i['pid'] == process.pid), None)
            if found:
                instance, socket = found['instance'], found['wl_socket']
                break
            assert process.poll() is None, 'Nested compositor exited; inspect hyprland.log'
            time.sleep(.1)
        assert instance
        print(f'Nested instance: {instance}', flush=True)
        time.sleep(.5)
        for name, mode, position, scale in [('MAP-A', '1000x700@60', '0x0', 1),
                                             ('MAP-B', '900x1200@60', '1000x0', 1.5)]:
            ctl('output', 'create', 'headless', name)
            lua(f'hl.monitor({{output="{name}",mode="{mode}",position="{position}",scale={scale}}})')
        for monitor in json.loads(ctl('monitors', '-j')):
            if monitor['name'] not in ['MAP-A', 'MAP-B']:
                ctl('output', 'remove', monitor['name'])
        lua('hl.dispatch(hl.dsp.focus({monitor="MAP-A"}))')
        move_cursor(20, 20, delay=.1)
        check(not ctl('configerrors').strip(), 'configuration loads')

        # Populate Karta 1 with a bright client on MAP-A so Karta 1 is persistent
        # and gives real live window thumbnails + measurable scrim dimming.
        spawn_kitty('karta-bright-a', '#c8dcf0')
        # Exclude outer window selection outline border on MAP-A when measuring minimap cards.
        MAP_A_INNER = (60, 70, 940, 668)
        MAP_B_INNER = (30, 80, 870, 1160)
        WIN_SAMPLE_A = (120, 80, 320, 150)

        # 1. Desktop direct-switch HUD stays centered on action monitor only.
        command('switch_workspace', 'r')
        hud_count, hud_bbox = gold_metrics(screenshot('desktop-map', 'MAP-A'), MAP_A_INNER)
        check(hud_count > 120 and hud_bbox is not None, 'switch shows desktop map')
        check(abs(((hud_bbox[1] + hud_bbox[3]) * 0.5) - 350.0) < 120.0, 'desktop HUD centers vertically on action monitor')
        check(gold_count(screenshot('desktop-other', 'MAP-B'), MAP_B_INNER) == 0, 'desktop HUD appears only on action monitor')
        time.sleep(1.7)
        check(gold_count(screenshot('desktop-expired', 'MAP-A'), MAP_A_INNER) == 0, 'desktop HUD disappears without input or stale pixels')

        command('switch_workspace', 'l')
        time.sleep(1.7)
        initial = repository()

        # 2. Overview opens in docked (window-focus) state on BOTH monitors simultaneously.
        command('toggle_overview')
        time.sleep(1.7)
        docked_a_img = screenshot('overview-docked-a', 'MAP-A')
        docked_b_img = screenshot('overview-docked-b', 'MAP-B')
        docked_a_count, docked_a_bbox = gold_metrics(docked_a_img, MAP_A_INNER)
        docked_b_count, docked_b_bbox = gold_metrics(docked_b_img, MAP_B_INNER)
        docked_luma = mean_luma(docked_a_img, WIN_SAMPLE_A)
        check(docked_a_count > 120 and docked_a_bbox is not None, 'overview map survives HUD deadline on primary monitor')
        check(docked_b_count > 120 and docked_b_bbox is not None, 'overview map renders simultaneously on secondary monitor')
        check(docked_luma > 150.0, f'docked overview keeps window preview bright (luma={docked_luma:.1f})')
        docked_a_w = docked_a_bbox[2] - docked_a_bbox[0]
        docked_b_w = docked_b_bbox[2] - docked_b_bbox[0]
        check(docked_a_bbox[1] > 350, 'docked overview map anchors in bottom half on primary monitor')
        check(docked_b_bbox[1] > 550, 'docked overview map anchors in bottom half on secondary portrait monitor')

        # 3. Karta navigation elevates & expands minimap simultaneously on BOTH monitors
        #    and dims the background window layer on MAP-A!
        command('focus_monitor', 'r', delay=.28)
        # Switch back to Karta 1 preview (where bright window lives) while STILL in map-focus!
        command('focus_monitor', 'l', delay=.28)
        focused_a_img = screenshot('overview-focused-a', 'MAP-A')
        focused_b_img = screenshot('overview-focused-b', 'MAP-B')
        _, focused_a_bbox = gold_metrics(focused_a_img, MAP_A_INNER)
        _, focused_b_bbox = gold_metrics(focused_b_img, MAP_B_INNER)
        focused_luma = mean_luma(focused_a_img, WIN_SAMPLE_A)
        check(focused_a_bbox is not None and focused_b_bbox is not None, 'focused overview map visible on both monitors')
        focused_a_w = focused_a_bbox[2] - focused_a_bbox[0]
        focused_b_w = focused_b_bbox[2] - focused_b_bbox[0]
        check(focused_a_w > docked_a_w * 1.25 and focused_a_bbox[1] < docked_a_bbox[1] - 20,
              f'map focus expands and lifts primary minimap ({docked_a_w}->{focused_a_w}, y {docked_a_bbox[1]}->{focused_a_bbox[1]})')
        check(focused_b_w > docked_b_w * 1.25 and focused_b_bbox[1] < docked_b_bbox[1] - 20,
              f'map focus expands and lifts secondary minimap ({docked_b_w}->{focused_b_w}, y {docked_b_bbox[1]}->{focused_b_bbox[1]})')
        check(focused_luma < docked_luma * 0.72,
              f'map focus dims underlying window layer (luma {docked_luma:.1f}->{focused_luma:.1f})')
        check(repository() == initial, 'preview does not switch or persist a karta')

        # 4. Auto-retreat settles back to docked state and full window brightness after ~1.3s.
        time.sleep(1.3)
        retreated_a_img = screenshot('overview-retreated-a', 'MAP-A')
        retreated_b_img = screenshot('overview-retreated-b', 'MAP-B')
        _, retreated_a_bbox = gold_metrics(retreated_a_img, MAP_A_INNER)
        _, retreated_b_bbox = gold_metrics(retreated_b_img, MAP_B_INNER)
        retreated_luma = mean_luma(retreated_a_img, WIN_SAMPLE_A)
        check(retreated_a_bbox is not None and abs((retreated_a_bbox[2] - retreated_a_bbox[0]) - docked_a_w) <= 8,
              'primary minimap auto-retreats back to docked size after idle')
        check(retreated_b_bbox is not None and abs((retreated_b_bbox[2] - retreated_b_bbox[0]) - docked_b_w) <= 10,
              'secondary minimap auto-retreats back to docked size after idle')
        check(retreated_luma > docked_luma * 0.92,
              f'auto-retreat restores full window brightness (luma={retreated_luma:.1f})')

        # 5. Window-layer navigation (move_focus) immediately docks minimap back without waiting.
        command('focus_monitor', 'r', delay=.28)
        command('focus_monitor', 'l', delay=.28)
        _, elevated_before_win = gold_metrics(screenshot('overview-before-win-a', 'MAP-A'), MAP_A_INNER)
        check(elevated_before_win is not None and (elevated_before_win[2] - elevated_before_win[0]) > docked_a_w * 1.25,
              'karta navigation re-elevates minimap')
        command('move_focus', 'r', delay=.28)
        after_win_img = screenshot('overview-after-win-a', 'MAP-A')
        _, after_win_bbox = gold_metrics(after_win_img, MAP_A_INNER)
        after_win_luma = mean_luma(after_win_img, WIN_SAMPLE_A)
        check(after_win_bbox is not None and abs((after_win_bbox[2] - after_win_bbox[0]) - docked_a_w) <= 8,
              'move_focus immediately retreats minimap back to docked state')
        check(after_win_luma > docked_luma * 0.92,
              f'move_focus immediately restores full window brightness (luma={after_win_luma:.1f})')

        # 6. Pointer hover on SECONDARY monitor elevates BOTH monitors, dims backdrop, and holds past idle.
        hover_b_global_x = 1000.0 + ((docked_b_bbox[0] + docked_b_bbox[2]) * 0.5) / 1.5
        hover_b_global_y = ((docked_b_bbox[1] + docked_b_bbox[3]) * 0.5) / 1.5
        move_cursor(hover_b_global_x, hover_b_global_y, delay=.30)
        hover_a_img = screenshot('overview-hover-a', 'MAP-A')
        hover_b_img = screenshot('overview-hover-b', 'MAP-B')
        _, hover_a_bbox = gold_metrics(hover_a_img, MAP_A_INNER)
        _, hover_b_bbox = gold_metrics(hover_b_img, MAP_B_INNER)
        check(hover_a_bbox is not None and (hover_a_bbox[2] - hover_a_bbox[0]) > docked_a_w * 1.25,
              'hovering secondary minimap elevates primary minimap')
        check(hover_b_bbox is not None and (hover_b_bbox[2] - hover_b_bbox[0]) > docked_b_w * 1.25,
              'hovering secondary minimap elevates secondary minimap')
        check(mean_luma(hover_a_img, WIN_SAMPLE_A) < docked_luma * 0.72,
              'hovering secondary minimap dims primary window layer')
        time.sleep(1.2)
        _, hover_held_b_bbox = gold_metrics(screenshot('overview-hover-held-b', 'MAP-B'), MAP_B_INNER)
        check(hover_held_b_bbox is not None and (hover_held_b_bbox[2] - hover_held_b_bbox[0]) > docked_b_w * 1.25,
              'pointer hover keeps minimap elevated past keyboard auto-retreat deadline')
        move_cursor(20, 20, delay=.30)
        _, hover_left_a_bbox = gold_metrics(screenshot('overview-hover-left-a', 'MAP-A'), MAP_A_INNER)
        check(hover_left_a_bbox is not None and abs((hover_left_a_bbox[2] - hover_left_a_bbox[0]) - docked_a_w) <= 8,
              'leaving minimap smoothly docks it back')

        # 7. Clicking '+' slot on primary monitor matches keyboard karta preview, and
        #    clicking the current cell on SECONDARY monitor returns preview to current karta.
        command('cancel_overview')
        move_cursor(20, 20, delay=.1)
        command('toggle_overview')
        _, fresh_a_bbox = gold_metrics(screenshot('overview-fresh-a', 'MAP-A'), MAP_A_INNER)
        card_a_h = fresh_a_bbox[3] - fresh_a_bbox[1]
        up_slot_x = (fresh_a_bbox[0] + fresh_a_bbox[2]) * 0.5
        up_slot_y = fresh_a_bbox[1] - card_a_h * 0.55
        click_global(up_slot_x, up_slot_y, delay=.30)
        move_cursor(20, 20, delay=.05)
        clicked = screenshot('overview-click-new', 'MAP-A')
        command('cancel_overview')
        command('toggle_overview')
        command('focus_monitor', 'u', delay=.30)
        keyboard = screenshot('overview-preview-up', 'MAP-A')
        diff_area = (100, 120, 900, 668)
        difference = ImageChops.difference(clicked.crop(diff_area), keyboard.crop(diff_area))
        check(sum(max(pixel) > 18 for pixel in difference.get_flattened_data()) < 60,
              'clicking new slot matches keyboard karta preview')

        # Click the lower cell (original current karta) on SECONDARY monitor MAP-B!
        _, up_b_bbox = gold_metrics(screenshot('overview-up-b', 'MAP-B'), MAP_B_INNER)
        card_b_h = up_b_bbox[3] - up_b_bbox[1]
        lower_b_global_x = 1000.0 + ((up_b_bbox[0] + up_b_bbox[2]) * 0.5) / 1.5
        lower_b_global_y = (up_b_bbox[3] + card_b_h * 0.55) / 1.5
        click_global(lower_b_global_x, lower_b_global_y, delay=.28)
        command('toggle_overview', 'accept')
        check(repository() == initial, 'clicking current karta on secondary monitor returns preview without creating a page')

        # 8. Cancel / accept / config disable / plugin unload clear BOTH monitors cleanly.
        command('toggle_overview')
        command('focus_monitor', 'u', delay=.25)
        command('cancel_overview')
        check(gold_count(screenshot('overview-cancelled-a', 'MAP-A'), MAP_A_INNER) == 0 and
              gold_count(screenshot('overview-cancelled-b', 'MAP-B'), MAP_B_INNER) == 0,
              'cancel removes minimap from both monitors without showing a switch HUD')
        check(repository() == initial, 'cancel retains original karta')

        command('toggle_overview')
        command('focus_monitor', 'd', delay=.25)
        command('toggle_overview', 'accept')
        check(gold_count(screenshot('overview-accepted-a', 'MAP-A'), MAP_A_INNER) == 0 and
              gold_count(screenshot('overview-accepted-b', 'MAP-B'), MAP_B_INNER) == 0,
              'accept dismisses overview map on both monitors without starting a HUD')

        command('switch_workspace', '1')
        check(gold_count(screenshot('direct-switch-after-overview', 'MAP-A'), MAP_A_INNER) > 120,
              'direct switch still shows desktop HUD')
        command('toggle_overview')
        command('cancel_overview')
        check(gold_count(screenshot('cancel-during-hud', 'MAP-A'), MAP_A_INNER) == 0,
              'cancel clears a pre-existing desktop HUD timer')
        command('switch_workspace', 'r')
        command('toggle_overview')
        command('toggle_overview', 'accept')
        check(gold_count(screenshot('accept-during-hud', 'MAP-A'), MAP_A_INNER) == 0,
              'accept clears a pre-existing desktop HUD timer')

        command('switch_workspace', '1')
        time.sleep(1.7)
        lua('hl.dispatch(hl.dsp.focus({monitor="MAP-B"}))')
        command('toggle_overview')
        check(gold_count(screenshot('overview-scaled-portrait', 'MAP-B'), MAP_B_INNER) > 120,
              'map renders on scaled portrait output')
        lua('hl.config({plugin={karta={karta_map=0}}})')
        check(gold_count(screenshot('overview-disabled-a', 'MAP-A'), MAP_A_INNER) == 0 and
              gold_count(screenshot('overview-disabled-b', 'MAP-B'), MAP_B_INNER) == 0,
              'configuration disables map on both monitors during overview')
        lua('hl.config({plugin={karta={karta_map=1}}})')
        check(gold_count(screenshot('overview-enabled-a', 'MAP-A'), MAP_A_INNER) > 120 and
              gold_count(screenshot('overview-enabled-b', 'MAP-B'), MAP_B_INNER) > 120,
              'configuration restores overview map on both monitors')
        command('cancel_overview')
        lua('hl.config({general={layout="dwindle"}})')
        ctl('plugin', 'unload', str(plugin))
        check(gold_count(screenshot('unloaded-a', 'MAP-A')) == 0 and
              gold_count(screenshot('unloaded-b', 'MAP-B')) == 0,
              'unload clears overlay on both monitors')
        check(process.poll() is None, 'isolated compositor remains healthy')
    finally:
        for proc in clients:
            try:
                proc.terminate()
            except OSError:
                pass
        if instance and process.poll() is None:
            try:
                ctl('eval', 'hl.dispatch(hl.dsp.exit())')
            except subprocess.CalledProcessError:
                pass
        try:
            process.wait(timeout=8)
        except subprocess.TimeoutExpired:
            process.terminate()
            process.wait(timeout=5)
