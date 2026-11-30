// Renders mock LCD screens for the media center from the project's own font, palette and picture data.
// Usage: node tools/render_screens.js . docs/screens
const fs = require('fs'), zlib = require('zlib'), path = require('path');
const [,, srcDir, outDir] = process.argv;
fs.mkdirSync(outDir, { recursive: true });

// ---- font: Font_16x24_h.h  (24 uint16 per glyph, glyph index = code - 0x20, bit i = pixel i from the left)
const fontTxt = fs.readFileSync(path.join(srcDir, 'Font_16x24_h.h'), 'utf8').replace(/\/\*[\s\S]*?\*\//g, '');
const FONT = (fontTxt.match(/0x[0-9A-Fa-f]{4}/g) || []).map(h => parseInt(h, 16));
console.log('font shorts', FONT.length, 'glyphs', FONT.length / 24);

// ---- pictures: C string literals with octal escapes, RGB565 little endian, 150x150
function parsePic(file) {
  const t = fs.readFileSync(path.join(srcDir, file), 'latin1');
  const body = t.slice(t.indexOf('=') + 1);
  const bytes = [];
  const re = /"((?:[^"\\]|\\.)*)"/g; let m;
  while ((m = re.exec(body))) {
    const s = m[1];
    for (let i = 0; i < s.length; i++) {
      const c = s[i];
      if (c !== '\\') { bytes.push(s.charCodeAt(i) & 255); continue; }
      const n = s[++i];
      if (/[0-7]/.test(n)) { let o = n; while (o.length < 3 && /[0-7]/.test(s[i + 1] || '')) o += s[++i]; bytes.push(parseInt(o, 8) & 255); }
      else if (n === 'x') { let h = ''; while (/[0-9a-fA-F]/.test(s[i + 1] || '')) h += s[++i]; bytes.push(parseInt(h, 16) & 255); }
      else bytes.push({ n: 10, t: 9, r: 13, a: 7, b: 8, f: 12, v: 11, '\\': 92, '"': 34, "'": 39, '?': 63 }[n]);
    }
  }
  return bytes;
}

// ---- palette (y2k.h), RGB565 -> RGB
const rgb565 = v => [((v >> 11) & 31) * 255 / 31 | 0, ((v >> 5) & 63) * 255 / 63 | 0, (v & 31) * 255 / 31 | 0];
const C = { BubbleBg: 0xFE1C, HotPink: 0xFB56, DeepPurple: 0x310C, Lime: 0xB788, BabyBlue: 0x869F, Lavender: 0xC51F, White: 0xFFFF };
const G = { HEART: 0x90, STAR: 0x91, FLOWER: 0x92, NOTE: 0x93, SPARKLE: 0x94, HEART_O: 0x95, SMILEY: 0x96, SQUARE: 0x83 };

class Lcd {
  constructor() { this.px = new Uint16Array(320 * 240); this.fg = C.White; this.bg = 0; }
  setBack(c) { this.bg = c; } setText(c) { this.fg = c; }
  clear(c) { this.px.fill(c); }
  put(x, y, c) { if (x >= 0 && x < 320 && y >= 0 && y < 240) this.px[y * 320 + x] = c; }
  ch(ln, col, code) {
    const g = (code - 32) * 24;
    for (let j = 0; j < 24; j++) { const bits = FONT[g + j] | 0; for (let i = 0; i < 16; i++) this.put(col * 16 + i, ln * 24 + j, (bits >> i) & 1 ? this.fg : this.bg); }
  }
  str(ln, col, s) { for (const c of s) this.ch(ln, col++, c.charCodeAt(0)); }
  bar(x, y, w, h, val) { val = (val * w) >> 10; for (let i = 0; i < h; i++) for (let j = 0; j < w; j++) this.put(x + j, y + i, j >= val ? this.bg : this.fg); }
  bitmap(x, y, w, h, bytes, flip) {
    for (let r = 0; r < h; r++) for (let c = 0; c < w; c++) {
      const sr = flip ? h - 1 - r : r, i = (sr * w + c) * 2;
      this.put(x + c, y + r, bytes[i] | (bytes[i + 1] << 8));
    }
  }
}
// strings are written with \xNN style codes like the C source; turn them into real char codes
const S = s => s.replace(/\\x([0-9a-f]{2})/gi, (_, h) => String.fromCharCode(parseInt(h, 16)));

