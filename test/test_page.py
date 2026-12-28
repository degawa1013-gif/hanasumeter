#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""What a program may rely on (prelude.js, canvas_js.c, canvas_trial.c), one by one, in the simulator; and the stand-in gadget for a PC (tools/gadget.py).
Needs hanasim from components/canvas/sim/build.sh (HANASIM) and the font pack (HANASIM_FONTS)"""
import json, os, pathlib, re, subprocess, sys, tempfile, unittest

HOME = pathlib.Path.home() / ".cache/hanasumeter"
SIM = os.environ.get("HANASIM", str(HOME / "sim/hanasim"))
FONTS = os.environ.get("HANASIM_FONTS", str(pathlib.Path(__file__).resolve().parents[1] / "components/canvas/fonts/fonts.bin"))
TOOLS = pathlib.Path(__file__).resolve().parents[1] / "tools"
BG = "ctx.fillStyle='#123';ctx.fillRect(0,0,320,240);"


def run(code, *args, files=None, timeout=60):
    with tempfile.TemporaryDirectory() as d:
        for n, b in (files or {}).items(): (pathlib.Path(d) / n).write_bytes(b)
        f = pathlib.Path(d) / "screen.js"
        f.write_text(code)
        r = subprocess.run([SIM, "--fonts", FONTS, *args, str(f)], capture_output=True, text=True, errors="replace", timeout=timeout)
        out = json.loads(r.stdout, strict=False)
        for k in args:
            if str(k).endswith(".png") and pathlib.Path(k).exists(): out["png"] = pathlib.Path(k).read_bytes()
        return out


def pixel(code, x, y, *args, **kw):
    from PIL import Image
    with tempfile.TemporaryDirectory() as d:
        p = f"{d}/a.png"
        o = run(code, "--picture", p, *args, **kw)
        assert o["ok"], o
        return Image.open(p).convert("RGB").getpixel((x, y))


ONE = ("--scene", "driving", "--seconds")


class Loops(unittest.TestCase):
    """本体の呼び出しと、プログラム自身の輪"""
    def counted(self, code, seconds=6):
        o = run(f"let n=0, big=0;{BG}" + code + "\nsetTimeout(()=>console.log('n='+n+' big='+big), " + str(seconds * 1000 - 100) + ");", *ONE, str(seconds))
        self.assertTrue(o["ok"], o)
        n, big = o["console"][-1].split(" ")
        return int(n[2:]), float(big[4:])

    def test_a_draw_that_schedules_itself_stays_one_loop(self):
        base, _ = self.counted("function step(){ n++; requestAnimationFrame(step); } step();")
        for code in ("function draw(){ n++; requestAnimationFrame(draw); } draw();", "function draw(){ n++; requestAnimationFrame(()=>draw()); }", "function draw(){ n++; requestAnimationFrame(t => { draw(t); }); } draw();",
                     "function draw(){ n++; requestAnimationFrame(loop); } function loop(){ draw(); } loop();", "const draw = () => { n++; requestAnimationFrame(draw); }; draw();"):
            with self.subTest(code):
                n, _ = self.counted(code)
                self.assertLess(n, base * 1.35)
                self.assertGreater(n, base * 0.7)

    def test_timer_loops_stay_one(self):
        for code in ("function draw(){ n++; setTimeout(draw, 200); } draw();", "function draw(){ n++; setTimeout(()=>{ draw(); }, 200); }"):
            with self.subTest(code): self.assertLess(self.counted(code)[0], 45)

    def test_loops_with_other_names_stay_one(self):
        """the gadget calls draw() once a second and on every new value, and draw() began one more loop each time: 651 pictures after ten seconds, 2,301 after twenty, until no timer was left. The rehearsal of two seconds
        doesn't show it"""
        for code in ("function render(){ n++; setTimeout(()=>requestAnimationFrame(render), 100); } function draw(){ render(); }", "const tick=()=>{ n++; setTimeout(tick, 100); }; function draw(){ tick(); }",
                     "const g={ loop(){ n++; setTimeout(()=>g.loop(), 100); } }; function draw(){ g.loop(); }", "function schedule(){ setTimeout(step, 100); } function step(){ frame(); } function frame(){ draw(); } function draw(){ n++; schedule(); }",
                     "window.draw=function(){ n++; setTimeout(()=>window.draw(), 100); };", "function tick(){ n++; } function draw(){ setInterval(tick, 100); }", "function count(){ n++; setTimeout(count, 100); } function update(){ count(); } function draw(){}",
                     "class Game{ loop(){ n++; setTimeout(this.loop.bind(this), 100); } } const game=new Game(); function draw(){ game.loop(); }", "function a(){ n++; setTimeout(b, 50); } function b(){ setTimeout(a, 50); } function draw(){ a(); }"):
            with self.subTest(code): self.assertLess(self.counted(code, 20)[0], 260, "a tenth of a second each, and once a second from the gadget")

    def test_loops_with_something_of_their_own_stay_apart(self):
        """five clouds, each begun by another call of draw(), each with a loop of its own; a number that runs to its new value; notices that go after a while"""
        for name, code in (("a function of its own", "const l=[]; function draw(){ if(l.length<5){ const c={x:0}; l.push(c); (function step(){ c.x++; n++; setTimeout(step, 100); })(); } }"),
                           ("arguments", "const l=[]; function step(c){ c.x++; n++; setTimeout(step, 100, c); } function draw(){ if(l.length<5){ const c={x:0}; l.push(c); step(c); } }"),
                           ("a wrapper with arguments", "const l=[]; function step(c){ c.x++; n++; setTimeout(()=>step(c), 100); } function draw(){ if(l.length<5){ const c={x:0}; l.push(c); step(c); } }"),
                           ("objects", "const l=[]; class Cloud{ go(){ this.x=(this.x||0)+1; n++; setTimeout(()=>this.go(), 100); } } function draw(){ if(l.length<5){ const c=new Cloud(); l.push(c); c.go(); } }")):
            with self.subTest(name): self.assertGreater(self.counted(code, 10)[0], 380)
        o = run("let n=0;" + BG + "let hid=0; function hide(){ hid++; } function draw(){ setTimeout(hide, 1500); } setTimeout(()=>console.log('hid '+(hid>=4)), 5900);", *ONE, "6")
        self.assertEqual(o["console"], ["hid true"], "every one of them comes")

    def test_what_is_asked_for_in_passing_always_comes(self):
        """a notice that goes after a while, a tone that ends, a lamp that goes out: asked for when a value changes, while another one of the same kind waits. What is left out here is a notice that never goes, or a warning
        that never comes"""
        drive = {"gear": "D", "power": 5, "speed": 50, "temp": 20, "then": [{"at": 4, "power": 60}, {"at": 5, "speed": 120}, {"at": 6, "temp": 50}, {"at": 7, "gear": "R"}, {"at": 8, "gear": "D"}, {"at": 9, "power": 5, "speed": 50, "temp": 20}]}
        shift = "let gear=''; function update(){ if(car.gear!==gear){ gear=car.gear; say(gear); } } function draw(){} setInterval(()=>say('tip'), 3100);"
        for name, code, left in (("a notice", "const l=[]; function say(s){ l.push(s); setTimeout(()=>l.shift(), 2000); }" + shift, "l.length"),
                                 ("a notice, by a named function", "const l=[]; function drop(){ l.shift(); } function say(s){ l.push(s); setTimeout(drop, 2000); }" + shift, "l.length"),
                                 ("a tone, beside another thing of the same name", "let on=0; const s={ stop(){} }; function say(w){ on++; const s={ stop(){ on--; } }; setTimeout(()=>s.stop(), 1500); }" + shift, "on"),
                                 ("a red frame, beside a clock that draws", "let warn=false; function draw(){ if(car.power>40&&!warn){ warn=true; setTimeout(()=>{ warn=false; draw(); }, 1500); } } setInterval(draw, 1000);", "+warn"),
                                 ("three lamps", "const l=['power','speed','temp'].map((k,i)=>({k, most:[40,100,45][i]})); function light(x){ x.on=true; setTimeout(()=>{ x.on=false; draw(); }, 1500); } function draw(){ for(const x of l) if(car[x.k]>x.most&&!x.on) light(x); }", "l.filter(x=>x.on).length")):
            with self.subTest(name):
                o = run(BG + code + f"setTimeout(()=>console.log('left '+({left})), 14700);", *ONE, "15", "--with", json.dumps(drive))
                self.assertEqual(o["console"], ["left 0"])

    def test_another_pace_counts_at_once(self):
        """what looked every five minutes while the car stood, and is to look every second now, doesn't wait for the five minutes; and the new interval first, then the old one away"""
        o = run(BG + "let looked=0, was=false; function look(){ looked++; setTimeout(look, car.driving?500:40000); } function update(){ if(car.driving&&!was) look(); was=car.driving; } look(); setTimeout(()=>console.log('looked '+(looked>12)), 61000);", *ONE, "62", "--with",
                '{"state":"stopped","then":[{"at":45,"state":"driving"}]}')
        self.assertEqual(o["console"], ["looked true"])
        o = run(BG + "let n=0, old=0, pace=0; function blink(){ n++; } function draw(){ const p=car.power>40?200:1000; if(p!==pace){ pace=p; const x=setInterval(blink, p); clearInterval(old); old=x; } } setTimeout(()=>console.log('blinks '+(n>25)), 9900);", *ONE, "10", "--with",
                '{"power":5,"then":[{"at":4,"power":60}]}')
        self.assertEqual(o["console"], ["blinks true"])

    def test_slow_loops_stay_one(self):
        """half a minute is over: this one counts them, and with one more begun by every call of draw() it would count thirty at a time"""
        self.assertEqual(self.counted("function draw(){ setTimeout(()=>{ n++; draw(); }, 30000); }", 100)[0], 3)
        self.assertLess(self.counted("function tick(){ n++; setTimeout(tick, 30000); } function draw(){ tick(); }", 100)[0], 115, "with every call of the gadget, and three times besides")

    def test_a_loop_ends_by_its_number(self):
        """a needle: many pictures a second while it moves, one look now and then while it rests. The number may be that of a frame or that of a timer"""
        o = run(BG + "let raf=0, t=0, k=0, late=0, off=false; function needle(){ k++; if(off) late++; if(k%40<20) raf=requestAnimationFrame(needle); else t=setTimeout(needle, 300); } function draw(){ if(!off) needle(); }"
                "setTimeout(()=>{ off=true; clearTimeout(t); cancelAnimationFrame(raf); }, 12000); setTimeout(()=>console.log('late '+late), 14900);", *ONE, "15")
        self.assertEqual(o["console"], ["late 0"])

    def test_a_word_in_a_remark_stops_nothing(self):
        """"last update, " in another timer made the gadget believe that the program calls update() itself: a trip meter that adds up in there stood still, and a warning never came"""
        for words in ("shared.t = 'last update (km) ' + 1;", "// every so often: update() runs much more often than that\n shared.t = 1;", "shared.t = `update (${1 + 1})`;", "shared.t = 'last update, ' + 1;", "/* then update, and draw */ shared.t = 1;", "['x'].forEach(x => shared.t = x + 'draw)');"):
            with self.subTest(words):
                o = run("let n=0;" + BG + "let km=0; function update(){ km++; } function draw(){} setInterval(()=>{ " + words + " }, 300); setTimeout(()=>console.log('counted '+(km>=3)), 4900);", *ONE, "5")
                self.assertEqual(o["console"], ["counted true"])

    def test_an_own_update_loop_gets_only_its_own_dt(self):
        n, big = self.counted("function update(dt){ n++; big=Math.max(big,dt); } let last=0; function loop(t){ const dt=(t-last)/1000; last=t; update(dt); requestAnimationFrame(loop); } requestAnimationFrame(loop);")
        self.assertLess(big, 0.5)
        n, big = self.counted("function update(dt){ n++; big=Math.max(big,dt); } let last=0; const step=t=>{ const dt=(t-last)/1000; last=t; update(dt); }; const loop=t=>{ step(t); requestAnimationFrame(loop); }; requestAnimationFrame(loop);")
        self.assertLess(big, 1.6, "a hidden loop: the gadget still calls update, but with seconds")

    def test_the_gadget_calls_draw_and_update(self):
        n, big = self.counted("function update(t){ big=t; } function draw(){ n++; }")
        self.assertGreater(n, 4)
        self.assertGreater(big, 3000)

    def test_unrelated_timers_in_draw_are_kept(self):
        o = run("let a=0; function draw(){" + BG + "[100,300,500].forEach(ms=>setTimeout(()=>{a++;}, ms)); } setTimeout(()=>console.log('a='+a), 2900);", *ONE, "3")
        self.assertGreaterEqual(int(o["console"][-1][2:]), 8)

    def test_arguments_by_name(self):
        for head, use in (("const draw = ctx =>", "ctx.fillRect(0,0,9,9)"), ("function draw(ctx, shared)", "if (typeof shared !== 'object') throw new Error('shared')"), ("const draw = ({ctx, car, t}) =>", "ctx.fillRect(0,0,9,9); if (car.speed === undefined || t === undefined) throw new Error('car')"),
                          ("async function draw(c, w, h)", "if (w !== 320 || h !== 240) throw new Error('size'); c.fillRect(0,0,w,h)"), ("function draw(dt)", "if (dt > 5) throw new Error('dt '+dt)"), ("const draw = async (time) =>", "if (!(time >= 0)) throw new Error('time')")):
            with self.subTest(head):
                o = run(f"{head} {{ {use}; }}")
                self.assertTrue(o["ok"], o)

    def test_timers_run_in_order_of_time(self):
        o = run(BG + "const s=[]; setTimeout(()=>s.push('a'),100); setTimeout(()=>s.push('b'),50); setTimeout(()=>s.push('c'),75); setTimeout(()=>console.log(s.join('')),400);", *ONE, "1")
        self.assertEqual(o["console"], ["bca"])

    def test_a_cancelled_frame_doesnt_run(self):
        o = run(BG + "let hit=0; requestAnimationFrame(()=>cancelAnimationFrame(b)); const b=requestAnimationFrame(()=>{hit++;}); setTimeout(()=>console.log('hit '+hit),300);", *ONE, "1")
        self.assertEqual(o["console"], ["hit 0"])


