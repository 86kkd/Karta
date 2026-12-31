import {
  BACKDROPS,
  CONFIG_BOUNDS,
  CURRENT_PLUGIN_CONFIG,
  DEFAULT_CONFIG,
  GRID_PRESETS,
  MAP_MODES,
  PRESETS,
  SIM_RESOLUTIONS,
  buildFooterText,
  clamp,
  computeMinimapLayout,
  fromPayload,
  generateCppSnippet,
  isPortraitWorkarea,
  matchPresetId,
  normalizeConfig,
  overviewBackdropDimAlpha,
  toPayload,
} from './model.mjs';

const STORAGE_KEY = 'karta.minimap-tuner.v1';

const $ = (id) => document.getElementById(id);

const NUMERIC_CONFIG_KEYS = Object.keys(CONFIG_BOUNDS);

let state = {
  config: { ...DEFAULT_CONFIG },
  preview: {
    mode: 'DesktopCenter',
    gridPreset: 'grid-4x3',
    backdrop: 'light-desktop',
    stageMode: 'native',
    simResolution: '1440x2560',
    focusWeight: 1.0,
  },
  selectedId: null,
  drawerOpen: true,
  showGuides: false,
  abComparing: false,
  tipDismissed: false,
};

let savedSnapshot = null;
let savedJsonCompact = null;
let toastTimer = null;
let lastBackdropRendered = null;

function toast(message) {
  const el = $('toast');
  el.textContent = message;
  el.classList.add('visible');
  clearTimeout(toastTimer);
  toastTimer = setTimeout(() => el.classList.remove('visible'), 2500);
}

/* ==================== Exact Karta style.h RGBA Color Helpers ==================== */
function lerp(a, b, t) {
  return a + (b - a) * clamp(t, 0, 1);
}

function rgba(r, g, b, a = 1) {
  return `rgba(${Math.round(r * 255)}, ${Math.round(g * 255)}, ${Math.round(b * 255)}, ${a.toFixed(3)})`;
}

function lerpRgba(c1, c2, t, alpha) {
  const s = clamp(t, 0, 1);
  return rgba(
    lerp(c1[0], c2[0], s),
    lerp(c1[1], c2[1], s),
    lerp(c1[2], c2[2], s),
    alpha,
  );
}

const KartaStyle = {
  matteBackground: (a = 1) => rgba(0.02, 0.03, 0.05, a),
  previewBorder: (selected, a = 1) =>
    selected ? rgba(0.64, 0.86, 0.98, a) : rgba(0.28, 0.31, 0.38, a),
  previewFallbackFill: (selected, a = 1) =>
    selected ? rgba(0.16, 0.22, 0.29, a) : rgba(0.08, 0.10, 0.14, a),
  titleBackdrop: (a = 1) => rgba(0.03, 0.04, 0.06, a),
  titleText: (a = 1) => rgba(0.95, 0.97, 1.0, a),
  selectionOutline: (a = 1) => rgba(0.91, 0.76, 0.27, a),
  minimapScrim: (a = 1) => rgba(0.01, 0.015, 0.025, a),
  minimapPanelFill: (w, a = 1) =>
    lerpRgba([0.055, 0.075, 0.115], [0.070, 0.095, 0.145], w, a),
  minimapPanelBorder: (w, a = 1) =>
    lerpRgba([0.42, 0.58, 0.76], [0.62, 0.85, 1.0], w, a),
  minimapAccentBar: (w, a = 1) =>
    lerpRgba([0.48, 0.72, 0.92], [0.72, 0.91, 1.0], w, a),
  minimapCardFill: (current, selected, a = 1) => {
    if (selected) return rgba(0.18, 0.23, 0.31, a);
    if (current) return rgba(0.14, 0.22, 0.30, a);
    return rgba(0.10, 0.13, 0.18, a);
  },
  minimapCardBorder: (current, a = 1) =>
    current ? rgba(0.64, 0.86, 0.98, a) : rgba(0.35, 0.41, 0.50, a),
  minimapSelectedBadgeFill: (a = 1) => rgba(0.90, 0.74, 0.26, a),
  minimapSelectedBadgeText: (a = 1) => rgba(0.05, 0.07, 0.10, a),
};

