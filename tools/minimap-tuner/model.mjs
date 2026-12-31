/**
 * Pure geometry & configuration model for Karta's portrait minimap aspect-ratio tuner.
 * Ports exact formulas from:
 *   - src/overview/minimap/logic.cpp (`computeUiScale`, `isPortraitWorkarea`, `place_grid`, `layoutOverview`, `summarizeApps`)
 *   - src/core/layout_math.cpp (`compute_overview_projection`)
 *   - src/overview/minimap/runtime.cpp (`project_thumbnails`)
 *
 * Zero DOM dependencies: runs identically in Node (`node --test`) and browsers.
 */

export const GOLDEN_RATIO = (Math.sqrt(5) - 1) / 2; // 0.6180339887498949

export const MAP_MODES = Object.freeze([
  'DesktopCenter',
  'OverviewFocused',
  'OverviewCompact',
]);

export const ASPECT_TARGETS = Object.freeze(['card', 'preview']);

export const SIM_RESOLUTIONS = Object.freeze([
  { id: '1440x2560', label: '1440×2560 (DP-2 2K 竖屏)', w: 1440, h: 2560 },
  { id: '1080x1920', label: '1080×1920 (FHD 竖屏)', w: 1080, h: 1920 },
  { id: '2560x1440', label: '2560×1440 (2K 横屏对照)', w: 2560, h: 1440 },
]);

export const BACKDROPS = Object.freeze([
  { id: 'light-desktop', label: '浅色网页+侧栏' },
  { id: 'dark-aurora', label: '暗色极光壁纸' },
  { id: 'overview-dim', label: '纯暗色 Overview 遮罩' },
]);

export const BASE_SPACING_DEFAULTS = Object.freeze({
  expandedBaseW: 144,
  compactBaseW: 98,
  baseGapExpanded: 14,
  baseGapCompact: 10,
  padXExpanded: 20,
  padXCompact: 14,
  previewInsetExpanded: 5,
  previewInsetCompact: 3.5,
  labelStripExpanded: 24,
  labelStripCompact: 19,
  maxPanelWExpandedRatio: 0.86,
  maxPanelHDesktopRatio: 0.78,
  maxPanelHFocusedRatio: 0.74,
  compactMaxPanelWRatio: 0.56,
  compactMaxPanelHRatio: 0.46,
  showSummaryCount: 1,
});

/** Exact parameters of the current plugin (golden-ratio card W/H = 0.618, saved in final-ratios.json). */
export const CURRENT_PLUGIN_CONFIG = Object.freeze({
  ...BASE_SPACING_DEFAULTS,
  aspectTarget: 'card',
  aspectRatio: 0.618,
});

/** Legacy 9:16 preview-box aspect ratio from commit b1d321b, preserved for A/B comparison. */
export const LEGACY_9X16_CONFIG = Object.freeze({
  ...BASE_SPACING_DEFAULTS,
  aspectTarget: 'preview',
  aspectRatio: 0.5625,
});

/** Default tuner config matches the active plugin golden-card (0.618) baseline. */
export const DEFAULT_CONFIG = Object.freeze({
  ...CURRENT_PLUGIN_CONFIG,
});

export const PRESETS = Object.freeze([
  {
    id: 'golden-card',
    name: '当前插件 · 黄金整卡 (0.618)',
    shortName: '当前插件 0.618',
    tag: '当前',
    description: '现行逻辑：卡片外框锁定黄金矩形 1/φ (0.618)，预览区约 0.673',
    config: { ...CURRENT_PLUGIN_CONFIG },
  },
  {
    id: 'portrait-9x16',
    name: '9:16 预览比 (0.5625)',
    shortName: '9:16 预览',
    tag: '旧版',
    description: '历史方案 (b1d321b)：预览区锁定 9:16 (0.5625)，整卡约 0.529',
    config: { ...LEGACY_9X16_CONFIG },
  },
  {
    id: 'golden-preview',
    name: '黄金比例 · 预览区 (0.618)',
    shortName: '黄金预览 0.618',
    tag: '平衡',
    description: '预览区为黄金矩形 0.618，整卡约 0.574，左右留黑极少',
    config: { ...BASE_SPACING_DEFAULTS, aspectTarget: 'preview', aspectRatio: 0.618 },
  },
  {
    id: 'ratio-2-3',
    name: '2:3 竖卡 (0.667)',
    shortName: '2:3 竖卡',
    tag: '经典',
    description: '卡片外框 2:3 (0.667)，摄影/海报常见竖版比例',
    config: { ...BASE_SPACING_DEFAULTS, aspectTarget: 'card', aspectRatio: 0.667 },
  },
  {
    id: 'ratio-3-4',
    name: '3:4 竖卡 (0.75)',
    shortName: '3:4 竖卡',
    tag: '紧凑',
    description: '卡片外框 3:4 (0.750)，多行网格纵向空间更充裕',
    config: { ...BASE_SPACING_DEFAULTS, aspectTarget: 'card', aspectRatio: 0.75 },
  },
  {
    id: 'ratio-4-5',
    name: '4:5 竖卡 (0.80)',
    shortName: '4:5 竖卡',
    tag: '宽竖',
    description: '卡片外框 4:5 (0.800)，单窗略有左右留黑但卡片饱满',
    config: { ...BASE_SPACING_DEFAULTS, aspectTarget: 'card', aspectRatio: 0.8 },
  },
  {
    id: 'ratio-1-1',
    name: '1:1 方卡',
    shortName: '1:1 方卡',
    tag: '方形',
    description: '正方形卡片 (1.000)，横竖窗口折中方案',
    config: { ...BASE_SPACING_DEFAULTS, aspectTarget: 'card', aspectRatio: 1.0 },
  },
  {
    id: 'old-landscape',
    name: '旧版横卡 (1.59)',
    shortName: '旧版横卡 1.59',
    tag: '旧版',
    description: '改造前原生横卡 220×138 (1.594)，竖屏单窗留黑严重',
    config: {
      ...BASE_SPACING_DEFAULTS,
      aspectTarget: 'card',
      aspectRatio: 1.594,
      expandedBaseW: 220,
      compactBaseW: 148,
    },
  },
]);

export const CONFIG_BOUNDS = Object.freeze({
  aspectRatio: [0.45, 1.65],
  expandedBaseW: [80, 280],
  compactBaseW: [56, 200],
  baseGapExpanded: [4, 32],
  baseGapCompact: [2, 24],
  padXExpanded: [8, 48],
  padXCompact: [6, 36],
  previewInsetExpanded: [1, 14],
  previewInsetCompact: [1, 10],
  labelStripExpanded: [14, 42],
  labelStripCompact: [12, 34],
  maxPanelWExpandedRatio: [0.45, 0.98],
  maxPanelHDesktopRatio: [0.4, 0.95],
  maxPanelHFocusedRatio: [0.4, 0.95],
  compactMaxPanelWRatio: [0.25, 0.9],
  compactMaxPanelHRatio: [0.2, 0.85],
});

export function clamp(value, min, max) {
  return Math.max(min, Math.min(max, value));
}

