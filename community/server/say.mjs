// SPDX-License-Identifier: MIT
// What the server says when it refuses, with a code for programs, and what it tells the operators.
// Three voices: to people in Japanese, to programs and assistants in English (which field, which line, what to do about it), and, where that is no way to talk to a person, to people in English
export const WORDS = {
  not_json: ['送られた内容を読めませんでした', 'The body is not JSON, or it is too large', 'What was sent could not be read'],
  not_here: ['見つかりませんでした', 'Not found'],
  no_such_way: ['そのやり方はありません', 'This address does not take that method', 'That is not possible here'],
  login: ['ログインか投稿キーが要ります', 'This needs a signed-in browser or a key (Authorization: Bearer hana_…). Ask the person for theirs: they make it on their page, under Account. Open a new account (POST /api/key) only if they ask you to', 'Please sign in first'],
  bad_key: ['この投稿キーは使えません。消されたか、写し間違いです', 'This key does not work: revoked or mistyped', 'This key does not work. It was taken away or mistyped'],
  other_site: ['ほかのサイトからの操作は受け付けません', 'Requests from other sites are refused'],
  name: ['先に呼び名を決めてください（1〜20 文字。絵文字だけではなく、文字か数字を 1 つは入れてください）', 'name: choose a name first (1 to 20 characters, at least one letter or digit)', 'Please choose a name first (1 to 20 characters, at least one letter or digit: emoji alone don’t do)'],
  name_taken: ['この呼び名は使えません', 'This name is reserved'],
  words: ['この言葉は使えません', 'Please choose other words'],
  other_account: ['この端末は、いま別の呼び名で入っています', 'This browser is signed in as somebody else. Send "leave": true to change', 'This browser is signed in as somebody else'],
  full: ['置き場がいっぱいです。運営が場所を空けるまで、少しお待ちください', 'The store is full. Please wait until an operator has made room'],
  terms: ['利用規約への同意が要ります', 'agree: the person has to accept the rules (/terms) first; ask them, then send "agree": true', 'Please accept the terms first'],
  blocked: ['このアカウントは止められています', 'This account is blocked'],
  not_yours: ['直せるのは投稿した人だけです', 'Only the person who posted it can do that'],
  own: ['自分自身や自分の画面にはできません', 'Not for yourself or your own things'],
  too_fast: ['続けて届きすぎています。少し待ってからもう一度（同じネットワークのほかの人の分も数えます）', 'Too many requests from this address. Wait and try again', 'A lot has come from your network just now (others in it count, too). Please wait a little and try again'],
  too_much: ['同じネットワークからの、きょうの分がいっぱいです。あすまた試してください', 'This address has brought enough for today. Try again tomorrow', 'That was all for today from your network (others in it count, too). Please try again tomorrow'],
  closed: ['いまは、投稿と、一覧に載っているものの変更を受け付けていません。一覧から外すことと消すことは、いつでもできます', 'Posting is closed at the moment, and so are changes of what is in the lists. Taking it out of the lists or deleting it always works'],
  comments_off: ['いまはコメントを受け付けていません', 'Comments are closed at the moment'],
  code_missing: ['プログラムがありません', 'code: the program is missing', 'There is no program'],
  code_big: ['プログラムは 96 KB までです', 'code: at most 96 KB', 'A program may have 96 KB at most'],
  syntax: ['プログラムの書き方がこわれています。何行目の何がいけないかを添えてあります', 'code: this is not JavaScript the gadget could read; line and detail say where and why', 'There is a mistake in the program'],
  field: ['選べる値ではありません', 'One value is none of those that are allowed; field, got and allowed say which', 'One value is not among those you can choose'],
  code_ctx: ['画面を描くプログラムではないようです（ctx を使っていません）', 'code: this does not draw a screen (it never uses ctx)', 'This does not seem to be a screen: it draws nothing (it never uses ctx)'],
  title: ['画面の名前を付けてください', 'title: give the screen a name', 'Please give it a name'],
  poster: ['絵は PNG か JPEG（180 KB まで）にしてください', 'poster: a data: URL of a PNG or JPEG, at most 180 KB', 'The picture has to be a PNG or JPEG of at most 180 KB'],
  sample: ['見本の値は JSON（4000 文字まで）にしてください。例: {"weather": {"temp": 8}}', 'sample: a JSON object of at most 4000 characters, for example {"weather": {"temp": 8}}', 'The example values have to be JSON, at most 4000 characters. For example {"weather": {"temp": 8}}'],
  parent: ['もとの画面が見つかりません', 'parent: there is no such screen', 'The original can’t be found'],
  twin: ['同じものが、もう投稿されています', 'The same has been posted already', 'The same thing has been posted already'],
  twin_wish: ['同じ願いが、もうあります', 'The same wish has been made already; url says where', 'This wish is there already'],
  private: ['個人的な情報らしきものが入っています。消すか、問題ないことを確かめてください', 'This seems to contain something private. Remove it, or ask the person and send "sure": true', 'This seems to contain something private. Take it out, or make sure that it is fine'],
  car_file: ['車ファイルを読めませんでした。何行目の何がいけないかを添えてあります', 'code: this is not a car file the gadget could use; line and detail say why', 'The car file can’t be used'],
  car_gone: ['この車のファイルは、もうここにありません。車を選び直してください', 'for: there is no such car file here. petrol, hybrid, electric (without a file) or the id of a car file', 'This car file is not here any more. Please choose your car again'],
  maker: ['メーカー名と車名を書いてください', 'maker and model: say which car it is', 'Please say which make and model it is'],
  empty: ['言葉を書いてください', 'text: write something', 'Please write something'],
  links: ['リンクは書けません', 'Links are not allowed; field says where one stands', 'Links are not allowed here'],
  bad_code: ['このコードは使えません。写し間違いか、作り直す前のコードです', 'This does not open an account. It was mistyped, or a newer one has taken its place'],
  code_old: ['このリンクは使用済みか、期限切れです', 'This link has been used or is too old'],
  code_typo: ['写し間違いか、途中で切れています。控えのコードは、hana_ のあとに 24 文字です。0、1、i、l、o は出てきません', 'code: neither a link nor a paper code (hana_ and 24 letters)', 'That looks mistyped or cut short. What you wrote down begins with hana_, and 24 letters and digits follow. 0, 1, i, l and o are never among them'],
  passkey: ['パスキーを確かめられませんでした', 'The passkey could not be verified'],
  last_key: ['いま使っている端末は、ログアウトから外してください', 'To remove this device, sign out instead'],
  admin: ['運営だけの場所です', 'Operators only'],
  admin_key: ['この鍵はちがいます', 'This key is wrong'],
  no_admin_key: ['いまは ADMIN_KEY がありません。npx wrangler secret put ADMIN_KEY で新しく決めると、開けられます（自分のコンピューターなら、ADMIN_KEY=... を付けて起動）', 'There is no ADMIN_KEY at the moment. Set a new one with: npx wrangler secret put ADMIN_KEY (on a computer of your own: start it with ADMIN_KEY=...)'],
  by_hand: ['運営のアカウントでは、これは Muse の鍵ではできません。ブラウザで行ってください', 'With an operator’s account this can’t be done with a key: the person has to do it in their browser', 'With an operator’s account this can’t be done with a key. Please do it in your browser'],
  weak_key: ['ADMIN_KEY が短すぎて、だれかに当てられてしまいます。npx wrangler secret put ADMIN_KEY で、12 文字以上のでたらめな文字に決め直してください', 'ADMIN_KEY is so short that somebody could guess it. Set another one with npx wrangler secret put ADMIN_KEY: at least 12 signs, at random'],
  secret: ['いまは、新しいアカウントを作れません。このサイトの SECRET が、前と違うものになっています。運営の方へ: 前と同じ文字を npx wrangler secret put SECRET で入れ直せば、みんなが元のアカウントに戻れます（分からないときは README の「元に戻す手順」）', 'No new accounts at the moment: the SECRET of this site is another one than before. For its operator: put the old text in again (npx wrangler secret put SECRET), and everybody is back in their account. If it can’t be found: README, “The way back”'],
  in_person: ['これは、鍵ではできません。ブラウザで行ってください', 'This can’t be done with a key: the person has to do it in their browser', 'This can’t be done with a key. Please do it in your browser'],
  backup_key: ['これは控えを取るためだけの鍵です', 'This key is good for backups only'],
  operator: ['運営のアカウントです。先に、運営から外してください', 'This is an operator’s account. Take the role from it first'],
  why: ['理由を選んでください', 'why: say what is wrong', 'Please choose what is wrong'],
  too_many: ['これ以上は作れません。古いものを消してください', 'Too many already. Delete an old one first'],
  moved_on: ['見ている間に、作者が中身を変えました。もう一度見てください', 'The maker has changed it while you were looking. Look again'],
  unblock_first: ['この人は止めてあります。先に、止めたのを解いてください', 'The maker is blocked. Unblock them first'],
  block_first: ['この人は止めてありません。先に、この人を止めてください', 'This person is not blocked. Block them first'],
  behind: ['先に別の変更が入っています。新しい版を読んでからもう一度', 'Somebody changed it in the meantime. Read the newest version first', 'Something else was changed in the meantime. Please look at the newest version first'],
  on_view: ['いま見えている版は消せません。新しい版を出すか、投稿を消してください', 'This is the version on view: post a new one first, or delete the whole post'],
  broke: ['サーバーで問題が起きました。少し待ってからもう一度', 'Something broke on the server. Try again in a while'],
};
// where it is, as the pages call it
const FIELDS = { title: ['名前', 'Name'], wish: ['頼んだ言葉', 'What you asked for'], wishes: ['頼んだ順番', 'What was asked, in order'], about: ['説明', 'About'], alt: ['ほかの言葉での訳', 'Translation'], note: ['変えたところ', 'What changed'], source: ['参考にした公開データ', 'Public data used'], power: ['動力', 'Runs on'], status: ['どこまでできたか', 'How far did you get?'], licence: ['ライセンス', 'Licence'], scene: ['車のようす', 'The car is'] };
export const say = (code, lang, person, { field } = {}) => { const [ja, en, plain = en] = WORDS[code] || [code, code], f = FIELDS[field]; return lang === 'ja' ? ja + (f ? `（${f[0]}）` : '') : person ? plain + (f ? ` (${f[1]})` : '') : en; };
export const langOf = request => { const l = request.headers.get('x-lang') || request.headers.get('accept-language') || ''; return /^\s*ja/i.test(l) ? 'ja' : 'en'; };
// only the site's own pages send x-lang: behind them sits a person
export const isPerson = request => request.headers.has('x-lang');

