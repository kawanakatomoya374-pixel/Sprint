# ime: a Japanese input method. Romaji typed on the keyboard becomes hiragana (or katakana); the Space key converts the kana to kanji from a dictionary in
# SKK format ("よみ /候補/候補/"); Enter commits. The engine knows nothing about windows: a window system feeds it keys and shows its `preedit()`, and puts what
# it returns from `key` / `text` into the program that has the focus.
#
#   let m = ime.Ime()
#   m.on = true
#   m.text("k"); m.text("a"); m.text("n"); m.text("j"); m.text("i")    # preedit: かんじ
#   m.key("Space")                                                      # preedit: 漢字 (first candidate), Space again: the next one
#   m.key("Enter")                                                      # returns "漢字"
#
# `text(ch)` and `key(name)` return nil when the engine did not take the key (the caller then handles it as usual) and a string (possibly empty) when it did:
# the string is text to commit.
import str

let VOWELS = "aiueo"

func kana_rows():
    let t = {}
    let rows = [["", "あいうえお"], ["k", "かきくけこ"], ["s", "さしすせそ"], ["t", "たちつてと"], ["n", "なにぬねの"], ["h", "はひふへほ"], ["m", "まみむめも"],
                ["r", "らりるれろ"], ["g", "がぎぐげご"], ["z", "ざじずぜぞ"], ["d", "だぢづでど"], ["b", "ばびぶべぼ"], ["p", "ぱぴぷぺぽ"],
                ["x", "ぁぃぅぇぉ"], ["l", "ぁぃぅぇぉ"]]
    for row in rows:
        let ks = [c for c in row[1].codepoints()]
        for i in range(5):
            t[row[0] .. VOWELS.slice(i, i + 1)] = str.from_codepoint(ks[i])
    t["ya"] = "や"
    t["yu"] = "ゆ"
    t["yo"] = "よ"
    t["wa"] = "わ"
    t["wo"] = "を"
    t["wi"] = "うぃ"
    t["we"] = "うぇ"
    t["nn"] = "ん"
    t["n'"] = "ん"
    t["xya"] = "ゃ"
    t["xyu"] = "ゅ"
    t["xyo"] = "ょ"
    t["lya"] = "ゃ"
    t["lyu"] = "ゅ"
    t["lyo"] = "ょ"
    t["xtu"] = "っ"
    t["xtsu"] = "っ"
    t["ltu"] = "っ"
    t["xwa"] = "ゎ"
    t["shi"] = "し"
    t["chi"] = "ち"
    t["tsu"] = "つ"
    t["fu"] = "ふ"
    t["ji"] = "じ"
    t["vu"] = "ゔ"
    # a consonant and ya / yu / yo (kya きゃ ...), and the spellings sha / sho / shu, cha, ja ...
    let ys = [["k", "き"], ["g", "ぎ"], ["n", "に"], ["h", "ひ"], ["m", "み"], ["r", "り"], ["b", "び"], ["p", "ぴ"], ["s", "し"], ["z", "じ"], ["t", "ち"], ["d", "ぢ"]]
    for y in ys:
        t[y[0] .. "ya"] = y[1] .. "ゃ"
        t[y[0] .. "yu"] = y[1] .. "ゅ"
        t[y[0] .. "yo"] = y[1] .. "ょ"
        t[y[0] .. "ye"] = y[1] .. "ぇ"
    t["sha"] = "しゃ"
    t["shu"] = "しゅ"
    t["sho"] = "しょ"
    t["she"] = "しぇ"
    t["cha"] = "ちゃ"
    t["chu"] = "ちゅ"
    t["cho"] = "ちょ"
    t["che"] = "ちぇ"
    t["ja"] = "じゃ"
    t["ju"] = "じゅ"
    t["jo"] = "じょ"
    t["je"] = "じぇ"
    t["jya"] = "じゃ"
    t["jyu"] = "じゅ"
    t["jyo"] = "じょ"
    t["fa"] = "ふぁ"
    t["fi"] = "ふぃ"
    t["fe"] = "ふぇ"
    t["fo"] = "ふぉ"
    t["thi"] = "てぃ"
    t["dhi"] = "でぃ"
    t["tsa"] = "つぁ"
    t["si"] = "し"
    t["ti"] = "ち"
    t["tu"] = "つ"
    t["hu"] = "ふ"
    t["zi"] = "じ"
    t["di"] = "ぢ"
    t["du"] = "づ"
    t["ca"] = "か"
    t["cu"] = "く"
    t["co"] = "こ"
    t["ce"] = "せ"
    t["ci"] = "し"
    t["qa"] = "くぁ"
    t["-"] = "ー"
    t[","] = "、"
    t["."] = "。"
    t["["] = "「"
    t["]"] = "」"
    t["/"] = "・"
    t["!"] = "！"
    t["?"] = "？"
    t["~"] = "〜"
    return t

