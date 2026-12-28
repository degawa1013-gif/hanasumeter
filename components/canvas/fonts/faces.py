"""What goes into the font pack: sources (pinned), master weights, character sets, CSS names.

Face ids are our own. Several sources reserve their name (OFL "Reserved Font Name": Orbitron, Audiowide, Share, Playfair
Display, Press Start 2P, Monoton, Lora, Quicksand, Comfortaa, Lobster, Righteous, DSEG, Source), and a subset is a modified version, so the original names appear only as
CSS aliases (what a program may ask for) and in NOTICE (where the shapes come from).
"""
import charsets as cs

GF_COMMIT = "4662aa00aa3cbe69de11428b65ead922c2ab9683"   # google/fonts, 2026-12-04
PIXELMPLUS_COMMIT = "d89b95f04eeb95bf98bb09cb9234a2f99d186df5"   # itouhiro/PixelMplus, 2013-06-02
MSYM_COMMIT = "10ecc14790612ca8fd164e3f4ffe9c16fc50d5b7"   # google/material-design-icons, 2026-10-23
STB_COMMIT = "6b5799bae8a1fe3792691ef4b72ae26434c3e799"   # nothings/stb, 2026-11-19 (stb_truetype 1.28)
DSEG_URL = "https://github.com/keshikan/DSEG/releases/download/v0.46/fonts-DSEG_v046.zip"   # 2020-03-15

def gf(path): return ("gf", path)
def dseg(path): return ("dseg", path)

# flags stored in the pack
JP, MONO, CAPS, PIXEL, EMOJI, ICONS, SYMBOLS, SERIF, ROUND, HAND, SEGMENT, KANA = (1 << i for i in range(12))

class Face:
    def __init__(self, id, src, chars, axes=None, flags=0, upem=512, tol=.0015, tol_text=None, jp="jp-gothic", bold=None, weight=400, emb=(110, 70), more=(), kern=True, digits=(), aliases="", note=""):
        self.__dict__.update(locals()); del self.__dict__["self"]
        self.aliases = [a.strip() for a in aliases.replace("\n", ",").split(",") if a.strip()]