export function roundTo(value, decimals = 3) {
  const factor = 10 ** decimals;
  return Math.round(value * factor) / factor;
}

/** Exact port of `Overview::Minimap::computeUiScale` in src/overview/minimap/logic.cpp. */
export function computeUiScale(area) {
  const shortSide = Math.min(area.w, area.h);
  return clamp(shortSide / 1080.0, 1.0, 1.75);
}

/** Exact port of `Overview::Minimap::isPortraitWorkarea` in src/overview/minimap/logic.cpp. */
export function isPortraitWorkarea(area) {
  return area.h > area.w;
}

/** Port of `Overview::Minimap::summaryNameLimit`, parameterized by `showSummaryCount` on portrait. */
export function summaryNameLimit(area, inOverview, focusWeight, config = DEFAULT_CONFIG) {
  if (isPortraitWorkarea(area)) {
    return config?.showSummaryCount === 2 ? 2 : 1;
  }
  return (!inOverview || focusWeight >= 0.5) ? 2 : 1;
}

/** Port of `Overview::Minimap::shortAppName`. */
export function shortAppName(appId) {
  if (!appId) return '';
  let name = String(appId);
  const dot = name.lastIndexOf('.');
  if (dot >= 0 && dot + 1 < name.length) name = name.slice(dot + 1);
  const slash = name.lastIndexOf('/');
  if (slash >= 0 && slash + 1 < name.length) name = name.slice(slash + 1);
  return name.length > 14 ? name.slice(0, 14) : name;
}

/** Port of `Overview::Minimap::summarizeApps`. */
export function summarizeApps(appIds, maxNames = 2) {
  const unique = [];
  const seenLower = new Set();
  for (const raw of appIds || []) {
    const shortName = shortAppName(raw);
    if (!shortName) continue;
    const lower = shortName.toLowerCase();
    if (seenLower.has(lower)) continue;
    seenLower.add(lower);
    unique.push(shortName);
  }
  if (!unique.length) return '';
  const shown = Math.min(unique.length, Math.max(1, maxNames));
  let result = unique.slice(0, shown).join(' · ');
  if (unique.length > shown) {
    result += ` +${unique.length - shown}`;
  }
  return result;
}

/** Exact port of `clamp_axis_window` in src/overview/minimap/logic.cpp. */
export function clampAxisWindow(center, dataMin, dataMax) {
  if (dataMax - dataMin <= 4) return [dataMin, dataMax];
  let winMin = center - 2;
  let winMax = center + 2;
  if (winMin < dataMin) {
    const shift = dataMin - winMin;
    winMin = dataMin;
    winMax = Math.min(dataMax, winMax + shift);
  } else if (winMax > dataMax) {
    const shift = winMax - dataMax;
    winMax = dataMax;
    winMin = Math.max(dataMin, winMin - shift);
  }
  return [winMin, winMax];
}

/** Exact port of `KartaCore::compute_overview_projection` in src/core/layout_math.cpp. */
export function computeOverviewProjection(items, visibleBox) {
  if (
    !items ||
    !items.length ||
    !Number.isFinite(visibleBox.w) ||
    !Number.isFinite(visibleBox.h) ||
    visibleBox.w <= 0 ||
    visibleBox.h <= 0
  ) {
    return {
      min: { x: 0, y: 0 },
      max: { x: 0, y: 0 },
      width: 0,
      height: 0,
      scale: 1,
      offset: { x: 0, y: 0 },
    };
  }

  let minX = items[0].x0;
  let maxX = items[0].x1;
  let minY = items[0].y0;
  let maxY = items[0].y1;
  for (const item of items) {
    if (item.x0 < minX) minX = item.x0;
    if (item.x1 > maxX) maxX = item.x1;
    if (item.y0 < minY) minY = item.y0;
    if (item.y1 > maxY) maxY = item.y1;
  }

  const width = maxX - minX;
  const height = maxY - minY;
  if (width <= 0 || height <= 0) {
    return {
      min: { x: minX, y: minY },
      max: { x: maxX, y: maxY },
      width,
      height,
      scale: 1,
      offset: { x: minX - visibleBox.x, y: minY - visibleBox.y },
    };
  }

  const scale = Math.min(visibleBox.w / width, visibleBox.h / height);
  const offset = {
    x: 0.5 * (visibleBox.w - width * scale),
    y: 0.5 * (visibleBox.h - height * scale),
  };
  return {
    min: { x: minX, y: minY },
    max: { x: maxX, y: maxY },
    width,
    height,
    scale,
    offset,
  };
}

/** Exact port of `project_thumbnails` in src/overview/minimap/runtime.cpp, plus fill metrics. */
export function projectThumbnails(windows, previewBox) {
  if (!windows || !windows.length || previewBox.w <= 4 || previewBox.h <= 4) {
    return {
      thumbnails: [],
      projection: null,
      fillX: 0,
      fillY: 0,
      areaFill: 0,
      pillarboxPercent: 0,
      letterboxPercent: 0,
    };
  }

  const rects = windows.map((win) => ({
    x0: win.box.x,
    x1: win.box.x + win.box.w,
    y0: win.box.y,
    y1: win.box.y + win.box.h,
  }));

  const projection = computeOverviewProjection(rects, previewBox);
  if (projection.width <= 0 || projection.height <= 0) {
    return {
      thumbnails: [],
      projection,
      fillX: 0,
      fillY: 0,
      areaFill: 0,
      pillarboxPercent: 0,
      letterboxPercent: 0,
    };
  }

  const thumbnails = windows.map((win) => ({
    ...win,
    projectedBox: {
      x: previewBox.x + projection.offset.x + (win.box.x - projection.min.x) * projection.scale,
      y: previewBox.y + projection.offset.y + (win.box.y - projection.min.y) * projection.scale,
      w: Math.max(4.0, win.box.w * projection.scale),
      h: Math.max(4.0, win.box.h * projection.scale),
    },
  }));

  const projectedW = projection.width * projection.scale;
  const projectedH = projection.height * projection.scale;
  const fillX = clamp(projectedW / previewBox.w, 0, 1);
  const fillY = clamp(projectedH / previewBox.h, 0, 1);
  const areaFill = fillX * fillY;

  return {
    thumbnails,
    projection,
    fillX,
    fillY,
    areaFill,
    pillarboxPercent: Math.max(0, (1 - fillX) * 100),
    letterboxPercent: Math.max(0, (1 - fillY) * 100),
  };
}

/**
 * Sample portrait/landscape window geometries scaled to the target workarea so
 * thumbnails reflect real Karta windows on 1440x2560, 1080x1920, and 2560x1440.
 */
