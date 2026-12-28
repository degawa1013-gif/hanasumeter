-- SPDX-License-Identifier: MIT
-- The gallery's memory. Runs unchanged on Cloudflare D1 and on node:sqlite. Times are milliseconds since 1970.
--
-- What people gave us must survive every update. So: once the site is open, NO file in this folder is ever changed. A change of the tables is a new file
-- with the next number, and it only adds (CREATE, ADD COLUMN, UPDATE of a new column). test/keep.test.mjs refuses anything that takes away.
--
-- No address, mail or real name is kept. Secrets are stored only as keyed hashes.

-- Somebody who liked, wrote or posted something. Without a name: a browser that pressed a heart once.
-- find: the name as people search for it (ネコ and ねこ are the same). It stands only here, so that a name that is changed or taken away is gone from the search, too
-- why: what an operator wrote when they blocked somebody. Shown to that person
-- fresh: since when others can read a name or a line about oneself that no operator has looked at, 0 = nothing of that kind
CREATE TABLE IF NOT EXISTS people (
  id TEXT PRIMARY KEY, name TEXT NOT NULL DEFAULT '', find TEXT NOT NULL DEFAULT '', bio TEXT NOT NULL DEFAULT '', role TEXT NOT NULL DEFAULT '',
  trusted INTEGER NOT NULL DEFAULT 0, blocked INTEGER NOT NULL DEFAULT 0, why TEXT NOT NULL DEFAULT '', agreed INTEGER NOT NULL DEFAULT 0, seen INTEGER NOT NULL DEFAULT 0, fresh INTEGER NOT NULL DEFAULT 0,
  created INTEGER NOT NULL, last INTEGER NOT NULL
);
CREATE INDEX IF NOT EXISTS people_last ON people (name, last);
CREATE INDEX IF NOT EXISTS people_fresh ON people (fresh) WHERE fresh > 0;
CREATE INDEX IF NOT EXISTS people_blocked ON people (id) WHERE blocked = 1;
-- What opens an account: a browser's cookie ('web'), an assistant's key ('muse'), a code on paper ('paper')
CREATE TABLE IF NOT EXISTS keys (hash TEXT PRIMARY KEY, id TEXT NOT NULL UNIQUE, person TEXT NOT NULL, kind TEXT NOT NULL, label TEXT NOT NULL DEFAULT '', created INTEGER NOT NULL, used INTEGER NOT NULL);
CREATE INDEX IF NOT EXISTS keys_person ON keys (person);
CREATE INDEX IF NOT EXISTS keys_old ON keys (used) WHERE kind = 'web';
CREATE TABLE IF NOT EXISTS passkeys (id TEXT PRIMARY KEY, person TEXT NOT NULL, spki TEXT NOT NULL, alg INTEGER NOT NULL, label TEXT NOT NULL DEFAULT '', created INTEGER NOT NULL, used INTEGER NOT NULL);
CREATE INDEX IF NOT EXISTS passkeys_person ON passkeys (person);
-- Good for one use and a short time: links that sign in another device, and the questions passkeys answer
CREATE TABLE IF NOT EXISTS codes (hash TEXT PRIMARY KEY, kind TEXT NOT NULL, person TEXT NOT NULL DEFAULT '', until INTEGER NOT NULL) WITHOUT ROWID;

