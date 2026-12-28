"""Character sets of the font pack. Plain facts (code points); see NOTICE for where the kanji lists come from."""

def jis_rows(rows):
    out = set()
    for r in rows:
        for c in range(1, 95):
            out |= set(bytes([r + 0xA0, c + 0xA0]).decode("euc_jp", "ignore"))
    return out

def rng(a, b):
    return {chr(c) for c in range(a, b + 1)}

ASCII = rng(0x20, 0x7E)
# what dashboards add to ASCII; every Latin face takes the ones its source has
LATIN_EXTRA = set(" °±µ×÷·•–—‘’“”…€£¥²³½¼¾©®™←↑→↓−≈≤≥∞Ω")
# other languages a family may want beside Japanese: Latin-1, Latin Extended-A, Vietnamese, Russian and Ukrainian (one face has them, the others fall back to it)
LATIN_WIDE = rng(0xA0, 0x17F) - {"\u00ad"} | set("ƠơƯưȘșȚț") | rng(0x1EA0, 0x1EF9) | rng(0x410, 0x44F) | set("ЁёІіЇїЄєҐґ")
JIS1 = jis_rows(range(16, 48))
JIS2 = jis_rows(range(48, 85))
KYOIKU = (  # MEXT grade table, 1026 characters, grades 1 to 6
    "一七三上下中九二五人休先入八六円出力十千口右名四土夕大天女子字学小山川左年手文日早月木本村林校森正気水火犬玉王生田男町白"
    "百目石空立竹糸耳花草虫見貝赤足車金雨青音"
    "万丸交京今会体何作元兄光公内冬刀分切前北午半南原友古台合同回図国園地場声売夏外多夜太妹姉室家寺少岩工市帰広店弓引弟弱強当"
    "形後心思戸才教数新方明星春昼時晴曜書朝来東楽歌止歩母毎毛池汽活海点父牛理用画番直矢知社秋科答算米紙細組絵線羽考聞肉自船色"
    "茶行西親角言計記話語読谷買走近通週道遠里野長門間雪雲電頭顔風食首馬高魚鳥鳴麦黄黒"
    "丁世両主乗予事仕他代住使係倍全具写列助勉動勝化区医去反取受号向君味命和品員商問坂央始委守安定実客宮宿寒対局屋岸島州帳平幸"
    "度庫庭式役待急息悪悲想意感所打投拾持指放整旅族昔昭暑暗曲有服期板柱根植業様横橋次歯死氷決油波注泳洋流消深温港湖湯漢炭物球"
    "由申界畑病発登皮皿相県真着短研礼神祭福秒究章童笛第筆等箱級終緑練羊美習者育苦荷落葉薬血表詩調談豆負起路身転軽農返追送速進"
    "遊運部都配酒重鉄銀開院陽階集面題飲館駅鼻"
    "不争井付令以仲伝位低佐例便信倉候借健側働億兆児共兵典冷初別利刷副功加努労勇包卒協単博印参司各周唱器固城埼塩変夫失奈好媛季"
    "孫完官害富察岐岡崎巣差希席帯底府康建径徒徳必念愛成戦折挙改敗散料旗昨景最望未末札材束松果栃栄案梅梨械極標機欠残氏民求沖治"
    "法泣浅浴清満滋漁潟灯無然焼照熊熱牧特産的省祝票種積競笑管節約結給続縄置群老臣良芸芽英茨菜街衣要覚観訓試説課議貨賀軍輪辞辺"
    "連達選郡量録鏡関阜阪陸隊静順願類飛飯養香験鹿"
    "久仏仮件任似余価保修個停備像再刊判制則効務勢厚句可史告喜営因団囲圧在均型基堂報境墓増士夢妻婦容寄導居属布師常幹序弁張往得"
    "復志応快性情態慣技招授採接提損支政故救断旧易暴条枝査格桜検構武歴殺毒比永河液混減測準演潔災燃版犯状独率現留略益眼破確示祖"
    "禁移程税築粉精紀素経統絶綿総編績織罪義耕職肥能脈興舎航術衛製複規解設許証評講謝識護豊象財貧責貯貸費貿資賛賞質輸述迷逆造過"
    "適酸鉱銅防限険際雑非領額飼"
    "並乱乳亡仁供俳俵値傷優党冊処券刻割創劇勤危卵厳収后否吸呼善困垂域奏奮姿存孝宅宇宗宙宝宣密寸専射将尊就尺届展層己巻幕干幼庁"
    "座延律従忘忠恩憲我批承担拝拡捨探推揮操敬敵映晩暖暮朗机枚染株棒模権樹欲段沿泉洗派済源潮激灰熟片班異疑痛皇盛盟看砂磁私秘穀"
    "穴窓筋策簡糖系紅納純絹縦縮署翌聖肺胃背胸脳腸腹臓臨至舌若著蒸蔵蚕衆裁装裏補視覧討訪訳詞誌認誕誠誤論諸警貴賃退遺郵郷針銭鋼"
    "閉閣降陛除障難革頂預骨")