// ---- helpers mirrored from main.c / y2k.h
function glyphRow(l, ln, off) {
  l.setBack(C.BubbleBg);
  for (let c = 0; c < 20; c++) {
    if (c & 1) l.ch(ln, c, 32);
    else { const f = ((c >> 1) + off) & 1; l.setText(f ? C.BabyBlue : C.HotPink); l.ch(ln, c, f ? G.FLOWER : G.HEART); }
  }
}
function prettyRow(l, ln, bg, fg, text) { l.setBack(bg); l.setText(fg); l.str(ln, 0, S(text)); l.setBack(C.BubbleBg); l.setText(C.DeepPurple); }
function template(l) {
  l.clear(C.BubbleBg);
  prettyRow(l, 0, C.DeepPurple, C.Lime, '  \\x90 COE718 DEMO \\x90   ');
  prettyRow(l, 1, C.DeepPurple, C.HotPink, '  \\x92 media center \\x92  ');
  l.setBack(C.BubbleBg); l.setText(C.DeepPurple);
}
function menu(l, sel, opts) {
  opts.forEach((o, i) => { l.setBack(i === sel ? C.HotPink : C.BubbleBg); l.str(4 + i, 0, S(o)); });
  l.setBack(C.BubbleBg);
}
const HOME = ['\\x90 Pretty Pics \\x90     ', '\\x92 Jam Session \\x93     ', '\\x95 Doodle Time \\x94     ', '\\x91 Play Time \\x90       '];
const GAMES = ['\\x91 Snake \\x90           ', '\\x92 Crossy Road \\x90     ', '\\x95 Back \\x94            '];

const screens = {};
const mk = (name, fn) => { const l = new Lcd(); fn(l); screens[name] = l; return l; };

mk('home', l => { template(l); glyphRow(l, 2, 0); glyphRow(l, 8, 1); prettyRow(l, 9, C.Lavender, C.DeepPurple, ' \\x90 pick your fave \\x90 '); l.setBack(C.BubbleBg); l.setText(C.DeepPurple); menu(l, 0, HOME); });

const pics = ['Pic1_Anime.c', 'Pic2_Y2K.c', 'Pic3_Dino.c', 'Pic4_Yellow.c'].map(parsePic);
pics.forEach(p => console.log('pic bytes', p.length));
const FLIP = process.env.FLIP !== '0';   // picture rows are stored bottom-first, so flip to show them upright
pics.forEach((p, i) => mk('gallery-' + (i + 1), l => {
  template(l); prettyRow(l, 1, C.DeepPurple, C.HotPink, '  \\x90 Pretty Pics \\x90   ');
  l.bitmap(85, 50, 150, 150, p, FLIP);
  l.setText(C.DeepPurple);
  prettyRow(l, 9, C.Lavender, C.DeepPurple, `  \\x90 ${i + 1}/4  browse \\x90   `);
}));

mk('jam-session', l => {
  template(l); prettyRow(l, 1, C.DeepPurple, C.HotPink, '  \\x93 Jam Session \\x93   '); glyphRow(l, 2, 0);
  const level = 16, pct = Math.floor(level * 100 / 32);
  l.setBack(C.BubbleBg); l.setText(C.DeepPurple); l.str(3, 1, S('\\x93 Volume: ' + String(pct).padStart(3) + '%  '));
  l.setBack(C.White); l.setText(C.HotPink); l.bar(20, 98, 280, 16, Math.floor(level * 1024 / 32));
  l.setBack(C.BubbleBg); l.setText(C.DeepPurple);
  l.str(5, 0, S('\\x93 jamming from PC \\x93 ')); l.str(7, 0, S('  \\x90 INT0 to exit \\x90  ')); glyphRow(l, 8, 1);
});

mk('doodle-time', l => {
  l.clear(C.BubbleBg); l.setBack(C.BubbleBg); glyphRow(l, 0, 0); glyphRow(l, 9, 1); l.setText(C.HotPink);
  for (let i = 1; i < 9; i++) { l.ch(i, 0, G.HEART); l.ch(i, 19, G.HEART); }
  l.setBack(C.DeepPurple); l.setText(C.Lime); l.str(0, 3, S('\\x92 Doodle Time \\x92')); l.setBack(C.BubbleBg);
  l.setBack(C.BubbleBg); l.setText(C.DeepPurple); l.str(1, 2, 'PEN DOWN');
  // an example doodle: ink cells (filled pink blocks), cursor at the end of the stroke
  const ink = [[3,6],[3,7],[3,11],[3,12],[4,5],[4,6],[4,7],[4,8],[4,9],[4,10],[4,11],[4,12],[4,13],[5,5],[5,6],[5,7],[5,8],[5,9],[5,10],[5,11],[5,12],[5,13],[6,6],[6,7],[6,8],[6,9],[6,10],[6,11],[6,12],[7,7],[7,8],[7,9],[7,10],[7,11],[8,8],[8,9],[8,10]];
  ink.forEach(([r, c]) => { l.setBack(C.HotPink); l.setText(C.HotPink); l.ch(r, c, 32); });
  l.setBack(C.BubbleBg); l.setText(C.DeepPurple); l.ch(8, 11, G.HEART);
});

mk('play-time', l => { template(l); prettyRow(l, 1, C.DeepPurple, C.HotPink, '   \\x91 Play Time \\x91    '); glyphRow(l, 2, 1); glyphRow(l, 8, 0); prettyRow(l, 9, C.Lavender, C.DeepPurple, ' \\x90 choose a game \\x90  '); l.setBack(C.BubbleBg); l.setText(C.DeepPurple); menu(l, 0, GAMES); });