-- kind: screen (a program for the gadget) or car (a table that teaches the gadget another car)
-- What is true of a post, each by itself:
--   want: where its maker wants it: open (in the lists) or link (only for whoever has the link)
--   wait: '' or why somebody has to look at it before it is listed: first, all (these only for so many hours), words, again (until somebody has looked)
--   held: '' or why it was taken down: reports, operator, or the operator's own words
--   gone: since when its maker has thrown it away. tossed: since when an operator has. Both can be true, and each takes back only their own. It is kept with all its likes and comments for 30 days
--   and whether its maker is blocked (people.blocked)
-- state: what follows from them, worked out by posts.mjs after every change and never set by itself: open, link, wait (as link), held (the maker and operators still see it), gone.
-- fresh: since when it shows something no operator has looked at, 0 = nothing. seen: the "updated" of what an operator has looked at and left. As long as both are the same, reports don't
-- take it down any more
-- no: the short number people say aloud, given when a post is listed for the first time. needs: names of car values a screen uses, or a car file offers
-- parent: what it was made from. parent_title, parent_name: empty as long as that is there (then they are read from it), written down when it goes for good (parent_name: the id of who made it, so that the name is always the one of now)
-- whose: whose news it is that this was made: the maker of the original, if that is somebody else
-- lang: the language of title, wish and about; alt: the same in others, {"en": {"title", "wish", "about"}}, usually written by the maker's assistant
-- stale: how often something changed that the index "words" has not heard of yet
CREATE TABLE IF NOT EXISTS posts (
  id TEXT PRIMARY KEY, kind TEXT NOT NULL DEFAULT 'screen', no INTEGER, person TEXT NOT NULL, state TEXT NOT NULL DEFAULT 'open',
  name TEXT NOT NULL, title TEXT NOT NULL, wish TEXT NOT NULL DEFAULT '', about TEXT NOT NULL DEFAULT '', car TEXT NOT NULL DEFAULT '', maker TEXT NOT NULL DEFAULT '', tags TEXT NOT NULL DEFAULT '[]', find TEXT NOT NULL DEFAULT '', lang TEXT NOT NULL DEFAULT '', alt TEXT NOT NULL DEFAULT '{}',
  needs TEXT NOT NULL DEFAULT '[]', acts TEXT NOT NULL DEFAULT '[]', facts TEXT NOT NULL DEFAULT '{}', scene TEXT NOT NULL DEFAULT 'driving', sample TEXT NOT NULL DEFAULT '', firmware TEXT NOT NULL DEFAULT '', waved TEXT NOT NULL DEFAULT '',
  parent TEXT NOT NULL DEFAULT '', parent_title TEXT NOT NULL DEFAULT '', parent_name TEXT NOT NULL DEFAULT '', whose TEXT NOT NULL DEFAULT '', stale INTEGER NOT NULL DEFAULT 0,
  version INTEGER NOT NULL DEFAULT 1, poster TEXT NOT NULL DEFAULT '', likes INTEGER NOT NULL DEFAULT 0, installs INTEGER NOT NULL DEFAULT 0, remixes INTEGER NOT NULL DEFAULT 0, works INTEGER NOT NULL DEFAULT 0, fails INTEGER NOT NULL DEFAULT 0, comments INTEGER NOT NULL DEFAULT 0, reports INTEGER NOT NULL DEFAULT 0,
  heat REAL NOT NULL DEFAULT 0, picked INTEGER NOT NULL DEFAULT 0, want TEXT NOT NULL DEFAULT 'open', wait TEXT NOT NULL DEFAULT '', held TEXT NOT NULL DEFAULT '', gone INTEGER NOT NULL DEFAULT 0, tossed INTEGER NOT NULL DEFAULT 0, fresh INTEGER NOT NULL DEFAULT 0, seen INTEGER NOT NULL DEFAULT 0, created INTEGER NOT NULL, listed INTEGER NOT NULL DEFAULT 0, updated INTEGER NOT NULL
);
CREATE UNIQUE INDEX IF NOT EXISTS posts_no ON posts (kind, no);
-- Cloudflare counts the rows that are read and written. So each order of the lists has an index of its own, and a page reads only what it shows (posts.mjs calls them by their names). After equals the newest comes first
CREATE INDEX IF NOT EXISTS posts_heat ON posts (kind, state, heat, listed);
CREATE INDEX IF NOT EXISTS posts_listed ON posts (kind, state, listed);
CREATE INDEX IF NOT EXISTS posts_likes ON posts (kind, state, likes, listed);
CREATE INDEX IF NOT EXISTS posts_installs ON posts (kind, state, installs, listed);
CREATE INDEX IF NOT EXISTS posts_remixes ON posts (kind, state, remixes, listed);
CREATE INDEX IF NOT EXISTS posts_works ON posts (kind, state, works, listed);
CREATE INDEX IF NOT EXISTS posts_picked ON posts (kind, picked) WHERE picked > 0;
CREATE INDEX IF NOT EXISTS posts_wanted ON posts (state, heat, listed) WHERE kind = 'wish' AND remixes = 0;
CREATE INDEX IF NOT EXISTS posts_car ON posts (car, state, works) WHERE kind = 'car';
CREATE INDEX IF NOT EXISTS posts_person ON posts (person, created);
CREATE INDEX IF NOT EXISTS posts_by ON posts (person, state, listed);
CREATE INDEX IF NOT EXISTS posts_parent ON posts (parent, state, likes, listed) WHERE parent <> '';
CREATE INDEX IF NOT EXISTS posts_credit ON posts (parent_name) WHERE parent_name <> '';
CREATE INDEX IF NOT EXISTS posts_whose ON posts (whose, listed) WHERE whose <> '';
CREATE INDEX IF NOT EXISTS posts_state ON posts (state, listed);
CREATE INDEX IF NOT EXISTS posts_fresh ON posts (fresh) WHERE fresh > 0;
CREATE INDEX IF NOT EXISTS posts_stale ON posts (no) WHERE stale > 0 AND no > 0;
-- What the search reads (search.mjs). It holds nothing that isn't in posts and people, and can be made anew at any time by setting stale. (wrangler can't export a database with such a table; the copies hold everything)
CREATE VIRTUAL TABLE IF NOT EXISTS words USING fts5(has, content = '', contentless_delete = 1, tokenize = 'ascii');
CREATE TRIGGER IF NOT EXISTS posts_gone AFTER DELETE ON posts WHEN OLD.no > 0 BEGIN DELETE FROM words WHERE rowid = OLD.no * 3 + CASE OLD.kind WHEN 'car' THEN 1 WHEN 'wish' THEN 2 ELSE 0 END; END;
-- an original that goes for good is nobody's news any more
CREATE TRIGGER IF NOT EXISTS posts_unnamed AFTER DELETE ON posts BEGIN UPDATE posts SET whose = '' WHERE parent = OLD.id AND parent <> '' AND whose <> ''; UPDATE comments SET whose = '' WHERE post = OLD.id AND whose <> ''; END;
CREATE TRIGGER IF NOT EXISTS people_find AFTER UPDATE OF find ON people WHEN OLD.find <> NEW.find BEGIN UPDATE posts SET stale = stale + 1 WHERE person = NEW.id AND no > 0; END;
-- kept: 1 = the second database has a copy of it (keep.mjs). The long text stands last, so that the rest is read without it
CREATE TABLE IF NOT EXISTS versions (post TEXT NOT NULL, n INTEGER NOT NULL, print TEXT NOT NULL, note TEXT NOT NULL DEFAULT '', created INTEGER NOT NULL, kept INTEGER NOT NULL DEFAULT 0, code TEXT NOT NULL, PRIMARY KEY (post, n));
CREATE INDEX IF NOT EXISTS versions_print ON versions (print);
CREATE INDEX IF NOT EXISTS versions_kept ON versions (created) WHERE kept = 0;
-- rev: goes up with every new picture. kept: the rev of which the second database has a copy, print: under which name
CREATE TABLE IF NOT EXISTS posters (post TEXT PRIMARY KEY, rev INTEGER NOT NULL DEFAULT 1, kept INTEGER NOT NULL DEFAULT 0, print TEXT NOT NULL DEFAULT '', data TEXT NOT NULL);
CREATE INDEX IF NOT EXISTS posters_kept ON posters (post) WHERE kept < rev;

