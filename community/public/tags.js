// SPDX-License-Identifier: MIT
// The same tag in several languages is one tag: it is stored under the first word of its row and shown in the visitor's language.
const ROWS = [
  ['かわいい', 'cute', 'kawaii'], ['動物', 'animals', 'animal', 'pets', 'ペット'], ['夜', 'night', 'dark'], ['シンプル', 'simple', 'minimal', 'minimalist'], ['レトロ', 'retro', 'vintage', 'analog', 'analogue'], ['研究室', 'lab', 'science', 'laboratory'], ['グラフ', 'charts', 'chart', 'graph', 'graphs'], ['数字', 'numbers', 'data'], ['レース', 'racing', 'race', 'sport'], ['宇宙', 'space', 'scifi', 'sci-fi'], ['のりもの', 'vehicles', 'trains', 'train', '電車'], ['こども', 'kids', 'children', '子ども', '子供'], ['家族', 'family'], ['あそび', 'play', 'game', 'games', 'ゲーム', '遊び'], ['音', 'sound', 'sounds', 'music'], ['光', 'light', 'lights'], ['アート', 'art'], ['ドット絵', 'pixelart', 'pixel-art', 'pixels', 'pixel'], ['手書き', 'handwriting', 'handwritten'], ['しずか', 'calm', 'quiet', '静か'], ['大きな字', 'bigtext', 'big-text', 'large-print'], ['見やすさ', 'accessible', 'accessibility', 'a11y'], ['ことば', 'languages', 'language', '言葉'], ['時計', 'clock', 'time'], ['タイマー', 'timer'], ['天気', 'weather'], ['予定', 'calendar', 'schedule'], ['おでかけ', 'trips', 'trip', 'travel', 'お出かけ', '旅行'], ['残量', 'range', 'charge'], ['電池', 'battery'], ['充電', 'charging'], ['エンジン', 'engine', 'engines'], ['回転数', 'revs', 'rpm', 'tachometer', 'タコメーター'], ['水温', 'coolant'], ['燃料', 'fuel', 'petrol', 'gasoline', 'ガソリン'], ['燃費', 'mpg', 'fuel-economy', 'fueleconomy'], ['ターボ', 'turbo', 'boost'], ['ディーゼル', 'diesel'], ['ハイブリッド', 'hybrid', 'hybrids'], ['マニュアル', 'manual', 'stickshift', 'stick-shift'], ['エコ運転', 'eco', 'eco-driving', 'エコ'], ['お金', 'money', 'cost'], ['温度', 'temperature', 'temperatures'], ['冬', 'winter', 'cold'], ['夏', 'summer'], ['点検', 'diagnosis', 'diagnostics', 'health'], ['記録', 'log', 'history', 'logger'], ['季節', 'seasonal', 'seasons'], ['クリスマス', 'christmas', 'xmas'], ['お正月', 'newyear', 'new-year'],
];
const KEY = t => String(t).normalize('NFKC').toLowerCase().replace(/\s+/g, '').replace(/[ァ-ヶ]/g, c => String.fromCharCode(c.charCodeAt(0) - 0x60));      // ペット and ぺっと are one word
const FIRST = new Map(ROWS.flatMap(r => r.map(w => [KEY(w), r])));
export const oneTag = t => FIRST.get(KEY(t))?.[0] || t;
export const showTag = (t, lang) => { const r = FIRST.get(KEY(t)); return r && lang !== 'ja' ? r[1] : t; };