/* ==================== Detailed Miniature Window Thumbnails ==================== */
function windowThumbnailSvg(theme) {
  switch (theme) {
    case 'firefox-light':
      return `<svg viewBox="0 0 180 320" preserveAspectRatio="none" xmlns="http://www.w3.org/2000/svg">
        <rect width="180" height="320" fill="#eef2f8"/>
        <rect width="180" height="22" fill="#ffffff"/>
        <rect x="6" y="5" width="44" height="12" rx="4" fill="#dbeafe"/>
        <rect x="55" y="6" width="38" height="10" rx="3" fill="#e2e8f0"/>
        <rect x="102" y="5" width="70" height="12" rx="6" fill="#f1f5f9"/>
        <rect x="0" y="22" width="40" height="298" fill="#f8fafd"/>
        <rect x="7" y="34" width="26" height="8" rx="3" fill="#cbd5e1"/>
        <rect x="7" y="48" width="26" height="10" rx="4" fill="#bfdbfe"/>
        <rect x="7" y="64" width="24" height="7" rx="3" fill="#e2e8f0"/>
        <rect x="7" y="77" width="22" height="7" rx="3" fill="#e2e8f0"/>
        <rect x="48" y="32" width="124" height="62" rx="9" fill="url(#ffHero)"/>
        <defs><linearGradient id="ffHero" x1="0" y1="0" x2="1" y2="1"><stop offset="0%" stop-color="#2563eb"/><stop offset="100%" stop-color="#38bdf8"/></linearGradient></defs>
        <rect x="58" y="44" width="66" height="10" rx="4" fill="rgba(255,255,255,0.88)"/>
        <rect x="58" y="60" width="92" height="6" rx="3" fill="rgba(255,255,255,0.58)"/>
        <rect x="48" y="104" width="38" height="46" rx="6" fill="#ffffff"/>
        <rect x="52" y="108" width="30" height="26" rx="4" fill="#fb7185"/>
        <rect x="91" y="104" width="38" height="46" rx="6" fill="#ffffff"/>
        <rect x="95" y="108" width="30" height="26" rx="4" fill="#38bdf8"/>
        <rect x="134" y="104" width="38" height="46" rx="6" fill="#ffffff"/>
        <rect x="138" y="108" width="30" height="26" rx="4" fill="#a78bfa"/>
        <rect x="48" y="160" width="124" height="148" rx="8" fill="#ffffff"/>
        <rect x="58" y="174" width="96" height="8" rx="4" fill="#cbd5e1"/>
        <rect x="58" y="192" width="104" height="6" rx="3" fill="#e2e8f0"/>
        <rect x="58" y="206" width="88" height="6" rx="3" fill="#e2e8f0"/>
        <rect x="58" y="220" width="98" height="6" rx="3" fill="#e2e8f0"/>
        <rect x="58" y="238" width="104" height="32" rx="6" fill="#f1f5f9"/>
        <rect x="58" y="280" width="76" height="6" rx="3" fill="#cbd5e1"/>
      </svg>`;
    case 'firefox-docs':
      return `<svg viewBox="0 0 180 220" preserveAspectRatio="none" xmlns="http://www.w3.org/2000/svg">
        <rect width="180" height="220" fill="#f8fafc"/>
        <rect width="180" height="20" fill="#1e293b"/>
        <rect x="8" y="6" width="46" height="8" rx="3" fill="#38bdf8"/>
        <rect x="62" y="6" width="68" height="8" rx="4" fill="#334155"/>
        <rect x="14" y="32" width="92" height="11" rx="4" fill="#1d4ed8"/>
        <rect x="14" y="50" width="148" height="6" rx="3" fill="#cbd5e1"/>
        <rect x="14" y="62" width="136" height="6" rx="3" fill="#cbd5e1"/>
        <rect x="14" y="76" width="152" height="58" rx="7" fill="#0f172a"/>
        <rect x="24" y="88" width="72" height="5" rx="2.5" fill="#7dd3fc"/>
        <rect x="24" y="100" width="108" height="5" rx="2.5" fill="#e8c245"/>
        <rect x="24" y="112" width="84" height="5" rx="2.5" fill="#6ee7b7"/>
        <rect x="14" y="146" width="140" height="6" rx="3" fill="#cbd5e1"/>
        <rect x="14" y="158" width="124" height="6" rx="3" fill="#cbd5e1"/>
        <rect x="14" y="174" width="152" height="32" rx="6" fill="#e2e8f0"/>
      </svg>`;
    case 'music-light':
      return `<svg viewBox="0 0 180 200" preserveAspectRatio="none" xmlns="http://www.w3.org/2000/svg">
        <rect width="180" height="200" fill="#f1f5f9"/>
        <rect x="10" y="12" width="160" height="72" rx="10" fill="#0f172a"/>
        <rect x="18" y="20" width="54" height="56" rx="7" fill="#f97316"/>
        <circle cx="45" cy="48" r="14" fill="rgba(255,255,255,0.28)"/>
        <rect x="82" y="28" width="74" height="10" rx="4" fill="#f8fafc"/>
        <rect x="82" y="45" width="52" height="6" rx="3" fill="#94a3b8"/>
        <rect x="82" y="61" width="78" height="6" rx="3" fill="#38bdf8"/>
        <rect x="10" y="94" width="160" height="94" rx="10" fill="#ffffff"/>
        <rect x="20" y="108" width="110" height="7" rx="3" fill="#cbd5e1"/>
        <rect x="20" y="126" width="132" height="7" rx="3" fill="#e2e8f0"/>
        <rect x="20" y="144" width="96" height="7" rx="3" fill="#cbd5e1"/>
        <rect x="20" y="162" width="122" height="7" rx="3" fill="#e2e8f0"/>
      </svg>`;
    case 'notes-warm':
      return `<svg viewBox="0 0 180 200" preserveAspectRatio="none" xmlns="http://www.w3.org/2000/svg">
        <rect width="180" height="200" fill="#faf6ee"/>
        <rect width="180" height="22" fill="#efe6d4"/>
        <rect x="14" y="34" width="84" height="10" rx="4" fill="#92400e"/>
        <rect x="14" y="54" width="142" height="6" rx="3" fill="#d6c7ae"/>
        <rect x="14" y="68" width="128" height="6" rx="3" fill="#d6c7ae"/>
        <rect x="14" y="88" width="10" height="10" rx="2" fill="#d97706"/>
        <rect x="30" y="90" width="112" height="6" rx="3" fill="#b4a083"/>
        <rect x="14" y="108" width="10" height="10" rx="2" fill="#d97706"/>
        <rect x="30" y="110" width="98" height="6" rx="3" fill="#b4a083"/>
      </svg>`;
    case 'vscode-dark':
      return `<svg viewBox="0 0 180 200" preserveAspectRatio="none" xmlns="http://www.w3.org/2000/svg">
        <rect width="180" height="200" fill="#171b26"/>
        <rect width="180" height="18" fill="#11141d"/>
        <rect x="0" y="18" width="22" height="182" fill="#131722"/>
        <rect x="22" y="18" width="38" height="182" fill="#141925"/>
        <rect x="28" y="28" width="24" height="5" rx="2" fill="#64748b"/>
        <rect x="28" y="39" width="28" height="5" rx="2" fill="#38bdf8"/>
        <rect x="28" y="50" width="22" height="5" rx="2" fill="#475569"/>
        <rect x="28" y="61" width="26" height="5" rx="2" fill="#475569"/>
        <rect x="68" y="30" width="46" height="5" rx="2" fill="#c084fc"/>
        <rect x="118" y="30" width="42" height="5" rx="2" fill="#7dd3fc"/>
        <rect x="76" y="43" width="66" height="5" rx="2" fill="#e8c245"/>
        <rect x="76" y="56" width="84" height="5" rx="2" fill="#94a3b8"/>
        <rect x="84" y="69" width="58" height="5" rx="2" fill="#6ee7b7"/>
        <rect x="76" y="82" width="76" height="5" rx="2" fill="#7dd3fc"/>
        <rect x="68" y="99" width="52" height="5" rx="2" fill="#c084fc"/>
        <rect x="76" y="112" width="88" height="5" rx="2" fill="#cbd5e1"/>
        <rect x="76" y="125" width="64" height="5" rx="2" fill="#fb923c"/>
        <rect x="84" y="138" width="70" height="5" rx="2" fill="#6ee7b7"/>
        <rect x="76" y="151" width="54" height="5" rx="2" fill="#94a3b8"/>
        <rect x="0" y="186" width="180" height="14" fill="#1d4ed8"/>
      </svg>`;
    case 'terminal-dark':
      return `<svg viewBox="0 0 180 140" preserveAspectRatio="none" xmlns="http://www.w3.org/2000/svg">
        <rect width="180" height="140" fill="#0d1118"/>
        <rect width="180" height="15" fill="#161c28"/>
        <rect x="10" y="24" width="32" height="5" rx="2" fill="#34d399"/>
        <rect x="46" y="24" width="84" height="5" rx="2" fill="#e2e8f0"/>
        <rect x="10" y="38" width="136" height="5" rx="2" fill="#64748b"/>
        <rect x="10" y="50" width="118" height="5" rx="2" fill="#38bdf8"/>
        <rect x="10" y="62" width="144" height="5" rx="2" fill="#94a3b8"/>
        <rect x="10" y="74" width="96" height="5" rx="2" fill="#34d399"/>
        <rect x="10" y="90" width="32" height="5" rx="2" fill="#34d399"/>
        <rect x="46" y="90" width="58" height="5" rx="2" fill="#e8c245"/>
        <rect x="10" y="106" width="128" height="5" rx="2" fill="#6ee7b7"/>
      </svg>`;
    case 'kicad-pcb':
      return `<svg viewBox="0 0 180 320" preserveAspectRatio="none" xmlns="http://www.w3.org/2000/svg">
        <rect width="180" height="320" fill="#090d14"/>
        <rect width="180" height="20" fill="#161c27"/>
        <rect x="148" y="20" width="32" height="300" fill="#121824"/>
        <g stroke="#1b2638" stroke-width="0.7">
          <path d="M0 50 H148 M0 90 H148 M0 130 H148 M0 170 H148 M0 210 H148 M0 250 H148 M0 290 H148"/>
          <path d="M30 20 V320 M60 20 V320 M90 20 V320 M120 20 V320"/>
        </g>
        <rect x="20" y="46" width="108" height="224" rx="6" fill="rgba(16, 40, 32, 0.45)" stroke="#eab308" stroke-width="1.5"/>
        <path d="M34 84 H66 L80 98 V146 L94 160 H116" fill="none" stroke="#ef4444" stroke-width="2.2"/>
        <path d="M34 96 H60 L72 108 V164 L88 180 H116" fill="none" stroke="#ef4444" stroke-width="2"/>
        <path d="M112 72 H88 L72 88 V204 L54 222 H34" fill="none" stroke="#22c55e" stroke-width="2.2"/>
        <path d="M112 246 H84 L68 230 V192 L48 172 H34" fill="none" stroke="#38bdf8" stroke-width="2"/>
        <rect x="52" y="132" width="44" height="44" rx="3" fill="#111827" stroke="#f8fafc" stroke-width="1.3"/>
        <g fill="#e8c245">
          <circle cx="34" cy="84" r="3.5"/><circle cx="34" cy="96" r="3.5"/><circle cx="116" cy="160" r="3.5"/>
          <circle cx="116" cy="180" r="3.5"/><circle cx="112" cy="72" r="3.5"/><circle cx="34" cy="222" r="3.5"/>
          <circle cx="112" cy="246" r="3.5"/><circle cx="34" cy="172" r="3.5"/>
        </g>
        <rect x="154" y="34" width="20" height="6" rx="2" fill="#ef4444"/>
        <rect x="154" y="46" width="20" height="6" rx="2" fill="#22c55e"/>
        <rect x="154" y="58" width="20" height="6" rx="2" fill="#38bdf8"/>
        <rect x="154" y="70" width="20" height="6" rx="2" fill="#eab308"/>
      </svg>`;
    case 'chat-dark':
      return `<svg viewBox="0 0 180 160" preserveAspectRatio="none" xmlns="http://www.w3.org/2000/svg">
        <rect width="180" height="160" fill="#121824"/>
        <rect x="0" y="0" width="48" height="160" fill="#0f1420"/>
        <circle cx="14" cy="24" r="7" fill="#38bdf8"/><rect x="25" y="21" width="18" height="5" rx="2" fill="#cbd5e1"/>
        <circle cx="14" cy="48" r="7" fill="#a78bfa"/><rect x="25" y="45" width="16" height="5" rx="2" fill="#64748b"/>
        <circle cx="14" cy="72" r="7" fill="#34d399"/><rect x="25" y="69" width="18" height="5" rx="2" fill="#64748b"/>
        <rect x="58" y="18" width="76" height="22" rx="8" fill="#1e293b"/>
        <rect x="82" y="50" width="86" height="24" rx="8" fill="#0284c7"/>
        <rect x="58" y="84" width="88" height="22" rx="8" fill="#1e293b"/>
        <rect x="92" y="116" width="76" height="20" rx="8" fill="#0284c7"/>
      </svg>`;
    case 'btop-dark':
      return `<svg viewBox="0 0 180 320" preserveAspectRatio="none" xmlns="http://www.w3.org/2000/svg">
        <rect width="180" height="320" fill="#0b0f18"/>
        <rect x="10" y="14" width="160" height="92" rx="6" fill="#101726" stroke="#38bdf8" stroke-width="1"/>
        <polyline points="16,92 32,76 48,82 64,54 80,62 96,42 112,58 128,48 144,66 164,52" fill="none" stroke="#34d399" stroke-width="2.5"/>
        <polyline points="16,96 36,88 56,90 76,72 96,78 116,66 136,74 164,68" fill="none" stroke="#38bdf8" stroke-width="1.8"/>
        <rect x="10" y="118" width="160" height="66" rx="6" fill="#101726" stroke="#a78bfa" stroke-width="1"/>
        <rect x="20" y="134" width="112" height="8" rx="4" fill="#a78bfa"/>
        <rect x="20" y="150" width="84" height="8" rx="4" fill="#e8c245"/>
        <rect x="20" y="166" width="128" height="8" rx="4" fill="#38bdf8"/>
        <rect x="10" y="196" width="160" height="110" rx="6" fill="#101726" stroke="#475569" stroke-width="1"/>
        <rect x="20" y="212" width="136" height="6" rx="2" fill="#cbd5e1"/>
        <rect x="20" y="228" width="122" height="6" rx="2" fill="#64748b"/>
        <rect x="20" y="244" width="130" height="6" rx="2" fill="#64748b"/>
        <rect x="20" y="260" width="110" height="6" rx="2" fill="#34d399"/>
        <rect x="20" y="276" width="126" height="6" rx="2" fill="#64748b"/>
        <rect x="20" y="292" width="96" height="6" rx="2" fill="#64748b"/>
      </svg>`;
    default:
      return `<svg viewBox="0 0 180 240" preserveAspectRatio="none" xmlns="http://www.w3.org/2000/svg">
        <rect width="180" height="240" fill="#1e293b"/>
      </svg>`;
  }
}