function buildSampleWindows(kind, area) {
  const w = area.w;
  const h = area.h;
  const pad = Math.round(Math.min(w, h) * 0.008);
  const topBar = Math.round(Math.min(w, h) * 0.022);
  const usableW = Math.max(100, w - pad * 2);
  const usableH = Math.max(100, h - topBar - pad);
  const gap = Math.max(6, Math.round(Math.min(w, h) * 0.008));

  switch (kind) {
    case 'firefox-single':
      return [
        {
          id: 'win-ff',
          appId: 'firefox',
          title: 'Mozilla Firefox',
          theme: 'firefox-light',
          active: true,
          box: { x: pad, y: topBar, w: usableW, h: usableH },
        },
      ];
    case 'split-code': {
      if (isPortraitWorkarea(area)) {
        const topH = Math.round((usableH - gap) * 0.59);
        const botH = usableH - gap - topH;
        return [
          {
            id: 'win-code',
            appId: 'code',
            title: 'logic.cpp — Karta',
            theme: 'vscode-dark',
            active: true,
            box: { x: pad, y: topBar, w: usableW, h: topH },
          },
          {
            id: 'win-foot',
            appId: 'foot',
            title: 'foot — cmake --build',
            theme: 'terminal-dark',
            active: false,
            box: { x: pad, y: topBar + topH + gap, w: usableW, h: botH },
          },
        ];
      }
      const leftW = Math.round((usableW - gap) * 0.58);
      const rightW = usableW - gap - leftW;
      return [
        {
          id: 'win-code',
          appId: 'code',
          title: 'logic.cpp — Karta',
          theme: 'vscode-dark',
          active: true,
          box: { x: pad, y: topBar, w: leftW, h: usableH },
        },
        {
          id: 'win-foot',
          appId: 'foot',
          title: 'foot — cmake --build',
          theme: 'terminal-dark',
          active: false,
          box: { x: pad + leftW + gap, y: topBar, w: rightW, h: usableH },
        },
      ];
    }
    case 'fan-3': {
      // Karta progressive 3-card vertical stack (61.8 / 19.1 / 19.1 with 100 / 95 / 85.5 cross widths)
      if (isPortraitWorkarea(area)) {
        const mainH = Math.round(usableH * 0.618);
        const secY = topBar + Math.round(usableH * 0.191);
        const mainY = topBar + Math.round(usableH * 0.382);
        const w3 = Math.round(usableW * 0.855);
        const w2 = Math.round(usableW * 0.95);
        return [
          {
            id: 'win-fan-3',
            appId: 'notes',
            title: 'Notes',
            theme: 'notes-warm',
            active: false,
            box: { x: pad + (usableW - w3) * 0.5, y: topBar, w: w3, h: mainH },
          },
          {
            id: 'win-fan-2',
            appId: 'music',
            title: 'Music Player',
            theme: 'music-light',
            active: false,
            box: { x: pad + (usableW - w2) * 0.5, y: secY, w: w2, h: mainH },
          },
          {
            id: 'win-fan-1',
            appId: 'firefox',
            title: 'Docs — Firefox',
            theme: 'firefox-docs',
            active: true,
            box: { x: pad, y: mainY, w: usableW, h: mainH },
          },
        ];
      }
      const mainW = Math.round(usableW * 0.618);
      const secX = pad + Math.round(usableW * 0.191);
      const mainX = pad + Math.round(usableW * 0.382);
      const h3 = Math.round(usableH * 0.855);
      const h2 = Math.round(usableH * 0.95);
      return [
        {
          id: 'win-fan-3',
          appId: 'notes',
          title: 'Notes',
          theme: 'notes-warm',
          active: false,
          box: { x: pad, y: topBar + (usableH - h3) * 0.5, w: mainW, h: h3 },
        },
        {
          id: 'win-fan-2',
          appId: 'music',
          title: 'Music Player',
          theme: 'music-light',
          active: false,
          box: { x: secX, y: topBar + (usableH - h2) * 0.5, w: mainW, h: h2 },
        },
        {
          id: 'win-fan-1',
          appId: 'firefox',
          title: 'Docs — Firefox',
          theme: 'firefox-docs',
          active: true,
          box: { x: mainX, y: topBar, w: mainW, h: usableH },
        },
      ];
    }
    case 'kicad-dark':
      return [
        {
          id: 'win-kicad',
          appId: 'kicad',
          title: 'KiCad PCB Editor',
          theme: 'kicad-pcb',
          active: true,
          box: { x: pad, y: topBar, w: usableW, h: usableH },
        },
      ];
    case 'music-chat': {
      if (isPortraitWorkarea(area)) {
        const topH = Math.round((usableH - gap) * 0.52);
        const botH = usableH - gap - topH;
        return [
          {
            id: 'win-music',
            appId: 'spotify',
            title: 'Music',
            theme: 'music-light',
            active: true,
            box: { x: pad, y: topBar, w: usableW, h: topH },
          },
          {
            id: 'win-chat',
            appId: 'telegram',
            title: 'Chat',
            theme: 'chat-dark',
            active: false,
            box: { x: pad, y: topBar + topH + gap, w: usableW, h: botH },
          },
        ];
      }
      const leftW = Math.round((usableW - gap) * 0.52);
      const rightW = usableW - gap - leftW;
      return [
        {
          id: 'win-music',
          appId: 'spotify',
          title: 'Music',
          theme: 'music-light',
          active: true,
          box: { x: pad, y: topBar, w: leftW, h: usableH },
        },
        {
          id: 'win-chat',
          appId: 'telegram',
          title: 'Chat',
          theme: 'chat-dark',
          active: false,
          box: { x: pad + leftW + gap, y: topBar, w: rightW, h: usableH },
        },
      ];
    }
    case 'terminal-single':
      return [
        {
          id: 'win-ghostty',
          appId: 'ghostty',
          title: 'ghostty — btop',
          theme: 'btop-dark',
          active: true,
          box: { x: pad, y: topBar, w: usableW, h: usableH },
        },
      ];
    case 'empty':
    default:
      return [];
  }
}

