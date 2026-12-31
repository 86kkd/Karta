import test from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import { fileURLToPath } from 'node:url';

import {
  CURRENT_PLUGIN_CONFIG,
  DEFAULT_CONFIG,
  GRID_PRESETS,
  LEGACY_9X16_CONFIG,
  MAP_MODES,
  PRESETS,
  buildFooterText,
  buildProjectedGridFromEntries,
  computeMinimapLayout,
  computeOverviewProjection,
  computeUiScale,
  fromPayload,
  generateCppSnippet,
  isPortraitWorkarea,
  layoutOverview,
  matchPresetId,
  normalizeConfig,
  placeGrid,
  projectThumbnails,
  summarizeApps,
  summaryNameLimit,
  toPayload,
  validateConfig,
} from './model.mjs';

function assertNear(actual, expected, eps = 1e-6, message = '') {
  assert.ok(
    Math.abs(actual - expected) <= eps,
    `${message ? `${message}: ` : ''}expected ${actual} to be within ${eps} of ${expected}`,
  );
}

function makeSimpleGrid(cols, rows) {
  const entries = [];
  let id = 1;
  for (let y = 0; y < rows; y++) {
    for (let x = 0; x < cols; x++) {
      entries.push({
        x,
        y,
        cell: {
          karta: { id, x, y, summary: `app${id}`, windowCount: 1 },
          number: id,
          current: id === 1,
          selected: id === 1,
          create: false,
          windows: [{ box: { x: 0, y: 0, w: 1440, h: 2560 } }],
        },
      });
      id++;
    }
  }
  return buildProjectedGridFromEntries(entries, 1, 1);
}

test('computeUiScale and isPortraitWorkarea match C++ logic.cpp', () => {
  assertNear(computeUiScale({ x: 0, y: 0, w: 1920, h: 1080 }), 1.0, 1e-9);
  assertNear(computeUiScale({ x: 0, y: 0, w: 1080, h: 1920 }), 1.0, 1e-9);
  assertNear(computeUiScale({ x: 0, y: 0, w: 1440, h: 2560 }), 1440 / 1080, 1e-9);
  assertNear(computeUiScale({ x: 0, y: 0, w: 2560, h: 1440 }), 1440 / 1080, 1e-9);
  assertNear(computeUiScale({ x: 0, y: 0, w: 3840, h: 2160 }), 1.75, 1e-9);
  assertNear(computeUiScale({ x: 0, y: 0, w: 600, h: 800 }), 1.0, 1e-9);

  assert.equal(isPortraitWorkarea({ x: 0, y: 0, w: 1440, h: 2560 }), true);
  assert.equal(isPortraitWorkarea({ x: 0, y: 0, w: 1080, h: 1920 }), true);
  assert.equal(isPortraitWorkarea({ x: 0, y: 0, w: 2560, h: 1440 }), false);
  assert.equal(isPortraitWorkarea({ x: 0, y: 0, w: 1000, h: 1000 }), false);
});