/* ==================== Backdrop Renderer ==================== */
function renderBackdrop(backdropId, area) {
  const key = `${backdropId}:${Math.round(area.w)}x${Math.round(area.h)}`;
  if (lastBackdropRendered === key) return;
  lastBackdropRendered = key;

  const layer = $('backdrop-layer');
  const waybar = `
    <div class="desktop-waybar">
      <div class="waybar-ws"><i class="active">1</i><i>2</i><i>3</i><i>4</i></div>
      <span>23:42 · Wed Dec 30</span>
      <span>DP-2 · ${Math.round(area.w)}×${Math.round(area.h)}</span>
    </div>`;

  if (backdropId === 'light-desktop') {
    const compactCols = area.w < 900 ? '140px minmax(0, 1fr)' : '210px minmax(0, 1fr)';
    layer.innerHTML = `
      <div class="backdrop-light">
        ${waybar}
        <div class="light-browser-chrome">
          <span class="light-tab">Karta Music &amp; Docs</span>
          <span class="light-tab dim">Hyprland Wiki</span>
          <span class="light-url">https://workspace.local/discover/portrait-feed</span>
        </div>
        <div class="light-app-body" style="grid-template-columns:${compactCols}">
          <div class="light-sidebar">
            <div class="light-sidebar-title">Browse</div>
            <div class="light-nav-item active"><span class="light-nav-dot"></span>Home Feed</div>
            <div class="light-nav-item"><span class="light-nav-dot"></span>Playlists</div>
            <div class="light-nav-item"><span class="light-nav-dot"></span>Radio</div>
            <div class="light-sidebar-title">Library</div>
            <div class="light-nav-item"><span class="light-nav-dot"></span>Recently Played</div>
            <div class="light-nav-item"><span class="light-nav-dot"></span>Ambient Focus</div>
            <div class="light-nav-item"><span class="light-nav-dot"></span>Synthwave Coding</div>
            <div class="light-nav-item"><span class="light-nav-dot"></span>Favorites</div>
          </div>
          <div class="light-main">
            <div class="light-hero">
              <h3>Evening Coding Mix · Portrait Workspace</h3>
              <p>浅色桌面与侧栏参考背景 — 方便直观评估暗色磨砂 HUD 对比度与卡片视觉重心</p>
            </div>
            <div class="light-card-row">
              <div class="light-media-card"><div class="light-cover c1"></div><strong>Warm Horizon</strong></div>
              <div class="light-media-card"><div class="light-cover c2"></div><strong>Deep Focus</strong></div>
              <div class="light-media-card"><div class="light-cover c3"></div><strong>Night Drive</strong></div>
            </div>
            <div class="light-card-row">
              <div class="light-media-card"><div class="light-cover c4"></div><strong>Nordic Calm</strong></div>
              <div class="light-media-card"><div class="light-cover c5"></div><strong>Sunset Tape</strong></div>
              <div class="light-media-card"><div class="light-cover c6"></div><strong>Clear Signal</strong></div>
            </div>
            <div class="light-track-list">
              <div class="light-track-row"><span class="light-track-idx">01</span><span>Golden Section — Ambient Modular</span><span class="light-track-dur">04:18</span></div>
              <div class="light-track-row"><span class="light-track-idx">02</span><span>Wayland Glass — Soft Piano</span><span class="light-track-dur">03:52</span></div>
              <div class="light-track-row"><span class="light-track-idx">03</span><span>Vertical Horizon — Synth Study</span><span class="light-track-dur">05:06</span></div>
              <div class="light-track-row"><span class="light-track-idx">04</span><span>Minimal Grid — Lo-Fi Loops</span><span class="light-track-dur">03:41</span></div>
              <div class="light-track-row"><span class="light-track-idx">05</span><span>Phosphor Glow — Late Commit</span><span class="light-track-dur">04:29</span></div>
            </div>
          </div>
        </div>
      </div>`;
  } else if (backdropId === 'dark-aurora') {
    layer.innerHTML = `
      <div class="backdrop-aurora">
        ${waybar}
        <div class="aurora-ribbon"></div>
      </div>`;
  } else {
    layer.innerHTML = `
      <div class="backdrop-overview">
        <div class="overview-bg-window selected">
          <div class="overview-bg-pill"></div>
          <div class="overview-bg-lines">
            <span style="width:76%"></span>
            <span style="width:92%"></span>
            <span style="width:64%"></span>
            <span style="width:84%"></span>
          </div>
        </div>
        <div class="overview-bg-window">
          <div class="overview-bg-pill"></div>
          <div class="overview-bg-lines">
            <span style="width:68%"></span>
            <span style="width:88%"></span>
            <span style="width:52%"></span>
          </div>
        </div>
      </div>`;
  }
}