-- One row for each person and thing done: like, install, remix, works, fails, pick. x-like and so on: of somebody who is blocked. It stands aside, not counted, and turns back when they are free.
-- whose: whose news it is (the maker of the post; '' for remixes and picks, of which they hear in another way).
-- w is its weight for "popular now": twice as much for each week it is younger, so a sum of them orders the posts for ever without anything having to be recomputed. The triggers keep the counts.
CREATE TABLE IF NOT EXISTS votes (post TEXT NOT NULL, kind TEXT NOT NULL, person TEXT NOT NULL, whose TEXT NOT NULL DEFAULT '', at INTEGER NOT NULL, w REAL NOT NULL DEFAULT 0, PRIMARY KEY (post, kind, person));
CREATE INDEX IF NOT EXISTS votes_at ON votes (kind, at);
CREATE INDEX IF NOT EXISTS votes_person ON votes (person, kind, at);
CREATE INDEX IF NOT EXISTS votes_whose ON votes (whose, at) WHERE whose <> '';
-- each kind by itself: a column that stands in a statement costs a written row in every index it is in, whether it changes or not
CREATE TRIGGER IF NOT EXISTS votes_in AFTER INSERT ON votes BEGIN
  UPDATE posts SET likes = likes + 1, heat = heat + NEW.w WHERE id = NEW.post AND NEW.kind = 'like';
  UPDATE posts SET installs = installs + 1, heat = heat + NEW.w WHERE id = NEW.post AND NEW.kind = 'install';
  UPDATE posts SET remixes = remixes + 1, heat = heat + NEW.w WHERE id = NEW.post AND NEW.kind = 'remix';
  UPDATE posts SET works = works + 1, heat = heat + NEW.w WHERE id = NEW.post AND NEW.kind = 'works';
  UPDATE posts SET fails = fails + 1, heat = heat + NEW.w WHERE id = NEW.post AND NEW.kind = 'fails';
  UPDATE posts SET heat = heat + NEW.w WHERE id = NEW.post AND NEW.kind = 'pick';
