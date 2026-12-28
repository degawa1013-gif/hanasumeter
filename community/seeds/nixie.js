// ニキシー管の時計。時刻が主役、下に電池残量を小さく。
const BG = '#070504', GLASS = '#120c08', EDGE = '#3a2616', GLOW = '#ff7a1a', HOT = '#ffc07a', DIMGLYPH = 'rgba(255,122,26,0.07)';
const FONT = '700 150px "Barlow Condensed", sans-serif';
const TW = 64, TH = 132, TY = 34, GAP = 10, PAIR = 26;
const total = 4 * TW + 2 * GAP + PAIR + GAP;        // 2 tubes, colon, 2 tubes
const X0 = (320 - (4 * TW + GAP * 2 + PAIR)) / 2;

// 各管の左端 x
const XS = [X0, X0 + TW + GAP, X0 + 2 * TW + 2 * GAP + PAIR, X0 + 3 * TW + 3 * GAP + PAIR];

function tube(x, digit) {
  // ガラス管
  ctx.save();
  ctx.beginPath(); ctx.roundRect(x, TY, TW, TH, 30);
  const g = ctx.createLinearGradient(x, 0, x + TW, 0);
  g.addColorStop(0, '#0d0907'); g.addColorStop(0.5, GLASS); g.addColorStop(1, '#0d0907');
  ctx.fillStyle = g; ctx.fill();
  ctx.strokeStyle = EDGE; ctx.lineWidth = 1.5; ctx.stroke();
  ctx.clip();
  // 奥の電極（うっすら見える8の形）
  ctx.font = FONT; ctx.textAlign = 'center'; ctx.textBaseline = 'middle';
  ctx.fillStyle = DIMGLYPH;
  ctx.fillText('8', x + TW / 2, TY + TH / 2 + 2);
  // 光る数字：外側のにじみ、中心の白っぽい芯
  const cx = x + TW / 2, cy = TY + TH / 2 + 2;
  ctx.shadowColor = GLOW; ctx.shadowBlur = 22;
  ctx.fillStyle = GLOW;
  ctx.fillText(digit, cx, cy);
  ctx.shadowBlur = 6; ctx.shadowColor = HOT;
  ctx.fillStyle = HOT;
  ctx.fillText(digit, cx, cy);
  ctx.restore();
  // 管の上下の光の反射
  ctx.save();
  ctx.beginPath(); ctx.roundRect(x + 6, TY + 10, 8, TH - 20, 4);
  ctx.fillStyle = 'rgba(255,200,140,0.06)'; ctx.fill();
  ctx.restore();
}

function colon(x) {
  const cy = TY + TH / 2;
  ctx.save();
  ctx.shadowColor = GLOW; ctx.shadowBlur = 16; ctx.fillStyle = HOT;
  for (const dy of [-22, 22]) { ctx.beginPath(); ctx.arc(x, cy + dy, 5, 0, Math.PI * 2); ctx.fill(); }
  ctx.restore();
}

const num = v => (typeof v === 'number' && !isNaN(v)) ? Math.round(v) : null;

function draw() {
  ctx.fillStyle = BG; ctx.fillRect(0, 0, 320, 240);
  const now = new Date();
  const hh = String(now.getHours()).padStart(2, '0');
  const mm = String(now.getMinutes()).padStart(2, '0');
  const d = [hh[0], hh[1], mm[0], mm[1]];
  for (let i = 0; i < 4; i++) tube(XS[i], d[i]);
  colon(XS[1] + TW + (XS[2] - XS[1] - TW) / 2);

  // 下に電池残量（小さく）
  const soc = num(car.soc);
  ctx.save();
  ctx.font = '600 15px sans-serif'; ctx.textAlign = 'center'; ctx.textBaseline = 'middle';
  ctx.fillStyle = 'rgba(255,170,90,0.75)';
  ctx.fillText('電池 ' + (soc === null ? '--' : soc) + ' %', 160, 210);
  ctx.restore();
}