/* ==================== Exact Karta Minimap Renderer (draw.cpp) ==================== */
function renderMinimap(map) {
  const overlay = $('minimap-overlay');
  const scrim = $('scrim-layer');
  const guides = $('guide-layer');

  const desktopCenter = map.mode === 'DesktopCenter';
  const w = desktopCenter ? 1.0 : clamp(map.focusWeight, 0.0, 1.0);
  const s = map.uiScale > 0 ? map.uiScale : 1.0;

  // Overview backdrop dim scrim
  const scrimAlpha = !desktopCenter ? overviewBackdropDimAlpha(w) : 0.0;
  scrim.style.background = scrimAlpha > 0.002 ? KartaStyle.minimapScrim(scrimAlpha) : 'transparent';

  if (!map.cells.length) {
    overlay.innerHTML = '';
    guides.innerHTML = '';
    return;
  }

  const panel = map.panel;
  const panelRound = (13.0 + 3.0 * w) * s;
  const cardRound = (8.0 + 2.0 * w) * s;
  const shadowRadius = (18.0 + 10.0 * w) * s;
  const shadowAlpha = 0.34 + 0.16 * w;
  const panelFill = KartaStyle.minimapPanelFill(w, 0.93 + 0.04 * w);
  const panelBorderColor = KartaStyle.minimapPanelBorder(w, 0.86 + 0.12 * w);
  const panelBorderW = (1.75 + 0.85 * w) * s;

  const accentW = Math.min(panel.w * 0.30, (84.0 + 40.0 * w) * s);
  const accentH = Math.max(2.0, 2.5 * s);
  const accentColor = KartaStyle.minimapAccentBar(w, 0.78 + 0.20 * w);

  const padX = (14.0 + 6.0 * w) * s;
  const headerTop = (7.5 + 2.5 * w) * s;
  const headerTextH = (15.0 + 4.0 * w) * s;
  const headerTitle = desktopCenter || w >= 0.5 ? 'KARTA WORKSPACES' : 'KARTA MAP';

  const selectedCell = map.cells.find((c) => c.selected) || null;
  const counterText =
    selectedCell && selectedCell.number > 0 && map.totalKartas > 0
      ? `${selectedCell.number} / ${map.totalKartas}`
      : '';
  const counterReserve = counterText ? Math.min(panel.w * 0.28, (48.0 + 12.0 * w) * s) : 0;
  const headerW = Math.max(12, panel.w - padX * 2 - counterReserve);
  const headerPt = Math.max(10, Math.round(13.5 * s));
  const counterPt = Math.max(10, Math.round(12.5 * s));

  const footerH = (26.0 + 8.0 * w) * s;
  const footerTextW = Math.max(12, panel.w - padX * 2);
  const footerTextH = Math.max(10, footerH - (8.0 + 4.0 * w) * s);
  const footerY = panel.h - footerH + (4.0 + 2.0 * w) * s;
  const footerText = buildFooterText(map);

  const parts = [];
  parts.push(
    `<div class="karta-panel" style="left:${panel.x}px;top:${panel.y}px;width:${panel.w}px;height:${panel.h}px;` +
      `border-radius:${panelRound}px;background:${panelFill};` +
      `border:${panelBorderW}px solid ${panelBorderColor};` +
      `box-shadow:0 ${Math.round(shadowRadius * 0.35)}px ${Math.round(shadowRadius * 1.4)}px rgba(0,0,0,${shadowAlpha.toFixed(3)});">`,
  );

  // Top accent bar
  if (accentW >= 16) {
    parts.push(
      `<div class="karta-accent-bar" style="left:${(panel.w - accentW) * 0.5}px;top:${3.0 * s}px;` +
        `width:${accentW}px;height:${accentH}px;border-radius:${accentH * 0.5}px;background:${accentColor};"></div>`,
    );
  }

  // Header title & counter
  parts.push(
    `<div class="karta-header-title" style="left:${padX}px;top:${headerTop}px;width:${headerW}px;height:${headerTextH}px;` +
      `font-size:${headerPt}px;font-weight:600;color:${KartaStyle.titleText(0.92 + 0.08 * w)};">${headerTitle}</div>`,
  );
  if (counterText && counterReserve >= 24) {
    const counterX = panel.w - padX - counterReserve + 4.0 * s;
    const counterW = Math.max(12, counterReserve - 4.0 * s);
    parts.push(
      `<div class="karta-header-counter" style="left:${counterX}px;top:${headerTop}px;width:${counterW}px;height:${headerTextH}px;` +
        `font-size:${counterPt}px;font-weight:600;color:${KartaStyle.minimapAccentBar(w, 0.90 + 0.10 * w)};">${counterText}</div>`,
    );
  }

  // Cells
  for (const cell of map.cells) {
    const relX = cell.box.x - panel.x;
    const relY = cell.box.y - panel.y;
    const bw = cell.box.w;
    const bh = cell.box.h;
    const ephemeral = cell.create || cell.karta.synthetic || cell.karta.temporary;
    const cellBg = ephemeral
      ? KartaStyle.previewFallbackFill(false, 0.38)
      : KartaStyle.minimapCardFill(cell.current, cell.selected, 0.94);
    const cellBorder = ephemeral
      ? KartaStyle.minimapCardBorder(false, 0.72)
      : KartaStyle.minimapCardBorder(cell.current, cell.current ? 0.95 : 0.80);
    const cellBorderW = (ephemeral ? 1.3 : cell.current ? 1.6 : 1.1) * s;

    parts.push(
      `<button type="button" class="karta-cell" data-karta-id="${cell.create ? '' : cell.karta.id}" ` +
        `aria-label="${cell.create ? '新建工作区槽位' : `工作区 ${cell.number} ${cell.karta.summary || 'Empty'}`}" ` +
        `style="left:${relX}px;top:${relY}px;width:${bw}px;height:${bh}px;border-radius:${cardRound}px;">`,
    );
    parts.push(
      `<div class="karta-cell-surface" style="border-radius:${cardRound}px;background:${cellBg};border:${cellBorderW}px solid ${cellBorder};">`,
    );

    if (cell.create) {
      const plusSize = clamp(Math.min(bw, bh) * 0.42, 12 * s, (18 + 8 * w) * s);
      parts.push(
        `<span class="karta-plus-glyph" style="font-size:${Math.max(14, Math.round(plusSize))}px;">+</span>`,
      );
    } else {
      const pRelX = cell.previewBox.x - cell.box.x;
      const pRelY = cell.previewBox.y - cell.box.y;
      const pw = cell.previewBox.w;
      const ph = cell.previewBox.h;
      const wellRound = Math.max(2, cardRound - 3 * s);
      const thumbRound = Math.max(2, (2.5 + 1.5 * w) * s);
      const thumbBorderW = Math.max(1, s);

      parts.push(
        `<div class="karta-preview-well" style="left:${pRelX}px;top:${pRelY}px;width:${pw}px;height:${ph}px;` +
          `border-radius:${wellRound}px;background:${KartaStyle.matteBackground(0.68)};">`,
      );

      if (cell.thumbnails && cell.thumbnails.length) {
        for (const thumb of cell.thumbnails) {
          const tx = thumb.projectedBox.x - cell.previewBox.x;
          const ty = thumb.projectedBox.y - cell.previewBox.y;
          parts.push(
            `<div class="karta-thumb" style="left:${tx}px;top:${ty}px;width:${thumb.projectedBox.w}px;height:${thumb.projectedBox.h}px;` +
              `border-radius:${thumbRound}px;border:${thumbBorderW}px solid ${KartaStyle.previewBorder(false, 0.58)};">` +
              `${windowThumbnailSvg(thumb.theme)}</div>`,
          );
        }
      } else if (pw > 42 * s && ph > 18 * s) {
        parts.push(
          `<span class="karta-empty-label" style="font-size:${Math.max(10, Math.round(12 * s))}px;">Empty</span>`,
        );
      }
      parts.push(`</div>`);

      // Bottom label strip (matching draw_minimap_cell_labels)
      const rawStripSpace = bh - (pRelY + ph);
      const badge = `${cell.number}${cell.karta.synthetic || cell.karta.temporary ? '*' : ''}`;
      if (rawStripSpace >= 12) {
        const topPad = Math.min(2.5 * s, rawStripSpace * 0.14);
        const botPad = Math.min(3.0 * s, rawStripSpace * 0.16);
        const stripTop = pRelY + ph + topPad;
        const stripH = Math.max(9, bh - stripTop - botPad);
        const stripPadX = Math.min(5 * s, bw * 0.06);
        const pillW = Math.min(bw - stripPadX * 2, Math.max(18 * s, badge.length * 8.5 * s + 9 * s));
        const pillBg = cell.selected
          ? KartaStyle.minimapSelectedBadgeFill(0.98)
          : cell.current
            ? KartaStyle.previewFallbackFill(true, 0.96)
            : KartaStyle.titleBackdrop(0.86);
        const pillFg = cell.selected ? KartaStyle.minimapSelectedBadgeText(1) : KartaStyle.titleText(1);
        const caption = cell.karta.summary || (cell.karta.windowCount === 0 ? 'Empty' : `${cell.karta.windowCount}w`);
        const fontPx = Math.max(9, Math.round(12 * s));
        const gapPx = 5 * s;

        parts.push(
          `<div class="karta-label-strip" style="left:${stripPadX}px;top:${stripTop}px;width:${Math.max(8, bw - stripPadX * 2)}px;height:${stripH}px;gap:${gapPx}px;">` +
            `<span class="karta-badge" style="width:${pillW}px;height:${stripH}px;border-radius:${Math.min(4 * s, stripH * 0.35)}px;background:${pillBg};color:${pillFg};font-size:${fontPx}px;">${badge}</span>` +
            `<span class="karta-caption" style="font-size:${fontPx}px;font-weight:${cell.selected ? 600 : 500};color:${KartaStyle.titleText(cell.selected ? 0.98 : 0.90)};">${caption}</span>` +
            `</div>`,
        );
      } else {
        const pillW = Math.min(bw - 8, Math.max(18 * s, badge.length * 6.8 * s + 10 * s));
        const pillH = Math.min(bh - 6, 17 * s);
        const pillBg = cell.selected ? KartaStyle.minimapSelectedBadgeFill(0.95) : KartaStyle.titleBackdrop(0.86);
        const pillFg = cell.selected ? KartaStyle.minimapSelectedBadgeText(1) : KartaStyle.titleText(1);
        parts.push(
          `<span class="karta-badge" style="position:absolute;left:4px;top:4px;width:${pillW}px;height:${pillH}px;border-radius:${4 * s}px;background:${pillBg};color:${pillFg};font-size:${Math.max(9, Math.round(11 * s))}px;">${badge}</span>`,
        );
      }

      if (cell.current) {
        const dot = (4.5 + 1.5 * w) * s;
        parts.push(
          `<span class="karta-current-dot" style="right:${5 * s}px;top:${5 * s}px;width:${dot}px;height:${dot}px;border-radius:${dot * 0.5}px;background:${KartaStyle.previewBorder(true, 1)};"></span>`,
        );
      }
    }

    parts.push(`</div></button>`);
  }

  // Yellow selection outline drawn cleanly on top of selected card
  if (selectedCell) {
    const selW = (2.4 + 0.8 * w) * s;
    parts.push(
      `<div class="karta-selection-outline" style="left:${selectedCell.box.x - panel.x}px;top:${selectedCell.box.y - panel.y}px;` +
        `width:${selectedCell.box.w}px;height:${selectedCell.box.h}px;border-radius:${cardRound}px;` +
        `border:${selW}px solid ${KartaStyle.selectionOutline(1)};box-shadow:0 0 0 1px rgba(0,0,0,0.28);"></div>`,
    );
  }

  // Footer
  parts.push(
    `<div class="karta-footer-text" style="left:${padX}px;top:${footerY}px;width:${footerTextW}px;height:${footerTextH}px;` +
      `font-size:${counterPt}px;font-weight:500;color:${KartaStyle.titleText(0.88 + 0.08 * w)};">${footerText}</div>`,
  );

  parts.push(`</div>`);
  overlay.innerHTML = parts.join('');

  // Bind click to select cards
  overlay.querySelectorAll('.karta-cell[data-karta-id]').forEach((btn) => {
    const idStr = btn.dataset.kartaId;
    if (!idStr) return;
    btn.addEventListener('click', () => {
      state.selectedId = Number(idStr);
      render();
    });
  });

  // Render optional geometric measurement overlay on selected card
  if (state.showGuides && selectedCell && !selectedCell.create) {
    const b = selectedCell.box;
    const p = selectedCell.previewBox;
    const gParts = [
      `<div class="guide-box" style="left:${b.x}px;top:${b.y}px;width:${b.w}px;height:${b.h}px;"></div>`,
      `<div class="guide-preview-box" style="left:${p.x}px;top:${p.y}px;width:${p.w}px;height:${p.h}px;"></div>`,
      `<div class="guide-tag" style="left:${b.x}px;top:${Math.max(4, b.y - 24)}px;">整卡 ${b.w.toFixed(0)}×${b.h.toFixed(0)} (${(b.w / b.h).toFixed(3)})</div>`,
      `<div class="guide-tag cyan" style="left:${b.x}px;top:${b.y + b.h + 5}px;">预览 ${p.w.toFixed(0)}×${p.h.toFixed(0)} (${(p.w / p.h).toFixed(3)}) · 横填 ${(map.metrics.singleWindowFillX * 100).toFixed(0)}%</div>`,
    ];
    if (selectedCell.thumbnails && selectedCell.thumbnails.length === 1 && selectedCell.fillX < 0.992) {
      const tb = selectedCell.thumbnails[0].projectedBox;
      const leftGap = Math.max(0, tb.x - p.x);
      const rightGap = Math.max(0, p.x + p.w - (tb.x + tb.w));
      if (leftGap > 1) {
        gParts.push(`<div class="guide-pillar" style="left:${p.x}px;top:${p.y}px;width:${leftGap}px;height:${p.h}px;"></div>`);
      }
      if (rightGap > 1) {
        gParts.push(`<div class="guide-pillar" style="left:${tb.x + tb.w}px;top:${p.y}px;width:${rightGap}px;height:${p.h}px;"></div>`);
      }
    }
    guides.innerHTML = gParts.join('');
  } else {
    guides.innerHTML = '';
  }
}