END;
CREATE TRIGGER IF NOT EXISTS votes_out AFTER DELETE ON votes BEGIN
  UPDATE posts SET likes = likes - 1, heat = MAX(0, heat - OLD.w) WHERE id = OLD.post AND OLD.kind = 'like';
  UPDATE posts SET installs = installs - 1, heat = MAX(0, heat - OLD.w) WHERE id = OLD.post AND OLD.kind = 'install';
  UPDATE posts SET remixes = remixes - 1, heat = MAX(0, heat - OLD.w) WHERE id = OLD.post AND OLD.kind = 'remix';
  UPDATE posts SET works = works - 1, heat = MAX(0, heat - OLD.w) WHERE id = OLD.post AND OLD.kind = 'works';
  UPDATE posts SET fails = fails - 1, heat = MAX(0, heat - OLD.w) WHERE id = OLD.post AND OLD.kind = 'fails';
  UPDATE posts SET heat = MAX(0, heat - OLD.w) WHERE id = OLD.post AND OLD.kind = 'pick';
END;
CREATE TRIGGER IF NOT EXISTS votes_turn AFTER UPDATE OF kind ON votes WHEN OLD.kind <> NEW.kind BEGIN
  UPDATE posts SET likes = likes + (NEW.kind = 'like') - (OLD.kind = 'like'), installs = installs + (NEW.kind = 'install') - (OLD.kind = 'install'), remixes = remixes + (NEW.kind = 'remix') - (OLD.kind = 'remix'), works = works + (NEW.kind = 'works') - (OLD.kind = 'works'), fails = fails + (NEW.kind = 'fails') - (OLD.kind = 'fails'),
    heat = MAX(0, heat + CASE WHEN NEW.kind LIKE 'x-%' THEN 0 ELSE NEW.w END - CASE WHEN OLD.kind LIKE 'x-%' THEN 0 ELSE OLD.w END) WHERE id = NEW.post;
END;