export const GRID_PRESETS = Object.freeze([
  {
    id: 'grid-4x3',
    label: '4×3 截图同款 (8卡)',
    currentId: 1,
    defaultSelectedId: 1,
    entries: [
      { create: true, x: 1, y: 0 },
      { id: 6, x: 2, y: 0, appIds: [], sampleKind: 'empty' },
      { id: 7, x: 3, y: 0, appIds: ['spotify', 'telegram'], sampleKind: 'music-chat' },
      { id: 2, x: 0, y: 1, appIds: ['firefox', 'music', 'notes'], sampleKind: 'fan-3' },
      { id: 1, x: 1, y: 1, appIds: ['firefox'], sampleKind: 'firefox-single' },
      { id: 3, x: 2, y: 1, appIds: ['code', 'foot'], sampleKind: 'split-code' },
      { id: 4, x: 3, y: 1, appIds: ['kicad'], sampleKind: 'kicad-dark' },
      { id: 5, x: 1, y: 2, appIds: [], sampleKind: 'empty' },
      { id: 8, x: 2, y: 2, appIds: ['ghostty'], sampleKind: 'terminal-single' },
    ],
  },
  {
    id: 'grid-3x2',
    label: '3×2 (5卡)',
    currentId: 1,
    defaultSelectedId: 1,
    entries: [
      { id: 1, x: 0, y: 0, appIds: ['firefox'], sampleKind: 'firefox-single' },
      { id: 2, x: 1, y: 0, appIds: ['code', 'foot'], sampleKind: 'split-code' },
      { id: 3, x: 2, y: 0, appIds: ['kicad'], sampleKind: 'kicad-dark' },
      { id: 4, x: 0, y: 1, appIds: ['firefox', 'music', 'notes'], sampleKind: 'fan-3' },
      { id: 5, x: 1, y: 1, appIds: [], sampleKind: 'empty' },
      { create: true, x: 2, y: 1 },
    ],
  },
  {
    id: 'grid-5x3',
    label: '5×3 满宽压力 (12卡)',
    currentId: 6,
    defaultSelectedId: 6,
    entries: [
      { id: 1, x: 0, y: 0, appIds: ['firefox'], sampleKind: 'firefox-single' },
      { id: 2, x: 1, y: 0, appIds: ['code', 'foot'], sampleKind: 'split-code' },
      { create: true, x: 2, y: 0 },
      { id: 3, x: 3, y: 0, appIds: ['ghostty'], sampleKind: 'terminal-single' },
      { id: 4, x: 4, y: 0, appIds: [], sampleKind: 'empty' },
      { id: 5, x: 0, y: 1, appIds: ['spotify', 'telegram'], sampleKind: 'music-chat' },
      { id: 6, x: 1, y: 1, appIds: ['firefox'], sampleKind: 'firefox-single' },
      { id: 7, x: 2, y: 1, appIds: ['firefox', 'music', 'notes'], sampleKind: 'fan-3' },
      { id: 8, x: 3, y: 1, appIds: ['kicad'], sampleKind: 'kicad-dark' },
      { id: 9, x: 4, y: 1, appIds: ['code', 'foot'], sampleKind: 'split-code' },
      { id: 10, x: 1, y: 2, appIds: [], sampleKind: 'empty' },
      { id: 11, x: 2, y: 2, appIds: ['ghostty'], sampleKind: 'terminal-single' },
      { id: 12, x: 3, y: 2, appIds: ['spotify', 'telegram'], sampleKind: 'music-chat' },
    ],
  },
  {
    id: 'grid-2x2',
    label: '2×2 精简 (3卡)',
    currentId: 1,
    defaultSelectedId: 1,
    entries: [
      { id: 1, x: 0, y: 0, appIds: ['firefox'], sampleKind: 'firefox-single' },
      { id: 2, x: 1, y: 0, appIds: ['code', 'foot'], sampleKind: 'split-code' },
      { id: 3, x: 0, y: 1, appIds: ['kicad'], sampleKind: 'kicad-dark' },
      { create: true, x: 1, y: 1 },
    ],
  },
  {
    id: 'grid-1x4',
    label: '1×4 竖列压力 (4卡)',
    currentId: 2,
    defaultSelectedId: 2,
    entries: [
      { id: 1, x: 0, y: 0, appIds: ['firefox', 'music', 'notes'], sampleKind: 'fan-3' },
      { id: 2, x: 0, y: 1, appIds: ['firefox'], sampleKind: 'firefox-single' },
      { id: 3, x: 0, y: 2, appIds: ['kicad'], sampleKind: 'kicad-dark' },
      { id: 4, x: 0, y: 3, appIds: ['code', 'foot'], sampleKind: 'split-code' },
    ],
  },
]);

export function getGridPreset(gridId) {
  return GRID_PRESETS.find((g) => g.id === gridId) || GRID_PRESETS[0];
}

export function buildGridFromPreset(gridId, area, config = DEFAULT_CONFIG, mode = 'DesktopCenter', focusWeight = 1.0, selectedId = null) {
  const preset = getGridPreset(gridId);
  const inOverview = mode !== 'DesktopCenter';
  const maxNames = summaryNameLimit(area, inOverview, focusWeight, config);
  const actualSelected = selectedId ?? preset.defaultSelectedId;

  const realKartas = preset.entries.filter((e) => !e.create).sort((a, b) => a.id - b.id);
  const numberById = new Map(realKartas.map((k, idx) => [k.id, idx + 1]));

  const entries = preset.entries.map((item) => {
    if (item.create) {
      return {
        x: item.x,
        y: item.y,
        cell: {
          karta: {
            id: -1,
            x: item.x,
            y: item.y,
            temporary: false,
            synthetic: false,
            summary: '',
            windowCount: 0,
          },
          number: 0,
          current: false,
          selected: false,
          create: true,
          windows: [],
        },
      };
    }

    const windows = buildSampleWindows(item.sampleKind, area);
    const summary = summarizeApps(item.appIds, maxNames);
    return {
      x: item.x,
      y: item.y,
      cell: {
        karta: {
          id: item.id,
          x: item.x,
          y: item.y,
          temporary: false,
          synthetic: false,
          summary,
          windowCount: windows.length,
          sampleKind: item.sampleKind,
        },
        number: numberById.get(item.id) || item.id,
        current: item.id === preset.currentId,
        selected: item.id === actualSelected,
        create: false,
        windows,
      },
    };
  });

  return buildProjectedGridFromEntries(entries, actualSelected, preset.currentId);
}

/** Build a ProjectedGrid compatible with `placeGrid` from arbitrary entries or kartas. */
export function buildProjectedGridFromEntries(entries, selectedId, currentId) {
  const realEntries = entries.filter((e) => !e.cell.create);
  let anchor = realEntries.find((e) => e.cell.karta.id === selectedId);
  if (!anchor) anchor = realEntries.find((e) => e.cell.karta.id === currentId);
  if (!anchor) anchor = entries[0];

  const centerX = anchor ? anchor.x : 0;
  const centerY = anchor ? anchor.y : 0;

  let dataMinX = centerX;
  let dataMaxX = centerX;
  let dataMinY = centerY;
  let dataMaxY = centerY;
  for (const entry of entries) {
    dataMinX = Math.min(dataMinX, entry.x);
    dataMaxX = Math.max(dataMaxX, entry.x);
    dataMinY = Math.min(dataMinY, entry.y);
    dataMaxY = Math.max(dataMaxY, entry.y);
  }

  const [winMinX, winMaxX] = clampAxisWindow(centerX, dataMinX, dataMaxX);
  const [winMinY, winMaxY] = clampAxisWindow(centerY, dataMinY, dataMaxY);

  let minX = centerX;
  let maxX = centerX;
  let minY = centerY;
  let maxY = centerY;
  for (const entry of entries) {
    if (entry.x < winMinX || entry.x > winMaxX || entry.y < winMinY || entry.y > winMaxY) continue;
    minX = Math.min(minX, entry.x);
    maxX = Math.max(maxX, entry.x);
    minY = Math.min(minY, entry.y);
    maxY = Math.max(maxY, entry.y);
  }

  return {
    entries,
    winMinX,
    winMaxX,
    winMinY,
    winMaxY,
    minX,
    maxX,
    minY,
    maxY,
    totalKartas: realEntries.length,
  };
}

function lerpBox(a, b, t) {
  return {
    x: a.x + (b.x - a.x) * t,
    y: a.y + (b.y - a.y) * t,
    w: a.w + (b.w - a.w) * t,
    h: a.h + (b.h - a.h) * t,
  };
}