/* ==================== Stage Sizing (1:1 Native vs Simulated Resolution) ==================== */
function getActiveWorkarea() {
  if (state.preview.stageMode === 'sim') {
    const res = SIM_RESOLUTIONS.find((r) => r.id === state.preview.simResolution) || SIM_RESOLUTIONS[0];
    return { x: 0, y: 0, w: res.w, h: res.h, label: res.label };
  }
  return {
    x: 0,
    y: 0,
    w: Math.max(320, window.innerWidth),
    h: Math.max(320, window.innerHeight),
    label: `${window.innerWidth}×${window.innerHeight}`,
  };
}

function applyStageTransform(area) {
  const root = $('stage-root');
  const canvas = $('monitor-canvas');
  const simBadge = $('sim-badge');

  root.dataset.stageMode = state.preview.stageMode;
  root.dataset.drawerOpen = String(state.drawerOpen);

  canvas.style.width = `${area.w}px`;
  canvas.style.height = `${area.h}px`;

  if (state.preview.stageMode === 'sim') {
    const isLandscapeViewport = window.innerWidth > window.innerHeight;
    const padR = state.drawerOpen && isLandscapeViewport ? 436 : 0;
    const availW = Math.max(240, window.innerWidth - padR - 48);
    const availH = Math.max(240, window.innerHeight - 64);
    const zoom = Math.min(availW / area.w, availH / area.h, 1.0);
    canvas.style.transform = `scale(${zoom.toFixed(4)})`;
    simBadge.hidden = false;
    simBadge.textContent = `模拟分辨率 ${area.w}×${area.h} · 缩放 ${Math.round(zoom * 100)}%`;
  } else {
    canvas.style.transform = 'none';
    simBadge.hidden = true;
  }
}

