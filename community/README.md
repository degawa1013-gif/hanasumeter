# Our Screens (みんなの画面)

[日本語](README.ja.md)

The gallery for the [Hanasumeter](../README.en.md): people show the screens they made by talking to Muse, others like them, install them, and have their own Muse change them. It also holds car files (tables that say what the numbers of a car mean) and wishes (screens somebody would like to have).

Not online yet. It runs on any computer with git, Python 3 and Node 22.16 or newer, without any packages. All commands are typed in this folder, `community`:

```sh
git clone https://github.com/degawa1013-gif/hanasumeter hanasumeter
cd hanasumeter/community
python3 tools/get_fonts.py        # once: the fonts of the screens, 23 MB
node server/dev.mjs               # opens at http://localhost:8787. Leave this window as it is while it runs (Ctrl+C ends it)
```

For the examples open a second window, in the same folder:

```sh
node tools/seed.mjs http://localhost:8787 admin       # the examples, the two car files that are built in, four wishes
```

Like this only the computer itself can open it, because its operators' key (`admin`, for `/admin`) stands here for everybody to read. To look at it from a phone in the same Wi-Fi, choose a key of your own, `ADMIN_KEY=your-own-key node server/dev.mjs`, and open `http://address-of-the-computer:8787`.

## What is in it