/**
 * Exact parameterized port of `place_grid` in src/overview/minimap/logic.cpp.
 * When `config` matches `CURRENT_PLUGIN_CONFIG` on any portrait or landscape
 * workarea, every computed box matches C++ `logic.cpp` to floating-point precision.
 */
export function placeGrid(grid, area, mode = 'DesktopCenter', config = DEFAULT_CONFIG, options = {}) {
  const cfg = normalizeConfig(config);
  const uiScale = computeUiScale(area);
  const columns = grid.maxX - grid.minX + 1;
  const rows = grid.maxY - grid.minY + 1;

  const desktopCenter = mode === 'DesktopCenter';
  const overviewFocused = mode === 'OverviewFocused';
  const expanded = desktopCenter || overviewFocused;
  const portrait = options.forcePortrait ? true : isPortraitWorkarea(area);

  // When portrait is active, use the parameterized portrait aspect ratio.
  // In C++ logic.cpp, kPortraitCardAspectRatio = 0.618 targets the whole card (W / H).
  const targetRatio = cfg.aspectRatio;
  const previewInsetBase = expanded ? cfg.previewInsetExpanded : cfg.previewInsetCompact;
  const labelStripBase = expanded ? cfg.labelStripExpanded : cfg.labelStripCompact;
  const basePreviewInset = previewInsetBase * uiScale;
  const baseLabelStrip = labelStripBase * uiScale;

  const baseCardW = portrait
    ? (expanded ? cfg.expandedBaseW : cfg.compactBaseW) * uiScale
    : (expanded ? 220.0 : 148.0) * uiScale;

  let baseCardH;
  if (portrait) {
    if (cfg.aspectTarget === 'card') {
      baseCardH = Math.max(
        basePreviewInset * 2.0 + baseLabelStrip + 16.0,
        baseCardW / targetRatio,
      );
    } else {
      // 'preview' target: exact formula from current src/overview/minimap/logic.cpp
      baseCardH =
        Math.max(16.0, baseCardW - basePreviewInset * 2.0) / targetRatio +
        basePreviewInset * 2.0 +
        baseLabelStrip;
    }
  } else {
    baseCardH = (desktopCenter ? 138.0 : overviewFocused ? 144.0 : 98.0) * uiScale;
  }

  const baseGap = (expanded ? cfg.baseGapExpanded : cfg.baseGapCompact) * uiScale;
  const padX = (expanded ? cfg.padXExpanded : cfg.padXCompact) * uiScale;
  const headerH = (expanded ? 36.0 : 28.0) * uiScale;
  const footerH = (expanded ? 34.0 : 26.0) * uiScale;
  const margin = (desktopCenter ? 24.0 : overviewFocused ? 20.0 : 16.0) * uiScale;

  const compactMinPanelW = portrait ? 260.0 : 420.0;
  const compactMaxPanelH = portrait
    ? Math.max(area.h * cfg.compactMaxPanelHRatio, 300.0)
    : Math.max(area.h * 0.36, 260.0);

  const maxPanelW = expanded
    ? Math.min(area.w, Math.max(148.0, Math.min(area.w - margin * 2.0, area.w * cfg.maxPanelWExpandedRatio)))
    : Math.min(
        area.w,
        Math.max(148.0, Math.min(area.w - margin * 2.0, Math.max(area.w * cfg.compactMaxPanelWRatio, compactMinPanelW))),
      );

  const maxPanelH = desktopCenter
    ? Math.min(area.h, Math.max(148.0, Math.min(area.h - margin * 2.0, area.h * cfg.maxPanelHDesktopRatio)))
    : overviewFocused
      ? Math.min(area.h, Math.max(148.0, Math.min(area.h - margin * 2.0, area.h * cfg.maxPanelHFocusedRatio)))
      : Math.min(area.h, Math.max(148.0, Math.min(area.h - margin * 2.0, compactMaxPanelH)));

  const availGridW = Math.max(32.0, maxPanelW - padX * 2.0);
  const availGridH = Math.max(32.0, maxPanelH - headerH - footerH);
  const idealGridW = columns * baseCardW + Math.max(0.0, columns - 1.0) * baseGap;
  const idealGridH = rows * baseCardH + Math.max(0.0, rows - 1.0) * baseGap;
  const prelimScale = Math.min(1.0, availGridW / Math.max(1.0, idealGridW), availGridH / Math.max(1.0, idealGridH));
  const gap = Math.max(2.0, baseGap * prelimScale);
  const maxCardW = Math.max(1.0, (availGridW - Math.max(0.0, columns - 1.0) * gap) / columns);
  const maxCardH = Math.max(1.0, (availGridH - Math.max(0.0, rows - 1.0) * gap) / rows);
  const widthScale = maxCardW / baseCardW;
  const heightScale = maxCardH / baseCardH;
  const scale = Math.min(1.0, widthScale, heightScale);

  const cardW = Math.max(1.0, baseCardW * scale);
  const cardH = Math.max(1.0, baseCardH * scale);
  const gridW = columns * cardW + Math.max(0.0, columns - 1.0) * gap;
  const gridH = rows * cardH + Math.max(0.0, rows - 1.0) * gap;

  const minPanelW = Math.min(maxPanelW, (expanded ? 240.0 : 196.0) * uiScale);
  const panelW = Math.min(maxPanelW, Math.max(minPanelW, gridW + padX * 2.0));
  const panelH = Math.min(maxPanelH, gridH + headerH + footerH);
  const safeMarginX = Math.min(margin, Math.max(0.0, (area.w - panelW) * 0.5));
  const safeMarginY = Math.min(margin, Math.max(0.0, (area.h - panelH) * 0.5));
  const minPanelY = area.y + safeMarginY;
  const maxPanelY = area.y + area.h - panelH - safeMarginY;

  let panelX = area.x + (area.w - panelW) * 0.5;
  let panelY = area.y + (area.h - panelH) * 0.5;
  if (mode === 'OverviewCompact') {
    panelX = area.x + area.w - panelW - safeMarginX;
    panelY = minPanelY;
  } else if (mode === 'OverviewFocused') {
    panelX = area.x + (area.w - panelW) * 0.5;
    panelY = clamp(area.y + (area.h - panelH) * 0.5, minPanelY, maxPanelY);
  }

  const panel = { x: panelX, y: panelY, w: panelW, h: panelH };
  const gridOriginX = panel.x + (panel.w - gridW) * 0.5;
  const gridOriginY = panel.y + headerH + (panel.h - headerH - footerH - gridH) * 0.5;

  const previewInset = expanded
    ? Math.max(3.0, cfg.previewInsetExpanded * uiScale * scale)
    : Math.max(2.0, cfg.previewInsetCompact * uiScale * scale);
  const maxLabelStrip = Math.max(0.0, cardH - previewInset * 2.0 - 12.0);
  const desiredLabelStrip = expanded
    ? Math.max(16.0, cfg.labelStripExpanded * uiScale * scale)
    : Math.max(13.0, cfg.labelStripCompact * uiScale * scale);
  const labelStripH = ((desktopCenter && !portrait) || cardH >= 48.0)
    ? Math.min(maxLabelStrip, desiredLabelStrip)
    : 0.0;

  let left = false;
  let right = false;
  let up = false;
  let down = false;
  const cells = [];

  for (const entry of grid.entries) {
    if (entry.x < grid.winMinX || entry.x > grid.winMaxX || entry.y < grid.winMinY || entry.y > grid.winMaxY) {
      if (!entry.cell.create) {
        left = left || entry.x < grid.winMinX;
        right = right || entry.x > grid.winMaxX;
        up = up || entry.y < grid.winMinY;
        down = down || entry.y > grid.winMaxY;
      }
      continue;
    }

    const box = {
      x: gridOriginX + (entry.x - grid.minX) * (cardW + gap),
      y: gridOriginY + (entry.y - grid.minY) * (cardH + gap),
      w: cardW,
      h: cardH,
    };
    const previewBox = {
      x: box.x + previewInset,
      y: box.y + previewInset,
      w: Math.max(1.0, box.w - previewInset * 2.0),
      h: Math.max(1.0, box.h - previewInset * 2.0 - labelStripH),
    };

    const projResult = entry.cell.create
      ? { thumbnails: [], fillX: 0, fillY: 0, areaFill: 0, pillarboxPercent: 0, letterboxPercent: 0 }
      : projectThumbnails(entry.cell.windows, previewBox);

    cells.push({
      ...entry.cell,
      box,
      previewBox,
      thumbnails: projResult.thumbnails,
      fillX: projResult.fillX,
      fillY: projResult.fillY,
      areaFill: projResult.areaFill,
      pillarboxPercent: projResult.pillarboxPercent,
      letterboxPercent: projResult.letterboxPercent,
    });
  }

  return attachMetrics({
    mode,
    panel,
    cellGap: gap,
    focusWeight: mode === 'OverviewCompact' ? 0.0 : 1.0,
    uiScale,
    totalKartas: grid.totalKartas,
    cells,
    left,
    right,
    up,
    down,
    portrait,
    scale,
    prelimScale,
    clampedByWidth: widthScale < 1.0 && widthScale <= heightScale,
    clampedByHeight: heightScale < 1.0 && heightScale < widthScale,
    columns,
    rows,
    headerH,
    footerH,
    padX,
    previewInset,
    labelStripH,
    area,
  });
}