/* ==================== Persistence & Draft ==================== */
function saveDraft() {
  try {
    localStorage.setItem(
      STORAGE_KEY,
      JSON.stringify({
        config: state.config,
        preview: state.preview,
        showGuides: state.showGuides,
      }),
    );
  } catch {
    // Ignore private-mode storage errors
  }
}

function compactPayloadString(cfg, preview) {
  const p = toPayload(cfg, preview);
  return JSON.stringify({ portrait_config: p.portrait_config, preview: p.preview });
}

function updateConfig(mutator, { exitAb = true } = {}) {
  if (exitAb && state.abComparing) {
    state.abComparing = false;
  }
  const next = { ...state.config };
  mutator(next);
  state.config = normalizeConfig(next);
  saveDraft();
  render();
}

function updatePreview(mutator) {
  const next = { ...state.preview };
  mutator(next);
  state.preview = next;
  saveDraft();
  render();
}

/* ==================== Main UI Sync ==================== */
function render() {
  const area = getActiveWorkarea();
  const activeConfig = state.abComparing ? CURRENT_PLUGIN_CONFIG : state.config;
  const activePresetId = matchPresetId(activeConfig);
  const presetObj = PRESETS.find((p) => p.id === activePresetId);

  applyStageTransform(area);
  renderBackdrop(state.preview.backdrop, area);

  const map = computeMinimapLayout({
    gridId: state.preview.gridPreset,
    area,
    mode: state.preview.mode,
    focusWeight: state.preview.focusWeight,
    selectedId: state.selectedId,
    config: activeConfig,
  });

  renderMinimap(map);

  // Landscape orientation helper tip when in native 1:1 mode on a landscape screen
  const tip = $('orientation-tip');
  const nativeLandscape = state.preview.stageMode === 'native' && !isPortraitWorkarea(area);
  tip.hidden = !nativeLandscape || state.tipDismissed;
  if (nativeLandscape) {
    $('orientation-tip-text').textContent = `当前视口为横屏 (${area.w}×${area.h})：拖至 DP-2 竖屏按 F 全屏，或切换竖屏模拟`;
  }

  // A/B indicator banner & pill state
  $('ab-banner').hidden = !state.abComparing;
  $('btn-ab').classList.toggle('active-ab', state.abComparing);
  $('pill-ab').classList.toggle('active', state.abComparing);
  $('pill-guides').classList.toggle('active', state.showGuides);

  // Drawer visibility
  const drawer = $('control-drawer');
  drawer.classList.toggle('collapsed', !state.drawerOpen);
  $('corner-pill').classList.toggle('hidden-by-drawer', state.drawerOpen);

  // Pill & header summary
  const ratioTxt = activeConfig.aspectRatio.toFixed(3);
  const shortLabel = state.abComparing
    ? 'A/B: 当前插件 0.618'
    : presetObj
      ? presetObj.shortName
      : `${activeConfig.aspectTarget === 'card' ? '整卡' : '预览'} ${ratioTxt}`;
  $('pill-preset').textContent = shortLabel;
  $('active-preset-tag').textContent = state.abComparing
    ? '对比中：当前插件 · 黄金整卡 (0.618)'
    : presetObj
      ? presetObj.name
      : `自定义 · ${activeConfig.aspectTarget === 'card' ? '整卡' : '预览区'} ${ratioTxt}`;
  $('drawer-subtitle').textContent = `${
    state.preview.stageMode === 'native' ? `1:1 原生 (${area.w}×${area.h})` : `模拟 ${area.w}×${area.h}`
  } · ${map.portrait ? '竖屏公式生效中' : '横屏原生模式'} · uiScale ${map.uiScale.toFixed(2)}×`;

  // Metrics cards
  const m = map.metrics;
  $('metric-card-size').textContent = `${m.cardW.toFixed(0)} × ${m.cardH.toFixed(0)} px`;
  $('metric-scale-info').textContent = `面板 ${(m.panelCoverageW * 100).toFixed(0)}%×${(m.panelCoverageH * 100).toFixed(0)}% · 缩放 ${map.scale.toFixed(2)}×`;
  $('metric-card-ratio').textContent = m.cardRatio.toFixed(3);
  $('metric-target-note').textContent = activeConfig.aspectTarget === 'card' ? '当前主目标' : `倒数 1:${(1 / Math.max(0.01, m.cardRatio)).toFixed(2)}`;
  $('metric-preview-ratio').textContent = m.previewRatio.toFixed(3);
  $('metric-preview-size').textContent = `${m.previewW.toFixed(0)} × ${m.previewH.toFixed(0)} px`;
  const fillPct = m.singleWindowFillX * 100;
  $('metric-fill-x').textContent = `${fillPct.toFixed(1)}%`;
  $('metric-fill-bar').style.width = `${clamp(fillPct, 0, 100).toFixed(1)}%`;

  const clampBadge = $('clamp-badge');
  if (!map.portrait) {
    clampBadge.textContent = '横屏原生比例';
    clampBadge.className = 'clamp-badge clamped';
  } else if (map.clampedByWidth) {
    clampBadge.textContent = `宽度受限 (${Math.round(map.scale * 100)}%)`;
    clampBadge.className = 'clamp-badge clamped';
  } else if (map.clampedByHeight) {
    clampBadge.textContent = `高度受限 (${Math.round(map.scale * 100)}%)`;
    clampBadge.className = 'clamp-badge clamped';
  } else {
    clampBadge.textContent = '未触顶 · 原生比例';
    clampBadge.className = 'clamp-badge';
  }

  // Preset buttons highlight
  document.querySelectorAll('.preset-btn').forEach((btn) => {
    btn.classList.toggle('selected', btn.dataset.presetId === activePresetId);
  });

  // Sync target segmented buttons
  $('target-card').setAttribute('aria-pressed', String(activeConfig.aspectTarget === 'card'));
  $('target-preview').setAttribute('aria-pressed', String(activeConfig.aspectTarget === 'preview'));

  // Sync summary count
  $('summary-1').setAttribute('aria-pressed', String(activeConfig.showSummaryCount === 1));
  $('summary-2').setAttribute('aria-pressed', String(activeConfig.showSummaryCount === 2));

  // Sync all numeric sliders + number inputs
  for (const key of NUMERIC_CONFIG_KEYS) {
    const rangeEl = $(`${key}-range`);
    const numEl = $(`${key}-num`);
    if (!rangeEl || !numEl) continue;
    const val = activeConfig[key];
    rangeEl.value = String(val);
    if (document.activeElement !== numEl) {
      numEl.value = key === 'aspectRatio' ? val.toFixed(3) : String(val);
    }
    const min = Number(rangeEl.min);
    const max = Number(rangeEl.max);
    const pct = max > min ? ((val - min) / (max - min)) * 100 : 0;
    rangeEl.style.setProperty('--fill', `${clamp(pct, 0, 100)}%`);
  }

  // Sync stage/mode/grid/backdrop controls
  $('stage-native').setAttribute('aria-pressed', String(state.preview.stageMode === 'native'));
  $('stage-sim').setAttribute('aria-pressed', String(state.preview.stageMode === 'sim'));
  $('sim-res-row').hidden = state.preview.stageMode !== 'sim';
  $('sim-resolution').value = state.preview.simResolution;

  document.querySelectorAll('[data-mode]').forEach((btn) => {
    btn.setAttribute('aria-pressed', String(btn.dataset.mode === state.preview.mode));
  });

  const showFocusSlider = state.preview.mode === 'OverviewFocused';
  $('focus-weight-row').hidden = !showFocusSlider;
  if (showFocusSlider) {
    const fwRange = $('focusWeight-range');
    fwRange.value = String(state.preview.focusWeight);
    fwRange.style.setProperty('--fill', `${state.preview.focusWeight * 100}%`);
    $('focusWeight-val').textContent = state.preview.focusWeight.toFixed(2);
  }

  $('grid-preset').value = state.preview.gridPreset;
  $('backdrop-select').value = state.preview.backdrop;
  $('toggle-guides').checked = state.showGuides;

  // C++ snippet preview
  $('cpp-preview').textContent = generateCppSnippet(activeConfig);

  // Save status line
  const statusEl = $('save-status');
  const currentCompact = compactPayloadString(state.config, state.preview);
  $('btn-load-saved').disabled = !savedSnapshot;
  if (savedSnapshot && savedJsonCompact === currentCompact) {
    statusEl.textContent = '已保存到 final-ratios.json';
    statusEl.className = 'saved';
  } else if (savedSnapshot) {
    statusEl.textContent = '有未保存的修改（草稿已本地缓存）';
    statusEl.className = 'dirty';
  } else {
    statusEl.textContent = '尚未保存最终参数（浏览器草稿已自动缓存）';
    statusEl.className = '';
  }
}