-- tone: '' or works/fails, when somebody tells how a car file did on their car. seen: 1 = an operator has looked at it and left it: reports don't hide it any more. whose: whose news it is: the maker of the
-- post, unless they wrote it themselves
CREATE TABLE IF NOT EXISTS comments (id INTEGER PRIMARY KEY AUTOINCREMENT, post TEXT NOT NULL, person TEXT NOT NULL, whose TEXT NOT NULL DEFAULT '', text TEXT NOT NULL, tone TEXT NOT NULL DEFAULT '', state TEXT NOT NULL DEFAULT 'open', reports INTEGER NOT NULL DEFAULT 0, seen INTEGER NOT NULL DEFAULT 0, created INTEGER NOT NULL);
CREATE INDEX IF NOT EXISTS comments_post ON comments (post, id);
CREATE INDEX IF NOT EXISTS comments_person ON comments (person, id);
CREATE INDEX IF NOT EXISTS comments_held ON comments (id) WHERE state = 'held';
CREATE INDEX IF NOT EXISTS comments_new ON comments (id) WHERE state = 'open' AND seen = 0;
CREATE INDEX IF NOT EXISTS comments_whose ON comments (whose, created) WHERE whose <> '';
CREATE TRIGGER IF NOT EXISTS comments_news AFTER INSERT ON comments WHEN NEW.whose = '' BEGIN UPDATE comments SET whose = (SELECT person FROM posts WHERE id = NEW.post) WHERE id = NEW.id AND person <> (SELECT person FROM posts WHERE id = NEW.post); END;
CREATE TRIGGER IF NOT EXISTS comments_in AFTER INSERT ON comments WHEN NEW.state = 'open' BEGIN UPDATE posts SET comments = comments + 1 WHERE id = NEW.post; END;
CREATE TRIGGER IF NOT EXISTS comments_out AFTER DELETE ON comments WHEN OLD.state = 'open' BEGIN UPDATE posts SET comments = comments - 1 WHERE id = OLD.post; END;
CREATE TRIGGER IF NOT EXISTS comments_turn AFTER UPDATE OF state ON comments WHEN OLD.state <> NEW.state BEGIN UPDATE posts SET comments = comments + (NEW.state = 'open') - (OLD.state = 'open') WHERE id = NEW.post; END;

-- follow: tell me what they post. mute: I don't want to see them
CREATE TABLE IF NOT EXISTS ties (person TEXT NOT NULL, kind TEXT NOT NULL, other TEXT NOT NULL, at INTEGER NOT NULL, PRIMARY KEY (person, kind, other));
CREATE INDEX IF NOT EXISTS ties_other ON ties (other, kind, at);

-- kind: post, comment, person. One per person, thing and reason. addr: a keyed hash of the address and the thing, to tell three people from one with three browsers. It is another one for each thing, and goes
-- when an operator has settled the report
CREATE TABLE IF NOT EXISTS reports (id INTEGER PRIMARY KEY AUTOINCREMENT, kind TEXT NOT NULL, target TEXT NOT NULL, person TEXT NOT NULL, addr TEXT NOT NULL DEFAULT '', why TEXT NOT NULL DEFAULT '', text TEXT NOT NULL DEFAULT '', at INTEGER NOT NULL, done INTEGER NOT NULL DEFAULT 0, UNIQUE (kind, target, person, why));
CREATE INDEX IF NOT EXISTS reports_done ON reports (done, at DESC);
CREATE INDEX IF NOT EXISTS reports_target ON reports (kind, target);
-- What operators did to somebody's things, told to that person; and the operators' own diary. sender: whose words stand in the text (of "it doesn't work"). Nobody is ever shown it: it is there so that the words go when
-- everything of that person is erased
CREATE TABLE IF NOT EXISTS events (id INTEGER PRIMARY KEY AUTOINCREMENT, person TEXT NOT NULL, kind TEXT NOT NULL, post TEXT NOT NULL DEFAULT '', text TEXT NOT NULL DEFAULT '', sender TEXT NOT NULL DEFAULT '', at INTEGER NOT NULL);
CREATE INDEX IF NOT EXISTS events_person ON events (person, at DESC);
CREATE INDEX IF NOT EXISTS events_sender ON events (sender) WHERE sender <> '';
CREATE TABLE IF NOT EXISTS diary (id INTEGER PRIMARY KEY AUTOINCREMENT, who TEXT NOT NULL, what TEXT NOT NULL, target TEXT NOT NULL DEFAULT '', note TEXT NOT NULL DEFAULT '', at INTEGER NOT NULL);
-- what = 'print': the print of a program that an operator had taken away and that is gone for good (posts.mjs, removed)
CREATE INDEX IF NOT EXISTS diary_prints ON diary (target) WHERE what = 'print';
-- News of the operators, and themes to join in: a theme has a tag
CREATE TABLE IF NOT EXISTS news (id INTEGER PRIMARY KEY AUTOINCREMENT, title TEXT NOT NULL, text TEXT NOT NULL DEFAULT '', tag TEXT NOT NULL DEFAULT '', starts INTEGER NOT NULL, ends INTEGER NOT NULL DEFAULT 0);
CREATE TABLE IF NOT EXISTS settings (name TEXT PRIMARY KEY, value TEXT NOT NULL);
-- What takes many rows to find out (the tags, the ranking of a month ...), remembered for a while: app.mjs, kept. It can be thrown away at any time
CREATE TABLE IF NOT EXISTS answers (name TEXT PRIMARY KEY, until INTEGER NOT NULL, data TEXT NOT NULL);