test('exact C++ logic.cpp parity on 1080x1920 and 1440x2560 portrait', () => {
  // 1080x1920 (uiScale = 1.0), 2x2 grid fits at scale = 1.0
  const fhdPortrait = { x: 0, y: 0, w: 1080, h: 1920 };
  const grid2x2 = makeSimpleGrid(2, 2);
  const fhdDesktop = placeGrid(grid2x2, fhdPortrait, 'DesktopCenter', CURRENT_PLUGIN_CONFIG);
  assertNear(fhdDesktop.uiScale, 1.0, 1e-9);
  assertNear(fhdDesktop.scale, 1.0, 1e-9);
  assertNear(fhdDesktop.cells[0].box.w, 144.0, 1e-9);
  assertNear(fhdDesktop.cells[0].box.h, 144.0 / 0.618, 1e-9);
  assertNear(fhdDesktop.cells[0].box.w / fhdDesktop.cells[0].box.h, 0.618, 1e-9);

  // 1440x2560 (uiScale = 4/3), 4x3 grid matches tests/minimap_tests.cpp and final-ratios.json
  const qhdPortrait = { x: 0, y: 0, w: 1440, h: 2560 };
  const grid4x3 = makeSimpleGrid(4, 3);
  for (const mode of MAP_MODES) {
    const map = placeGrid(grid4x3, qhdPortrait, mode, CURRENT_PLUGIN_CONFIG);
    assert.ok(map.panel.x >= 0 && map.panel.y >= 0);
    assert.ok(map.panel.x + map.panel.w <= qhdPortrait.w + 1e-9);
    assert.ok(map.panel.y + map.panel.h <= qhdPortrait.h + 1e-9);
    const c1 = map.cells[0];
    const c2 = map.cells[1];
    assertNear(c1.box.w / c1.box.h, 0.618, 1e-9, `${mode} golden card ratio`);
    assert.ok(c1.previewBox.h > c1.previewBox.w, `${mode} preview stays portrait`);
    assert.ok(c1.box.y + c1.box.h - (c1.previewBox.y + c1.previewBox.h) >= 16.0);
    assertNear(c2.box.x - (c1.box.x + c1.box.w), map.cellGap, 1e-9);
    if (mode === 'OverviewCompact') {
      assertNear(c1.box.w, 130.67, 0.01);
      assertNear(c1.box.h, 211.43, 0.01);
      assertNear(c1.previewBox.w / c1.previewBox.h, 0.6864, 0.001);
      assertNear(map.panel.w, 600.0, 0.05);
      assertNear(map.panel.h, 733.0, 0.05);
      assert.ok(map.panel.y < 40.0 && map.panel.x + map.panel.w > qhdPortrait.w - 40.0);
    } else {
      assertNear(c1.box.w, 192.0, 1e-6);
      assertNear(c1.box.h, 310.68, 0.01);
      assertNear(c1.previewBox.w, 178.67, 0.01);
      assertNear(c1.previewBox.h, 265.35, 0.01);
      assertNear(c1.previewBox.w / c1.previewBox.h, 0.6733, 0.001);
      assertNear(map.panel.w, 877.3, 0.05);
      assertNear(map.panel.h, 1062.7, 0.05);
      assertNear(map.panel.x + map.panel.w * 0.5, qhdPortrait.w * 0.5, 1e-9);
      assertNear(map.panel.y + map.panel.h * 0.5, qhdPortrait.h * 0.5, 1e-9);
    }
  }

  // Legacy 9:16 preview-ratio comparison preset stays intact for A/B comparison.
  const legacyFhd = placeGrid(grid2x2, fhdPortrait, 'DesktopCenter', LEGACY_9X16_CONFIG);
  const expectedLegacyHFhd = (144.0 - 10.0) / 0.5625 + 10.0 + 24.0;
  assertNear(legacyFhd.cells[0].box.h, expectedLegacyHFhd, 1e-9);
  assertNear(legacyFhd.cells[0].previewBox.w / legacyFhd.cells[0].previewBox.h, 9 / 16, 1e-9);
});

test('saved final-ratios.json stays synchronized with CURRENT_PLUGIN_CONFIG', () => {
  const finalRatiosPath = fileURLToPath(new URL('./final-ratios.json', import.meta.url));
  const saved = JSON.parse(fs.readFileSync(finalRatiosPath, 'utf8'));
  const parsed = fromPayload(saved);
  assert.ok(parsed);
  assert.deepEqual(parsed.config, CURRENT_PLUGIN_CONFIG);
  assert.equal(matchPresetId(parsed.config), 'golden-card');
});

test('exact C++ logic.cpp parity on 1920x1080 and 2560x1440 landscape', () => {
  const fhd = { x: 0, y: 0, w: 1920, h: 1080 };
  const qhd = { x: 0, y: 0, w: 2560, h: 1440 };
  const grid2x2 = makeSimpleGrid(2, 2);

  const d1080 = placeGrid(grid2x2, fhd, 'DesktopCenter', DEFAULT_CONFIG);
  assertNear(d1080.cells[0].box.w, 220.0, 1e-9);
  assertNear(d1080.cells[0].box.h, 138.0, 1e-9);

  const f1080 = placeGrid(grid2x2, fhd, 'OverviewFocused', DEFAULT_CONFIG);
  assertNear(f1080.cells[0].box.w, 220.0, 1e-9);
  assertNear(f1080.cells[0].box.h, 144.0, 1e-9);

  const c1080 = placeGrid(grid2x2, fhd, 'OverviewCompact', DEFAULT_CONFIG);
  assertNear(c1080.cells[0].box.w, 148.0, 1e-9);
  assertNear(c1080.cells[0].box.h, 98.0, 1e-9);

  const d2560 = placeGrid(grid2x2, qhd, 'DesktopCenter', DEFAULT_CONFIG);
  assertNear(d2560.cells[0].box.w, 220.0 * (1440 / 1080), 1e-9);
  assertNear(d2560.cells[0].box.h, 138.0 * (1440 / 1080), 1e-9);
  assert.ok(d2560.cells[0].box.w > d2560.cells[0].box.h);
});