FREQ450 = (  # most frequent other kanji in news + Wikipedia
    "歳藤催監郎捕施震撃督込脚更逮影被称津与含吉沢項響浜彼継江載離違渡援及了伊訴企販攻獲頃介廃突捜越艦請爆超尾籍審雄療刑浦献振"
    "闘韓概婚御為甲鮮般魔況契舞環弾替湾併之倒巨秀伴騎脱昇跡帝携拠換抜壊症抗麻聴瀬華締避惑偽房掲躍釈邦盤彦塚戻致覇撮塁龍逃緊漫"
    "普巡端摘執途頼銃杯払掛扱描恵徴也遣募遅幅奪欧崩迎索盗撤鈴阿恋襲竜娘弘剤砲隆撲駐融戒仙押衝幌絡棄稲紹触駆詳恐占智滅既訃搭侵"
    "還隣到伸藩刺免兼吹亜繰維範核譲舗豪那齢陣怪敷却姫雇堀患枠杉誘購渉圏択荒炎依鶴奥須殿露猛哲削慶裕俊誉隠没茂双菊儀渋駒緯迫償"
    "距霊踏互澤冠柄緒旬析沼柳墜閲浩床挑診鎖稿芝濃翻垣亀抱僚丘剣棟袋寿勧即烈拒雅排噴輝斉笠充債彰鬼飾摩壁鑑該伯託徹滞抑潜繁封岳"
    "拓菱彩爵丹唯訟搬顧翼寛架煙雷較縁琴遂胞慮浮控泰葬昌貫慎懸靖宏腕軌詰罰綱鎮耐埋奇旭傾狙陰穂貢滑拘寝騒皆網祐乃剛懲掘嶋贈嫌措"
    "沈敏塔獣廷弥斎伏佳殊威畿柏添漏栗怒裂嘉促塾旋喫覆浪征柔滝脇髪括誰讀賢吾賣綾菅暦謀貞峰拳箇芳棋趣汚轄恒握羅陥輔礎苫妨邸脅薦"
    "幡祥旨庄泊犠琉冒筑呂尚賠勲倫醒紫鶏祉偵頁猫銘牲咲微菌虚狭克艇")
JOYO_NOT_JIS1 = '丼傲刹剝哺喩嗅嘲塡彙恣惧慄憬拉摯曖楷毀璧瘍箋籠緻羞訃諧貪踪辣錮頰鬱'
FREQ_NOT_JIS1 = (
    "澤讀賣國翔餃祀眞藝莉彗學應條廣遽捏曰渕萬嶽絆櫻魏麒鐵濱竄趙潘輌騙浙諫憑髙黎盧譚來罠凛痺聘罹榴辯彌崔會謳巫裔峙灌薇薔檜熙縣"
    "揆嗜扁圓綺茉獨頸咸矮嘔齋邉袁壺鍼邊焉證遙諱瘤拿膵佛墟冑蹊汪尹蕭梵壽薨諡喘棘團實荼站礫絲經漱曼冤漑脩傳隋愕榮蔡毫襄筐幇崑屏")