- **Everything runs where you look.** Each card is the real program on a port of the gadget's drawing, fonts and made-up car. One knob changes what all cars are doing, one switch makes it night.
- **The workbench.** Press "Remix", send one sentence to your own Muse, and the screen in front of you changes while Muse works on it. Muse gets a picture of what you see, and the error if there is one. Undo, colours, words and the program itself can be changed by hand, too. What is changed on it after posting becomes the next version. The site has no AI of its own and pays for none.
- **Posting** needs a name, nothing else. Before that the page tries the program in every situation of its car, takes its picture, and asks when something looks private. The words that made it, round by round, go along, and so do the background programs it needs.
- **Likes without an account**, comments, following, a page for every maker, remixes with credit both ways (kept when the original goes), versions, search that doesn't mind ネコ or ねこ, tags, themes, rankings for the week, the month and all time, a shelf for people's first posts, news about your own things, feed and site map.
- **Every car.** Each screen tells what it needs of a car: nothing, official values that most petrol, diesel and hybrid cars give by themselves, an electric car, or a file that names its values. It says in which car it was made and runs here with the values of that one; if nobody has said, with a made-up car that has every value.
- **"Which car do you drive?"** One question, kept in the visitor's browser. Then a screen says what would stay empty in their car and shows how it would look there, and the lists show only what works. They do so from the moment somebody has chosen a car: whoever says which one they have is looking for something for it. The bar above tells how many screens of how many that are, and one touch shows all of them again. In an electric car without a file next to nothing works; there everything stays in sight.
- **"I got my car working."** A car file with every value, where it was asked and how sure it is; others say whether it works on theirs. The two files that are built into the gadget stand first, alike.
- **People from everywhere.** Japanese and English throughout; posts carry translations, usually written by the maker's Muse.
- **For whoever runs it:** a page in Japanese and English (`/admin`). Look at posts before they appear (all, or only a person's first); a list of what went up, changed or goes around as a link without anybody having looked, translations included, and beside it what people you trust have posted or changed and new names, each with one button for all of it; put words right, hold, block, words to watch. A post that was looked at long ago has the same buttons on its own page. Reports about private data, rights and danger stand on top, each with who sent it, and three people take a post down until somebody has looked. Everything of a blocked person goes with one order, into the trash or for good. A diary says what operators did, without anybody's words. What an operator deleted its maker can't bring back; after a block that was a mistake posts, comments and likes come back as they were. New comments, and what looked private and was sent all the same, stand in the list, too. Muse can help with a key of the operator's account: it looks, lists, holds, puts words right, blocks and puts into the trash. It can't replace a program, erase for good, fetch everybody's data, change settings or make other keys.

## Nothing gets lost

People give their work and their likes; an update must never eat them. How that is made sure:

| | |
|---|---|
| Code and data are apart | putting a new version online never touches the database |
| Tables only grow | changes are numbered files in [migrations/](migrations/) that may only add. A test refuses `DROP`, `DELETE` and any change of a file that is in use, and carries a filled database through every step |
| Copies in a second database | the site makes them itself ([server/keep.mjs](server/keep.mjs)): a new program with its picture and the words of its post within about ten minutes, everything else once a day. 14 days are kept, then one copy a week for half a year. Each daily copy compares all programs and pictures with those in the second database, so none is missed. Of several pictures a post had between two daily copies the last one stays |
| Copies that would lie | both databases count the steps of the copying. If one of them went back in time or was replaced, the numbers don't agree, and everything is compared at once |
| Copies that stop | if the newest one is more than two days old, if something has waited that long for its copy, or if the second database can't be reached, operators are told once a day and see the reason on their page. The site itself goes on. Above 400 MB (`KEEP_ROOM`) the oldest days make room, and operators hear of that, too: copying never stops because the place is full |
| An update between a copy and the way back | every row of a copy notes which updates of the tables it had been through. When it comes back, the later ones do to it what they did to the gallery |
| The last days, minute by minute | Cloudflare keeps the history of the database for 7 days (30 on the paid plan): `npx wrangler d1 time-travel restore hana-screens --timestamp=...` |
| Copies at home | `tools/backup.mjs` for your own computer: it checks that it has every row, and keeps the newest 60 files, none longer than half a year (delete them yourself when you stop using it). Its key is made on `/admin`, Settings, with "Make a key for backups". It can read everything and do nothing else. `tools/mirror.mjs` for a public repository of all public posts; the files of a post that is no longer public go with its next run |
| The way back is tried | restoring from a copy is part of the tests, row by row, and every step [below](#the-way-back) was practised on Cloudflare's own runtime |
| `tools/release.mjs` | tests, copies, updates, sees whether the site answers, counts before and after. Wherever it stops, it says how things stand with the site and what to type next. On Linux or a Mac; on Windows inside WSL |
| Slips | what is deleted stays in the trash for 30 days, with its likes and comments. Lifting a block brings back posts, comments and likes as they were |
| People come, go and sign in elsewhere | the hearts they gave stay; their screens can stay without a name, for ever. An account is never left without a warning if this browser is the only way into it |
| A full database | operators are told at 80 %, and posting stops before the limit (setting `room`); looking, liking, commenting and the operators' orders go on. Whatever is big is weighed before it is stored, and one address may bring only so much a day. Workbenches need no account, so they get a quarter of the room at most: whatever somebody does to them, posting goes on |

What was deleted has to go, though. It leaves the copies with the last daily copy that needs it, after half a year at the latest. What an operator erases for good leaves the programs and pictures in the second database at once and its daily copies step by step, within a day or so (a few days in a large gallery). An earlier version that somebody takes away, or the words beside it, goes at once, too. It all stays in your files at home until they are deleted, and in the history of a public repository until you rewrite that.

A post that the site no longer has, because its maker deleted the account for example, can be taken out of the copies with the command below. It begins within ten minutes. Use it only for such a one. A post that is still there goes with "erase for good" (完全に消す) on the operators' page, also when it lies in its maker's trash, where everybody else reads "not found". The command leaves it alone, and the diary on that page says so:

```sh
npx wrangler d1 execute DB --remote --command "INSERT INTO diary (who, what, target, at) VALUES ('by hand', 'erase', 'ID-OF-THE-POST', 0)"
```

## The way back

Something is missing, or a database is gone. There is time: the copies of the last two weeks stay, whatever happens to the site, and nothing here changes them.

**The site is not well since an update, but nothing of anybody is missing** (a page doesn't open, a button does nothing, something looks wrong). This is all it takes. It doesn't touch the database, so what people have done since the update stays, too. Tables only grow, so the site from before works with the new ones:

```sh
npx wrangler rollback
```

**Posts, hearts or people have gone or were changed in the last 7 days** (a slip, a wrong command, an update that did harm to the data). Choose a moment shortly before, in UTC. Whatever people did after that moment will be gone:

```sh
npx wrangler d1 time-travel restore DB --timestamp=2027-01-31T03:00:00Z
npx wrangler d1 migrations apply DB --remote       # the tables went back, too: this makes those again that an update has brought since then
```

The first line asks "OK to proceed (y/N)": only a `y` goes back, Enter alone does nothing. If it was an update that did the harm, go back to the site from before it instead of the second line: `npx wrangler rollback`. With neither of the two, every page would say that something broke, because the site asks for tables that aren't there any more. If there was no update since that moment, the second line does nothing.

Within ten minutes the copies notice it and compare everything. Whatever people did since that moment is undone, deleting included. What an operator had erased for good is back, too. Within ten minutes posts go into the trash, and what a person of whom everything was erased had written under the posts of others is held: look at both on `/admin` and erase it again. wrangler prints a bookmark with which this step can be undone as well.

**The database is gone, or it is too late for that.** A new one is made from the second database:

```sh
npx wrangler d1 export hana-screens-copies --remote --output copies.sql   # 1  the second database as a file. It holds accounts: put it nowhere public
node tools/restore.mjs copies.sql look.sqlite                             # 2  look at it first, on your own computer: http://localhost:8787
node server/dev.mjs 8787 --data look.sqlite                               #    Ctrl+C when you have seen it
node tools/restore.mjs copies.sql restore.sql                             # 3  the same as statements for Cloudflare
npx wrangler d1 create hana-screens-2                                     # 4  a new, empty database. In wrangler.toml, where the lost one stands (DB), write this name instead, and under it the line database_id = "..." that is shown
npx wrangler d1 migrations apply DB --remote                              # 5  its tables
npx wrangler d1 execute DB --remote --file restore.sql                    # 6  everything goes in. It refuses a database that isn't empty
npx wrangler deploy                                                       # 7  the site takes the new database (from a new folder python3 tools/get_fonts.py first, or every screen loses its typefaces)
```

- `restore.mjs` says how many rows of everything there are and when the copy was made. For an older state write a day behind the names: `node tools/restore.mjs copies.sql restore.sql 2027-01-31` takes the last daily copy up to that day, or lists the days there are. Words, pictures and programs are those of that day; newer programs of the same posts stand behind them as versions. Posts, hearts, comments and accounts that came after that day are not in it: what is needed of them can only be taken by hand out of a `look.sqlite` of the newest copy.
- If only a few things are missing, don't make a new database. Take them out of `look.sqlite` by hand: then no heart and no comment is lost that came after the copy.
- For a week after a way back no trash is emptied: what somebody had taken out of it after the copy was made may lie in it again. The same after the clock was silent for more than two hours, because that is how an older database looks, too.
- Everybody is still signed in. The secrets belong to the Worker, not to the database. If the Worker is gone, too, `SECRET` has to be the same text as before. While it is another one, nobody comes into their account, and nobody gets a new one either (it would take the place of the old one in that browser, for good). With the old text all are back. Only if it can't be found any more: `npx wrangler d1 execute DB --remote --command "DELETE FROM settings WHERE name = 'mark'"`. Then everybody begins with a new account.
- Programs, pictures and posts are there up to the last ten minutes or so, hearts, comments and new accounts up to the last daily copy. Somebody who joined after it and has posted already has a post without a name.
- Open `/admin`: programs that are newer than the daily copy stand under "not looked at yet". What was deleted or taken down after the daily copy is in the lists again.
- `KEEP` stays as it is. The site begins a new daily copy at once and compares everything.
- wrangler can export only the second database. The first one holds the index of the search, a kind of table it refuses. Nothing is in there that the second one doesn't have.

**Both databases are gone.** Take the newest file of `tools/backup.mjs` instead of the export (`node tools/restore.mjs ~/gallery-backups/gallery-2027-01-31-03-12.json restore.sql`), go on with step 4, and make a new second database as in the next paragraph. If something was erased for good after that file was made, erase it again.

**Only the second database is gone, full or can't be reached.** `npx wrangler d1 create hana-screens-copies-2`, write this name into `wrangler.toml` where the old one stands (`KEEP`), and under it the line `database_id = "..."` that is shown, then `npx wrangler deploy`. It fills itself: the daily copy within hours, all programs and pictures of a big gallery within a few days. If the old one is still there, keep it for the days it holds, but no longer than half a year: nothing is deleted from it by itself any more (`npx wrangler d1 delete hana-screens-copies`).

**Your computer is broken, or you have a new one.** The site is at Cloudflare: nothing is lost. Get this folder on the new computer as at the top of this page, `npx wrangler login`, then `node tools/open.mjs`: it looks at everything the site has, one by one, and gets only what this computer lacks, the typefaces and a copy. A new key for backups is made on `/admin`. **Don't type** `secret put SECRET` again.

**On your own computer** (`server/dev.mjs`) the second database is the file `gallery-copies.sqlite` next to the first. Stop the server, put the broken file aside, and make it anew under the same name. Then start as always:

```sh
mkdir .data/broken && mv .data/gallery.sqlite* .data/broken/
node tools/restore.mjs .data/gallery-copies.sqlite .data/gallery.sqlite
```

To keep both files in another place as well, copy them while the server is stopped: then everything stands in them. For a new version, too: stop it, copy both files, `git pull`, start it. The tables are brought up to date when it starts.

## Safety

Posted programs are strangers' code. They run in a Worker inside a sandboxed frame that has no origin and no network at all (fonts are handed in by the page). What is limited: time (a program that doesn't stop computing is ended after a few seconds, and none gets more than a third of the time), messages to the page, and canvases, pictures and number arrays (256 MB together). What isn't: ordinary objects and text, because no browser tells how much they take. There the browser itself is the limit: on a PC Chrome ended such a program at about 4 GB, and a phone may throw the whole page away. Whatever was stopped, or ran at that moment, isn't started again by itself on that visit, and on `/admin` no program runs before somebody touches it, so a harmful one can always be taken down. The site's own pages load nothing from elsewhere, and whatever people wrote goes in as text. There are no mail addresses, passwords or raw network addresses in the database; keys are stored as keyed hashes; accounts work with a cookie the page cannot read, passkeys, one-time links, a paper code, and keys for assistants that can be taken away.

Car files are checked line by line ([public/carfile.js](public/carfile.js)): only reading requests, no numbers that hold chassis or serial numbers, no "free" for brakes or steering. The gadget has its own rules and the last word.

## Running it for real

On Cloudflare's free plan (100,000 requests a day; files and fonts don't count), or on any computer with `server/dev.mjs` behind a web server that adds https. The free plan needs no credit card. What is used up rests until midnight UTC, and nothing is charged.

For Cloudflare type one line in this folder:

```sh
node tools/open.mjs
```

It shows all it is going to do, then goes step by step. It makes two databases, puts the keys in, fetches the typefaces, puts the site online and the examples in. After each step it asks the site or the database whether that has really worked. Stop it whenever you like (Ctrl+C): the same line again goes on from there. Nothing is made twice, and nothing that is there is written over. When something doesn't work, it says why and what to do next. With `--dry-run` it only shows the steps and does nothing.

Your hands are needed here:

1. **An account at Cloudflare**, made [here](https://dash.cloudflare.com/sign-up). It takes a mail address and a password. Then type `npx wrangler login` when you are told to, and press "Allow" in the browser that opens.
2. **Paper and a pen.** You are shown `SECRET` once, to write it down. Everybody's login is made from it. If the site ever has to be made anew, nobody comes back into their account without it.
3. **Your name, address and how to reach you**, as the person who runs the site. They stand on its page "Contact". Instead of the address it can say that you give it to whoever asks.
4. **The address.** You choose THAT-NAME in `https://hana-screens.THAT-NAME.workers.dev`. A domain of your own works, too.
5. **In the browser** you become the operator, make a passkey and a paper code for that account, and a key for backups. The command names the pages to open and the buttons to press.
6. **At the end `ADMIN_KEY` goes.** It makes people operators, so whoever learned it could become one.

Until the clock of a new site strikes for the first time nearly half an hour may pass. Wait there, or stop and type the line again later.

You can rehearse first: `node tools/open.mjs --local` needs no account and does the same on this computer only. Both fetch wrangler, Cloudflare's tool, from npm if you haven't got it, about 250 MB, and ask before they do.

As of 28 December 2026 this has been gone through on Linux only: the rehearsal, and the whole way with a test program in the place of Cloudflare. Nobody has done it with a real account yet, nor on a Mac or on Windows.

When the site is online, do two things before you invite anybody. Look at the computing time ([below](#what-the-free-plan-gives-and-what-a-visit-costs)). And on `/admin`, Settings, choose which posts are looked at before they are listed, and which words to watch. If you want to hear of it when something waits, set an address that takes a line of text by POST (ntfy, for example): `npx wrangler secret put NOTIFY_URL`. Without it you see it when you open `/admin`.

**Every later update** takes two lines, in this folder. Visitors may be on the site. The key is the one for backups:

```sh
git pull
KEY=hana_... node tools/release.mjs https://your-address
```

If you have changed `wrangler.toml` yourself (after a way back, above), `git pull --autostash` keeps that. With a ZIP instead of git, copy `migrations/released.json` from the old folder into the new one before you type the second line.

### Step by step, by hand

This is what `node tools/open.mjs` does. There are no ids to copy: wrangler (4.102 or newer) finds both databases by the names in `wrangler.toml`.

```sh
npx wrangler login
npx wrangler d1 create hana-screens
npx wrangler d1 create hana-screens-copies
npx wrangler secret put SECRET               # a long random text: node -p "crypto.randomUUID()" makes one (at least 20 signs). Keep a copy: without it nobody can come back into their account
npx wrangler secret put ADMIN_KEY            # opens /admin the first time. Random, too, and at least 12 signs: a short one like "admin" opens nothing
python3 tools/get_fonts.py
node tools/release.mjs                       # the workers.dev name it asks for becomes part of the address: https://hana-screens.THAT-NAME.workers.dev
node tools/seed.mjs https://your-address ADMIN_KEY    # the examples
npx wrangler secret delete ADMIN_KEY         # last of all. Before that open /admin with ADMIN_KEY, make a passkey or a paper code for the account you are in there (Me, Account), and write under Settings how to reach you
```

Never type `secret put SECRET` again once the site is in use.

For copies on your own computer make a key on `/admin`, Settings, "Make a key for backups", and try it once: `KEY=hana_... node tools/backup.mjs https://your-address`. Then have it done every morning at 4:15 (Linux and Mac, if the computer is on; type it in this folder, with your key and address):

```sh
(crontab -l 2>/dev/null; echo "15 4 * * * cd '$PWD' && KEY=hana_... '$(command -v node)' tools/backup.mjs https://your-address >> '$HOME/gallery-backups/log.txt' 2>&1") | crontab -
```

### In trouble, or on a computer of your own

**An operator's account is lost, or in the wrong hands.** Set a new key with `npx wrangler secret put ADMIN_KEY` and open `/admin` with it in any browser: the account you are in there becomes an operator's. Under People take the role from the other one with "No longer an operator". It asks for the key once more. All keys and signed-in devices of that account go, and it is an account like any other, which you can block. The diary shows what was done with it. At the end take ADMIN_KEY away again.

On a computer of your own, four variables make `server/dev.mjs` fit for that: `SECRET` (a long random text of at least 20 signs; keep a copy), `ADMIN_KEY` (opens `/admin` the first time), `ORIGIN` (the address people type, `https://screens.example`) and `TRUST_PROXY=1` (believe the web server in front when it says who is asking, in `X-Forwarded-For`; without it all visitors count as one). For example `SECRET=... ADMIN_KEY=... ORIGIN=https://screens.example TRUST_PROXY=1 node server/dev.mjs 8787 --data /srv/gallery/gallery.sqlite`. With an https address and without the first two it doesn't start: the keys for trying it out stand in the source, and anybody could become an operator with them. After the first use start it with an empty one (`ADMIN_KEY=`): then nobody can become an operator any more, until you start it with a new one.

Things to know: passkeys belong to the address, so choose the domain before you open. To change `SECRET`, give the old one as `SECRET_OLD` for a while: cookies, assistants' keys and paper codes move over when they are used. `NOTIFY_URL` gets a line of text (POST) when something waits for a look: what it is and where to look, never anybody's words or names, because that address usually belongs to another company. Each kind of thing is said once, and again when somebody has looked or an hour has passed; reports about private data, rights and danger are said at once. The lines speak the language in which an operator last opened the page. The limits against floods are in `wrangler.toml`, `server/app.mjs`, `posts.mjs`, `bench.mjs` and `talk.mjs`. Read [terms](public/docs/terms.en.md) and [privacy](public/docs/privacy.en.md) with your own country's law in mind before you open; they were written for a private person in Japan and are not legal advice.

### What the free plan gives, and what a visit costs

| | in the free plan | what uses it |
|---|---|---|
| Requests that reach the site | 100,000 a day | the home page 10 to 40, the first time (a picture and a program for each card in sight; browsers keep those), a screen 2 or 3 |
| Rows read | 5 million a day | a page of a list 50 to 110, one of what works in a car 120 to 420, a tag or a search up to 500, a screen 20 to 60 |
| Rows written | 100,000 a day | a heart 10 (18 with the first one of a new browser), a comment 8, a post about 50, a step on a workbench 6 |
| Room | 500 MB in each database | a screen about 100 KB with its picture |
| Computing | 10 ms for each request | see below |

These numbers were measured with `wrangler dev`, with 2,000 and with 8,000 posts: they don't grow with the gallery. A test keeps it so. When one of the first three is used up, the site rests until midnight UTC. Nothing is lost, and nothing is charged. The requests are what runs out first. The site refuses more than 1200 questions and 120 changes a minute from one address (a class of 35, each at a workbench, asks about 930 times). The same heart can be pressed 40 times a day from one address. But Cloudflare counts what is refused, too. So block somebody who floods it in front of the site: in Cloudflare's settings under Security, which needs a domain of your own.

**Look at the computing time before you invite anybody.** All of this was tried on Cloudflare's own runtime, but on a PC, and how strictly Cloudflare ends a request that takes longer than 10 ms we don't know. When the site is online and the examples are in, look around in it, make a copy at home with `tools/backup.mjs`, and wait ten minutes for the clock. Then open Cloudflare → Workers & Pages → hana-screens → Metrics. "CPU time P99" should lie below 10 ms, and "Errors by outcome" should know no "Exceeded CPU limit". Otherwise `npx wrangler tail` shows which requests it hits. The export and the clock read about 300 KB at a time (`server/keep.mjs`); a smaller number there helps them. The paid plan allows far more. How many rows are read each day stands under D1 → hana-screens → Metrics, and `npx wrangler d1 insights hana-screens --sort-by reads` names the questions behind them.

## The end

The [terms](public/docs/terms.en.md) promise to say so at least 30 days ahead, and that everybody can take their posts with them.

1. On `/admin`, Settings, write the last day into the notice at the top, and how to take one's things (Me, Account, "Download my data"). Close posting and comments. Looking, downloading and deleting go on.
2. The pictures of the screens are not in that file. Whoever asks for theirs can get them out of a copy of `tools/backup.mjs` (`posters`). Unfinished screens are in no copy: until the last day people take them along with "Copy the program" on their workbench.
3. To keep the public posts for everybody, as plain files with names and licences, for example on GitHub: `node tools/mirror.mjs https://your-address ../our-screens-archive`.
4. On that day make a last copy with `tools/backup.mjs`, then take it down. Nothing brings it back:

```sh
npx wrangler delete                          # the site
npx wrangler d1 delete hana-screens          # the two databases (if you ever made new ones: npx wrangler d1 list shows their names)
npx wrangler d1 delete hana-screens-copies
```

5. Delete people's data on your own computer, too: the folder `gallery-backups`, and the line in `crontab -e`.

Screens that are on a gadget go on without the site.

## How it is built

No framework, no build step for the pages, no packages.

```
public/     the site: app.js (addresses), home/post/make/me/admin.js (pages), mycar.js (which car somebody has), live.js (running screens), words.js (languages), muse.md (for assistants)
src/play/   the player: host.js (the frame around a running screen) and runner.js (its world, in a Worker for each program). What a program finds there is made by the gadget's own ../components/canvas/prelude.js; runner.js is only what lies below it, in C on the gadget. tools/build.py puts them into public/play/, with tables from the gadget's sources (tools/make_data.py)
server/     app.mjs (one function from Request to Response), posts, search (the index of words), people, talk, bench, admin, keep (the copies), files, look and code (what stands in a program), cars (the official numbers, and what each kind of car gives, made by tools/make_data.py); worker.mjs for Cloudflare, dev.mjs for Node
migrations/ the tables     seeds/ the examples     test/ the promises
```

```sh
node --test test/*.test.mjs                                   # rules of the server, "nothing gets lost", the ways back, what a visit costs, and what reviewers found, 15 s
PLAYWRIGHT=playwright node test/browser.mjs chrome            # the whole way through the site in a real browser; also webkit and firefox
PLAYWRIGHT=playwright node test/operators.mjs chrome          # the operators' page, in Japanese and in English; also webkit and firefox
HANASIM=/path/hanasim PLAYWRIGHT=playwright node test/player.mjs chrome    # the player beside the gadget's own engine, and the examples beside the rules of the site; also webkit and firefox (hanasim: ../components/canvas/sim/build.sh /absolute/folder)
node test/live.mjs http://localhost:8787 admin                # the same operations over the network, for wrangler dev
```

A new language is one more object in `public/words.js`. The interface for programs is described where they read it: [public/muse.md](public/muse.md).

MIT. The examples were made in rehearsals with an AI in the role of Muse. The player contains [acorn](https://github.com/acornjs/acorn) (MIT) and three [DSEG](https://github.com/keshikan/DSEG) fonts (OFL 1.1); PixelMplus12 (M+ FONTS) lies in `src/fonts/`, the other typefaces are fetched from Google Fonts (OFL 1.1 or Apache-2.0).

What works in one car: what a screen needs is read from its program (`server/look.mjs`): values it can't do without, values it looks for first (`car.has`), lists of which one is enough, and what it comes to only in some cars. `lacks()` in `public/carfile.js` says what of that a car hasn't got, for the server and for the pages. A list for one car goes along its own order and leaves out the others. A search, a tag and the number in the bar ask the index, which holds the same in short (`server/search.mjs`, suits). So all of these read about as much as a list for a tag, and a new kind of car needs no new table. `for=` in a list takes `petrol`, `hybrid`, `electric` (without a file), a car file from here, or the id a gadget calls its car by.

The player, the names of values, the built-in car files and the manual for car files come from the gadget's own sources: after a change in `components/canvas` (prelude.js, fontpack.c, canvas_font.c, fonts), `components/hana` (hana_car.c, hana_raw_samples.inc, cars) or `docs/CARFILE.md` run `python3 tools/build.py && python3 tools/make_leaf_car.py`. After a change of an example `node tools/shoot.mjs NAME` takes its picture anew.