class Page(unittest.TestCase):
    def ok(self, code, *args, **kw):
        o = run(code, *args, **kw)
        self.assertTrue(o["ok"], o)
        return o

    def test_created_canvas_becomes_the_page(self):
        code = "const canvas=document.createElement('canvas'); canvas.width=320; canvas.height=240; canvas.style.width='320px'; document.body.appendChild(canvas); const ctx=canvas.getContext('2d'); let hit=0; canvas.addEventListener('click',()=>{hit++;}); function draw(){ctx.fillStyle=hit?'#00ff00':'#ff0000';ctx.fillRect(0,0,320,240);}"
        self.assertEqual(pixel(code, 160, 120), (255, 0, 0))
        self.assertEqual(pixel(code, 160, 120, "--with", '{"taps":[[10,10]]}'), (0, 255, 0))
        self.assertIn("already has a canvas", " ".join(run(code)["notes"]))

    def test_canvas_of_an_offscreen_context(self):
        self.ok(BG + "const s=new OffscreenCanvas(50,40), c=s.getContext('2d'); if (c.canvas!==s || c.canvas.width!==50 || ctx.canvas!==canvas) throw new Error('canvas');")

    def test_browser_names_exist(self):
        self.ok(BG + "if (!CanvasRenderingContext2D.prototype.roundRect || !(ctx instanceof CanvasRenderingContext2D) || !(canvas instanceof HTMLCanvasElement) || !(new Image() instanceof HTMLImageElement)) throw new Error('names');"
                "const m=ctx.getTransform().translate(10,20).rotate(90).scale(2); const p=m.inverse().transformPoint(new DOMPoint(10,24)); if (Math.abs(p.x-2)>1e-5||Math.abs(p.y)>1e-5) throw new Error(JSON.stringify(p)); ctx.setTransform(new DOMMatrix([1,0,0,1,5,5])); if (ctx.getTransform().e!==5) throw new Error('e');")

    def test_font_reads_back_like_a_browser(self):
        self.ok(BG + "ctx.font='24px sans-serif'; if (parseInt(ctx.font,10)!==24) throw new Error(ctx.font); ctx.font='bold 30px sans-serif'; if (!ctx.font.startsWith('bold 30px')) throw new Error(ctx.font); if (ctx.textAlign!=='start') throw new Error(ctx.textAlign); ctx.letterSpacing='0.1em'; if (ctx.letterSpacing!=='0.1em') throw new Error(ctx.letterSpacing); const a=ctx.measureText('AAAAAAAAAA').width; ctx.letterSpacing='0px'; const b=ctx.measureText('AAAAAAAAAA').width; if (Math.abs(a-b-30)>4) throw new Error('em '+(a-b));")

    def test_once_and_duplicates(self):
        o = self.ok("let a=0,b=0; canvas.addEventListener('click',()=>{a++;},{once:true}); const f=()=>{b++;}; addEventListener('click',f); addEventListener('click',f); function draw(){" + BG + "} setTimeout(()=>console.log(a+' '+b),2500);", "--with", '{"taps":[[9,9],[9,9],[9,9]]}', "--seconds", "3")
        self.assertEqual(o["console"], ["1 3"])

    def test_a_tap_shows_at_once(self):
        code = "let on=false; canvas.addEventListener('click',()=>{on=!on;}); function draw(){ctx.fillStyle=on?'#00ff00':'#ff0000';ctx.fillRect(0,0,320,240);}"
        self.assertEqual(pixel(code, 9, 9, "--with", '{"taps":[[160,120]]}', "--seconds", "0.7"), (0, 255, 0))

    def test_console(self):
        o = self.ok(BG + "console.log(NaN, {a:NaN,b:[Infinity]}, undefined, null); console.log('n 12'); console.log('n 1'); console.log(new Map([['k',1]]));")
        self.assertEqual(o["console"], ['NaN {"a":"NaN","b":["Infinity"]} undefined null', "n 12", "n 1", '{"k":1}'])

    def test_local_storage_is_a_store(self):
        self.ok(BG + "localStorage.best='3'; if (!('best' in localStorage) || Object.keys(localStorage).join()!=='best' || JSON.stringify(localStorage)!=='{\"best\":\"3\"}' || localStorage.length!==1 || localStorage.getItem('x')!==null) throw new Error(Object.keys(localStorage).join());")

    def test_own_var_data_survives(self):
        self.ok("var data=[1,2,3]; function draw(){" + BG + "data.map(x=>x);} hana.put({w:1}); setTimeout(()=>hana.put({w:2}),300);", "--with", '{"data":{"q":1},"then":[{"at":1,"data":{"q":2}}]}', "--seconds", "3")

    def test_world_clock(self):
        o = self.ok(BG + "const d=new Date(Date.UTC(2026,6,1,12,0)), w=new Date(Date.UTC(2026,11,24,12,0)); const f=(x,z)=>x.toLocaleTimeString('en-GB',{timeZone:z,hour:'2-digit',minute:'2-digit'}); console.log(f(d,'America/New_York'),f(w,'America/New_York'),f(d,'Europe/London'),f(w,'Europe/Paris'),f(w,'UTC'),f(w,'Asia/Kolkata'),f(w,'Australia/Sydney'),f(w,'Pacific/Honolulu'),f(w,'+02:00'),f(w,'Asia/Tokyo')); f(w,'Mars/Base');")
        self.assertEqual(o["console"], ["08:00 07:00 13:00 13:00 12:00 17:30 23:00 02:00 14:00 21:00"])
        self.assertIn("Mars/Base", " ".join(o["notes"]))

    def test_where_and_for_whom(self):
        """the time is that of the phone, the words are in the language of the owner: nothing is Japanese by itself"""
        code = BG + """const d = new Date(Date.UTC(2026, 11, 24, 16, 4)), z = Intl.DateTimeFormat().resolvedOptions(); console.log([d.getHours(), d.toLocaleDateString(undefined, { weekday: 'long' }), d.toLocaleTimeString([], { hour: 'numeric', minute: '2-digit' }),
          (12345).toLocaleString(undefined, { notation: 'compact' }), navigator.language, navigator.languages[1], z.timeZone, z.locale, new Intl.RelativeTimeFormat(undefined, { numeric: 'auto' }).format(-1, 'day'), d.toLocaleTimeString('en-GB', { timeZone: z.timeZone })].join(' | '));"""
        NEW_YORK = "11 | Thursday | 11:04 AM | 12K | en-US | en | -05:00 | en-US | yesterday | 11:04:00"
        for args, want in ((("--taste", "en", "--zone", "LOC5"), NEW_YORK), (("--zone", "LOC5", "--with", '{"language": "en"}'), NEW_YORK), ((), "1 | 金曜日 | 1:04 | 1.2万 | ja-JP | ja | Asia/Tokyo | ja-JP | 昨日 | 1:04:00"),
                           (("--taste", "en", "--zone", "LOC-5:30"), "21 | Thursday | 9:34 PM | 12K | en-US | en | +05:30 | en-US | yesterday | 21:34:00"), (("--taste", "en", "--zone", "LOC0"), "16 | Thursday | 4:04 PM | 12K | en-US | en | UTC | en-US | yesterday | 16:04:00")):
            with self.subTest(args): self.assertEqual(self.ok(code, *args)["console"], [want])
        o = self.ok(BG + "new Date().toLocaleTimeString('en-GB', { timeZone: 'Mars/Base' });")
        self.assertIn("the gadget's own time", " ".join(o["notes"]))
        self.assertNotIn("Japan", " ".join(o["notes"]))

    def test_tools_of_a_browser(self):
        o = self.ok(BG + """const out = [], say = v => out.push(typeof v === 'string' ? v : JSON.stringify(v));
          const a = { d: new Date(5), m: new Map([[1, { x: [1, 2] }]]), u: new Uint8Array([1, 2]) }; a.self = a; const b = structuredClone(a); say([+b.d, b.m.get(1).x, b.u.length, b.self === b, b.m !== a.m]);
          say(atob(btoa('hello?'))); say(Array.from(new TextEncoder().encode('あa🔋'))); say(new TextDecoder().decode(new TextEncoder().encode('値 3.5 kW 🔋')));
          class Store extends EventTarget { put(v) { this.dispatchEvent(new CustomEvent('new', { detail: v })); } } const s = new Store(); s.addEventListener('new', e => say(e.detail)); s.put(7);
          const c = new AbortController(); c.signal.addEventListener('abort', () => say('stopped')); c.abort(); say(c.signal.aborted); say(crypto.randomUUID().length); console.log(out.join(' '));""")
        self.assertEqual(o["console"], ["[5,[1,2],2,true,true] hello? [227,129,130,97,240,159,148,139] 値 3.5 kW 🔋 7 stopped true 36"])

    def test_numbers_and_dates_in_words(self):
        o = self.ok(BG + """const d = new Date(2026, 11, 24, 15, 4, 5), J = 'ja-JP', yen = { style: 'currency', currency: 'JPY' }; console.log([
          (1500.4).toLocaleString(J, yen), (-3).toLocaleString(J, yen), (12.5).toLocaleString('en-US', { style: 'currency', currency: 'USD' }), (1234.5).toLocaleString('de-DE'), (12345).toLocaleString(J, { notation: 'compact' }), (1234).toLocaleString('en', { notation: 'compact' }),
          (123456).toLocaleString('en', { maximumSignificantDigits: 3 }), (12).toLocaleString(J, { style: 'unit', unit: 'kilometer-per-hour' }), (0.256).toLocaleString(J, { style: 'percent' }), d.toLocaleDateString('sv-SE'), d.toLocaleString('sv-SE'), d.toLocaleDateString('en-CA'),
          d.toLocaleDateString('ja-JP-u-ca-japanese', { era: 'long', year: 'numeric', month: 'long', day: 'numeric' }), new Date(2019, 4, 1).toLocaleDateString('ja-JP-u-ca-japanese', { year: 'numeric', month: 'long' }),
          new Intl.DateTimeFormat('en-US', { timeZone: 'America/New_York', hour: '2-digit', minute: '2-digit' }).formatToParts(d).find(p => p.type === 'hour').value, new Intl.RelativeTimeFormat('ja', { numeric: 'auto' }).format(-1, 'day'), new Intl.RelativeTimeFormat('ja').format(3, 'hours')].join(' | '));""")
        self.assertEqual(o["console"], ["￥1,500 | -￥3 | $12.50 | 1.234,5 | 1.2万 | 1.2K | 123,000 | 12 km/h | 26% | 2026-12-24 | 2026-12-24 15:04:05 | 2026-12-24 | 令和8年12月24日 | 令和元年5月 | 01 | 昨日 | 3 時間後"])

    def test_pictures(self):
        from PIL import Image
        import base64, io
        b = io.BytesIO(); Image.new("RGB", (8, 6), (0, 255, 0)).save(b, "PNG")
        inside = "data:image/png;base64," + base64.b64encode(b.getvalue()).decode()
        self.assertEqual(pixel(BG + f"const im=new Image(); im.onload=()=>ctx.drawImage(im,0,0,320,240); im.src='{inside}';", 100, 100), (0, 255, 0))
        code = BG + "const all=[...Array(30).keys()].map(i=>{const im=new Image(); im.src='a.png?'+i; return im;}); const more=[...Array(20).keys()].map(()=>{const im=new Image(); im.src='a.png'; return im.decode();}); Promise.all([...all.map(x=>x.decode()),...more]).then(()=>{ctx.drawImage(all[29],0,0,320,240);});"
        self.assertEqual(pixel(code, 100, 100, files={"a.png": b.getvalue()}), (0, 255, 0))
        self.assertIn("no internet", " ".join(run(BG + "const im=new Image(); im.src='https://example.com/a.png'; im.onerror=()=>{}; fetch('https://x.y/z').catch(e=>console.warn(e.message));")["notes"]))

    def test_what_isnt_drawn_reads_as_transparent(self):
        o = run("""const out = [], a = (x, y) => out.push(Array.from(ctx.getImageData(x, y, 1, 1).data).join());
          a(5, 5); ctx.fillStyle = '#fff'; ctx.fillRect(0, 0, 50, 50); a(5, 5); a(60, 60); ctx.fillStyle = 'rgba(255,0,0,.5)'; ctx.fillRect(100, 0, 50, 50); a(110, 10);
          ctx.clearRect(0, 0, 20, 20); a(5, 5); ctx.fillStyle = '#000'; ctx.fillRect(0, 0, 320, 240); a(60, 60); console.log(out.join(' ')); function draw() {}""", *ONE, "1")
        self.assertEqual(o["console"], ["0,0,0,0 255,255,255,255 0,0,0,0 255,0,0,128 0,0,0,0 0,0,0,255"])
        # 描き足しが続いて、画面の上にじかに重ねるようになっても同じ
        o = run("let n = 0; function draw() { ctx.globalCompositeOperation = 'destination-out'; ctx.fillStyle = 'rgba(0,0,0,.3)'; ctx.fillRect(0, 0, 320, 240); ctx.globalCompositeOperation = 'source-over'; ctx.fillStyle = '#0f0'; ctx.fillRect(100, 100, 20, 20); if (++n === 40) { const d = ctx.getImageData(0, 0, 320, 240).data; console.log(d[3], d[(110 * 320 + 110) * 4 + 3]); } requestAnimationFrame(draw); } draw();", *ONE, "6")
        self.assertEqual(o["console"][:1], ["0 255"])

    def test_shapes_that_vanish_are_reported(self):
        """座標が数でないものは、ブラウザと同じで黙って消える。どの行かを伝える"""
        o = run("function draw(){ " + BG + "\n  const h = car.history('power', 60);\n  ctx.beginPath(); h.forEach((p, i) => ctx.lineTo(i * 4, 120 - p));\n  ctx.stroke(); }")
        self.assertTrue(any("lineTo in line 3 got a coordinate that isn't a number" in n for n in o["notes"]), o["notes"])
        o = run("function draw(){ " + BG + "\n  ctx.beginPath(); car.history('power', 60).forEach((p, i) => ctx.lineTo(i * 4, 120 - p.v)); ctx.strokeStyle='#fff'; ctx.stroke(); }")
        self.assertFalse(any("isn't a number" in n for n in o["notes"]), o["notes"])

    def test_given_history_and_timed_taps(self):
        """試しで、履歴・触る時刻・センサーの返事の移り変わりを決められる"""
        import json as J
        w = lambda **k: ("--with", J.dumps(k))
        o = run("console.log(car.history('power', 60).map(p => p.t + ':' + p.v).join(' ')); function draw(){ " + BG + " }", *w(history={"power": [3, 5, 4]}), "--seconds", "1")
        self.assertIn("-60:3 -30:5 0:4", " ".join(o["console"]))
        o = run("canvas.onclick = () => console.log('tap ' + (performance.now() / 1000).toFixed(1)); function draw(){ " + BG + " }", *w(taps=[[10, 10, 2], [10, 10, 3.5]]), "--seconds", "5")
        self.assertEqual([c for c in o["console"] if c.startswith("tap")], ["tap 2.0", "tap 3.5"])
        o = run("const s = hw.i2c(0x44); setInterval(() => { try { console.log('t' + Math.floor(performance.now() / 1000) + '=' + s.receive(1)[0]); } catch (e) { console.log('gone'); } }, 1000); function draw(){ " + BG + " }",
                *w(i2c={"0x44": {"receive": [7]}}, then=[{"at": 2.5, "i2c": {}}]), "--seconds", "5")
        self.assertIn("t1=7", o["console"]); self.assertIn("gone", o["console"])

    def test_what_would_do_nothing_is_reported(self):
        o = run("for (let i = 0; i < 5; i++) hana.sound({hz: 200 + i, volume: 0.1}); function draw(){ " + BG + " }")
        self.assertTrue(any("only 4 sounds" in n for n in o["notes"]), o["notes"])

    def test_other_screen_sizes(self):
        from PIL import Image
        code = "const W = canvas.width, H = canvas.height; function draw(){ ctx.fillStyle='#fff'; ctx.fillRect(0, 0, W, H); ctx.fillStyle='#f00'; ctx.fillRect(W - 8, H - 8, 8, 8); const w = Math.min(W, 466), h = Math.min(H, 466), d = ctx.getImageData(0, 0, w, h); if (d.width !== w || d.height !== h || innerWidth !== W || screen.height !== H) throw new Error('size'); }"
        for w, h in ((320, 240), (240, 320), (135, 240), (128, 128), (466, 466), (960, 540), (1280, 720)):
            with self.subTest(f"{w}x{h}"), tempfile.TemporaryDirectory() as d:
                o = run(code, "--size", f"{w}x{h}", "--picture", f"{d}/a.png", "--sheet", f"{d}/s.png")
                self.assertTrue(o["ok"], o)
                a, s = Image.open(f"{d}/a.png").convert("RGB"), Image.open(f"{d}/s.png").convert("RGB")
                self.assertEqual((a.size, a.getpixel((w - 2, h - 2)), a.getpixel((2, 2)), s.size), ((w, h), (255, 0, 0), (255, 255, 255), (660, 417)))

    def test_offscreen_limits(self):
        self.ok(BG + "const s=new OffscreenCanvas(960,240); if (s.width!==960) throw new Error('w'); const m=[...Array(52)].map(()=>new OffscreenCanvas(60,40)); if (m.length!==52) throw new Error('n');")
        o = run(BG + "new OffscreenCanvas(3000,10);")
        self.assertIn("2048", o["error"])
        o = run("function draw(){" + BG + "new OffscreenCanvas(100,100).getContext('2d').fillRect(0,0,9,9);}", *ONE, "8")
        self.assertTrue(o["ok"], "canvases that are no longer used must not add up")

    def test_a_clip_set_once_stays_round(self):
        code = "ctx.beginPath(); ctx.arc(160,120,100,0,7); ctx.clip(); function draw(){ctx.fillStyle='#00ff00';ctx.fillRect(0,0,320,240);}"
        self.assertEqual(pixel(code, 70, 30), (0, 0, 0))
        self.assertEqual(pixel(code, 160, 120), (0, 255, 0))

    def test_trails_fade_out_and_stay_fast(self):
        code = "ctx.fillStyle='#fff'; ctx.fillRect(0,0,320,240); let n=0; function draw(){ ctx.fillStyle='rgba(0,0,0,.08)'; ctx.fillRect(0,0,320,240); n++; requestAnimationFrame(draw); }"
        self.assertLess(max(pixel(code, 50, 50, *ONE, "9")), 25)

    def test_too_much_drawing_is_all_there(self):
        code = "function draw(){" + BG + "ctx.strokeStyle='#fff'; for(let k=0;k<40;k++){ctx.beginPath(); for(let i=0;i<3000;i++) ctx.lineTo(i%320,(i*7+k*13)%200); ctx.stroke();} ctx.fillStyle='#00ff00'; ctx.fillRect(100,210,20,20);}"
        o = run(code, *ONE, "0.3")
        self.assertEqual([x for x in o["notes"] if "missing" in x], [])
        self.assertEqual(pixel(code, 110, 220, *ONE, "0.3"), (0, 255, 0))