let ROMA = kana_rows()
let PREFIX = {}                    # every proper prefix of a key of ROMA
for k in ROMA:
    let n = len(k)
    for i in range(1, n):
        PREFIX[k.slice(0, i)] = true

export func to_katakana(s):
    let out = []
    for c in s.codepoints():
        out.append(str.from_codepoint(c + 96 if c >= 0x3041 and c <= 0x3096 else c))
    return out.join("")

export func to_hiragana(s):
    let out = []
    for c in s.codepoints():
        out.append(str.from_codepoint(c - 96 if c >= 0x30a1 and c <= 0x30f6 else c))
    return out.join("")

# a few hundred common words, so that conversion works before any dictionary is loaded; `Ime.add_dict` takes a full SKK dictionary
let BASIC = "わたし /私/\nあなた /貴方/\nにほん /日本/\nにほんご /日本語/\nにっぽん /日本/\nとうきょう /東京/\nおおさか /大阪/\nきょうと /京都/\nせかい /世界/\nこんにちは /今日は/\nきょう /今日/\nあした /明日/\nきのう /昨日/\nいま /今/\nじかん /時間/\nなまえ /名前/\nひと /人/\nひとびと /人々/\nこども /子供/\nおとこ /男/\nおんな /女/\nともだち /友達/\nかぞく /家族/\nがっこう /学校/\nせんせい /先生/\nがくせい /学生/\nかいしゃ /会社/\nしごと /仕事/\nでんわ /電話/\nでんしゃ /電車/\nくるま /車/\nえき /駅/\nみち /道/\nいえ /家/\nへや /部屋/\nみず /水/\nひ /日/火/\nつき /月/\nやま /山/\nかわ /川/\nうみ /海/\nそら /空/\nあめ /雨/\nゆき /雪/\nかぜ /風/\nはな /花/\nき /木/気/\nいぬ /犬/\nねこ /猫/\nさかな /魚/\nたべる /食べる/\nのむ /飲む/\nみる /見る/\nきく /聞く/\nはなす /話す/\nかく /書く/\nよむ /読む/\nいく /行く/\nくる /来る/\nする /為る/\nある /有る/\nいる /居る/\nおもう /思う/\nかんがえる /考える/\nしる /知る/\nわかる /分かる/\nつくる /作る/\nつかう /使う/\nはじめる /始める/\nおわる /終わる/\nあける /開ける/\nしめる /閉める/\nおおきい /大きい/\nちいさい /小さい/\nあたらしい /新しい/\nふるい /古い/\nたかい /高い/\nやすい /安い/\nはやい /速い/早い/\nおそい /遅い/\nいい /良い/\nわるい /悪い/\nおいしい /美味しい/\nうれしい /嬉しい/\nかなしい /悲しい/\nかんじ /漢字/感じ/幹事/\nかな /仮名/\nもじ /文字/\nことば /言葉/\nぶんしょう /文章/\nほん /本/\nしんぶん /新聞/\nてがみ /手紙/\nじしょ /辞書/\nぱそこん /パソコン/\nこんぴゅーた /コンピュータ/\nぷろぐらむ /プログラム/\nそふとうぇあ /ソフトウェア/\nいんたーねっと /インターネット/\nさいと /サイト/\nだうんろーど /ダウンロード/\nあっぷろーど /アップロード/\nふぁいる /ファイル/\nふぉるだ /フォルダ/\nせってい /設定/\nきどう /起動/\nしゅうりょう /終了/\nほぞん /保存/\nさくじょ /削除/\nけんさく /検索/\nにゅうりょく /入力/\nへんかん /変換/\nかくてい /確定/\nひょうじ /表示/\nがめん /画面/\nまうす /マウス/\nきーぼーど /キーボード/\nどうが /動画/\nおんがく /音楽/\nがぞう /画像/\nしゃしん /写真/\nありがとう /有難う/\nよろしく /宜しく/\nおねがいします /お願いします/\nおねがい /お願い/\nすみません /済みません/\nはい /はい/\nいいえ /いいえ/\nだいじょうぶ /大丈夫/\nたのしい /楽しい/\nむずかしい /難しい/\nかんたん /簡単/\nじゅうよう /重要/\nひつよう /必要/\nもんだい /問題/\nこたえ /答え/\nしつもん /質問/\nりゆう /理由/\nほうほう /方法/\nけっか /結果/\nじっこう /実行/\nかいはつ /開発/\nかんきょう /環境/\nかいぞうど /解像度/\nじゅうしょ /住所/\nゆうびん /郵便/\nあさ /朝/\nひる /昼/\nよる /夜/\nこんしゅう /今週/\nらいしゅう /来週/\nせんしゅう /先週/\nこんげつ /今月/\nらいげつ /来月/\nことし /今年/\nらいねん /来年/\nきょねん /去年/\nいちにち /一日/\nひとり /一人/\nふたり /二人/\nみんな /皆/\nなに /何/\nなぜ /何故/\nどこ /何処/\nだれ /誰/\nいつ /何時/\nどう /如何/\nとても /凄く/\nすこし /少し/\nたくさん /沢山/\nぜんぶ /全部/\nもっと /もっと/\nまだ /未だ/\nもう /もう/\nそして /そして/\nしかし /しかし/\nだから /だから/\nでも /でも/\nまた /又/\nおなじ /同じ/\nべつ /別/\nつぎ /次/\nまえ /前/\nうしろ /後ろ/\nうえ /上/\nした /下/\nなか /中/\nそと /外/\nみぎ /右/\nひだり /左/\nひがし /東/\nにし /西/\nみなみ /南/\nきた /北/\n"

