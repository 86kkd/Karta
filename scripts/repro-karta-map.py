#!/usr/bin/env python3
"""Verify karta-map lifetime, multi-monitor desktop HUD, per-monitor workspace
isolation (landscape vs portrait), top-right docked anchor, center elevation,
hide-on-move-focus, backdrop dimming, and dual-monitor sync in isolated
two-output Hyprland.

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


def pink_count(image, crop_box=None):
    """Count vivid pink/magenta pixels from MAP-A's landscape test client (#f080d8)."""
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
    for y in range(y0, y1):
        for x in range(x0, x1):
            r, g, b = pixels[x, y]
            if r > 170 and b > 145 and g < 155 and (r - g) > 45 and (b - g) > 25:
                count += 1
    return count


def green_metrics(image, crop_box=None):
    """Return (pixel_count, (min_x, min_y, max_x, max_y) | None) for MAP-B's portrait client (#20e050)."""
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
            if g > 150 and r < 105 and b < 130 and (g - r) > 60 and (g - b) > 45:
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


def green_count(image, crop_box=None):
    """Count vivid emerald-green pixels from MAP-B's portrait test client (#20e050)."""
    return green_metrics(image, crop_box)[0]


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

        # Populate Karta 1 with a bright pink client on landscape MAP-A so Karta 1
        # is persistent and gives real live window thumbnails + measurable scrim dimming
        # + unambiguous color isolation from portrait MAP-B.
        spawn_kitty('karta-bright-a', '#f080d8')
        # Exclude outer window selection outline border on MAP-A when measuring minimap cards.
        MAP_A_INNER = (50, 35, 975, 665)
        MAP_B_INNER = (30, 35, 875, 1165)
        # Bottom-left sample inside the bright window stays outside both top-right and centered panels.
        WIN_SAMPLE_A = (60, 560, 140, 640)

        # 1. Desktop direct-switch HUD renders centered on ALL enabled monitors simultaneously,
        #    with each monitor showing ONLY windows from its own bound Hyprland workspace.
        command('switch_workspace', 'r')
        desktop_a_img = screenshot('desktop-map-a', 'MAP-A')
        desktop_b_img = screenshot('desktop-map-b', 'MAP-B')
        hud_count, hud_bbox = gold_metrics(desktop_a_img, MAP_A_INNER)
        hud_b_count, hud_b_bbox = gold_metrics(desktop_b_img, MAP_B_INNER)
        check(hud_count > 120 and hud_bbox is not None, 'switch shows desktop map on primary monitor')
        check((hud_bbox[2] - hud_bbox[0]) > (hud_bbox[3] - hud_bbox[1]),
              f'desktop HUD cards on landscape MAP-A stay landscape-proportioned (bbox={hud_bbox})')
        check(abs(((hud_bbox[1] + hud_bbox[3]) * 0.5) - 350.0) < 120.0, 'desktop HUD centers vertically on primary monitor')
        check(hud_b_count > 120 and hud_b_bbox is not None, 'switch shows desktop map simultaneously on secondary monitor')
        hud_b_w = hud_b_bbox[2] - hud_b_bbox[0]
        hud_b_h = hud_b_bbox[3] - hud_b_bbox[1]
        hud_b_ratio = hud_b_w / max(1, hud_b_h)
        check(hud_b_h > hud_b_w and 0.58 <= hud_b_ratio <= 0.67,
              f'desktop HUD cards on portrait MAP-B use golden-ratio portrait proportions (bbox={hud_b_bbox}, ratio={hud_b_ratio:.3f})')
        check(abs(((hud_b_bbox[1] + hud_b_bbox[3]) * 0.5) - 600.0) < 160.0, 'desktop HUD centers vertically on secondary monitor')
        check(pink_count(desktop_a_img, MAP_A_INNER) > 80, 'desktop HUD on MAP-A renders MAP-A window thumbnail')
        check(pink_count(desktop_b_img, MAP_B_INNER) == 0, 'desktop HUD on empty MAP-B does not leak MAP-A window thumbnail')
        time.sleep(1.7)
        check(gold_count(screenshot('desktop-expired-a', 'MAP-A'), MAP_A_INNER) == 0 and
              gold_count(screenshot('desktop-expired-b', 'MAP-B'), MAP_B_INNER) == 0,
              'desktop HUD disappears on all monitors without input or stale pixels')

        # 1b. Triggering move_focus mid-HUD fades the desktop HUD out within 160ms on ALL monitors.
        command('switch_workspace', 'l', delay=.10)
        check(gold_count(screenshot('desktop-before-movefocus-a', 'MAP-A'), MAP_A_INNER) > 120 and
              gold_count(screenshot('desktop-before-movefocus-b', 'MAP-B'), MAP_B_INNER) > 120,
              'desktop HUD appears on both monitors on switch back before move_focus')
        command('move_focus', 'r', delay=.24)
        check(gold_count(screenshot('desktop-after-movefocus-a', 'MAP-A'), MAP_A_INNER) == 0 and
              gold_count(screenshot('desktop-after-movefocus-b', 'MAP-B'), MAP_B_INNER) == 0,
              'desktop move_focus smoothly fades out lingering desktop HUD on all monitors within 160ms')
        lua('hl.dispatch(hl.dsp.focus({monitor="MAP-A"}))')
        initial = repository()

        # 2. Overview opens in top-right docked state on BOTH monitors simultaneously.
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
        docked_a_h = docked_a_bbox[3] - docked_a_bbox[1]
        docked_b_w = docked_b_bbox[2] - docked_b_bbox[0]
        docked_b_h = docked_b_bbox[3] - docked_b_bbox[1]
        docked_b_ratio = docked_b_w / max(1, docked_b_h)
        check(docked_a_w > docked_a_h, f'docked overview cards on landscape MAP-A stay landscape-proportioned ({docked_a_w}x{docked_a_h})')
        check(docked_b_h > docked_b_w and 0.58 <= docked_b_ratio <= 0.67,
              f'docked overview cards on portrait MAP-B use golden-ratio portrait proportions ({docked_b_w}x{docked_b_h}, ratio={docked_b_ratio:.3f})')
        check(docked_a_bbox[0] > 500 and docked_a_bbox[3] < 350,
              f'docked overview map anchors in top-right on primary monitor (bbox={docked_a_bbox})')
        check(docked_b_bbox[0] > 300 and docked_b_bbox[3] < 500,
              f'docked overview map anchors in top-right on secondary portrait monitor (bbox={docked_b_bbox})')

        # 3. Karta navigation elevates & expands minimap directly to SCREEN CENTER on BOTH monitors
        #    and dims the background window layer on MAP-A.
        command('focus_monitor', 'r', delay=.28)
        command('focus_monitor', 'l', delay=.28)
        focused_a_img = screenshot('overview-focused-a', 'MAP-A')
        focused_b_img = screenshot('overview-focused-b', 'MAP-B')
        _, focused_a_bbox = gold_metrics(focused_a_img, MAP_A_INNER)
        _, focused_b_bbox = gold_metrics(focused_b_img, MAP_B_INNER)
        focused_luma = mean_luma(focused_a_img, WIN_SAMPLE_A)
        check(focused_a_bbox is not None and focused_b_bbox is not None, 'focused overview map visible on both monitors')
        focused_a_w = focused_a_bbox[2] - focused_a_bbox[0]
        focused_a_h = focused_a_bbox[3] - focused_a_bbox[1]
        focused_b_w = focused_b_bbox[2] - focused_b_bbox[0]
        focused_b_h = focused_b_bbox[3] - focused_b_bbox[1]
        focused_b_ratio = focused_b_w / max(1, focused_b_h)
        check(focused_a_w > focused_a_h, f'focused overview cards on landscape MAP-A stay landscape-proportioned ({focused_a_w}x{focused_a_h})')
        check(focused_b_h > focused_b_w and 0.58 <= focused_b_ratio <= 0.67,
              f'focused overview cards on portrait MAP-B use golden-ratio portrait proportions ({focused_b_w}x{focused_b_h}, ratio={focused_b_ratio:.3f})')
        focused_a_cx = (focused_a_bbox[0] + focused_a_bbox[2]) * 0.5
        focused_a_cy = (focused_a_bbox[1] + focused_a_bbox[3]) * 0.5
        focused_b_cx = (focused_b_bbox[0] + focused_b_bbox[2]) * 0.5
        focused_b_cy = (focused_b_bbox[1] + focused_b_bbox[3]) * 0.5
        check(focused_a_w > docked_a_w * 1.25 and abs(focused_a_cx - 500.0) < 40.0 and abs(focused_a_cy - 350.0) < 40.0,
              f'map focus expands and centers primary minimap (w {docked_a_w}->{focused_a_w}, center=({focused_a_cx:.0f},{focused_a_cy:.0f}))')
        check(focused_b_w > docked_b_w * 1.25 and abs(focused_b_cx - 450.0) < 50.0 and abs(focused_b_cy - 600.0) < 60.0,
              f'map focus expands and centers secondary minimap (w {docked_b_w}->{focused_b_w}, center=({focused_b_cx:.0f},{focused_b_cy:.0f}))')
        check(focused_luma < docked_luma * 0.72,
              f'map focus dims underlying window layer (luma {docked_luma:.1f}->{focused_luma:.1f})')
        check(repository() == initial, 'preview does not switch or persist a karta')

        # 4. Auto-retreat glides back to top-right docked state and restores window brightness.
        time.sleep(1.3)
        retreated_a_img = screenshot('overview-retreated-a', 'MAP-A')
        retreated_b_img = screenshot('overview-retreated-b', 'MAP-B')
        _, retreated_a_bbox = gold_metrics(retreated_a_img, MAP_A_INNER)
        _, retreated_b_bbox = gold_metrics(retreated_b_img, MAP_B_INNER)
        retreated_luma = mean_luma(retreated_a_img, WIN_SAMPLE_A)
        check(retreated_a_bbox is not None and abs((retreated_a_bbox[2] - retreated_a_bbox[0]) - docked_a_w) <= 8 and retreated_a_bbox[0] > 500,
              'primary minimap auto-retreats back to top-right docked state after idle')
        check(retreated_b_bbox is not None and abs((retreated_b_bbox[2] - retreated_b_bbox[0]) - docked_b_w) <= 10 and retreated_b_bbox[0] > 300,
              'secondary minimap auto-retreats back to top-right docked state after idle')
        check(retreated_luma > docked_luma * 0.92,
              f'auto-retreat restores full window brightness (luma={retreated_luma:.1f})')

        # 5. Window-layer focus (move_focus) HIDES the minimap completely on BOTH monitors
        #    and restores 100% window brightness; subsequent workspace focus wakes it at CENTER!
        command('focus_monitor', 'r', delay=.28)
        command('focus_monitor', 'l', delay=.28)
        _, elevated_before_win = gold_metrics(screenshot('overview-before-win-a', 'MAP-A'), MAP_A_INNER)
        check(elevated_before_win is not None and (elevated_before_win[2] - elevated_before_win[0]) > docked_a_w * 1.25,
              'karta navigation re-elevates minimap to center')
        command('move_focus', 'r', delay=.28)
        hidden_a_img = screenshot('overview-hidden-a', 'MAP-A')
        hidden_b_img = screenshot('overview-hidden-b', 'MAP-B')
        hidden_luma = mean_luma(hidden_a_img, WIN_SAMPLE_A)
        check(gold_count(hidden_a_img, MAP_A_INNER) == 0 and gold_count(hidden_b_img, MAP_B_INNER) == 0,
              'move_focus hides minimap completely on both monitors')
        check(hidden_luma > docked_luma * 0.92,
              f'move_focus restores full window brightness (luma={hidden_luma:.1f})')

        # Moving workspace focus while hidden brings minimap right back in SCREEN CENTER!
        command('switch_workspace', '1', delay=.28)
        woken_a_img = screenshot('overview-woken-a', 'MAP-A')
        woken_b_img = screenshot('overview-woken-b', 'MAP-B')
        _, woken_a_bbox = gold_metrics(woken_a_img, MAP_A_INNER)
        _, woken_b_bbox = gold_metrics(woken_b_img, MAP_B_INNER)
        check(woken_a_bbox is not None and abs(((woken_a_bbox[0] + woken_a_bbox[2]) * 0.5) - 500.0) < 40.0 and
              abs(((woken_a_bbox[1] + woken_a_bbox[3]) * 0.5) - 350.0) < 40.0,
              'workspace focus wakes hidden minimap directly in primary monitor center')
        check(woken_b_bbox is not None and abs(((woken_b_bbox[0] + woken_b_bbox[2]) * 0.5) - 450.0) < 50.0 and
              abs(((woken_b_bbox[1] + woken_b_bbox[3]) * 0.5) - 600.0) < 60.0,
              'workspace focus wakes hidden minimap directly in secondary monitor center')

        # 6. Pointer hover inside CENTERED minimap on secondary monitor holds it open past idle timeout.
        hover_b_global_x = 1000.0 + ((woken_b_bbox[0] + woken_b_bbox[2]) * 0.5) / 1.5
        hover_b_global_y = ((woken_b_bbox[1] + woken_b_bbox[3]) * 0.5) / 1.5
        move_cursor(hover_b_global_x, hover_b_global_y, delay=.20)
        time.sleep(1.25)
        hover_held_a_img = screenshot('overview-hover-held-a', 'MAP-A')
        hover_held_b_img = screenshot('overview-hover-held-b', 'MAP-B')
        _, hover_held_a_bbox = gold_metrics(hover_held_a_img, MAP_A_INNER)
        _, hover_held_b_bbox = gold_metrics(hover_held_b_img, MAP_B_INNER)
        check(hover_held_a_bbox is not None and (hover_held_a_bbox[2] - hover_held_a_bbox[0]) > docked_a_w * 1.25,
              'hovering centered secondary minimap holds primary minimap centered past idle deadline')
        check(hover_held_b_bbox is not None and (hover_held_b_bbox[2] - hover_held_b_bbox[0]) > docked_b_w * 1.25,
              'hovering centered secondary minimap holds secondary minimap centered past idle deadline')
        check(mean_luma(hover_held_a_img, WIN_SAMPLE_A) < docked_luma * 0.72,
              'holding centered minimap keeps primary window layer dimmed')
        move_cursor(20, 20, delay=.30)
        _, hover_left_a_bbox = gold_metrics(screenshot('overview-hover-left-a', 'MAP-A'), MAP_A_INNER)
        check(hover_left_a_bbox is not None and abs((hover_left_a_bbox[2] - hover_left_a_bbox[0]) - docked_a_w) <= 8 and hover_left_a_bbox[0] > 500,
              'leaving centered minimap smoothly docks it back to top-right')

        # 7. Clicking '+' slot in top-right minimap on primary monitor matches keyboard karta preview,
        #    and clicking the current cell in centered minimap on SECONDARY monitor returns preview.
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
        diff_area = (100, 100, 900, 620)
        difference = ImageChops.difference(clicked.crop(diff_area), keyboard.crop(diff_area))
        check(sum(max(pixel) > 18 for pixel in difference.get_flattened_data()) < 60,
              'clicking top-right new slot matches keyboard karta preview')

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
        check(gold_count(screenshot('direct-switch-after-overview-a', 'MAP-A'), MAP_A_INNER) > 120 and
              gold_count(screenshot('direct-switch-after-overview-b', 'MAP-B'), MAP_B_INNER) > 120,
              'direct switch still shows desktop HUD on both monitors')
        command('toggle_overview')
        command('cancel_overview')
        check(gold_count(screenshot('cancel-during-hud-a', 'MAP-A'), MAP_A_INNER) == 0 and
              gold_count(screenshot('cancel-during-hud-b', 'MAP-B'), MAP_B_INNER) == 0,
              'cancel clears a pre-existing desktop HUD timer on both monitors')
        command('switch_workspace', 'r')
        command('toggle_overview')
        command('toggle_overview', 'accept')
        check(gold_count(screenshot('accept-during-hud-a', 'MAP-A'), MAP_A_INNER) == 0 and
              gold_count(screenshot('accept-during-hud-b', 'MAP-B'), MAP_B_INNER) == 0,
              'accept clears a pre-existing desktop HUD timer on both monitors')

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

        # 9. Dual-monitor per-monitor workspace isolation (landscape pink on MAP-A,
        #    portrait emerald-green on MAP-B in Karta 1): neither desktop HUD nor
        #    Overview minimap ever combines landscape and portrait windows in one cell.
        lua('hl.dispatch(hl.dsp.focus({monitor="MAP-B"}))')
        spawn_kitty('karta-green-b', '#20e050')
        lua('hl.dispatch(hl.dsp.focus({monitor="MAP-A"}))')

        # 9a. Desktop switch to empty Karta 2: both monitors display centered HUD,
        #     each showing ONLY its own bound workspace's window thumbnail.
        command('switch_workspace', 'r')
        iso_desk_a = screenshot('isolated-desktop-a', 'MAP-A')
        iso_desk_b = screenshot('isolated-desktop-b', 'MAP-B')
        iso_desk_a_gold, _ = gold_metrics(iso_desk_a, MAP_A_INNER)
        iso_desk_b_gold, iso_desk_b_card = gold_metrics(iso_desk_b, MAP_B_INNER)
        iso_desk_b_green, iso_desk_b_thumb = green_metrics(iso_desk_b, MAP_B_INNER)
        check(iso_desk_a_gold > 120 and iso_desk_b_gold > 120 and iso_desk_b_card is not None,
              'dual-populated desktop switch displays HUD on both landscape and portrait monitors')
        check(pink_count(iso_desk_a, MAP_A_INNER) > 80 and green_count(iso_desk_a, MAP_A_INNER) == 0,
              'desktop HUD on landscape MAP-A shows only MAP-A pink window (0 portrait green pixels)')
        check(iso_desk_b_green > 80 and pink_count(iso_desk_b, MAP_B_INNER) == 0 and iso_desk_b_thumb is not None,
              'desktop HUD on portrait MAP-B shows only MAP-B green window (0 landscape pink pixels)')
        iso_desk_card_w = iso_desk_b_card[2] - iso_desk_b_card[0]
        iso_desk_card_h = iso_desk_b_card[3] - iso_desk_b_card[1]
        iso_desk_thumb_w = iso_desk_b_thumb[2] - iso_desk_b_thumb[0]
        iso_desk_thumb_h = iso_desk_b_thumb[3] - iso_desk_b_thumb[1]
        iso_desk_card_ratio = iso_desk_card_w / max(1, iso_desk_card_h)
        check(iso_desk_card_h > iso_desk_card_w and 0.58 <= iso_desk_card_ratio <= 0.67 and
              iso_desk_thumb_h > iso_desk_thumb_w and
              iso_desk_thumb_w >= iso_desk_card_w * 0.65,
              f'portrait desktop HUD thumbnail fills golden-ratio portrait card cleanly (card={iso_desk_card_w}x{iso_desk_card_h} ratio={iso_desk_card_ratio:.3f}, thumb={iso_desk_thumb_w}x{iso_desk_thumb_h})')
        time.sleep(1.7)

        # 9b. Overview minimap (centered map-focus AND docked top-right) on empty Karta 2:
        #     each monitor's Karta 1 cell shows ONLY its own bound workspace's window.
        command('switch_workspace', '1')
        time.sleep(1.7)
        command('toggle_overview')
        command('focus_monitor', 'r', delay=.28)
        iso_ov_focused_a = screenshot('isolated-overview-focused-a', 'MAP-A')
        iso_ov_focused_b = screenshot('isolated-overview-focused-b', 'MAP-B')
        _, iso_ov_focused_b_card = gold_metrics(iso_ov_focused_b, MAP_B_INNER)
        iso_ov_focused_b_green, iso_ov_focused_b_thumb = green_metrics(iso_ov_focused_b, MAP_B_INNER)
        check(pink_count(iso_ov_focused_a, MAP_A_INNER) > 80 and green_count(iso_ov_focused_a, MAP_A_INNER) == 0,
              'focused Overview minimap on landscape MAP-A shows only MAP-A pink window (0 portrait green pixels)')
        check(iso_ov_focused_b_green > 80 and pink_count(iso_ov_focused_b, MAP_B_INNER) == 0 and
              iso_ov_focused_b_card is not None and iso_ov_focused_b_thumb is not None,
              'focused Overview minimap on portrait MAP-B shows only MAP-B green window (0 landscape pink pixels)')
        iso_ov_f_card_w = iso_ov_focused_b_card[2] - iso_ov_focused_b_card[0]
        iso_ov_f_card_h = iso_ov_focused_b_card[3] - iso_ov_focused_b_card[1]
        iso_ov_f_thumb_w = iso_ov_focused_b_thumb[2] - iso_ov_focused_b_thumb[0]
        iso_ov_f_thumb_h = iso_ov_focused_b_thumb[3] - iso_ov_focused_b_thumb[1]
        iso_ov_f_card_ratio = iso_ov_f_card_w / max(1, iso_ov_f_card_h)
        check(iso_ov_f_card_h > iso_ov_f_card_w and 0.58 <= iso_ov_f_card_ratio <= 0.67 and
              iso_ov_f_thumb_h > iso_ov_f_thumb_w and
              iso_ov_f_thumb_w >= iso_ov_f_card_w * 0.65,
              f'portrait focused overview thumbnail fills golden-ratio portrait card cleanly (card={iso_ov_f_card_w}x{iso_ov_f_card_h} ratio={iso_ov_f_card_ratio:.3f}, thumb={iso_ov_f_thumb_w}x{iso_ov_f_thumb_h})')
        time.sleep(1.3)
        iso_ov_docked_a = screenshot('isolated-overview-docked-a', 'MAP-A')
        iso_ov_docked_b = screenshot('isolated-overview-docked-b', 'MAP-B')
        _, iso_ov_docked_b_card = gold_metrics(iso_ov_docked_b, MAP_B_INNER)
        iso_ov_docked_b_green, iso_ov_docked_b_thumb = green_metrics(iso_ov_docked_b, MAP_B_INNER)
        check(pink_count(iso_ov_docked_a, MAP_A_INNER) > 30 and green_count(iso_ov_docked_a, MAP_A_INNER) == 0,
              'docked Overview minimap on landscape MAP-A shows only MAP-A pink window (0 portrait green pixels)')
        check(iso_ov_docked_b_green > 30 and pink_count(iso_ov_docked_b, MAP_B_INNER) == 0 and
              iso_ov_docked_b_card is not None and iso_ov_docked_b_thumb is not None,
              'docked Overview minimap on portrait MAP-B shows only MAP-B green window (0 landscape pink pixels)')
        iso_ov_d_card_w = iso_ov_docked_b_card[2] - iso_ov_docked_b_card[0]
        iso_ov_d_card_h = iso_ov_docked_b_card[3] - iso_ov_docked_b_card[1]
        iso_ov_d_thumb_w = iso_ov_docked_b_thumb[2] - iso_ov_docked_b_thumb[0]
        iso_ov_d_thumb_h = iso_ov_docked_b_thumb[3] - iso_ov_docked_b_thumb[1]
        iso_ov_d_card_ratio = iso_ov_d_card_w / max(1, iso_ov_d_card_h)
        check(iso_ov_d_card_h > iso_ov_d_card_w and 0.58 <= iso_ov_d_card_ratio <= 0.67 and
              iso_ov_d_thumb_h > iso_ov_d_thumb_w and
              iso_ov_d_thumb_w >= iso_ov_d_card_w * 0.65,
              f'portrait docked overview thumbnail fills golden-ratio portrait card cleanly (card={iso_ov_d_card_w}x{iso_ov_d_card_h} ratio={iso_ov_d_card_ratio:.3f}, thumb={iso_ov_d_thumb_w}x{iso_ov_d_thumb_h})')
        command('cancel_overview')

        # 9c. Removing the action monitor mid-HUD preserves and cleanly expires the
        #     desktop HUD on remaining enabled monitors.
        ctl('output', 'create', 'headless', 'MAP-C')
        lua('hl.monitor({output="MAP-C",mode="600x400@60",position="1600x0",scale=1})')
        lua('hl.dispatch(hl.dsp.focus({monitor="MAP-C"}))')
        command('switch_workspace', 'r', delay=.10)
        ctl('output', 'remove', 'MAP-C')
        time.sleep(.15)
        check(gold_count(screenshot('hud-after-remove-c-a', 'MAP-A'), MAP_A_INNER) > 120 and
              gold_count(screenshot('hud-after-remove-c-b', 'MAP-B'), MAP_B_INNER) > 120,
              'removing action monitor mid-HUD preserves desktop HUD on remaining monitors')
        time.sleep(1.7)
        check(gold_count(screenshot('hud-expired-after-remove-c-a', 'MAP-A'), MAP_A_INNER) == 0 and
              gold_count(screenshot('hud-expired-after-remove-c-b', 'MAP-B'), MAP_B_INNER) == 0,
              're-homed desktop HUD expires cleanly on remaining monitors')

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