class Errors(unittest.TestCase):
    def bad(self, code, *want, args=()):
        o = run(code, *args)
        self.assertFalse(o["ok"], "it should have failed")
        for w in want: self.assertIn(w, f"{o['error']} | line {o['line']} | {o['code']}")
        return o

    def test_memory(self):
        self.bad("const a=[]; for(let i=0;i<1e7;i++) a.push({x:i,y:i});", "out of memory", "typed array")

    def test_async(self):
        self.bad("async function main(){ " + BG + " await 0;\n nosuch.x; } main();", "nosuch", "line 2")
        self.bad("async function draw(){ " + BG + "\n await null;\n car.trip.x.y; }", "line 3")
        self.assertTrue(run(BG + "car.read('VCM','221299').then(()=>{});")["ok"], "a missing answer isn't a mistake in the program")

    def test_top_level_await(self):
        self.assertTrue(run(BG + "const t = await (await fetch('t.json')).json(); function draw(){ ctx.fillText(t.a, 9, 90); }", files={"t.json": b'{"a":"x"}'})["ok"])
        self.bad("await 0;\nthrow new Error('at the top');", "at the top", "line 2")
        self.assertTrue(run("export default function draw(){" + BG + "}")["ok"])

    def test_hints(self):
        self.bad("import x from 'y';\nfunction draw(){}", "isn't available", "line 1")
        self.bad("const a: number = 3;", "TypeScript")

    def test_a_looping_error_ends(self):
        for code in ("throw { toString(){ for(;;){} } };", "class E extends Error { get stack(){ for(;;){} } } throw new E('x');", "function draw(){ throw { toString(){ for(;;){} } }; }"): self.bad(code)

    def test_long_japanese_lines_stay_whole(self):
        o = self.bad("throw new Error('" + "電池の温度が高い" * 40 + "');")
        self.assertNotIn("\ufffd", o["error"] + o["code"])

    def test_inline_handlers(self):
        self.assertIn("addEventListener", " ".join(run('<body onload="init()">\n<canvas id="c"></canvas>\n<script>function init(){}\n' + BG + "</script></body>")["notes"]))

    def test_log(self):
        self.bad("hana.log('充電', {a:1});" + BG, "1 to 24 letters")
        self.bad("hana.log('x');" + BG, "object")
        self.bad("hana.log('raw', {a: 1});" + BG, "the gadget's own record")
        self.bad("hana.log('x', {t: 'x'.repeat(1800)});" + BG, "too wide")
        o = run(BG + "hana.log('cell_voltage_trend', {mv: car.cellMv.slice(0,3), at: {km: 3.123456789}, n: NaN, big: 1766520000000});")
        self.assertIn('"mv1":', o["actions_in_the_trial"][0])
        self.assertIn('"at_km":3.1234568,"n":null,"big":1766520000000', o["actions_in_the_trial"][0])