LAT = cs.ASCII | cs.LATIN_EXTRA
FACES = [
 # ---- Japanese ----
 Face("jp-gothic", gf("ofl/notosansjp/NotoSansJP[wght].ttf"), cs.MAIN_TEXT | cs.MAIN_KANJI, {"wght": 500}, JP, tol=.003, tol_text=.0012, emb=(110, 15),
      more=[(gf("ofl/sourcesans3/SourceSans3[wght].ttf"), set(cs.SUPSUB), {"wght": 500}, 1.128)],
      aliases="""sans-serif, Noto Sans JP, Noto Sans CJK JP, Noto Sans Japanese, Noto Sans, Noto Sans CJK, Source Han Sans, Source Han Sans JP, Source Han Sans Japanese, Hiragino Sans, Hiragino Kaku Gothic ProN,
      Hiragino Kaku Gothic Pro, Hiragino Kaku Gothic StdN, Yu Gothic, Yu Gothic UI, Yu Gothic Medium, Meiryo, Meiryo UI, MS Gothic, MS PGothic, MS UI Gothic, Osaka, TakaoPGothic, TakaoGothic, IPAGothic, IPAPGothic,
      IPAexGothic, VL Gothic, VL PGothic, BIZ UDPGothic, BIZ UDGothic, BIZ UDP Gothic, UD Digi Kyokasho, M PLUS 1p, M PLUS 1, M PLUS 2, Zen Kaku Gothic New, Zen Kaku Gothic Antique, IBM Plex Sans JP, LINE Seed JP, Murecho,
      Sawarabi Gothic, Kosugi, Droid Sans Japanese, PingFang SC, PingFang TC, Microsoft YaHei, Noto Sans SC, Noto Sans KR, Dela Gothic One=900, Reggae One=800, Rampart One=900, Train One=800, Stick=300, 游ゴシック, 游ゴシック体, メイリオ, ＭＳ ゴシック, ＭＳ Ｐゴシック, ヒラギノ角ゴシック, ヒラギノ角ゴ ProN W3, ヒラギノ角ゴ Pro W3"""),
 Face("jp-maru", gf("ofl/zenmarugothic/ZenMaruGothic-Medium.ttf"), cs.SECOND_TEXT | cs.MAIN_KANJI, None, JP | ROUND, tol=.004, tol_text=.0015, emb=(110, 20),
      aliases="""ui-rounded, Zen Maru Gothic, M PLUS Rounded 1c, Rounded Mplus 1c, Rounded M+ 1c, Kosugi Maru, Kiwi Maru, Hiragino Maru Gothic ProN, Hiragino Maru Gothic Pro, Tsukimi Rounded, Mochiy Pop One,
      Mochiy Pop P One, Potta One, RocknRoll One, SF Pro Rounded, HGMaruGothicMPRO, HG丸ゴシックM-PRO, 丸ゴシック, ヒラギノ丸ゴ ProN W4, ヒラギノ丸ゴ Pro W4, Darumadrop One"""),
 Face("jp-mincho", gf("ofl/bizudpmincho/BIZUDPMincho-Bold.ttf"), cs.SECOND_TEXT | cs.SECOND_KANJI, None, JP | SERIF, tol=.004, tol_text=.0015, weight=600, emb=(90, 10),
      aliases="""Noto Serif JP, Noto Serif CJK JP, Source Han Serif, Source Han Serif JP, Hiragino Mincho ProN, Hiragino Mincho Pro, Yu Mincho, MS Mincho, MS PMincho, BIZ UDPMincho, BIZ UDMincho, Shippori Mincho,
      Shippori Mincho B1, Zen Old Mincho, Zen Antique, Zen Antique Soft, Sawarabi Mincho, Kaisei Opti, Kaisei Decol, Kaisei Tokumin, Kaisei HarunoUmi, Hina Mincho, New Tegomin, 游明朝, 游明朝体, ＭＳ 明朝, ＭＳ Ｐ明朝, ヒラギノ明朝 ProN, ヒラギノ明朝 ProN W3"""),
 Face("jp-hand", gf("ofl/kleeone/KleeOne-SemiBold.ttf"), cs.SECOND_TEXT | cs.SECOND_KANJI, None, JP | HAND, tol=.004, tol_text=.0015, emb=(110, 25),
      aliases="""Klee One, Klee, Yomogi, Zen Kurenaido, Hachi Maru Pop, Yusei Magic, Yuji Syuku, Yuji Boku, Yuji Mai, HG行書体, HGP行書体, HGS行書体, 行書体, 手書き, 手書きフォント, クレー, クレー One, HanaMinA, Aoyagi Reisho, あんずもじ, ふい字, しょかきさらり"""),
 # ---- neutral, instrument, table ----
 Face("ui", gf("ofl/inter/Inter[opsz,wght].ttf"), LAT | cs.LATIN_WIDE, {"opsz": 14, "wght": 500}, digits=("tnum",),
      aliases="""system-ui, -apple-system, BlinkMacSystemFont, ui-sans-serif, Inter, Arial, Helvetica, Helvetica Neue, Roboto, Open Sans, Lato, Montserrat, Poppins, Segoe UI, San Francisco, SF Pro, SF Pro Display, SF Pro Text,
      SF UI Display, SF UI Text, Ubuntu, Cantarell, Oxygen, Oxygen Sans, Fira Sans, Source Sans Pro, Source Sans 3, Work Sans, DM Sans, Manrope, Rubik, Karla, Verdana, Tahoma, Geneva, Trebuchet MS, Lucida Grande, Lucida Sans, Lucida Sans Unicode,
      Gill Sans, Futura, Avenir, Avenir Next, Century Gothic, Candara, Calibri, Corbel, Franklin Gothic Medium, IBM Plex Sans, Public Sans, Plus Jakarta Sans, Space Grotesk, Outfit, Urbanist, Sora, Lexend, Figtree, Raleway,
      Red Hat Display, Archivo, Barlow, Mulish, Josefin Sans, Cabin, Heebo, Assistant, Liberation Sans, DejaVu Sans, Bitstream Vera Sans, Arimo, Arial Black=900, Arial Bold=700, Univers, Akzidenz-Grotesk, Myriad Pro, Albert Sans, Geist, Geist Sans, Satoshi, Onest, Schibsted Grotesk"""),
 Face("cockpit", gf("ofl/b612/B612-Regular.ttf"), LAT, aliases="B612, DIN, DIN Alternate, D-DIN, DIN Next, DIN Pro, Bahnschrift, Highway Gothic, Interstate, Overpass, Frutiger, Clearview, ISOCPEUR, Titillium Web"),
 Face("mono", gf("ofl/jetbrainsmono/JetBrainsMono[wght].ttf"), LAT | cs.BOX | cs.BLOCK | set("↔↕↖↗↘↙▲▼◀▶●○■□◆◇✓✗★"), {"wght": 500}, MONO, kern=False,
      aliases="""monospace, ui-monospace, JetBrains Mono, Courier New, Courier, Menlo, Monaco, Consolas, SF Mono, SFMono-Regular, Fira Code, Fira Mono, Roboto Mono, Source Code Pro, IBM Plex Mono, Ubuntu Mono, DejaVu Sans Mono, Liberation Mono,
      Lucida Console, Lucida Sans Typewriter, Andale Mono, Cascadia Code, Cascadia Mono, Hack, Inconsolata, Space Mono, DM Mono, Noto Sans Mono, Noto Mono, Geist Mono, Red Hat Mono, Anonymous Pro, PT Mono, Cousine, Overpass Mono, Droid Sans Mono,
      Operator Mono, Input Mono, Iosevka, Courier 10 Pitch, Bitstream Vera Sans Mono, M PLUS 1 Code, M PLUS Code Latin, Sometype Mono, Martian Mono, Azeret Mono"""),
 Face("cockpit-mono", gf("ofl/b612mono/B612Mono-Regular.ttf"), LAT, None, MONO, kern=False, aliases="B612 Mono"),
 Face("hud-mono", gf("ofl/sharetechmono/ShareTechMono-Regular.ttf"), LAT, None, MONO, kern=False, aliases="Share Tech Mono, Share Tech, Nova Mono, Major Mono Display, Syne Mono, Xanh Mono, OCR A, OCR A Std, OCR A Extended, OCR-A, OCRB, OCR B"),
 Face("typewriter", gf("ofl/courierprime/CourierPrime-Regular.ttf"), LAT, None, MONO | SERIF, kern=False, jp="jp-mincho", emb=(110, 60), aliases="Courier Prime, American Typewriter, Special Elite, Cutive Mono, Cutive, Traveling Typewriter, Typewriter"),
 # ---- segment displays ----
 Face("seg7", dseg("DSEG7-Classic/DSEG7Classic-Regular.ttf"), cs.ASCII | {"°"}, None, MONO | SEGMENT, tol=.001, kern=False, bold="seg7-bold", emb=(0, 0),
      aliases="DSEG7 Classic, DSEG7, DSEG, DSEG7 Modern, DSEG7 Classic Mini, DSEG7 Modern Mini, Digital-7, Digital-7 Mono, Digital Dismay, Digital Numbers, DS-Digital, Seven Segment, 7 Segment, 7-Segment, 7Seg, LCD, LCDMono, LED, LED Digital 7, Calculator, Alarm Clock, Digital, Technology, Segment7"),
 Face("seg7-bold", dseg("DSEG7-Classic/DSEG7Classic-Bold.ttf"), cs.ASCII | {"°"}, None, MONO | SEGMENT, tol=.001, kern=False, weight=700, emb=(0, 0)),
 Face("seg14", dseg("DSEG14-Classic/DSEG14Classic-Regular.ttf"), cs.ASCII | {"°"}, None, MONO | SEGMENT, tol=.001, kern=False, emb=(0, 0),
      aliases="DSEG14 Classic, DSEG14, DSEG14 Modern, DSEG14 Classic Mini, DSEG14 Modern Mini, Fourteen Segment, 14 Segment, Sixteen Segment, 16 Segment, DSEG16, Segment14"),
 Face("seg7-smile", dseg("DSEG7-7SEGG-CHAN/DSEG7SEGGCHAN-Regular.ttf"), cs.ASCII, None, MONO | SEGMENT, tol=.001, kern=False, emb=(0, 0), jp="jp-maru", aliases="DSEG7 7SEGG-CHAN, DSEG7SEGGCHAN, 7SEGG-CHAN"),
 # ---- condensed ----
 Face("cond", gf("ofl/barlowcondensed/BarlowCondensed-Medium.ttf"), LAT, digits=("tnum",),
      aliases="""Barlow Condensed, Barlow Semi Condensed, Roboto Condensed, Arial Narrow, Archivo Narrow, PT Sans Narrow, Open Sans Condensed, Saira Condensed, Saira Extra Condensed, Saira Semi Condensed, Fira Sans Condensed, IBM Plex Sans Condensed, DIN Condensed,
      Avenir Next Condensed, Sofia Sans Condensed, Sofia Sans Extra Condensed, Encode Sans Condensed, Asap Condensed, Pathway Gothic One, Yanone Kaffeesatz, Big Shoulders Display, Big Shoulders Text, League Gothic, Antonio, Teko, Khand, Helvetica Neue Condensed, Six Caps, Ubuntu Condensed, Cabin Condensed"""),
 Face("poster", gf("ofl/oswald/Oswald[wght].ttf"), LAT, {"wght": 500}, aliases="Oswald, Fjalla One, Staatliches, Pragati Narrow"),
 Face("tallcaps", gf("ofl/bebasneue/BebasNeue-Regular.ttf"), LAT, None, CAPS, aliases="Bebas Neue, Bebas, Bebas Kai, League Spartan, Unica One"),
 Face("heavy", gf("ofl/anton/Anton-Regular.ttf"), LAT, None, emb=(60, 40), aliases="Impact, Anton, Haettenschweiler, Franklin Gothic Heavy, Charcoal, Archivo Black, Alfa Slab One, Passion One, Bowlby One, Russo One"),
 # ---- techno, racing, science fiction ----
 Face("techno", gf("ofl/orbitron/Orbitron[wght].ttf"), LAT, {"wght": 600}, aliases="Orbitron, Zen Dots, Nasalization, Aldrich, Bank Gothic, BankGothic, BankGothic Md BT, Ethnocentric, Sarpanch, Tomorrow, Gugi, Squada One, Syncopate, Space Age, Stalinist One"),
 Face("racing", gf("ofl/audiowide/Audiowide-Regular.ttf"), LAT, None, aliases="Audiowide, Goldman, Racing Sans One, Turret Road, Speed, Motorsport"),
 Face("hud", gf("ofl/rajdhani/Rajdhani-SemiBold.ttf"), LAT, None, aliases="Rajdhani, Quantico, Electrolize, Tektur, Saira, Kdam Thmor Pro, Blender Pro, Agency FB, Iceland, Iceberg, Homenaje, Rationale"),
 Face("wide", gf("ofl/michroma/Michroma-Regular.ttf"), LAT, None, aliases="Michroma, Eurostile, Eurostile Extended, Eurostile LT Std, Microgramma, Microgramma D Extended, Unbounded, Krona One"),
 Face("aero", gf("ofl/exo2/Exo2[wght].ttf"), LAT, {"wght": 600}, digits=("tnum",), aliases="Exo 2, Exo, Jura, Play, Nova Square"),
 Face("cyber", gf("ofl/chakrapetch/ChakraPetch-SemiBold.ttf"), LAT, None, aliases="Chakra Petch, Oxanium, K2D, Cyberpunk, Blade Runner"),
 Face("stencil", gf("ofl/blackopsone/BlackOpsOne-Regular.ttf"), LAT, None, digits=("tnum",), emb=(60, 40), aliases="Black Ops One, Stencil, Stencil Std, Saira Stencil One, Allerta Stencil, Stardos Stencil, Wallpoet, Sirin Stencil, Army"),
 # ---- serif ----
 Face("elegant", gf("ofl/playfairdisplay/PlayfairDisplay[wght].ttf"), LAT, {"wght": 600}, SERIF, jp="jp-mincho", emb=(100, 20), digits=("lnum",),
      aliases="Playfair Display, Playfair, Playfair Display SC, Didot, Bodoni MT, Bodoni 72, Bodoni Moda, Abril Fatface, DM Serif Display, DM Serif Text, Cormorant Garamond, Cormorant, Cormorant Infant, Gilda Display, Prata, Yeseva One, Libre Caslon Display, Italiana, Poiret One, Limelight"),
 Face("roman", gf("ofl/cinzel/Cinzel[wght].ttf"), LAT, {"wght": 600}, SERIF | CAPS, jp="jp-mincho", emb=(100, 30), aliases="Cinzel, Cinzel Decorative, Trajan Pro, Trajan, Marcellus, Marcellus SC, Copperplate, Copperplate Gothic Light, Perpetua Titling MT, Forum, Uncial Antiqua, MedievalSharp, UnifrakturMaguntia, Papyrus"),
 Face("book", gf("ofl/lora/Lora[wght].ttf"), LAT, {"wght": 500}, SERIF, jp="jp-mincho", emb=(100, 25), digits=("tnum",),
      aliases="""serif, ui-serif, Georgia, Times New Roman, Times, Palatino, Palatino Linotype, Book Antiqua, Garamond, EB Garamond, Cambria, Merriweather, Lora, PT Serif, Noto Serif, Source Serif Pro, Source Serif 4, Libre Baskerville, Baskerville,
      Crimson Text, Crimson Pro, Spectral, Bitter, Gelasio, Tinos, Charter, Iowan Old Style, Hoefler Text, Century Schoolbook, Rockwell, Roboto Slab, Zilla Slab, Roboto Serif, Liberation Serif, DejaVu Serif, Constantia, Cardo, Vollkorn, Alegreya, Arvo, Domine, Noto Serif Display, Fraunces, Newsreader"""),
 # ---- rounded ----
 Face("bubble", gf("ofl/fredoka/Fredoka[wdth,wght].ttf"), LAT, {"wdth": 100, "wght": 500}, ROUND, jp="jp-maru", aliases="Fredoka, Fredoka One, Baloo 2, Baloo, Baloo Bhai 2, Baloo Da 2, Chewy, Luckiest Guy, Titan One, Lilita One, Bubblegum Sans, Sniglet, Grandstander, Arial Rounded MT Bold=700, Arial Rounded, Coiny, Paytone One, Modak, fantasy, Changa One, Dongle, Jua, Nerko One"),
 Face("soft", gf("ofl/quicksand/Quicksand[wght].ttf"), LAT, {"wght": 600}, ROUND, jp="jp-maru", aliases="Quicksand, Nunito, Nunito Sans, Varela Round, Rounded Elegance, Dosis, Cabin Rounded, Gotham Rounded, Museo Sans Rounded"),
 Face("loop", gf("ofl/comfortaa/Comfortaa[wght].ttf"), LAT, {"wght": 600}, ROUND, jp="jp-maru", aliases="Comfortaa, Righteous Round, Gruppo, Megrim, Varela"),
 # ---- handwriting ----
 Face("hand", gf("ofl/caveat/Caveat[wght].ttf"), LAT, {"wght": 600}, HAND, tol=.0025, jp="jp-hand", emb=(100, 80), aliases="Caveat, Caveat Brush, Kalam, Indie Flower, Shadows Into Light, Handlee, Gochi Hand, Covered By Your Grace, Segoe Print, Segoe Script, Bradley Hand, Bradley Hand ITC, Noteworthy, Reenie Beanie, Homemade Apple, Architects Daughter, Patrick Hand, Gaegu, Nanum Pen Script, Zeyada, Nothing You Could Do, Just Another Hand, Handwriting"),
 Face("script", gf("ofl/pacifico/Pacifico-Regular.ttf"), LAT, None, HAND, tol=.002, jp="jp-hand", kern=True, emb=(80, 60), aliases="Pacifico, Dancing Script, Satisfy, Great Vibes, Brush Script MT, Brush Script Std, Snell Roundhand, Sacramento, Cookie, Kaushan Script, Lucida Handwriting, Apple Chancery, Zapfino, Courgette, Yellowtail, Allura, Parisienne, Tangerine, Lucida Calligraphy, Edwardian Script ITC"),
 Face("comic", gf("ofl/comicneue/ComicNeue-Bold.ttf"), LAT, None, HAND | ROUND, jp="jp-hand", aliases="cursive, Comic Sans MS, Comic Sans, Comic Neue, Chalkboard, Chalkboard SE, Chalkduster, Comic Relief, Schoolbell, Kristen ITC, Balsamiq Sans"),
 Face("marker", gf("apache/permanentmarker/PermanentMarker-Regular.ttf"), cs.ASCII | set("°"), None, HAND | CAPS, tol=.004, jp="jp-hand", kern=False, emb=(60, 60), aliases="Permanent Marker, Marker Felt, Creepster, Nosifer, Eater, Butcherman, Rock Salt, Rubik Wet Paint, Rubik Marker Hatch, Sedgwick Ave Display"),
 # ---- pixel ----
 Face("arcade", gf("ofl/pressstart2p/PressStart2P-Regular.ttf"), LAT, None, MONO | PIXEL, jp="jp-pixel16", kern=False, emb=(0, 0), aliases="Press Start 2P, Press Start, 8-bit, 8bit, 8Bit Wonder, Emulogic, Pixel Emulator, Pixel, NES, Arcade, Arcade Classic, Joystix, Upheaval"),
 Face("terminal", gf("ofl/vt323/VT323-Regular.ttf"), LAT | cs.BOX | cs.BLOCK, None, MONO, upem=1000, tol=.0062, jp="jp-pixel16", kern=False, aliases="VT323, Terminal, Fixedsys, Glass TTY VT220, IBM VGA, Perfect DOS VGA 437, Px437 IBM VGA8, Unifont, Cozette, Sixtyfour, Workbench, Commodore 64, C64 Pro Mono"),
 Face("tiny", gf("ofl/silkscreen/Silkscreen-Regular.ttf"), LAT, None, PIXEL | CAPS, jp="jp-pixel12", kern=False, aliases="Silkscreen, Tiny5, 04b03, 04b_03, Pixelify Sans, Jersey 10, Jersey 15, Jersey 20, Jersey 25, Micro 5, Minecraft, Minecraftia, Munro, Pixeloid"),
 # ---- posters ----
 Face("neon", gf("ofl/monoton/Monoton-Regular.ttf"), cs.ASCII | set("°"), None, CAPS, tol=.002, kern=False, emb=(0, 0), aliases="Monoton, Neon, Tilt Neon, Neonderthaw, Neon Tubes"),
 Face("sign", gf("ofl/bungee/Bungee-Regular.ttf"), LAT, None, CAPS, emb=(40, 40), aliases="Bungee, Bungee Inline, Bungee Shade, Rubik Mono One, Black Han Sans, Shrikhand"),
 Face("diner", gf("ofl/lobster/Lobster-Regular.ttf"), LAT, None, HAND, jp="jp-maru", emb=(80, 40), aliases="Lobster, Lobster Two, Oleo Script, Leckerli One"),
 Face("pow", gf("ofl/bangers/Bangers-Regular.ttf"), LAT, None, CAPS, jp="jp-maru", emb=(60, 50), aliases="Bangers, Comic Book, Badaboom BB, Boogaloo, Knewave"),
 Face("retro", gf("ofl/righteous/Righteous-Regular.ttf"), LAT, None, kern=False, jp="jp-maru", aliases="Righteous, Fascinate, Contrail One, Fugaz One, Concert One, Bauhaus 93, ITC Bauhaus"),
]