# words a car, a diary, the weather, a small game or a fortune teller needs; only their kanji matter
WORDS = """
充電 急速充電 普通充電 残量 航続可能距離 走行距離 電費 燃費 電圧 電流 電力 出力 回生 制動 冷却水 暖房 冷房 空調 外気温 室内 霜取り 曇り止め 空気圧
駐車 停車 発進 加速 減速 渋滞 高速道路 料金所 信号 交差点 踏切 故障 警告 注意 異常 診断 点検 整備 車検 洗車 給電 劣化 寿命 蓄電池 容量 積算 平均 瞬間 履歴
記録 送信 受信 接続 切断 設定 更新 再起動 停止 開始 終了 準備 完了 失敗 成功 確認 承認 拒否 鍵 施錠 解錠 窓 扉 前照灯 方向指示器 座席 運転席 助手席 後部座席
荷室 雪道 凍結 濃霧 豪雨 雷 台風 津波 地震 避難 迂回 到着 出発 目的地 経路 案内 右折 左折 直進 橋 峠 坂 隧道 海岸 湖 駅 空港 港 病院 薬局 郵便局 銀行 図書館 公園
自宅 実家 買い物 散歩 掃除 洗濯 料理 朝食 昼食 夕食 弁当 珈琲 紅茶 抹茶 緑茶 麦茶 牛乳 卵 寿司 拉麺 蕎麦 天丼 焼肉 唐揚げ 餃子 焼き鳥 刺身 鍋 苺 葡萄 林檎 蜜柑 桃 梨 柿 栗
西瓜 桜 梅 菊 薔薇 紅葉 向日葵 紫陽花 猫 犬 兎 狐 狸 熊 鶏 鶴 亀 鯨 蛙 蝶 蛍 龍 虎 獅子 鬼 妖怪 忍者 侍 城 神社 寺 祭り 花火 風鈴 団扇 浴衣 着物 下駄 傘 帽子 眼鏡 靴 鞄 財布 携帯
電話 写真 音楽 映画 漫画 遊戯 誕生日 記念日 結婚 卒業 入学 頑張れ 応援 感謝 笑顔 涙 嬉しい 楽しい 悲しい 寂しい 怖い 眠い 疲れた 痛い 風邪 熱 薬 睡眠 体重 血圧 脈拍 歩数 呼吸
瞑想 筋肉 腕 脚 肩 腰 膝 頭 髪 瞳 唇 爪 銀河 宇宙 彗星 惑星 夜空 虹 雲 霧 嵐 吹雪 氷 霜 露 暁 黄昏 夕焼け 朝焼け 春夏秋冬 週末 平日 祝日 正月 大晦日 節分 雛祭り 端午 七夕 盆 占い
大吉 中吉 小吉 末吉 凶 運勢 幸運 恋愛 俳句 短歌 格言 豆知識 雑学 謎 暗号 迷路 将棋 囲碁 麻雀 冒険 勇者 魔法 剣 盾 宝箱 呪文 竜 姫 敵 攻撃 防御 回復 経験値 所持金 逃げる 戦う 装備
僕 俺 誰 奴 君 達 皆 頃 嘘 噂 飴 匂い 柔らかい 硬い 甘い 辛い 苦い 酸っぱい 美味しい 暇 忙しい 嫌い 頼む 貰う 叱る 覗く 掴む 摑む 揺れ 響き 煌めき 凛 絆 夢 魂 鼓動 刹那 蒼 翠 碧 紺 藍 茜 朱 橙
檸檬 麒麟 琥珀 瑠璃 翡翠 珊瑚 蜻蛉 蝸牛 蟋蟀 胡瓜 饅頭 煎餅 﨑 髙 颯 煌 莉 茉 椛 澪 彗 暉 晏 綸 蕾 菫 笙 惺 皓 眸 悠 遙 雫 霞 渚 汐 凪 梓 柚 楓 蓮 葵 萌 絢 詩 奏 陽 翔 樹 蘭
"""
KANA = rng(0x3041, 0x3096) | rng(0x309B, 0x309E) | rng(0x30A1, 0x30FE)
JP_PUNCT = set("　、。，．・：；？！゛゜´｀¨＾￣＿〃仝々〆〇ー―‐／＼～∥｜…‥‘’“”（）〔〕［］｛｝〈〉《》「」『』【】＋－±×÷＝≠＜＞≦≧∞∴♂♀°′″℃￥＄％＃＆＊＠§☆★○●◎◇◆□■△▲▽▼※〒→←↑↓〓〜")
SYM_SMALL = set("♪♫♡♥♨①②③④⑤⑥⑦⑧⑨⑩▶◀")
GREEK = rng(0x391, 0x3A9) - {"΢"} | rng(0x3B1, 0x3C9)
CYR = set("ДдЭэЯяИиШшЗзЖжЩщЪъФфЁё")
ARROWS = set("←↑→↓↔↕↖↗↘↙⇄⇅⇆⇐⇑⇒⇓⇔⇕⇦⇧⇨⇩↩↪↰↱↲↳↵↺↻⟲⟳➔➜➡⬅⬆⬇⏎⌘")
MATH = set("−∓≒≠≤≥≦≧≪≫∝∟∠⊥⌒∂∇∑∏∆√∛∫∬∮∈∉∋⊂⊃⊆⊇∪∩∧∨¬∀∃∅≡∥≈∼≅⊕⊖⊗⊙∙⋅⋯⋮⋱‰")
LETTERLIKE = set("℃℉№ℓ™Ω℧ÅK℮°µ′″‴℡")
UNITS = set("㎜㎝㎞㎎㎏㏄㎡㎥㎾㎿㎖㎘㎧㎐㎑㎒㎲㎳㎵㎷㎸㎃㎂㏀㏁㏂㏘㏈㍉㌔㍍㌘㍑㍗㌫㍊㍿㍻㋿")
GEO = set("■□▢▪▫▬▭▮▯▰▱▲△▴▵▶▷▸▹►▻▼▽▾▿◀◁◂◃◄◅◆◇◈◉◊○◌◍◎●◐◑◒◓◔◕◖◗◜◝◞◟◠◡◢◣◤◥◦◯◰◱◲◳◴◵◶◷⬛⬜⬟⬠⬡⬢⬣⬤⬥⬦⭐⭑⭒⭓⭔⭕")
CIRCLED = set("⓪①②③④⑤⑥⑦⑧⑨⑩⑪⑫⑬⑭⑮⑯⑰⑱⑲⑳❶❷❸❹❺❻❼❽❾❿ⒶⒷⒸⓅ㊙㊗㊤㊥㊦㊧㊨㈱㈲ⅠⅡⅢⅣⅤⅥⅦⅧⅨⅩⅪⅫⅰⅱⅲⅳⅴⅵ")
MISC = set("★☆☀☁☂☃☄☎☏☐☑☒☓☔☕☘☛☞☠☢☣☮☯☸☹☺☻♀♂⚥♔♕♖♗♘♙♚♛♜♝♞♟♠♡♢♣♤♥♦♧♨♩♪♫♬♭♮♯♲♻♾♿⚀⚁⚂⚃⚄⚅⚑⚐⚒⚓⚔⚕⚖⚗⚙⚛⚜⚠⚡⚪⚫⛄⛔✁✂✆✈✉✌✍✎✏✒✓✔✕✖✗✘✙✚✛✜✝✡✢✣✤✥✦✧✨✩✪✫✬✭✮✯✰✱✲✳✴✵✶✷✸✹✺✻✼✽✾✿❀❁❂❃❄❅❆❇❈❉❊❋❌❍❏❐❖❗❘❙❚❛❜❝❞❢❣❤❥❦❧❮❯❰❱⌂⌐⌚⌛⌨⏏⏩⏪⏭⏮⏯⏱⏲⏳⏴⏵⏶⏷⏸⏹⏺⏻⏼⏽⏾")
KAOMOJI = set("ω∀ДдεσθγΣμ益皿´｀゜ʘ๑•́‸˘˂˃ಠಥᐛوヮ︶﹏￣▽◡≧≦")
HALFKANA = rng(0xFF61, 0xFF9F)
FULLWIDTH = rng(0xFF01, 0xFF5E) | set("￥￡￠￢￣")
SUPSUB = "⁰⁴⁵⁶⁷⁸⁹⁺⁻⁼ⁿ₀₁₂₃₄₅₆₇₈₉₊₋⅓⅔⅛"
BLOCK = rng(0x2580, 0x259F)
BOX = set("─━│┃┄┆┈┊╌╎┌┏┐┓└┗┘┛├┣┤┫┬┳┴┻┼╋═║╔╗╚╝╠╣╦╩╬╒╕╘╛╞╡╤╧╪╭╮╰╯╱╲╳")