// ---- the line that goes to NOTIFY_URL, and why copies are late ----
// That address is another company's as often as not, and the privacy page promises that nobody else gets anything: so it says what waits and where to look, and never a word of anybody
const THING = { post: ['投稿', 'a post'], comment: ['コメント', 'a comment'], person: ['人', 'a person'] };
const REASON = { private: ['個人の情報', 'private data'], rights: ['権利', 'rights'], offensive: ['ひどい内容', 'offensive'], spam: ['宣伝・いたずら', 'advertising or nonsense'], danger: ['危ない', 'dangerous'], broken: ['動かない', 'does not work'], other: ['そのほか', 'something else'] };
const NOTES = {
  waits: [() => '確認待ちの投稿があります', () => 'A post waits for a look'], comment: [() => '確認待ちのコメントがあります', () => 'A comment waits for a look'],
  report: [o => `通報: ${REASON[o.why][0]}（${THING[o.kind][0]}）${o.up ? '（自動では止めていません）' : ''}`, o => `Report: ${REASON[o.why][1]} (${THING[o.kind][1]})${o.up ? '. It has not been taken down by itself' : ''}`],
  room: [o => `置き場が ${o.mb} MB になりました（${o.most} MB で投稿を止めます）${o.blocked ? `。止めた人の投稿が ${o.blocked} 件あり、確認のページのボタンでまとめて消せます` : ''}`, o => `The store holds ${o.mb} MB now (posting stops at ${o.most} MB)${o.blocked ? `. ${o.blocked === 1 ? '1 post belongs' : `${o.blocked} posts belong`} to blocked people: the list has a button that erases all of it` : ''}`],
  secret: [() => 'SECRET が、前と違うものになっています。みんなが自分のアカウントに入れません。前と同じ文字を、npx wrangler secret put SECRET で入れ直してください', () => 'SECRET is another one than before: nobody can come into their account. Put the old text in again with npx wrangler secret put SECRET'],
  copies: [o => late(o, 'ja'), o => late(o, 'en')] };
export const note = (what, lang, o, at) => `${NOTES[what] ? NOTES[what][lang === 'ja' ? 0 : 1](o) : what} ${at}/admin${{ room: '?tab=stats', copies: '?tab=settings' }[what] || ''}`;
// keep.mjs says in Japanese why there is no fresh copy. The same in English, from its numbers
export const late = (h, lang) => {
  if (lang === 'ja' || !h.late) return h.why; const [, wrong] = /: (.+)$/s.exec(h.why) || [], mb = ` (the copies take ${Math.round(h.size / 1e6)} MB)`, age = h.at ? Math.floor((Date.now() - h.at) / 864e5) : h.days;
  if (h.waiting === undefined) return `There are no copies: the second database (KEEP) ${wrong ? `can’t be reached: ${wrong}` : 'is not connected'}`; if (age >= 2) return `The newest copy is ${age} days old${mb}`;
  return h.waiting && h.days >= 2 ? `${h.waiting} programs and pictures have no copy yet. The oldest has waited for ${h.days} days${mb}` : `There is little room for copies, so those of older days go before their time${mb}`;
};