-- The workbench: a screen in the making, shared between a browser and an assistant. Whoever knows its long random id may read and change it.
-- A car file can lie on it, too, until its owner has looked and posted it; extra: what else the post will say (maker, model ...).
-- n: the newest step. at: the step on view (undo and redo move it). rev: goes up with every change of anything, so that the page hears of it. fits: the rev from which on a picture shows the example values and the car of now. of: the post it will become a new version of; what isn't changed
-- here (title, wish, about ...) is that post's. open: when a page last asked for news. kb: how much was brought to it
CREATE TABLE IF NOT EXISTS benches (id TEXT PRIMARY KEY, kind TEXT NOT NULL DEFAULT 'screen', extra TEXT NOT NULL DEFAULT '{}', person TEXT NOT NULL DEFAULT '', title TEXT NOT NULL DEFAULT '', wish TEXT NOT NULL DEFAULT '', parent TEXT NOT NULL DEFAULT '', of TEXT NOT NULL DEFAULT '', sample TEXT NOT NULL DEFAULT '', n INTEGER NOT NULL DEFAULT 1, at INTEGER NOT NULL DEFAULT 1, rev INTEGER NOT NULL DEFAULT 1, fits INTEGER NOT NULL DEFAULT 1, open INTEGER NOT NULL DEFAULT 0, kb INTEGER NOT NULL DEFAULT 0, created INTEGER NOT NULL, used INTEGER NOT NULL);
CREATE INDEX IF NOT EXISTS benches_person ON benches (person);
-- view: the situation in which a step is best looked at, {"scene", "night"}. drawn, error: what the page of the person made of it, so that the assistant can know. cut: lines the site took off the top of
-- what was sent (its own remarks), so that an error can name the line of the file the assistant has. private: something in it should not become public: it goes when a clean step comes. acts: what look.mjs found that
-- the program does, worked out once
CREATE TABLE IF NOT EXISTS steps (bench TEXT NOT NULL, n INTEGER NOT NULL, wish TEXT NOT NULL DEFAULT '', says TEXT NOT NULL DEFAULT '', who TEXT NOT NULL DEFAULT 'web', view TEXT NOT NULL DEFAULT '', acts TEXT NOT NULL DEFAULT '[]', drawn INTEGER NOT NULL DEFAULT 0, error TEXT NOT NULL DEFAULT '', cut INTEGER NOT NULL DEFAULT 0, private INTEGER NOT NULL DEFAULT 0, at INTEGER NOT NULL, code TEXT NOT NULL, PRIMARY KEY (bench, n)) WITHOUT ROWID;
-- the newest picture of the display on that page, for the assistant's eyes
CREATE TABLE IF NOT EXISTS shots (bench TEXT PRIMARY KEY, n INTEGER NOT NULL, kind TEXT NOT NULL, data TEXT NOT NULL, at INTEGER NOT NULL);

-- How often one address did something, or how many KB it brought, in one hour or one day. The hash changes every day and old rows go away.
CREATE TABLE IF NOT EXISTS pace (who TEXT NOT NULL, what TEXT NOT NULL, slot INTEGER NOT NULL, n INTEGER NOT NULL, PRIMARY KEY (who, what, slot)) WITHOUT ROWID;