/* ==================== Keyboard & Fullscreen Helpers ==================== */
async function toggleFullscreen() {
  try {
    if (!document.fullscreenElement) {
      await document.documentElement.requestFullscreen();
      toast('已进入全屏模式（按 F 或 Esc 退出，按 H 隐藏面板）');
    } else {
      await document.exitFullscreen();
    }
  } catch {
    toast('当前浏览器环境不允许自动全屏，请按 F11');
  }
}

function moveCardSelection(dx, dy) {
  const area = getActiveWorkarea();
  const map = computeMinimapLayout({
    gridId: state.preview.gridPreset,
    area,
    mode: state.preview.mode,
    focusWeight: state.preview.focusWeight,
    selectedId: state.selectedId,
    config: state.abComparing ? CURRENT_PLUGIN_CONFIG : state.config,
  });
  const realCells = map.cells.filter((c) => !c.create);
  if (!realCells.length) return;
  const current = realCells.find((c) => c.selected) || realCells[0];
  const target = realCells.find((c) => c.karta.x === current.karta.x + dx && c.karta.y === current.karta.y + dy);
  if (target) {
    state.selectedId = target.karta.id;
    render();
  }
}

/* ==================== Initialization & Event Binding ==================== */
function populateStaticOptions() {
  // Presets
  const grid = $('preset-grid');
  grid.innerHTML = PRESETS.map(
    (p) =>
      `<button type="button" class="preset-btn" data-preset-id="${p.id}" title="${p.description}">` +
      `<div class="preset-btn-top"><strong>${p.shortName}</strong><span class="preset-tag">${p.tag}</span></div>` +
      `<span class="preset-sub">${p.config.aspectTarget === 'card' ? '整卡' : '预览'} ${p.config.aspectRatio.toFixed(3)}</span>` +
      `</button>`,
  ).join('');

  grid.querySelectorAll('.preset-btn').forEach((btn) => {
    btn.addEventListener('click', () => {
      const preset = PRESETS.find((p) => p.id === btn.dataset.presetId);
      if (!preset) return;
      state.abComparing = false;
      state.config = normalizeConfig({ ...preset.config });
      saveDraft();
      render();
      toast(`已切换预设：${preset.name}`);
    });
  });

  // Grid presets select
  $('grid-preset').innerHTML = GRID_PRESETS.map((g) => `<option value="${g.id}">${g.label}</option>`).join('');

  // Backdrops select
  $('backdrop-select').innerHTML = BACKDROPS.map((b) => `<option value="${b.id}">${b.label}</option>`).join('');

  // Sim resolutions select
  $('sim-resolution').innerHTML = SIM_RESOLUTIONS.map((r) => `<option value="${r.id}">${r.label}</option>`).join('');
}