MAIN_KANJI = JIS1 | set(JOYO_NOT_JIS1) | set(FREQ_NOT_JIS1) | {c for c in WORDS if ord(c) >= 0x4E00}
# court, war and company-name kanji of the news list: the main face has them, a casual or literary screen can fall back to it
FREQ_DROP = set("催監督込逮捕韓拘釈訴訟刑浦献逃遣募撤覇撮塁銃請甲般販企攻津沢吉江浜渉購舗郎彦邦兼藩那齢陣鎖掲閲郊索盗撲駐仙綱陥核亜繰維範譲還伸刺却堀枠鶴奥須殿削哲慶裕俊彰儀緯償距互澤冠柄緒析柳沼墜拓菱爵唯搬顧翼架較縁遂胞慮控泰葬昌貢拘網祐剛懲掘嶋措斎殊威畿漏塾征柔讀賢賣綾菅謀貞拳箇芳棋趣轄恒羅輔礎邸脅幡旨庄泊犠冒筑尚賠勲倫偵頁銘牲虚狭艇郵龍國")
SECOND_KANJI = set("".join(KYOIKU)) | (set(FREQ450) - FREQ_DROP) | {c for c in WORDS if ord(c) >= 0x4E00}
MAIN_TEXT = (ASCII | rng(0xA0, 0xFF) - {"­"} | LATIN_EXTRA | KANA | JP_PUNCT | GREEK | CYR | ARROWS | MATH | LETTERLIKE | UNITS | GEO | CIRCLED | MISC | KAOMOJI
             | HALFKANA | FULLWIDTH | BLOCK | set("ŒœŸĀāĒēĪīŌōŪū†‡‣․‹›⁄‼⁇⁈⁉〝〟〖〗〘〙ゔヷヸヹヺ₿"))