// The make of a car, too: 日産 and Nissan are one make, whoever wrote it. What isn't here stays as it was written.
const MAKES = [
  ['日産', 'Nissan', 'ニッサン', '日産自動車'], ['トヨタ', 'Toyota', '豊田'], ['ホンダ', 'Honda', '本田', '本田技研'], ['スズキ', 'Suzuki'], ['ダイハツ', 'Daihatsu'], ['マツダ', 'Mazda'], ['スバル', 'Subaru', '富士重工'], ['三菱', 'Mitsubishi', '三菱自動車'], ['レクサス', 'Lexus'], ['いすゞ', 'Isuzu', 'いすず'], ['日野', 'Hino'], ['光岡', 'Mitsuoka'], ['アキュラ', 'Acura'], ['インフィニティ', 'Infiniti'],
  ['ヒョンデ', 'Hyundai', 'ヒュンダイ', '現代', '현대'], ['キア', 'Kia', '起亜', '기아'], ['ジェネシス', 'Genesis', '제네시스'], ['BYD', 'BYD', '比亜迪', '比亚迪'], ['MG', 'MG'], ['ニーオ', 'NIO', '蔚来'], ['シャオペン', 'XPeng', '小鵬', '小鹏'], ['ジーカー', 'Zeekr', '极氪'], ['ジーリー', 'Geely', '吉利'], ['ウーリン', 'Wuling', '五菱'], ['シャオミ', 'Xiaomi', '小米'], ['タタ', 'Tata'], ['マヒンドラ', 'Mahindra'],
  ['フォルクスワーゲン', 'Volkswagen', 'VW', 'ワーゲン'], ['アウディ', 'Audi'], ['BMW', 'BMW'], ['メルセデス・ベンツ', 'Mercedes-Benz', 'Mercedes', 'Benz', 'メルセデス', 'ベンツ'], ['ミニ', 'MINI'], ['ポルシェ', 'Porsche'], ['オペル', 'Opel'], ['スマート', 'smart'], ['セアト', 'SEAT'], ['クプラ', 'Cupra'], ['シュコダ', 'Škoda'], ['ボルボ', 'Volvo'], ['ポールスター', 'Polestar'],
  ['プジョー', 'Peugeot'], ['シトロエン', 'Citroën'], ['DS', 'DS'], ['ルノー', 'Renault'], ['ダチア', 'Dacia'], ['フィアット', 'Fiat'], ['アバルト', 'Abarth'], ['アルファロメオ', 'Alfa Romeo'], ['ランチア', 'Lancia'], ['フェラーリ', 'Ferrari'], ['マセラティ', 'Maserati'], ['ランボルギーニ', 'Lamborghini'], ['ジャガー', 'Jaguar'], ['ランドローバー', 'Land Rover'], ['ロータス', 'Lotus'],
  ['テスラ', 'Tesla'], ['フォード', 'Ford'], ['シボレー', 'Chevrolet', 'Chevy'], ['GMC', 'GMC'], ['キャデラック', 'Cadillac'], ['ビュイック', 'Buick'], ['ジープ', 'Jeep'], ['ダッジ', 'Dodge'], ['ラム', 'Ram'], ['クライスラー', 'Chrysler'], ['リンカーン', 'Lincoln'], ['リヴィアン', 'Rivian'], ['ルーシッド', 'Lucid'],
];
// In the place of a make where a file is for cars of every make: the official numbers, which the gadget has built in (seeds/cars.json)
const EVERY = ['公式の値', 'Official values'];
const MAKE = t => KEY(t).normalize('NFD').replace(/[\u0300-\u036f\-‐・.]/g, ''), FIRM = new Map(MAKES.flatMap(r => r.map(w => [MAKE(w), r])));
// all names of a make, also as they are typed without accents: for the search
export const makeNames = t => { const r = t === EVERY[0] ? EVERY : FIRM.get(MAKE(t)); return r ? [...new Set([...r, ...r.map(MAKE)])] : t ? [t] : []; };
export const oneMake = t => FIRM.get(MAKE(t))?.[0] || t;
export const showMake = (t, lang) => (t === EVERY[0] ? EVERY : FIRM.get(MAKE(t)))?.[lang === 'ja' ? 0 : 1] || t;
export const makes = lang => MAKES.map(r => r[lang === 'ja' ? 0 : 1]);
// Make and model for a visitor. A model in Japanese letters says nothing to the others: they get the name out of the car's own file, if that is in letters they can read
const KANA = /[\u3040-\u30ff\u3400-\u9fff]/;
export const showCar = (maker, facts, lang) => {
  const make = showMake(maker || '', lang), model = facts?.model || '', name = facts?.name || ''; if (lang === 'ja' || !KANA.test(model) || !name || KANA.test(name)) return [make, model];
  // "VW Golf" of a Volkswagen is the Golf: the make stands in front of it already, whichever of its names the file has
  const w = name.split(' '), head = n => MAKE(w.slice(0, n).join(' ')), own = MAKE(make), n = [3, 2, 1].find(n => w.length > n && (head(n) === own || (FIRM.has(own) && FIRM.get(head(n)) === FIRM.get(own)))) || 0; return [make, w.slice(n).join(' ')];
};