SYMBOL_PARTS = [gf("ofl/notosanssymbols2/NotoSansSymbols2-Regular.ttf"), gf("ofl/notosanssymbols/NotoSansSymbols[wght].ttf"), gf("ofl/notosansmath/NotoSansMath-Regular.ttf")]
EMOJI_SRC = gf("ofl/notoemoji/NotoEmoji[wght].ttf")
EMOJI_ALIASES = "emoji, Noto Emoji, Noto Color Emoji, Apple Color Emoji, Segoe UI Emoji, Segoe UI Symbol, Twemoji, Twemoji Mozilla, EmojiOne, EmojiOne Color, Android Emoji, OpenMoji"
SYMBOL_ALIASES = "Symbols, math, Noto Sans Symbols, Noto Sans Symbols 2, Noto Sans Math, Cambria Math, Symbola, Wingdings, Webdings, Zapf Dingbats"
ICON_ALIASES = "Material Icons, Material Icons Round, Material Icons Outlined, Material Icons Sharp, Material Icons Two Tone, Material Symbols, Material Symbols Rounded, Material Symbols Outlined, Material Symbols Sharp, icons"
PIXEL12_ALIASES = "PixelMplus12, PixelMplus, PixelMplus10, M+ BITMAP, Misaki Gothic, 美咲ゴシック, k8x12, JF Dot, JF Dot Shinonome Gothic 12, ドットフォント"
PIXEL16_ALIASES = "DotGothic16, Dot Gothic 16, DotGothic, Best Ten DOT, BestTen, JF Dot K14, ドットゴシック16"