test('golden ratio card vs preview targeting', () => {
  const area = { x: 0, y: 0, w: 1440, h: 2560 };
  const goldenCard = computeMinimapLayout({
    gridId: 'grid-4x3',
    area,
    mode: 'DesktopCenter',
    config: { ...DEFAULT_CONFIG, aspectTarget: 'card', aspectRatio: 0.618 },
  });
  assertNear(goldenCard.metrics.cardRatio, 0.618, 1e-4, 'whole card golden ratio');
  assert.ok(
    goldenCard.metrics.previewRatio > goldenCard.metrics.cardRatio,
    'preview box is slightly wider than whole card because label strip consumes height',
  );

  const goldenPreview = computeMinimapLayout({
    gridId: 'grid-4x3',
    area,
    mode: 'DesktopCenter',
    config: { ...DEFAULT_CONFIG, aspectTarget: 'preview', aspectRatio: 0.618 },
  });
  assertNear(goldenPreview.metrics.previewRatio, 0.618, 1e-4, 'preview box golden ratio');
  assert.ok(
    goldenPreview.metrics.cardRatio < goldenPreview.metrics.previewRatio,
    'whole card is taller than preview box when targeting preview ratio',
  );
  assert.ok(goldenPreview.metrics.singleWindowFillX > goldenCard.metrics.singleWindowFillX);
});

test('layoutOverview interpolates smoothly between compact and focused', () => {
  const area = { x: 0, y: 0, w: 1440, h: 2560 };
  const grid = makeSimpleGrid(4, 3);
  const docked = layoutOverview(grid, area, 0.0, DEFAULT_CONFIG);
  const mid = layoutOverview(grid, area, 0.5, DEFAULT_CONFIG);
  const focused = layoutOverview(grid, area, 1.0, DEFAULT_CONFIG);

  assertNear(mid.panel.x, (docked.panel.x + focused.panel.x) * 0.5, 1e-9);
  assertNear(mid.panel.y, (docked.panel.y + focused.panel.y) * 0.5, 1e-9);
  assertNear(mid.panel.w, (docked.panel.w + focused.panel.w) * 0.5, 1e-9);
  assertNear(mid.panel.h, (docked.panel.h + focused.panel.h) * 0.5, 1e-9);
  assertNear(mid.cells[0].box.w, (docked.cells[0].box.w + focused.cells[0].box.w) * 0.5, 1e-9);
  assertNear(mid.cells[0].previewBox.h, (docked.cells[0].previewBox.h + focused.cells[0].previewBox.h) * 0.5, 1e-9);

  // computeMinimapLayout with OverviewFocused + focusWeight=0 must dock to OverviewCompact without jumping to center
  const compactViaMode = computeMinimapLayout({
    gridId: 'grid-4x3',
    area,
    mode: 'OverviewCompact',
    config: DEFAULT_CONFIG,
  });
  const compactViaZeroWeight = computeMinimapLayout({
    gridId: 'grid-4x3',
    area,
    mode: 'OverviewFocused',
    focusWeight: 0.0,
    config: DEFAULT_CONFIG,
  });
  assertNear(compactViaZeroWeight.panel.x, compactViaMode.panel.x, 1e-9);
  assertNear(compactViaZeroWeight.panel.y, compactViaMode.panel.y, 1e-9);
  assertNear(compactViaZeroWeight.panel.w, compactViaMode.panel.w, 1e-9);
  assertNear(compactViaZeroWeight.panel.h, compactViaMode.panel.h, 1e-9);
});

test('all presets and grid presets stay strictly inside workarea bounds', () => {
  const areas = [
    { x: 0, y: 0, w: 1440, h: 2560 },
    { x: 0, y: 0, w: 1080, h: 1920 },
    { x: 0, y: 0, w: 2560, h: 1440 },
  ];
  for (const preset of PRESETS) {
    assert.equal(validateConfig(preset.config), true, `preset ${preset.id} is valid`);
    assert.equal(matchPresetId(preset.config), preset.id, `preset ${preset.id} round-trips ID`);
    for (const gridPreset of GRID_PRESETS) {
      for (const area of areas) {
        for (const mode of MAP_MODES) {
          const map = computeMinimapLayout({
            gridId: gridPreset.id,
            area,
            mode,
            config: preset.config,
          });
          assert.ok(map.cells.length > 0);
          assert.ok(map.panel.x >= area.x - 1e-9);
          assert.ok(map.panel.y >= area.y - 1e-9);
          assert.ok(map.panel.x + map.panel.w <= area.x + area.w + 1e-9);
          assert.ok(map.panel.y + map.panel.h <= area.y + area.h + 1e-9);
          for (const cell of map.cells) {
            assert.ok(cell.box.w >= 1 && cell.box.h >= 1);
            assert.ok(cell.previewBox.w >= 1 && cell.previewBox.h >= 1);
            assert.ok(cell.box.x >= map.panel.x - 1e-6);
            assert.ok(cell.box.x + cell.box.w <= map.panel.x + map.panel.w + 1e-6);
          }
        }
      }
    }
  }
});