/** Exact port of `Overview::Minimap::layoutOverview` with smooth box interpolation. */
export function layoutOverview(grid, area, focusWeight, config = DEFAULT_CONFIG, options = {}) {
  const weight = clamp(focusWeight, 0.0, 1.0);
  if (!grid.entries.length || area.w < 180 || area.h < 180) {
    return attachMetrics({
      mode: weight >= 0.5 ? 'OverviewFocused' : 'OverviewCompact',
      panel: { x: 0, y: 0, w: 0, h: 0 },
      cellGap: 0,
      focusWeight: weight,
      uiScale: computeUiScale(area),
      totalKartas: grid.totalKartas || 0,
      cells: [],
      left: false,
      right: false,
      up: false,
      down: false,
      portrait: options.forcePortrait ? true : isPortraitWorkarea(area),
      scale: 1,
      prelimScale: 1,
      clampedByWidth: false,
      clampedByHeight: false,
      columns: 0,
      rows: 0,
      headerH: 0,
      footerH: 0,
      padX: 0,
      previewInset: 0,
      labelStripH: 0,
      area,
    });
  }

  if (weight <= 0.0) return placeGrid(grid, area, 'OverviewCompact', config, options);
  if (weight >= 1.0) return placeGrid(grid, area, 'OverviewFocused', config, options);

  const docked = placeGrid(grid, area, 'OverviewCompact', config, options);
  const focused = placeGrid(grid, area, 'OverviewFocused', config, options);
  const count = Math.min(docked.cells.length, focused.cells.length);
  const cells = [];
  for (let i = 0; i < count; i++) {
    const box = lerpBox(docked.cells[i].box, focused.cells[i].box, weight);
    const previewBox = lerpBox(docked.cells[i].previewBox, focused.cells[i].previewBox, weight);
    const projResult = docked.cells[i].create
      ? { thumbnails: [], fillX: 0, fillY: 0, areaFill: 0, pillarboxPercent: 0, letterboxPercent: 0 }
      : projectThumbnails(docked.cells[i].windows, previewBox);
    cells.push({
      ...docked.cells[i],
      box,
      previewBox,
      thumbnails: projResult.thumbnails,
      fillX: projResult.fillX,
      fillY: projResult.fillY,
      areaFill: projResult.areaFill,
      pillarboxPercent: projResult.pillarboxPercent,
      letterboxPercent: projResult.letterboxPercent,
    });
  }

  return attachMetrics({
    ...docked,
    mode: weight >= 0.5 ? 'OverviewFocused' : 'OverviewCompact',
    focusWeight: weight,
    panel: lerpBox(docked.panel, focused.panel, weight),
    cellGap: docked.cellGap + (focused.cellGap - docked.cellGap) * weight,
    headerH: docked.headerH + (focused.headerH - docked.headerH) * weight,
    footerH: docked.footerH + (focused.footerH - docked.footerH) * weight,
    padX: docked.padX + (focused.padX - docked.padX) * weight,
    previewInset: docked.previewInset + (focused.previewInset - docked.previewInset) * weight,
    labelStripH: docked.labelStripH + (focused.labelStripH - docked.labelStripH) * weight,
    scale: docked.scale + (focused.scale - docked.scale) * weight,
    cells,
  });
}

/** High-level layout entry matching C++ `layout` + `layoutOverview`. */
export function computeMinimapLayout({
  gridId = 'grid-4x3',
  area = { x: 0, y: 0, w: 1440, h: 2560 },
  mode = 'DesktopCenter',
  focusWeight = 1.0,
  selectedId = null,
  config = DEFAULT_CONFIG,
  forcePortrait = false,
} = {}) {
  const effectiveWeight = mode === 'DesktopCenter' ? 1.0 : mode === 'OverviewCompact' ? 0.0 : clamp(focusWeight, 0.0, 1.0);
  const grid = buildGridFromPreset(gridId, area, config, mode, effectiveWeight, selectedId);
  if (mode === 'DesktopCenter') {
    return placeGrid(grid, area, 'DesktopCenter', config, { forcePortrait });
  }
  if (mode === 'OverviewCompact') {
    return placeGrid(grid, area, 'OverviewCompact', config, { forcePortrait });
  }
  return layoutOverview(grid, area, effectiveWeight, config, { forcePortrait });
}