mk('pre-game', l => {
  l.clear(C.BubbleBg); l.setBack(C.BubbleBg); glyphRow(l, 0, 0); l.setText(C.DeepPurple);
  l.str(2, 0, S('\\x90 Move Joystick')); l.str(3, 0, S('  to start \\x90')); glyphRow(l, 9, 1);
});

function frame(l) { glyphRow(l, 0, 0); glyphRow(l, 9, 1); l.setBack(C.BubbleBg); l.setText(C.HotPink); for (let i = 1; i < 9; i++) { l.ch(i, 0, G.HEART); l.ch(i, 19, G.HEART); } }
mk('snake', l => {
  l.clear(C.BubbleBg); frame(l);
  l.setText(C.HotPink); [[4,8],[4,9],[4,10],[4,11],[4,12]].forEach(([r, c]) => l.ch(r, c, G.SQUARE));  // head at col 12, heading right
  l.setText(C.DeepPurple); l.ch(6, 15, G.STAR);
});
mk('crossy-road', l => {
  l.clear(C.BubbleBg); glyphRow(l, 0, 0); glyphRow(l, 9, 1);
  l.setText(C.HotPink); l.setBack(C.BubbleBg); for (let i = 1; i < 9; i++) { l.ch(i, 0, G.HEART); l.ch(i, 19, G.HEART); }
  [3, 5, 7].forEach(r => { l.setBack(C.Lavender); for (let c = 1; c < 19; c++) l.ch(r, c, 32); });
  const cars = [[3,5,0],[3,13,0],[5,12,1],[5,4,1],[7,7,0],[7,17,0]];   // positions a few ticks into the game
  cars.forEach(([r, c], i) => { l.setBack([3,5,7].includes(r) ? C.Lavender : C.BubbleBg); l.setText(i & 1 ? C.BabyBlue : C.HotPink); l.ch(r, c, i & 2 ? G.STAR : G.HEART); });
  l.setBack(C.BubbleBg); l.setText(C.DeepPurple); l.ch(6, 10, G.SMILEY);
});
mk('score', l => {
  l.clear(C.BubbleBg); l.setBack(C.BubbleBg); glyphRow(l, 0, 0); l.setText(C.DeepPurple);
  l.str(3, 0, S('\\x91 Score:')); l.str(3, 9, '4'); l.str(5, 0, S('\\x90 UP to Restart')); l.str(6, 0, S('\\x90 Down to Exit')); glyphRow(l, 9, 1);
});

// ---- PNG writer (RGB, scaled nearest-neighbour)
const crcT = new Int32Array(256).map((_, n) => { let c = n; for (let k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320 ^ (c >>> 1) : c >>> 1; return c; });
const crc = b => { let c = -1; for (const x of b) c = crcT[(c ^ x) & 255] ^ (c >>> 8); return (c ^ -1) >>> 0; };
const chunk = (t, d) => { const len = Buffer.alloc(4); len.writeUInt32BE(d.length); const td = Buffer.concat([Buffer.from(t), d]); const cr = Buffer.alloc(4); cr.writeUInt32BE(crc(td)); return Buffer.concat([len, td, cr]); };
function png(w, h, rgb) {
  const raw = Buffer.alloc((w * 3 + 1) * h);
  for (let y = 0; y < h; y++) { raw[y * (w * 3 + 1)] = 0; rgb.copy(raw, y * (w * 3 + 1) + 1, y * w * 3, (y + 1) * w * 3); }
  const ihdr = Buffer.alloc(13); ihdr.writeUInt32BE(w, 0); ihdr.writeUInt32BE(h, 4); ihdr[8] = 8; ihdr[9] = 2;
  return Buffer.concat([Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]), chunk('IHDR', ihdr), chunk('IDAT', zlib.deflateSync(raw, { level: 9 })), chunk('IEND', Buffer.alloc(0))]);
}
function toRgb(l, scale) {
  const W = 320 * scale, H = 240 * scale, out = Buffer.alloc(W * H * 3);
  for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) { const [r, g, b] = rgb565(l.px[((y / scale) | 0) * 320 + ((x / scale) | 0)]); const o = (y * W + x) * 3; out[o] = r; out[o + 1] = g; out[o + 2] = b; }
  return { W, H, out };
}
const SCALE = 2;
for (const [name, l] of Object.entries(screens)) { const { W, H, out } = toRgb(l, SCALE); fs.writeFileSync(path.join(outDir, name + '.png'), png(W, H, out)); }
// gallery montage 2x2
{
  const names = ['gallery-1', 'gallery-2', 'gallery-3', 'gallery-4'], gap = 12, W = 320 * 2 + gap, H = 240 * 2 + gap;
  const out = Buffer.alloc(W * H * 3, 255);
  names.forEach((n, i) => { const { W: w, out: o } = toRgb(screens[n], 1); const ox = (i % 2) * (320 + gap), oy = ((i / 2) | 0) * (240 + gap);
    for (let y = 0; y < 240; y++) o.copy(out, ((oy + y) * W + ox) * 3, y * w * 3, (y + 1) * w * 3); });
  fs.writeFileSync(path.join(outDir, 'gallery-all.png'), png(W, H, out));
}
console.log('done', Object.keys(screens).join(' '));