SECOND_TEXT = ASCII | LATIN_EXTRA | KANA | JP_PUNCT | SYM_SMALL

EMOJI = """
☀🌤⛅🌥☁🌦🌧⛈🌩🌨❄⛄🌬💨🌪🌫🌈☂☔⚡🌊🔥💧💦🌙🌛🌝🌞⭐🌟✨🌠🌌🌑🌒🌓🌔🌕🌖🌗🌘🌡🌏🌅🌇🌃⛱
🚗🚙🚕🚌🏎🚓🚑🚒🚐🚚🏍🚲🚨🚦🛑🚧⛽🔌🔋🪫🛞🛣🅿🏁🚩🗺🧭📍📌🚄🚃🚂✈🛫🛬🚀🛸⛵🚢⚓🎢🎡
⛔🚫🔧🔩🛠⚙🧰🔨🪛🔑🗝🔒🔓🔦💡🕯🧲🧪🧬🔬🔭📡🛰⚖📏📐⚠❗❓❕❔‼⁉❌❎⭕✅☑✔✖➕➖➗♾♻🆗🆕🆙🆒🆓🆘🆚ℹ
🔴🟠🟡🟢🔵🟣🟤⚫⚪🟥🟧🟨🟩🟦🟪🟫⬛⬜🔶🔷🔸🔹🔺🔻💠🔘
🔔🔕📢📣🔊🔉🔈🔇🔍🔎🔄🔁▶⏸⏯⏹⏺⏭⏮⏩⏪◀🔼🔽📶🛜📳📴💤💢💬💭💯🔗📎✂㊗㊙🔰⬆↗➡↘⬇↙⬅↖↕↔↩↪⤴⤵
😀😃😄😁😆😅😂🤣🙂🙃🫠😉😊😇🥰😍🤩😘🥲😋😛😜🤪🤗🤭🤫🤔🫡🤨😐😑😶😏😒🙄😬😌😔🤤😴😷🤒🤕🤢🤧🥵🥶😵🤯🤠🥳😎🤓😕😟🙁😮😲😳🥺😨😰😢😭😱😞😓😩😫🥱😤😡😠😈👿💀💩🤡👹👻👽👾🤖
😺😸😹😻🙀🙈🙉🙊💌💘💝💖💗💓💕💔❤🩷🧡💛💚💙🩵💜🤎🖤🩶🤍💥💫
👍👎👌✌🤞🤘👈👉👆👇☝✋👋👏🙌🫶🤝🙏💪👂🧠👀
👶👦👧👨👩👷🥷👸🎅🧙🏃🚶💃🕺🧘🚴🏊🏂🙋🙆🙅🙇🤷🛌🛀👪
🐶🐱🐭🐹🐰🦊🐻🐼🐨🐯🦁🐮🐷🐸🐵🐔🐧🐦🐤🐣🦆🦉🦇🐴🦄🐝🐛🦋🐞🐢🐍🦖🦕🐙🦀🐠🐟🐬🐳🐋🦈🐘🦌🐈🐿🐾🐉🦭
🌸🌹🌺🌻🌷💐🌱🌿🍀🍁🍂🍃🌲🌳🌴🌵🍄🌾🌰🎋🎍🐚
🍎🍊🍋🍌🍉🍇🍓🍒🍑🍍🍅🍆🥑🥦🌶🌽🥕🍠🥐🍞🧀🥚🍳🥞🥩🍗🍖🍔🍟🍕🌮🍝🍜🍛🍣🍱🥟🍤🍙🍚🍡🍧🍦🍰🎂🍮🍭🍬🍫🍿🍩🍪🥛☕🫖🍵🥤🧋🍶🍺🍻🍷🧊🍴🍽
⚽🏀🏈⚾🎾🏐🎱🏓⛳🎣🏆🥇🥈🥉🏅🎨🎬🎤🎧🎵🎶🎹🥁🎷🎺🎸🎲🎯🎳🎮🧩🧸♠♥♦♣🎉🎊🎈🎁🎀🎄🎃🎆🎇🎏🎐🪄🔮🎓
⌚📱💻⌨🖥💿📷📸🎥📺🎙⏱⏰⌛⏳💰💴💳🪙💎📈📉📊📋📅📝✏🖊📚📖🔖📦📫✉📧📩📤📥🗑📁📂📰📜☎📞
💊💉🩹🩺🌂🧹🛒🛏🚪🧯🎩👑👓🕶👕🧣👗🎒👟💍🗡⚔🛡💣🏮
🏠🏢🏥🏪🏫🏭🏯🏰🗼⛩⛺🏕🏖🏔🗻🌋♨🕒
"""
# a palette index per emoji lets the runtime tint one-colour emoji the way people expect them; 0 = text colour
PALETTE = ["-", "#ff5a52", "#ff9b2f", "#ffd23f", "#4fd06b", "#35c9c0", "#4aa8ff", "#a88bff", "#ff8fc0", "#c08a5a", "#c9d3dc", "#8b98a5", "#ffe0b0"]
TINT = {
 1: "🍴🍷💣🚑❕❔❗🏓🎯🚩📍📌📉📕🥟🍣🍱🚂😡😠🏮🎤🐞🐔🐓🎅🛒🌋❓‼⁉❌⭕⛔🚫🚭📵🔞🛑🔴🟥🔺🔻❤💋💌💘💝💖💗💓💞💕💟❣💔💢💥🚨🚒🍎🍒🍓🍅🌶🥊🎈🎀🧧🌹🥀🍄🗼⛩🩹👹👺🆘💯🎏🎴♥♦🧨🧯🅿🉐🈵🈲㊗㊙🈹🍉🦞🦀🐙🎒📕🥩🪅🏮💄👠",
 2: "🔥🥵🍗🥓🚲🏍🌅🌄🌇🟠🟧🔶🔸🧡🦊🐯🐅🐆🍊🥕🎃🍂🍁🏀🚧🌋🦁🐪🦒🍔🌮🥐🍞🥨🥖🧇🥞🍗🍖🍤🍘🍥🍪🍩🥜🍯🍠🍜🍲🍛🥘📙♨🦐🐡🐠🐥🎻🪔🕯☄🦓",
 3: "☀🌈🎵🎶🚕🚌🔦🏅🥳🍝🎨🎭🔖🗝🔗📎⌛⏳⏰⏱🛵🍢🎓📁📂🌤🌝🌞⭐🌟✨🌠⚡🌙🌛🌜🌑🌒🌓🌔🌕🌖🌗🌘⚠🔔💡🟡🟨💛😀😃😄😁😆😅😂🤣🙂🙃🫠😉😊😇🥰😍🤩😘😗😚😙🥲😋😛😜🤪😝🤑🤗🤭🫢🫣🤫🤔🫡🤐🤨😐😑😶😏😒🙄😬🤥😌😔😪🤤😴😷🤒🤕🤧😵🤯🤠🥳🥸😎🤓🧐😕🫤😟🙁☹😮😯😲😳🥺🥹😦😧😨😰😥😢😭😱😖😣😞😓😩😫🥱🏆🥇🏅🎖👑🍋🍌🍍🧀🍺🍻🌻🌼🐤🐣🌽🎺🎷🎸🪙💰💫😺😸😹😻😼😽🙀😿😾🍟🍿🧈🍳🐝🍮🔑🗝🔆🔅🚕🔱🎗🥂🍾🥧🌾🔰🟰🐱",
 4: "✅🎾💴💳📈🗺🧩🏕🥦🐲🎱⛳☑✔🟢🟩💚♻🔋🌱🌿🍀☘🍃🌲🌳🌴🌵🐸🐢🐍🦎🦖🦕🐊🥦🥬🥒🥝🍏🍐🥑🍵📗🎋🎍🪴🐉🐲🤢🤮🔌🈯💵🆗🐛🧩🎄🥗🈚",
 5: "🧊🚢⛵🔬🔭🚿🩺🥤🚄🚃🌬💨🌪🌫🩵🧪🛜📶🐬🦋🦭🪼🛟⛄☃❄🧼🫧🐚🥶🎐🏝",
 6: "⚽💧👕🧘🛀🚦🏖👖🚓🌡💊💉📺📱💬💭📧✉📩📤📥📫📞☎🔍🔎🔊🔉🔈📢📣👓🕶🏊💤🔒🔓📡🏥🏫🏪🥏📝✏🖊📖📚💦🌊☔🌧🌦⛈🌩🌨☂🌂🌍🌎🌏🔵🟦🔷🔹💙🐳🐋🐟🦈📘🚙🚹🅿💠ℹ🧭🗺🌐🎽👖🧢🆒🆕🆙🔄🔃🔁🔂🔀▶⏸⏯⏹⏺⏭⏮⏩⏪⏫⏬◀🔼🔽⏏⬆↗➡↘⬇↙⬅↖↕↔↩↪⤴⤵🫐💎🐧🚰🛂🏧🐦",
 7: "🟣🟪💜🍇🍆🔮☯🪩👾🎮🕹😈👿🦄🪻☪✝🌌🌃🌉🌆🛸🎆🎇🧙🪄🧬",
 8: "🌸🌷🌺💐🩷🐷🐽🐖🍑🧁🍰🎂🍡🍬🍭🍧🍨🍦👛👙👄👅🧠🐰🦩👘🎎💮💅🪷👧👸🧚🎉🎊🎁🐙👶",
 9: "🟤🎸🎹🚪🏯🏠🏢🐾🐈🐹🥁👟🎒🎡🟫🤎🐻🐨🐶🐕🐩🐵🐴🐎🦌🐿🦔🦥🦦🦫☕🍫🌰🪵🐌🦉🦅🍄💩📦🥮🥔🏺🐮🐄🪑🚪🧸🏈🐂🧋🎩🍖🐗🐒🦍📜🧺🎠🛖🏕⛺👜👞🥾",
 10: "📋📰🏰🏔🗻🕒💿📏📐💍⚓🧲🥷❎✖🍽⚙🔧🔩🛠🔨⛏🪛🪚🗡⚔🛡🔪🥈🚗🚚🚛🏎🚐🚀🛰🤖🐼🐭🐁🐀👻🐑🐐🦢🕊🥛🍚🍙🎧🦷🦴🏐⚪⬜💀☠🤍🖥💻⌨🖱🖨📱⌚☁🌥⛅🧻🚿🚽🛁🎛🐇📷📸📹🎥✈🛫🛬⛓🚁",
 11: "⚫⬛🖤🩶🐘🦏🦛🪨🎱♟♠♣🕷🕸🦇🔇🔕🗑🗿🛞🕳🦝🐺",
 12: "👀💃🏃🚶🙋🙆🙅🙇🤷👷👪👍👎👌🤌🤏✌🤞🫰🤟🤘🤙👈👉👆👇☝✋🤚🖐🖖👋👏🙌🫶👐🤲🤝🙏💪👂👃🦶🦵👣✊👊🤛🤜✍🤳🧒👦🧑👨👩👴👵",
}
EMOJI_ALIAS = {**{c: "❤" for c in "🩷🧡💛💚💙🩵💜🤎🖤🩶🤍♥"}, **{c: "⚫" for c in "🔴🟠🟡🟢🔵🟣🟤⚪"}, **{c: "⬛" for c in "🟥🟧🟨🟩🟦🟪🟫⬜◼"}}