function attachMetrics(map) {
  const sampleCell = map.cells.find((c) => !c.create) || map.cells[0] || null;
  const cardW = sampleCell ? sampleCell.box.w : 0;
  const cardH = sampleCell ? sampleCell.box.h : 0;
  const previewW = sampleCell ? sampleCell.previewBox.w : 0;
  const previewH = sampleCell ? sampleCell.previewBox.h : 0;
  const cardRatio = cardH > 0 ? cardW / cardH : 0;
  const previewRatio = previewH > 0 ? previewW / previewH : 0;

  const populated = map.cells.filter((c) => !c.create && c.thumbnails && c.thumbnails.length > 0);
  const avgFillX = populated.length
    ? populated.reduce((acc, c) => acc + c.fillX, 0) / populated.length
    : 0;
  const avgFillY = populated.length
    ? populated.reduce((acc, c) => acc + c.fillY, 0) / populated.length
    : 0;

  // Single full-screen window reference fill (exact workarea proportions)
  const singleRef = sampleCell
    ? projectThumbnails(
        [{ box: { x: 0, y: 0, w: Math.max(1, map.area.w), h: Math.max(1, map.area.h) } }],
        sampleCell.previewBox,
      )
    : { fillX: 0, fillY: 0, areaFill: 0, pillarboxPercent: 0, letterboxPercent: 0 };

  map.metrics = {
    cardW,
    cardH,
    previewW,
    previewH,
    cardRatio,
    previewRatio,
    avgFillX,
    avgFillY,
    singleWindowFillX: singleRef.fillX,
    singleWindowFillY: singleRef.fillY,
    singleWindowAreaFill: singleRef.areaFill,
    singleWindowPillarboxPercent: singleRef.pillarboxPercent,
    singleWindowLetterboxPercent: singleRef.letterboxPercent,
    panelCoverageW: map.area.w > 0 ? map.panel.w / map.area.w : 0,
    panelCoverageH: map.area.h > 0 ? map.panel.h / map.area.h : 0,
  };
  return map;
}

/** Exact port of `build_minimap_footer_text` in src/overview/render/draw.cpp. */
export function buildFooterText(map) {
  let footer = '';
  for (const cell of map.cells) {
    if (cell.current) {
      footer = `Now ${cell.number}`;
      if (cell.karta.summary) footer += `: ${cell.karta.summary}`;
    }
  }
  for (const cell of map.cells) {
    if (cell.selected && !cell.current) {
      footer += `  /  View ${cell.number}`;
      if (cell.karta.summary) footer += `: ${cell.karta.summary}`;
    }
  }
  if (!footer) footer = 'Karta map';
  if (map.left) footer += ' <';
  if (map.up) footer += ' ^';
  if (map.down) footer += ' v';
  if (map.right) footer += ' >';
  return footer;
}

/** Exact port of `overviewBackdropDimAlpha` in src/overview/minimap/logic.cpp. */
export function overviewBackdropDimAlpha(focusWeight) {
  return 0.44 * clamp(focusWeight, 0.0, 1.0);
}

/** Validate portrait tuning config against `CONFIG_BOUNDS`. */
export function validateConfig(cfg) {
  if (!cfg || typeof cfg !== 'object') return false;
  if (!ASPECT_TARGETS.includes(cfg.aspectTarget)) return false;
  if (cfg.showSummaryCount !== 1 && cfg.showSummaryCount !== 2) return false;
  for (const [key, [min, max]] of Object.entries(CONFIG_BOUNDS)) {
    const val = cfg[key];
    if (typeof val !== 'number' || !Number.isFinite(val) || val < min || val > max) {
      return false;
    }
  }
  return true;
}

/** Merge partial config onto `DEFAULT_CONFIG` and clamp all bounds safely. */
export function normalizeConfig(partial = {}) {
  const out = {
    ...DEFAULT_CONFIG,
    ...(partial && typeof partial === 'object' ? partial : {}),
  };
  if (!ASPECT_TARGETS.includes(out.aspectTarget)) {
    out.aspectTarget = DEFAULT_CONFIG.aspectTarget;
  }
  out.showSummaryCount = Number(out.showSummaryCount) === 2 ? 2 : 1;
  for (const [key, [min, max]] of Object.entries(CONFIG_BOUNDS)) {
    const n = Number(out[key]);
    out[key] = Number.isFinite(n) ? clamp(n, min, max) : DEFAULT_CONFIG[key];
  }
  return out;
}

/** Identify matching preset ID if the current config equals a known preset. */
export function matchPresetId(config) {
  const cfg = normalizeConfig(config);
  for (const preset of PRESETS) {
    let matches = preset.config.aspectTarget === cfg.aspectTarget &&
      preset.config.showSummaryCount === cfg.showSummaryCount;
    if (!matches) continue;
    for (const key of Object.keys(CONFIG_BOUNDS)) {
      if (Math.abs(preset.config[key] - cfg[key]) > 1e-4) {
        matches = false;
        break;
      }
    }
    if (matches) return preset.id;
  }
  return 'custom';
}

/** Build the JSON payload written to `tools/minimap-tuner/final-ratios.json`. */
export function toPayload(config, preview = {}) {
  const cfg = normalizeConfig(config);
  const presetId = matchPresetId(cfg);
  const refDesktop = computeMinimapLayout({
    gridId: 'grid-4x3',
    area: { x: 0, y: 0, w: 1440, h: 2560 },
    mode: 'DesktopCenter',
    config: cfg,
  });
  const refCompact = computeMinimapLayout({
    gridId: 'grid-4x3',
    area: { x: 0, y: 0, w: 1440, h: 2560 },
    mode: 'OverviewCompact',
    config: cfg,
  });

  return {
    schema_version: 1,
    tool: 'karta-minimap-tuner',
    preset_id: presetId,
    portrait_config: {
      aspectTarget: cfg.aspectTarget,
      aspectRatio: roundTo(cfg.aspectRatio, 4),
      expandedBaseW: roundTo(cfg.expandedBaseW, 2),
      compactBaseW: roundTo(cfg.compactBaseW, 2),
      baseGapExpanded: roundTo(cfg.baseGapExpanded, 2),
      baseGapCompact: roundTo(cfg.baseGapCompact, 2),
      padXExpanded: roundTo(cfg.padXExpanded, 2),
      padXCompact: roundTo(cfg.padXCompact, 2),
      previewInsetExpanded: roundTo(cfg.previewInsetExpanded, 2),
      previewInsetCompact: roundTo(cfg.previewInsetCompact, 2),
      labelStripExpanded: roundTo(cfg.labelStripExpanded, 2),
      labelStripCompact: roundTo(cfg.labelStripCompact, 2),
      maxPanelWExpandedRatio: roundTo(cfg.maxPanelWExpandedRatio, 3),
      maxPanelHDesktopRatio: roundTo(cfg.maxPanelHDesktopRatio, 3),
      maxPanelHFocusedRatio: roundTo(cfg.maxPanelHFocusedRatio, 3),
      compactMaxPanelWRatio: roundTo(cfg.compactMaxPanelWRatio, 3),
      compactMaxPanelHRatio: roundTo(cfg.compactMaxPanelHRatio, 3),
      showSummaryCount: cfg.showSummaryCount,
    },
    preview: {
      mode: MAP_MODES.includes(preview.mode) ? preview.mode : 'DesktopCenter',
      gridPreset: getGridPreset(preview.gridPreset).id,
      backdrop: BACKDROPS.some((b) => b.id === preview.backdrop) ? preview.backdrop : 'light-desktop',
      stageMode: preview.stageMode === 'sim' ? 'sim' : 'native',
      simResolution: SIM_RESOLUTIONS.some((r) => r.id === preview.simResolution) ? preview.simResolution : '1440x2560',
      focusWeight: roundTo(clamp(Number.isFinite(Number(preview.focusWeight)) ? Number(preview.focusWeight) : 1.0, 0, 1), 3),
    },
    computed_reference_1440x2560: {
      desktopCenter: {
        cardW: roundTo(refDesktop.metrics.cardW, 2),
        cardH: roundTo(refDesktop.metrics.cardH, 2),
        cardRatio: roundTo(refDesktop.metrics.cardRatio, 4),
        previewW: roundTo(refDesktop.metrics.previewW, 2),
        previewH: roundTo(refDesktop.metrics.previewH, 2),
        previewRatio: roundTo(refDesktop.metrics.previewRatio, 4),
        singleWindowFillX: roundTo(refDesktop.metrics.singleWindowFillX * 100, 1),
        panelW: roundTo(refDesktop.panel.w, 1),
        panelH: roundTo(refDesktop.panel.h, 1),
      },
      overviewCompact: {
        cardW: roundTo(refCompact.metrics.cardW, 2),
        cardH: roundTo(refCompact.metrics.cardH, 2),
        cardRatio: roundTo(refCompact.metrics.cardRatio, 4),
        previewRatio: roundTo(refCompact.metrics.previewRatio, 4),
        panelW: roundTo(refCompact.panel.w, 1),
        panelH: roundTo(refCompact.panel.h, 1),
      },
    },
  };
}