function bindEvents() {
  // Numeric config sliders + inputs
  for (const key of NUMERIC_CONFIG_KEYS) {
    const rangeEl = $(`${key}-range`);
    const numEl = $(`${key}-num`);
    if (!rangeEl || !numEl) continue;

    rangeEl.addEventListener('input', (e) => {
      const val = Number(e.target.value);
      if (Number.isFinite(val)) updateConfig((cfg) => { cfg[key] = val; });
    });

    numEl.addEventListener('change', (e) => {
      const val = Number(e.target.value);
      if (Number.isFinite(val)) {
        updateConfig((cfg) => { cfg[key] = val; });
      } else {
        render();
      }
    });
  }

  // Ratio tick quick buttons
  document.querySelectorAll('.ratio-ticks button').forEach((btn) => {
    btn.addEventListener('click', () => {
      const r = Number(btn.dataset.ratio);
      if (Number.isFinite(r)) updateConfig((cfg) => { cfg.aspectRatio = r; });
    });
  });

  // Aspect target toggle
  ['target-card', 'target-preview'].forEach((id) => {
    $(id).addEventListener('click', (e) => {
      const target = e.currentTarget.dataset.target;
      updateConfig((cfg) => { cfg.aspectTarget = target; });
    });
  });

  // Summary app count
  ['summary-1', 'summary-2'].forEach((id) => {
    $(id).addEventListener('click', (e) => {
      const count = Number(e.currentTarget.dataset.summary);
      updateConfig((cfg) => { cfg.showSummaryCount = count; });
    });
  });

  // Stage mode
  ['stage-native', 'stage-sim'].forEach((id) => {
    $(id).addEventListener('click', (e) => {
      const stageMode = e.currentTarget.dataset.stage;
      updatePreview((p) => { p.stageMode = stageMode; });
    });
  });

  $('sim-resolution').addEventListener('change', (e) => {
    updatePreview((p) => { p.simResolution = e.target.value; });
  });

  // HUD mode
  document.querySelectorAll('[data-mode]').forEach((btn) => {
    btn.addEventListener('click', (e) => {
      const mode = e.currentTarget.dataset.mode;
      updatePreview((p) => {
        p.mode = mode;
        if (mode === 'OverviewFocused') p.focusWeight = 1.0;
        if (mode === 'OverviewCompact') p.focusWeight = 0.0;
      });
    });
  });

  $('focusWeight-range').addEventListener('input', (e) => {
    const fw = Number(e.target.value);
    if (Number.isFinite(fw)) updatePreview((p) => { p.focusWeight = fw; });
  });

  $('grid-preset').addEventListener('change', (e) => {
    state.selectedId = null;
    updatePreview((p) => { p.gridPreset = e.target.value; });
  });

  $('backdrop-select').addEventListener('change', (e) => {
    updatePreview((p) => { p.backdrop = e.target.value; });
  });

  $('toggle-guides').addEventListener('change', (e) => {
    state.showGuides = e.target.checked;
    saveDraft();
    render();
  });

  // Orientation tip actions
  $('tip-switch-sim').addEventListener('click', () => {
    updatePreview((p) => {
      p.stageMode = 'sim';
      p.simResolution = '1440x2560';
    });
    toast('已切换到 1440×2560 竖屏模拟');
  });

  $('tip-dismiss').addEventListener('click', () => {
    state.tipDismissed = true;
    render();
  });

  // Drawer & floating pill buttons
  const toggleDrawer = () => {
    state.drawerOpen = !state.drawerOpen;
    render();
  };
  const toggleAb = () => {
    state.abComparing = !state.abComparing;
    render();
  };

  $('btn-hide-drawer').addEventListener('click', toggleDrawer);
  $('pill-drawer').addEventListener('click', toggleDrawer);
  $('btn-ab').addEventListener('click', toggleAb);
  $('pill-ab').addEventListener('click', toggleAb);
  $('btn-fullscreen').addEventListener('click', toggleFullscreen);
  $('pill-fullscreen').addEventListener('click', toggleFullscreen);
  $('pill-guides').addEventListener('click', () => {
    state.showGuides = !state.showGuides;
    saveDraft();
    render();
  });

  // Reset / Load / Save / Copy / Export
  $('btn-reset').addEventListener('click', () => {
    state.abComparing = false;
    state.config = { ...DEFAULT_CONFIG };
    saveDraft();
    render();
    toast('已恢复默认黄金比例 (整卡 0.618)');
  });

  $('btn-load-saved').addEventListener('click', () => {
    if (!savedSnapshot) return;
    state.abComparing = false;
    state.config = normalizeConfig(savedSnapshot.config);
    state.preview = { ...state.preview, ...savedSnapshot.preview };
    saveDraft();
    render();
    toast('已载入保存的 final-ratios.json 参数');
  });

  $('btn-save').addEventListener('click', async () => {
    const saveBtn = $('btn-save');
    saveBtn.disabled = true;
    const payloadObj = toPayload(state.config, state.preview);
    try {
      const resp = await fetch('/api/save', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify(payloadObj),
      });
      if (!resp.ok) throw new Error('保存失败，请确认本地 server.py 正在运行');
      const data = await resp.json();
      savedSnapshot = fromPayload(data);
      if (savedSnapshot) {
        savedJsonCompact = compactPayloadString(savedSnapshot.config, savedSnapshot.preview);
      }
      render();
      toast('最终参数已保存到 tools/minimap-tuner/final-ratios.json');
    } catch (err) {
      $('save-status').textContent = err.message;
      $('save-status').className = 'error';
      toast(err.message);
    } finally {
      saveBtn.disabled = false;
    }
  });

  $('btn-copy-cpp').addEventListener('click', async () => {
    try {
      await navigator.clipboard.writeText(generateCppSnippet(state.config));
      toast('已复制 C++ 常量摘要');
    } catch {
      toast('剪贴板受限，请直接选中文本框复制');
    }
  });

  $('btn-copy-json').addEventListener('click', async () => {
    try {
      await navigator.clipboard.writeText(JSON.stringify(toPayload(state.config, state.preview), null, 2));
      toast('已复制完整 JSON 参数');
    } catch {
      toast('剪贴板受限，请使用导出 JSON');
    }
  });

  $('btn-export-json').addEventListener('click', () => {
    const blob = new Blob([`${JSON.stringify(toPayload(state.config, state.preview), null, 2)}\n`], {
      type: 'application/json',
    });
    const url = URL.createObjectURL(blob);
    const a = document.createElement('a');
    a.href = url;
    a.download = 'minimap-ratios.json';
    a.click();
    setTimeout(() => URL.revokeObjectURL(url), 1000);
  });

  // Global keyboard shortcuts (ignored when typing in inputs/selects)
  window.addEventListener('keydown', (e) => {
    const tag = e.target?.tagName;
    if (tag === 'INPUT' || tag === 'SELECT' || tag === 'TEXTAREA') return;
    if (e.metaKey || e.ctrlKey || e.altKey) return;

    if (e.key === 'h' || e.key === 'H') {
      e.preventDefault();
      state.drawerOpen = !state.drawerOpen;
      render();
    } else if (e.key === 'f' || e.key === 'F') {
      e.preventDefault();
      toggleFullscreen();
    } else if (e.code === 'Space') {
      e.preventDefault();
      state.abComparing = !state.abComparing;
      render();
    } else if (e.key === 'g' || e.key === 'G') {
      e.preventDefault();
      state.showGuides = !state.showGuides;
      saveDraft();
      render();
    } else if (e.key === 'ArrowLeft') {
      e.preventDefault();
      moveCardSelection(-1, 0);
    } else if (e.key === 'ArrowRight') {
      e.preventDefault();
      moveCardSelection(1, 0);
    } else if (e.key === 'ArrowUp') {
      e.preventDefault();
      moveCardSelection(0, -1);
    } else if (e.key === 'ArrowDown') {
      e.preventDefault();
      moveCardSelection(0, 1);
    }
  });

  window.addEventListener('resize', () => render());
}

function applyUrlOverrides() {
  const params = new URLSearchParams(window.location.search);
  const presetId = params.get('preset');
  if (presetId) {
    const preset = PRESETS.find((p) => p.id === presetId);
    if (preset) state.config = normalizeConfig({ ...preset.config });
  }
  const mode = params.get('mode');
  if (mode && MAP_MODES.includes(mode)) state.preview.mode = mode;
  const grid = params.get('grid');
  if (grid && GRID_PRESETS.some((g) => g.id === grid)) state.preview.gridPreset = grid;
  const backdrop = params.get('backdrop');
  if (backdrop && BACKDROPS.some((b) => b.id === backdrop)) state.preview.backdrop = backdrop;
  const stage = params.get('stage');
  if (stage === 'native' || stage === 'sim') state.preview.stageMode = stage;
  const simRes = params.get('res');
  if (simRes && SIM_RESOLUTIONS.some((r) => r.id === simRes)) state.preview.simResolution = simRes;
  if (params.get('drawer') === '0') state.drawerOpen = false;
  if (params.get('drawer') === '1') state.drawerOpen = true;
  if (params.get('guides') === '1') state.showGuides = true;
}

function restoreLocalDraft() {
  try {
    const raw = localStorage.getItem(STORAGE_KEY);
    if (!raw) return false;
    const draft = JSON.parse(raw);
    if (!draft || typeof draft !== 'object') return false;
    if (draft.config) state.config = normalizeConfig(draft.config);
    if (draft.preview) {
      state.preview = {
        ...state.preview,
        mode: MAP_MODES.includes(draft.preview.mode) ? draft.preview.mode : state.preview.mode,
        gridPreset: GRID_PRESETS.some((g) => g.id === draft.preview.gridPreset)
          ? draft.preview.gridPreset
          : state.preview.gridPreset,
        backdrop: BACKDROPS.some((b) => b.id === draft.preview.backdrop)
          ? draft.preview.backdrop
          : state.preview.backdrop,
        stageMode: draft.preview.stageMode === 'sim' ? 'sim' : 'native',
        simResolution: SIM_RESOLUTIONS.some((r) => r.id === draft.preview.simResolution)
          ? draft.preview.simResolution
          : state.preview.simResolution,
        focusWeight: clamp(Number(draft.preview.focusWeight ?? 1), 0, 1),
      };
    }
    if (typeof draft.showGuides === 'boolean') state.showGuides = draft.showGuides;
    return true;
  } catch {
    return false;
  }
}

async function bootstrap() {
  populateStaticOptions();
  bindEvents();

  // 1. Synchronous first paint (draft + optional URL query overrides) for zero-flicker startup
  const hadDraft = restoreLocalDraft();
  const hasUrlOverrides = window.location.search.length > 1;
  applyUrlOverrides();
  render();
  requestAnimationFrame(() => document.body.classList.add('ui-ready'));

  // 2. Load saved final-ratios.json from local server in the background
  try {
    const resp = await fetch('/api/saved');
    if (resp.ok) {
      const data = await resp.json();
      const restored = fromPayload(data);
      if (restored) {
        savedSnapshot = restored;
        savedJsonCompact = compactPayloadString(restored.config, restored.preview);
        if (!hadDraft && !hasUrlOverrides) {
          state.config = normalizeConfig(restored.config);
          state.preview = { ...state.preview, ...restored.preview };
        }
        render();
      }
    }
  } catch {
    toast('未检测到本地服务，请用 python3 tools/minimap-tuner/server.py 启动');
  }
}

bootstrap();
