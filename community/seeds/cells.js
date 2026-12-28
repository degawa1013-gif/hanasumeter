// 96 セルのヒートマップ。論文の図のように: viridis、目盛つきカラーバー、低い 3 つに赤い枠と順位。
// 色は「平均からのずれ」。1 回ごとの読みは 1mV 刻みで踊るので、直近 20 回の平均で見る。
car.refresh = 1;
const N = 96, COL = 12, CW = 19, CH = 18, X0 = 28, Y0 = 36, KEEP = 20;
const VIR = ['#440154', '#482777', '#3e4a89', '#31688e', '#26828e', '#1f9e89', '#35b779', '#6ece58', '#b5de2b', '#fde725'].map(h => [1, 3, 5].map(i => parseInt(h.slice(i, i + 2), 16)));
const viridis = u => { const p = Math.max(0, Math.min(1, u)) * 9, i = Math.min(8, Math.floor(p)), k = p - i; return 'rgb(' + VIR[i].map((a, j) => Math.round(a + (VIR[i + 1][j] - a) * k)).join() + ')'; };
const bar = new OffscreenCanvas(10, 144), B = bar.getContext('2d');
for (let y = 0; y < 144; y++) { B.fillStyle = viridis(1 - y / 143); B.fillRect(0, y, 10, 1); }
let runs = [], lastKey = '';
const signed = (v, d = 1) => (v < 0 ? '−' : '+') + Math.abs(v).toFixed(d);

function draw() {
  const hour = new Date().getHours(), night = hour >= 18 || hour < 6;
  const PAPER = night ? '#0e0f12' : '#fbfaf6', INK = night ? '#d9d6cc' : '#1a1a1a', SUB = night ? '#9a978d' : '#5d5b55', RED = night ? '#ff5a4d' : '#d4001a';
  const T = (s, x, y, font, color, align = 'left') => { ctx.font = font; ctx.fillStyle = color; ctx.textAlign = align; ctx.fillText(s, x, y); };
  ctx.fillStyle = PAPER; ctx.fillRect(0, 0, 320, 240); ctx.textBaseline = 'alphabetic'; ctx.fontVariantNumeric = 'tabular-nums';

  const mv = car.cellMv, key = mv.join();
  if (mv.length === N && key !== lastKey) { const m = sci.stats(mv).mean; runs.push(mv.map(v => v - m)); if (runs.length > KEEP) runs.shift(); lastKey = key; }
  const have = runs.length > 0 && mv.length === N;
  T('セル電圧  平均からのずれ', 8, 16, 'bold 15px Arial', INK);
  T(!have ? '' : !car.live ? '最後に読めた値' : `${runs.length} 回平均`, 312, 16, '13px Arial', SUB, 'right');

  // 軸
  for (let c = 0; c < COL; c++) T(c + 1, X0 + c * CW + CW / 2, 32, '12px Arial', SUB, 'center');
  for (let r = 0; r < 8; r++) T(r * COL + 1, X0 - 5, Y0 + r * CH + 13, '12px Arial', SUB, 'right');
  ctx.strokeStyle = INK; ctx.lineWidth = 1; ctx.strokeRect(X0 - 0.5, Y0 - 0.5, COL * CW + 1, 8 * CH + 1);
  if (!have) { T('まだ読めていません', X0 + COL * CW / 2, Y0 + 66, '18px sans-serif', INK, 'center'); T('車のスイッチが入ると測りはじめます', X0 + COL * CW / 2, Y0 + 90, '13px sans-serif', SUB, 'center'); return; }

  const dev = Array.from({ length: N }, (_, i) => { let s = 0; for (const r of runs) s += r[i]; return s / runs.length; });
  const lim = Math.max(5, Math.ceil(Math.max(...dev.map(Math.abs)) / 5) * 5);                       // ±5 mV より狭い差は大げさに見せない
  dev.forEach((d, i) => { ctx.fillStyle = viridis((d + lim) / (2 * lim)); ctx.fillRect(X0 + (i % COL) * CW, Y0 + Math.floor(i / COL) * CH, CW - 1, CH - 1); });

  // カラーバー
  ctx.drawImage(bar, 266, Y0); ctx.strokeStyle = INK; ctx.strokeRect(265.5, Y0 - 0.5, 11, 145);
  [lim, lim / 2, 0, -lim / 2, -lim].forEach((v, i) => { const y = Y0 + i * 36; ctx.fillStyle = INK; ctx.fillRect(277, Math.min(y, Y0 + 143), 4, 1); T(v === 0 ? '0' : signed(v, v % 1 ? 1 : 0), 284, y + (i === 0 ? 8 : i === 4 ? 1 : 4), '12px Arial', INK); });
  T('mV', 312, 32, '12px Arial', SUB, 'right');

  // 低い 3 つ
  const low = dev.map((d, i) => [d, i]).sort((a, b) => a[0] - b[0]).slice(0, 3), st = sci.stats(mv);
  low.forEach(([d, i], k) => {
    const x = X0 + (i % COL) * CW, y = Y0 + Math.floor(i / COL) * CH;
    ctx.strokeStyle = RED; ctx.lineWidth = 2; ctx.strokeRect(x - 0.5, y - 0.5, CW, CH);
    T(k + 1, x + CW / 2 - 0.5, y + 13, 'bold 13px Arial', '#ffffff', 'center');
    const ly = 198 + k * 18;
    T(`${k + 1}`, 14, ly, 'bold 14px Arial', RED); T(`${i + 1}番`, 66, ly, 'bold 15px Arial', INK, 'right');
    T(`${(mv[i] / 1000).toFixed(3)} V`, 128, ly, '14px Arial', INK, 'right'); T(`${signed(d)}`, 172, ly, 'bold 14px Arial', RED, 'right');
  });
  ctx.fillStyle = SUB; ctx.fillRect(184, 186, 1, 50);
  [['平均', (st.mean / 1000).toFixed(3) + ' V'], ['ばらつき σ', st.std.toFixed(1) + ' mV'], ['最大−最小', (st.max - st.min).toFixed(0) + ' mV']].forEach(([a, b], k) => { T(a, 194, 198 + k * 18, '13px Arial', SUB); T(b, 312, 198 + k * 18, '14px Arial', INK, 'right'); });
}