class Rehearsal(unittest.TestCase):
    def says(self, code, w, *args):
        o = run(BG + code, "--with", json.dumps(w), "--seconds", "0.5", *args)
        self.assertTrue(o["ok"], o)
        return o

    def test_unread_values_have_the_real_shape(self):
        o = self.says("console.log(car.temps.map(x=>x).length, car.cellMv.length, car.trip.km.toFixed(1), JSON.stringify(car.gear), car.charging);", {"temps": None, "cellMv": None, "trip": None, "gear": None, "charging": None})
        self.assertEqual(o["console"], ['0 0 -- "" false'])

    def test_everything_the_car_knows(self):
        """car.get('名前'): 見本の値・一覧・with の values・知らない名前には似た名前"""
        r = run("console.log(car.get('motorTemp'), car.get('cellVolts').length, car.get('restVolts').length, typeof car.get('hazard'))")
        self.assertIn("38 96 63 number", " ".join(r["console"]))
        r = run("console.log(car.get('motorTemp'), car.get('soh') > 80)", "--with", '{"values": {"motorTemp": 95}, "then": [{"at": 1, "values": {"motorTemp": 101}}]}')
        self.assertIn("95 true", " ".join(r["console"]))
        r = run("let a = []; function draw() { a.push(car.get('motorTemp')); } setTimeout(() => console.log([...new Set(a)].join()), 1800)", "--with", '{"values": {"motorTemp": 95}, "then": [{"at": 1, "values": {"motorTemp": 101}}]}')
        self.assertIn("95,101", " ".join(r["console"]))
        r = run("car.get('moterTemp')")
        self.assertFalse(r["ok"])
        self.assertIn("motorTemp", json.dumps(r))
        r = run("console.log(car.get('soh'))", "--scene", "none")
        self.assertIn("NaN", " ".join(r["console"]))

    def test_state_brings_its_values(self):
        o = self.says("console.log(car.speed, car.gear, car.plug, isNaN(car.chargeKw), car.driving);", {"state": "charging"})
        self.assertEqual(o["console"], ["0 P 2 false false"])
        o = self.says("console.log(car.speed, JSON.stringify(car.gear), car.power, car.live);", {"state": "off"})
        self.assertEqual(o["console"], ['NaN "" NaN false'])
        o = run("let s=''; function draw(){" + BG + "const n=car.state+Math.round(car.speed); if(n!==s) console.log(s=n);}", "--with", '{"then":[{"at":1,"state":"off"},{"at":2,"state":"driving"}]}', "--seconds", "3")
        self.assertRegex(" ".join(o["console"]), r"^driving5\d .*offNaN driving\d\d")

    def test_loose_shapes_are_understood(self):
        o = run("canvas.onclick=()=>console.log('hit'); function draw(){" + BG + "}", "--with", '{"taps":[160,120],"hour":"21:30","accel":{"x":0.1,"y":0,"z":1},"dahs":3}', "--seconds", "1.5")
        self.assertIn("hit", o["console"])
        self.assertIn('"dahs"', " ".join(o["notes"]))
        o = self.says("console.log(new Date().getHours(), new Date().getMinutes(), device.accel.x);", {"hour": "21:30", "accel": {"x": 0.1, "y": 0, "z": 1}})
        self.assertEqual(o["console"], ["21 30 0.1"])

    def test_early_end_is_told(self):
        o = run("function draw(){" + BG + "const t=performance.now(); let q=0; for(let i=0;i<3e6;i++) q+=Math.sin(i); ctx.fillText(q,9,99); requestAnimationFrame(draw);}", *ONE, "50", timeout=100)
        self.assertIn("the trial stopped after", " ".join(o["notes"]))

    def test_page_over_any_page(self):
        """手引きの「ひととき、どのページの上にも」: 信号で出し、動いたら戻す。途中で人がめくっていたら、触らない"""
        code = "let back = null; function update() { const wait = car.state === 'driving' && car.speed === 0; if (wait && back === null && device.page !== 'plans') { back = device.page; hana.show('plans'); } if (!wait && back !== null) { if (device.page === 'plans') hana.show(back); back = null; } }"
        w = {"page": "yen", "speed": 40, "then": [{"at": 2, "speed": 0}, {"at": 6, "speed": 30}]}
        o = run(code, "--background", *ONE, "9", "--with", json.dumps(w))
        self.assertEqual([x for x in o["actions_in_the_trial"] if "show" in x], ['hana.show {"name":"plans"} at 2.0 s', 'hana.show {"name":"yen"} at 6.0 s'], o)
        w["then"].insert(1, {"at": 4, "page": "scope"})
        o = run(code, "--background", *ONE, "9", "--with", json.dumps(w))
        self.assertEqual([x for x in o["actions_in_the_trial"] if "show" in x], ['hana.show {"name":"plans"} at 2.0 s'], o)

    def test_pretended_values_reach_the_history(self):
        code = BG + "setTimeout(() => { const h = car.history('power', 60), l = h[h.length - 1], old = h[0]; console.log('now', l.v, l.min, l.max, 'old', old.v === -9, 'car', car.power, 'soc', car.history('soc', 60).pop().v > 20); }, 3000); function draw() {}"
        o = run(code, "--scene", "regen", "--seconds", "4", "--with", '{"power": -9}')
        self.assertIn("now -9 -9 -9 old false car -9 soc true", " ".join(o["console"]), o)
        o = run(code.replace("60)", "2)", 1), *ONE, "4", "--with", '{"power": 5, "then": [{"at": 1, "power": 40}]}')
        self.assertIn("now 40 40 40", " ".join(o["console"]), o)

    def test_nightfall_on_the_way(self):
        o = run(BG + "const a = []; setInterval(() => a.push(new Date().getHours()), 1000); setTimeout(() => console.log(a.join()), 3500); function draw() {}", *ONE, "4", "--with", '{"hour": 16.5, "then": [{"at": 1.5, "hour": 21}]}')
        self.assertIn("16,21,21", " ".join(o["console"]), o)

    def test_motion_follows_the_pretended_tilt(self):
        o = run(BG + "device.motion(8); setTimeout(() => { const m = device.motion(100), s = a => sci.stats(a).mean; console.log([s(m.x), s(m.y), s(m.z)].map(v => Math.round(v * 5) / 5).join()); }, 2500); function draw() {}", *ONE, "3", "--with", '{"accel": [0.4, 0, 1]}')
        self.assertIn("0.4,0,1", " ".join(o["console"]), o)

    def test_a_car_without_it(self):
        """with "has": as in a car that doesn't give this value. The program goes on asking car.has()"""
        code = "let s = ''; function draw() {" + BG + " const t = [car.has('soc'), car.soc, car.get('soc'), car.has('rpm'), isNaN(car.rpm)].join(); if (t !== s) console.log(s = t); }"
        o = run(code, *ONE, "2", "--with", '{"has": {"soc": false}, "then": [{"at": 1, "has": {"rpm": false}}]}')
        self.assertTrue(o["ok"], o)
        self.assertEqual(o["console"], ["false,NaN,NaN,true,false", "false,NaN,NaN,false,true"])
        o = run(code, *ONE, "1", "--with", '{"get": 5, "watch": null}')
        self.assertTrue(o["ok"], "a function of car is never replaced")
        self.assertIn('"get" is neither a car value nor an option', " ".join(o["notes"]))

    def test_an_alert_doesnt_speak_to_muse(self):
        o = run(BG + "hana.alert({value: 'soc', below: 20, say: 'charge', ask_muse: true});", *ONE, "1")
        self.assertIn("hana.ask", " ".join(o["notes"]))
        self.assertNotIn("ask_muse", " ".join(o["actions_in_the_trial"]))

    def test_page_names(self):
        o = run(BG + "console.log(device.page, device.pages.length); function draw() {}", *ONE, "1")
        self.assertIn("main 0", " ".join(o["console"]), o)

    def test_notice_with_a_length(self):
        o = run("let n = 0; function update() { if (n++ === 1) { hana.notify('渋滞', '10 分', {seconds: 5}); hana.dismiss(); } }", "--background", *ONE, "4")
        t = " ".join(o["actions_in_the_trial"])
        self.assertIn('"seconds":5', t); self.assertIn("hana.dismiss", t)

    def test_picture_of_a_layer(self):
        """別紙の背景は、そのまま・ずらして・拡大して・薄くして置いても、同じ色になる"""
        code = "const l = new OffscreenCanvas(320, 240), g = l.getContext('2d'); g.fillStyle = '#c04020'; g.fillRect(0, 0, 320, 240); g.fillStyle = '#2040c0'; g.fillRect(100, 100, 100, 100);"
        for put, x, y, want in (("ctx.drawImage(l, 0, 0)", 150, 150, (32, 64, 192)), ("ctx.drawImage(l, 0, 0)", 50, 50, (192, 64, 32)), ("ctx.drawImage(l, 20, 10)", 210, 150, (32, 64, 192)), ("ctx.drawImage(l, -30, -30)", 80, 80, (32, 64, 192)),
                                ("ctx.drawImage(l, 100, 100, 100, 100, 0, 0, 320, 240)", 10, 10, (32, 64, 192)), ("ctx.drawImage(l, 100, 100, 100, 100, 40, 40, 50, 50)", 60, 60, (32, 64, 192)), ("ctx.globalAlpha = 0.5; ctx.drawImage(l, 0, 0)", 150, 150, (16, 32, 96))):
            p = pixel(code + f"function draw() {{ ctx.fillStyle = '#000'; ctx.fillRect(0, 0, 320, 240); {put}; ctx.globalAlpha = 1; }}", x, y, *ONE, "1")
            self.assertTrue(all(abs(a - b) <= 9 for a, b in zip(p, want)), (put, p, want))

    def test_repeated_outlined_text(self):
        """使い回した輪郭でも、初めて描いたときと同じ絵。場所・太さ・回し方が違えば、別のもの"""
        head = "function word(x, y, w, r) { ctx.save(); ctx.translate(x, y); ctx.rotate(r); ctx.font = 'bold 40px sans-serif'; ctx.lineWidth = w; ctx.strokeStyle = '#fff'; ctx.strokeText('8月', 0, 0); ctx.restore(); }"
        body = "ctx.fillStyle = '#000'; ctx.fillRect(0, 0, 320, 240); word(10.3, 60.7, 3, 0); word(150, 60, 9, 0); word(60, 170, 3, 0.4); word(200.5, 200, 3, 0);"
        from PIL import Image, ImageChops
        with tempfile.TemporaryDirectory() as d:
            for n, c in (("a", f"let k = 0; function draw() {{ if (!k++) {{ {body} }} }}"), ("b", f"setInterval(() => {{ {body} }}, 50); function draw() {{}}")): self.assertTrue(run(head + c, "--picture", f"{d}/{n}.png", *ONE, "1")["ok"])
            a, b = (Image.open(f"{d}/{n}.png").convert("RGB") for n in "ab")
            self.assertGreater(sum(a.convert("L").histogram()[200:]), 300)
            self.assertLess(max(v for _, v in ImageChops.difference(a, b).getextrema()), 10)

    def test_motion_starts_empty(self):
        self.assertTrue(run("let n=0; function draw(){" + BG + "const m=device.motion(256), f=sci.fft(m.z,m.hz); if(!n++ && m.z.length) throw new Error('not empty'); ctx.fillText(f.mag.length,9,99);}")["ok"])

    def test_limits_are_told(self):
        o = run("function draw(){" + BG + "hana.sync(); hana.ask('x');}")
        self.assertIn("hana.sync was called", " ".join(o["notes"]))
        o = run("canvas.onclick=()=>hana.ask('x'); function draw(){" + BG + "}")
        self.assertNotIn("hana.ask", " ".join(o["notes"]), "the trial's own tapping doesn't count")

    def test_shared_never_hides_the_car(self):
        o = run(BG + "shared.speed=5; const h=car.history('speed',60); if (h.length<3) throw new Error('replaced');", *ONE, "0.3")
        self.assertTrue(o["ok"], o)
        self.assertIn("name of a car value", " ".join(o["notes"]))

    def test_numbers(self):
        o = run(BG + "console.log(sci.ticks(0,1,10).join(), sci.interp([0,NaN,10],[0,5,10],5), sci.fft([1,2],1).n, car.history('power',3600,50).at(-1).t);")
        self.assertEqual(o["console"], ["0,0.1,0.2,0.3,0.4,0.5,0.6,0.7,0.8,0.9,1 5 0 0"])