export class Ime:
    let on = false
    let katakana = false
    let rb = ""                    # romaji typed but not yet turned into kana
    let kana = ""                  # the kana typed so far (the preedit before conversion)
    let cands = nil                # the candidates while converting, else nil
    let ci = 0
    let dict = nil
    let big = nil                      # readings of dictionaries loaded in slices: reading -> raw candidates
    let skip = false
    let lines = nil                    # a dictionary that is being loaded (see load_start)
    let pos = 0
    func init(self):
        self.dict = {}
        self.big = {}
        self.add_dict(BASIC)
    # a dictionary in SKK format (UTF-8): "よみ /候補1/候補2;注釈/". Lines that start with ";" are comments. Entries with an okurigana mark (a trailing letter) are skipped.
    func add_dict(self, text):
        for line in text.split("\n"):
            self.add_line(line)
    # one line of a dictionary being loaded in slices: the candidates stay a raw string ("/機械/器械/") in `big` and are split when a conversion asks for them.
    # The okuri-ari section (readings that end in a letter, which kana typing never produces) is skipped.
    func add_line(self, line):
        if len(line) == 0:
            return nil
        if line.starts_with(";"):
            if line.starts_with(";; okuri-ari"):
                self.skip = true
            elif line.starts_with(";; okuri-nasi"):
                self.skip = false
            return nil
        if self.skip:
            return nil
        let sp = line.find(" /")
        if sp < 0:
            return nil
        let k = line.slice(0, sp)
        let old = self.big[k] ?? nil
        self.big[k] = line.slice(sp + 1, len(line)) if old == nil else old .. line.slice(sp + 1, len(line))
    # the readings that are known (the built-in words and the big dictionary)
    func size(self):
        return len(self.dict) + len(self.big)
    # a big dictionary in slices, so that a window system keeps running while it loads: `load_start(text)`, then `load_step(lines)` on every frame until it returns true
    func load_start(self, text):
        self.lines = text.split("\n")
        self.pos = 0
    func loading(self):
        return self.lines != nil
    func progress(self):
        if self.lines == nil or len(self.lines) == 0:
            return 100
        return self.pos * 100 // len(self.lines)
    func load_step(self, n):
        if self.lines == nil:
            return true
        let end = self.pos + n
        if end > len(self.lines):
            end = len(self.lines)
        while self.pos < end:
            self.add_line(self.lines[self.pos])
            self.pos = self.pos + 1
        if self.pos >= len(self.lines):
            self.lines = nil
            return true
        return false
    func converting(self):
        return self.cands != nil
    func empty(self):
        return self.rb == "" and self.kana == "" and self.cands == nil
    # the text to show underlined in the program: the chosen candidate, or the kana and the romaji still waiting
    func preedit(self):
        if self.cands != nil:
            return self.cands[self.ci]
        return (to_katakana(self.kana) if self.katakana else self.kana) .. self.rb
    func reset(self):
        self.rb = ""
        self.kana = ""
        self.cands = nil
        self.ci = 0
    func pump(self):
        while self.rb != "":
            let r = ROMA[self.rb]
            if r != nil:
                self.kana = self.kana .. r
                self.rb = ""
                return nil
            let c0 = self.rb.slice(0, 1)
            if len(self.rb) >= 2 and c0 == self.rb.slice(1, 2) and not (c0 in VOWELS) and c0 != "n" and c0 >= "a" and c0 <= "z":
                self.kana = self.kana .. "っ"
                self.rb = self.rb.slice(1, len(self.rb))
                continue
            if c0 == "n" and len(self.rb) >= 2 and not (self.rb.slice(1, 2) in "aiueoyn'"):
                self.kana = self.kana .. "ん"
                self.rb = self.rb.slice(1, len(self.rb))
                continue
            if PREFIX[self.rb] != nil:
                return nil               # wait for more letters
            self.kana = self.kana .. c0   # not romaji: it stays as it was typed
            self.rb = self.rb.slice(1, len(self.rb))
    func commit(self):
        let out = self.preedit()
        if self.cands == nil and self.rb == "n":
            out = (to_katakana(self.kana .. "ん") if self.katakana else self.kana .. "ん")
        self.reset()
        return out
    func convert(self):
        if self.rb == "n":
            self.kana = self.kana .. "ん"
            self.rb = ""
        let list = []
        for w in (self.dict[self.kana] ?? []):
            list.append(w)
        for p in (self.big[self.kana] ?? "").split("/"):
            let semi = p.find(";")
            let w = p.slice(0, semi) if semi >= 0 else p
            if len(w) > 0 and not (w in list):
                list.append(w)
        list.append(self.kana)
        let kk = to_katakana(self.kana)
        if not (kk in list):
            list.append(kk)
        self.cands = list
        self.ci = 0
    # a character from the keyboard; nil: not ours
    func text(self, ch):
        if not self.on:
            return nil
        let out = ""
        if self.cands != nil:
            out = self.commit()
        let lower = ch.lower()
        if len(ch) == 1 and ch >= "a" and ch <= "z" or ch >= "A" and ch <= "Z" and len(ch) == 1:
            if ch >= "A" and ch <= "Z" and self.empty() and out == "":
                return nil              # a capital opens a pass-through: the letter goes to the program as typed
            self.rb = self.rb .. lower
            self.pump()
            return out
        if ROMA[ch] != nil and len(ch) == 1:
            self.rb = self.rb .. ch
            self.pump()
            return out
        # anything else (digits, space already handled by key): commit what is there and let the character through
        if out != "" or not self.empty():
            return out .. self.commit() .. ch
        return nil
    # a named key ("Space", "Enter", "Backspace", "Escape", "Tab", "Left" ...); nil: not ours
    func key(self, name):
        if not self.on:
            return nil
        if self.empty():
            return nil
        if name == "Space":
            if self.cands == nil:
                self.convert()
            else:
                self.ci = (self.ci + 1) % len(self.cands)
            return ""
        if name == "Enter":
            return self.commit()
        if name == "Backspace":
            if self.cands != nil:
                self.cands = nil
            elif self.rb != "":
                self.rb = self.rb.slice(0, len(self.rb) - 1)
            else:
                let cs = [c for c in self.kana.codepoints()]
                self.kana = [str.from_codepoint(c) for c in cs.slice(0, len(cs) - 1)].join("")
            return ""
        if name == "Escape":
            self.reset()
            return ""
        if name == "Tab":                # katakana for this word
            if self.cands == nil:
                self.convert()
            self.ci = len(self.cands) - 1
            return ""
        return self.commit()               # an arrow key, Home...: the text is committed and the key goes on to the program