/** Parse and validate a loaded `final-ratios.json` payload. Returns `{ config, preview, savedAt }` or `null`. */
export function fromPayload(payload) {
  if (!payload || typeof payload !== 'object' || payload.schema_version !== 1) {
    return null;
  }
  const raw = payload.portrait_config;
  if (!validateConfig(raw)) return null;
  const p = payload.preview && typeof payload.preview === 'object' ? payload.preview : {};
  return {
    config: normalizeConfig(raw),
    preview: {
      mode: MAP_MODES.includes(p.mode) ? p.mode : 'DesktopCenter',
      gridPreset: getGridPreset(p.gridPreset).id,
      backdrop: BACKDROPS.some((b) => b.id === p.backdrop) ? p.backdrop : 'light-desktop',
      stageMode: p.stageMode === 'sim' ? 'sim' : 'native',
      simResolution: SIM_RESOLUTIONS.some((r) => r.id === p.simResolution) ? p.simResolution : '1440x2560',
      focusWeight: clamp(Number.isFinite(Number(p.focusWeight)) ? Number(p.focusWeight) : 1.0, 0, 1),
    },
    savedAt: typeof payload.saved_at === 'string' ? payload.saved_at : null,
  };
}

/** Generate a copy-ready C++ snippet targeting `src/overview/minimap/logic.cpp`. */
export function generateCppSnippet(config) {
  const cfg = normalizeConfig(config);
  const fmt = (n, digits = 4) => {
    const s = Number(n).toFixed(digits).replace(/\.?0+$/, '');
    return s.includes('.') ? s : `${s}.0`;
  };
  const ratioLiteral = fmt(cfg.aspectRatio, 4);
  if (cfg.aspectTarget === 'card') {
    return [
      `// src/overview/minimap/logic.h & logic.cpp — portrait minimap constants (card W/H = ${ratioLiteral})`,
      `inline constexpr double kPortraitCardAspectRatio = ${ratioLiteral};`,
      `const double baseCardW = portrait`,
      `    ? (expanded ? ${fmt(cfg.expandedBaseW, 2)} : ${fmt(cfg.compactBaseW, 2)}) * uiScale`,
      `    : (expanded ? 220.0 : 148.0) * uiScale;`,
      `const double baseCardH = portrait`,
      `    ? (baseCardW / kPortraitCardAspectRatio)`,
      `    : (desktopCenter ? 138.0 : (overviewFocused ? 144.0 : 98.0)) * uiScale;`,
      `const double baseGap = (expanded ? ${fmt(cfg.baseGapExpanded, 2)} : ${fmt(cfg.baseGapCompact, 2)}) * uiScale;`,
      `const double padX = (expanded ? ${fmt(cfg.padXExpanded, 2)} : ${fmt(cfg.padXCompact, 2)}) * uiScale;`,
      `// previewInset: expanded=${fmt(cfg.previewInsetExpanded, 2)}, compact=${fmt(cfg.previewInsetCompact, 2)}; labelStrip: expanded=${fmt(cfg.labelStripExpanded, 2)}, compact=${fmt(cfg.labelStripCompact, 2)}`,
      `// Panel ratio caps: expandedW=${fmt(cfg.maxPanelWExpandedRatio, 3)}, desktopH=${fmt(cfg.maxPanelHDesktopRatio, 3)}, focusedH=${fmt(cfg.maxPanelHFocusedRatio, 3)}, compactW=${fmt(cfg.compactMaxPanelWRatio, 3)}, compactH=${fmt(cfg.compactMaxPanelHRatio, 3)}`,
      `// summaryNameLimit (portrait): ${cfg.showSummaryCount}`,
    ].join('\n');
  }

  const cardHExpr = `std::max(16.0, baseCardW - basePreviewInset * 2.0) / portraitAspect + basePreviewInset * 2.0 + baseLabelStrip`;
  return [
    `// src/overview/minimap/logic.cpp — portrait minimap constants (preview W/H = ${ratioLiteral})`,
    `const double portraitAspect = portrait ? ${ratioLiteral} : 1.0;`,
    `const double basePreviewInset = (expanded ? ${fmt(cfg.previewInsetExpanded, 2)} : ${fmt(cfg.previewInsetCompact, 2)}) * uiScale;`,
    `const double baseLabelStrip = (expanded ? ${fmt(cfg.labelStripExpanded, 2)} : ${fmt(cfg.labelStripCompact, 2)}) * uiScale;`,
    `const double baseCardW = portrait`,
    `    ? (expanded ? ${fmt(cfg.expandedBaseW, 2)} : ${fmt(cfg.compactBaseW, 2)}) * uiScale`,
    `    : (expanded ? 220.0 : 148.0) * uiScale;`,
    `const double baseCardH = portrait`,
    `    ? (${cardHExpr})`,
    `    : (desktopCenter ? 138.0 : (overviewFocused ? 144.0 : 98.0)) * uiScale;`,
    `const double baseGap = (expanded ? ${fmt(cfg.baseGapExpanded, 2)} : ${fmt(cfg.baseGapCompact, 2)}) * uiScale;`,
    `const double padX = (expanded ? ${fmt(cfg.padXExpanded, 2)} : ${fmt(cfg.padXCompact, 2)}) * uiScale;`,
    `// Panel ratio caps: expandedW=${fmt(cfg.maxPanelWExpandedRatio, 3)}, desktopH=${fmt(cfg.maxPanelHDesktopRatio, 3)}, focusedH=${fmt(cfg.maxPanelHFocusedRatio, 3)}, compactW=${fmt(cfg.compactMaxPanelWRatio, 3)}, compactH=${fmt(cfg.compactMaxPanelHRatio, 3)}`,
    `// summaryNameLimit (portrait): ${cfg.showSummaryCount}`,
  ].join('\n');
}