test('thumbnail projection and fill metrics accurately measure pillarboxing', () => {
  const zeroProj = computeOverviewProjection([{ x0: 0, x1: 100, y0: 0, y1: 100 }], { x: 0, y: 0, w: 0, h: 100 });
  assert.equal(zeroProj.width, 0);
  assert.equal(zeroProj.scale, 1);

  const emptyThumbs = projectThumbnails([], { x: 0, y: 0, w: 100, h: 100 });
  assert.equal(emptyThumbs.thumbnails.length, 0);
  assert.equal(emptyThumbs.fillX, 0);

  const area = { x: 0, y: 0, w: 1440, h: 2560 };
  const legacy9x16Map = computeMinimapLayout({ gridId: 'grid-4x3', area, mode: 'DesktopCenter', config: LEGACY_9X16_CONFIG });
  const goldenMap = computeMinimapLayout({ gridId: 'grid-4x3', area, mode: 'DesktopCenter', config: CURRENT_PLUGIN_CONFIG });
  const oldLandscapeMap = computeMinimapLayout({
    gridId: 'grid-4x3',
    area,
    mode: 'DesktopCenter',
    config: PRESETS.find((p) => p.id === 'old-landscape').config,
  });

  assertNear(legacy9x16Map.metrics.singleWindowFillX, 1.0, 0.01, 'legacy 9:16 preview has ~100% horizontal fill');
  assert.ok(
    goldenMap.metrics.singleWindowFillX > 0.80 && goldenMap.metrics.singleWindowFillX < 0.90,
    `golden card single-window fillX expected in (0.80, 0.90), got ${goldenMap.metrics.singleWindowFillX}`,
  );
  assertNear(goldenMap.metrics.singleWindowFillY, 1.0, 1e-6);
  assert.ok(
    oldLandscapeMap.metrics.singleWindowFillX < 0.35,
    `old landscape single-window fillX expected < 0.35, got ${oldLandscapeMap.metrics.singleWindowFillX}`,
  );
});

test('config normalization, payload serialization, summary, footer, and C++ snippet', () => {
  const clamped = normalizeConfig({ aspectRatio: 99, expandedBaseW: -5, showSummaryCount: 5, aspectTarget: 'bogus' });
  assert.equal(validateConfig(clamped), true);
  assert.equal(clamped.aspectRatio, 1.65);
  assert.equal(clamped.expandedBaseW, 80);
  assert.equal(clamped.showSummaryCount, 1);
  assert.equal(clamped.aspectTarget, 'card');

  const payload = toPayload(DEFAULT_CONFIG, { mode: 'OverviewFocused', gridPreset: 'grid-5x3', stageMode: 'sim' });
  assert.equal(payload.schema_version, 1);
  assert.equal(payload.preset_id, 'golden-card');
  const restored = fromPayload(payload);
  assert.ok(restored);
  assert.deepEqual(restored.config, DEFAULT_CONFIG);
  assert.equal(restored.preview.mode, 'OverviewFocused');
  assert.equal(restored.preview.gridPreset, 'grid-5x3');
  assert.equal(restored.preview.stageMode, 'sim');
  assert.equal(fromPayload({ schema_version: 2 }), null);
  assert.equal(fromPayload({ schema_version: 1, portrait_config: { aspectRatio: 99 } }), null);

  assert.equal(summaryNameLimit({ x: 0, y: 0, w: 1440, h: 2560 }, false, 1.0, { showSummaryCount: 1 }), 1);
  assert.equal(summaryNameLimit({ x: 0, y: 0, w: 1440, h: 2560 }, false, 1.0, { showSummaryCount: 2 }), 2);
  assert.equal(summarizeApps(['org.mozilla.firefox', 'code', 'foot'], 1), 'firefox +2');
  assert.equal(summarizeApps(['org.mozilla.firefox', 'code', 'foot'], 2), 'firefox · code +1');

  const map = computeMinimapLayout({ gridId: 'grid-4x3', area: { x: 0, y: 0, w: 1440, h: 2560 }, selectedId: 4 });
  assert.equal(buildFooterText(map), 'Now 1: firefox  /  View 4: kicad');

  const snippet = generateCppSnippet(DEFAULT_CONFIG);
  assert.ok(snippet.includes('0.618'));
  assert.ok(snippet.includes('baseCardW / kPortraitCardAspectRatio'));
  const previewSnippet = generateCppSnippet(LEGACY_9X16_CONFIG);
  assert.ok(previewSnippet.includes('0.5625'));
  assert.ok(previewSnippet.includes('baseCardW - basePreviewInset * 2.0'));
});