ICONS = """
bolt battery_0_bar battery_1_bar battery_2_bar battery_3_bar battery_4_bar battery_5_bar battery_6_bar battery_full battery_alert battery_unknown battery_saver
battery_charging_full battery_charging_20 battery_charging_50 battery_charging_80 battery_horiz_000 battery_horiz_050 battery_horiz_075 ev_station ev_charger electric_car
electric_bolt electrical_services power power_off power_settings_new charging_station charger eco energy_savings_leaf solar_power wind_power offline_bolt electric_meter
flash_on flash_off local_gas_station speed directions_car car_crash car_repair garage tire_repair steering_wheel_heat seat_heat_left seat_heat_right car_defrost_low_left
windshield_heat_front car_fan_recirculate car_fan_low_left car_lock traffic local_parking local_car_wash directions add_road road route alt_route fork_left fork_right
turn_left turn_right turn_slight_left turn_slight_right u_turn_left roundabout_left straight merge navigation near_me my_location location_on location_off map explore flag
trip_origin sports_score sos airline_seat_recline_normal airline_seat_recline_extra directions_bus directions_bike directions_walk directions_run train flight sailing
thermostat device_thermostat thermometer thermometer_gain thermometer_loss ac_unit mode_heat mode_fan mode_cool heat_pump heat air humidity_percentage humidity_high
humidity_low water_drop sunny clear_day partly_cloudy_day cloud rainy snowing thunderstorm foggy dark_mode light_mode bedtime nightlight wb_twilight cyclone tornado
umbrella water waves public local_fire_department home menu settings tune search close check check_circle cancel add remove add_circle do_not_disturb_on refresh sync
autorenew undo redo restart_alt replay delete edit save download upload share link open_in_full close_fullscreen fullscreen visibility visibility_off lock lock_open key
info help warning error report notifications notifications_active notifications_off priority_high block star star_half favorite thumb_up thumb_down bookmark more_horiz
more_vert dashboard arrow_back arrow_forward arrow_upward arrow_downward chevron_left chevron_right expand_more expand_less arrow_drop_up arrow_drop_down north south east
west north_east south_east north_west south_west swap_horiz swap_vert touch_app toggle_on toggle_off radio_button_checked radio_button_unchecked check_box
check_box_outline_blank circle square change_history monitoring show_chart bar_chart pie_chart timeline analytics insights query_stats trending_up trending_down
trending_flat area_chart scatter_plot candlestick_chart donut_large data_usage equalizer graphic_eq science biotech functions calculate scale timer hourglass_empty
hourglass_top schedule history alarm update today calendar_month event sensors sensors_off database storage memory terminal code bug_report build handyman construction
format_list_numbered folder bluetooth bluetooth_disabled wifi wifi_off signal_cellular_alt cell_tower smartphone videocam photo_camera mic mic_off volume_up volume_off
headphones speaker music_note radio play_arrow pause stop skip_next skip_previous repeat shuffle play_circle pause_circle stop_circle contrast palette vibration person
group face mood sentiment_satisfied sentiment_dissatisfied sentiment_neutral sentiment_very_satisfied sentiment_very_dissatisfied sick pets child_care cruelty_free
emoji_events celebration cake restaurant local_cafe local_bar ramen_dining lunch_dining icecream shopping_cart store medical_services monitor_heart ecg_heart
fitness_center work school call send smart_toy psychology lightbulb tips_and_updates rocket_launch auto_awesome casino sports_esports extension park forest local_florist
hiking camping hotel spa savings payments currency_yen translate language self_improvement castle temple_buddhist hot_tub coffee nutrition egg skull toys diamond crown
trophy bubble_chart hub cookie
""".split()