class Watching(unittest.TestCase):
    def test_the_end_of_a_watch(self):
        """car.watch gives back a function that ends it. Whoever hands that to clearInterval means the same"""
        for end in ("stop()", "clearInterval(stop)", "clearTimeout(stop)"):
            o = run(BG + "let n = 0, at = -1; const stop = car.watch('VCM', '221304', 0.2, () => { n++; }); setTimeout(() => { " + end + "; at = n; }, 900); setTimeout(() => console.log('then', at > 1, n - at), 1900); function draw() {}", *ONE, "3")
            self.assertIn("then true 0", " ".join(o["console"]), (end, o["console"]))


class StandIn(unittest.TestCase):
    """tools/gadget.py, for people without a gadget: the same rules and words as in hana_prog.c (test/prog/harness.c asks the real one the same)"""
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.d = pathlib.Path(self.tmp.name)
        for f in ("screens/main.js", "screens/big-numbers-for-grandma.js", "screens/standard.js", "screens/yen.js", "programs/count-hard-braking.js", "programs/add-up-the-climbs.js"):
            (self.d / "workspace/hana-log" / f).parent.mkdir(parents=True, exist_ok=True)
            (self.d / "workspace/hana-log" / f).write_text("function draw() {" + BG + "} // " + f if f[0] == "s" else "function update() { shared.x = 1; } // " + f)

    def say(self, cmd, **params):
        r = subprocess.run([sys.executable, TOOLS / "gadget.py", cmd, json.dumps(params)], cwd=self.d, capture_output=True, text=True, timeout=120, env=dict(os.environ, HANASIM=SIM, HANASIM_FONTS=FONTS))
        a = json.loads(r.stdout)
        return a["payload"] if a["ok"] else a["error"]["message"]

    def test_the_examples_of_the_manuals(self):
        """what stands in PROGRAMS.md and HARDWARE.md as an example runs as it is, whatever the car: the one with the most values, one with the official numbers alone"""
        some = [(m, k, code) for m in ("PROGRAMS.md", "HARDWARE.md") for k, code in enumerate(re.findall(r"```js\n(.*?)```", (TOOLS.parent / "components/hana" / m).read_text(encoding="utf-8"), re.S))]
        self.assertGreater(len(some), 4); (self.d / "ex.js").write_text("")
        for car in ("standard", "leaf"):
            self.assertIsInstance(self.say("hana.car", action="load", text=car), dict)
            for m, k, code in some:
                with self.subTest(m, example=k, car=car):
                    (self.d / "ex.js").write_text(code); self.assertIsInstance(r := self.say("hana.screen" if "ctx." in code else "hana.program", path="ex.js", name="ex"), dict, r)
        self.assertEqual(self.say("hana.car")["car"]["id"], "nissan-leaf-ze1"); self.assertIn("there is no file", self.say("hana.car", action="load", text="nowhere.tsv"))

    def test_names(self):
        S, P = "workspace/hana-log/screens/", "workspace/hana-log/programs/"
        self.assertEqual(self.say("hana.screen", path=S + "main.js")["version"], 1)
        for cmd, path in (("hana.screen", S + "big-numbers-for-grandma.js"), ("hana.screen", S + "standard.js"), ("hana.program", P + "count-hard-braking.js"), ("hana.program", P + "add-up-the-climbs.js")):
            self.assertEqual(self.say(cmd, path=path), "the name of this file can't be the name of a program: also give name, 1 to 16 letters, digits, - or _")
        self.assertIn("screens/main.js", (self.d / S / "main.js").read_text(), "the page that was there is still the same")
        self.assertEqual(self.say("hana.screen")["screens"], ["main"])
        self.assertEqual(self.say("hana.screen", path=S + "big-numbers-for-grandma.js", name="grandma")["screen"], "grandma")
        self.assertEqual(self.say("hana.screen", path=S + "yen.js", name="far-too-long-a-name"), "name must be 1 to 16 letters, digits, - or _")
        self.assertEqual(self.say("hana.program", code="function update() {}")["program"], "main", "code without a file")

    def test_first(self):
        for n in ("main", "yen"): self.say("hana.screen", path=f"workspace/hana-log/screens/{n}.js")
        a = self.say("hana.screen", action="first", name="yen")
        self.assertEqual((a["screens"], a["showing"], a["starts_with"]), (["yen", "main"], "yen", "yen"))
        a = self.say("hana.screen", action="first", name="standard")
        self.assertEqual((a["screens"], a["showing"], a["starts_with"]), (["yen", "main"], "standard", "standard"))
        self.assertNotIn("starts_with", self.say("hana.screen", action="first", name="last shown"))
        self.assertEqual(self.say("hana.screen", action="first", name="nope"), "there is no screen called nope")
        self.say("hana.screen", action="first", name="main")
        self.assertNotIn("starts_with", self.say("hana.screen", action="remove", name="main"))
        self.assertIn("first", self.say("hana.screen", action="nonsense", name="yen"))


if __name__ == "__main__":
    unittest.main()
