# Sprint — 軽くて速くて隠し事のないスクリプト言語

C11 で書かれたスタックVM型インタプリタと、その言語仕様（`SPEC.md` が目次、本文は `docs/spec/`。日本語・規範文書）です。

- **隠れた制御フローなし / 隠れたメモリ割り当てなし**: 暗黙のコード実行・暗黙の割り当てが起きる場所は仕様の付録A・Bに列挙したものだけ。
- **堅牢なビルド**: `-Werror` と約70の警告、hardening、ASan+UBSan、`-fanalyzer` をすべて通ります。
- **単一バイナリ・依存なし**（libc と libm のみ）。

## ビルドとテスト

```sh
make            # 厳格リリースビルド → build/sprint
make test       # 回帰テスト（stdout と終了コードを比較）
make debug && make test-san   # ASan + UBSan 版で同じテスト
make analyze    # GCC 静的解析 (-fanalyzer)
make test-san-nopool          # ASan with the object pools off: a dangling pointer to a collected VM object is reported at its first use
make test-san-nopool-stress   # the same under a collection at every allocation (language and class tests)
make test-gc-stress-all       # the whole suite with a collection at every allocation, then with the JIT compiling at once (~15 min)
make test-valgrind            # valgrind memcheck over the language tests (uninitialised reads, which ASan cannot see)
make fuzz-trace               # differential fuzz of the TraceJIT path builder
make strict-clang # clang -Weverything -Werror（構文検査）。`make strict` は GCC厳格ビルド・ASan版・analyze・これを全部実行
make fuzz       # .spc ローダ/verifier/VM の変異ファジング（ASan+UBSan）
make lib        # 埋め込み用 build/libsprint.a（ヘッダ src/sprint.h。リンクは -lm -ldl）
make test-embed # 埋め込みAPIのテスト（通常版＋ASan/UBSan版）とサンプル
```

コンパイラは GCC 9 以降で動きます（GCC 13 で検証）。GCC 12/13 で追加された警告・防御フラグ（`-Wstrict-flex-arrays` `-fstrict-flex-arrays=3` `-ftrivial-auto-var-init=zero` など）は、`$(CC)` が受け付けるときだけ付きます。別のコンパイラ特有の警告で止まるときは `make WERROR=` で `-Werror` を外せます。`make analyze` は `-fanalyzer` を使うので GCC 11 以降が必要です。

## 使い方

```sh
build/sprint run program.sp [引数...]
build/sprint check program.sp          # 構文・名前解決だけ検査
build/sprint disasm program.sp         # バイトコード表示
build/sprint compile -o out.spc program.sp   # program image (.spc) を出力（決定的）
build/sprint exec out.spc [引数...]    # imageを検証してから実行（`run`でも自動判別）
build/sprint run --json program.sp     # 診断・未処理エラーをJSONで
build/sprint repl                      # 対話環境（:help :names :reset :quit、直前の値は _）
build/sprint fmt [--check] [-w] FILE... # 整形（トークン同値を検査してから出力）
build/sprint lint [--json] FILE...     # L001-L006 の警告（未使用・到達不能・重複key など）
build/sprint love DIR | GAME.love      # Lua で書かれた LÖVE のゲームを遊ぶ（ウィンドウが開く）
build/sprint lua FILE.lua [引数...]    # Lua 5.1 のプログラムを実行
```

実行時オプション: `--deterministic` / `--max-heap N` / `--max-instr N` /
`--max-runtime-ms N` / `--allow-read=DIR` / `--allow-write=DIR`（fs・gfxの保存）/ `--allow-random` / `--allow-ffi` / `--deny-clock` / `--allow-all`（ffi は含まない）。
権限が無い操作は PermissionError（終了コード 3）になります。

終了コード: 0 正常 / 1 実行時エラー / 2 使い方 / 3 権限 / 4 import失敗 / 12 コンパイルエラー / 13 imageのロード失敗 / 14 資源上限 / 101 panic / 124 タイムアウト / 130 中断（`sp_interrupt`）。

## 30秒で分かる Sprint

```sprint
import math

class Counter:
    let n = 0
    func init(self, start):
        self.n = start
    func bump(self):
        self.n += 1
        return self.n

let c = Counter(5)
for i in range(3):
    c.bump()
print(c.n)                                   # 8

try:
    throw error("ValueError", "negative")
catch e:
    print(e.kind, e.message)

print([1, 2, 3].map(func(x): x * x))         # [1, 4, 9]

func work():
    defer print("cleanup")                   # 関数を抜ける時に必ず実行
    return 1
```

2.1 で追加した構文:

```sprint
let [first, second, ...rest] = [1, 2, 3, 4]     # 分割代入
print(f"{first}+{second} = {first + second}")    # f-string（{{ }} で波括弧）
print([10, 20, 30, 40][1:3], nil ?? "既定値")     # スライス糖衣 / nil合体
let n = 5
n **= 2                                          # 追加の複合代入（//= <<= など）
```

2.2 で追加した構文（すべて既存構文への糖衣で、2.1 のプログラムはそのまま動きます）:

```sprint
let sq = x => x * x                              # アロー関数（(a, b) => a + b、() => 1）
let ok = [1, 2, 3, 4]
    |> filter_odd                                # パイプ x |> f(a) は f(x, a)。行頭の |> は継続行
    |> scale(10)
print([x * 2 for x in range(10) if x % 3 == 0])  # 内包表記（二重の for も可）
print({k: len(k) for k in ["a", "bcd"]})         # table内包表記（キーは式）
for x in [1, 2, 3, 4] if x % 2 == 0:             # for ... if: 本体を if で包む糖衣
    print(sq(x))
let size = match 7:                               # match式（腕は case p => e）
    case 0 => "zero"
    case n if n < 10 => "small"
    case _ => "big"
```

2.3 で追加した構文（これも糖衣で、2.2 のプログラムはそのまま動きます）:

```sprint
print(3 in [1, 2, 3], "ab" in "cabd", "k" not in {j: 1})   # in / not in（配列・文字列・table）
if 0 < n <= 10:                                  # 連鎖比較（中間の項は1回だけ評価）
    print("in range")
let city = user?.address?.city ?? "unknown"      # ?. ?[ ] は nil なら後続を飛ばして nil
cache.hits ??= 0                                 # nil のときだけ代入
a, b = b, a                                      # 多重代入（入れ替え）。x, y = pair も可
let point = {x, y}                               # table省略形 = {x: x, y: y}
for [name, score] in pairs:                      # for の分割代入（{x, y: z} も可）
    print(name, score)
if let found = lookup("k"):                      # nil でなければ束縛して実行
    print(found)
while let job = next_job():                      # nil になるまで繰り返す
    run(job)
print(r"C:\new\table")                           # 生文字列（エスケープなし）
```

2.3 より後の版や、上の例に無い構文です（`with` は 2.5。全構文の一覧は [`docs/Sprint-Complete-Syntax.md`](docs/Sprint-Complete-Syntax.md)）:

```sprint
class Resource:
    func close(self):
        print("close")

with r = Resource():                             # ブロックを抜けるとき必ず r.close()
    print("using")

func risky(n):
    if n < 0:
        throw error("ValueError", "negative")
    return n

print(try risky(-1) else 0)                      # try 式（else を省くと nil）
try:
    risky(1)
catch e:
    print(e.kind)
finally:                                         # どの抜け方でも最後に1回
    print("done")

if (size := len("abc")) > 2:                     # walrus: 式の中で代入
    print(size)

enum Color:                                      # {名前: 整数} の table
    Red
    Green = 10
    Blue
print(Color.Blue)

class Vec:
    let x = 0
    func init(self, x):
        self.x = x
    func __add(self, o):                         # 演算子フック（通常の演算が失敗したときだけ呼ばれる）
        return Vec(self.x + o.x)
print((Vec(1) + Vec(2)).x)

let a = [10, 20, 30, 40]
print(a[^1], a[^3:^1])                           # ^n は末尾から数えた位置

outer: for i in range(3):                        # ラベル付き break / continue
    if i == 1:
        continue outer
    print(i)
else:                                            # break せずに終わったときだけ
    print("no break")
```

`examples/` に動く例があります（`basics/` の `tour.sp` `wordcount.sp` `generator.sp` `json_roundtrip.sp`、`gfx/gfx_demo.sp`、`gui/` の `gui_demo.sp` `gui_layout.sp` `gui_workbench.sp` `gui_studio.sp` など、埋め込みは `examples/embed/host.c`）。

## 参考プログラム 3 例

それぞれ違う書き方を使った、そのまま動く例です。

```sprint
# 例1: 在庫管理（class・例外・match）
class Stock:
    let items = {}

    func add(self, name, n):
        if n <= 0:
            throw error("ValueError", f"bad count for {name}: {n}")
        self.items[name] = (self.items[name] ?? 0) + n

    func take(self, name, n):
        let have = self.items[name] ?? 0
        if have < n:
            throw error("Shortage", f"{name}: have {have}, need {n}")
        self.items[name] = have - n

let shop = Stock()
for line in ["add apple 5", "add pear 2", "take apple 3", "take pear 9", "add fig 0"]:
    let [cmd, name, count] = line.split(" ")
    try:
        match cmd:
            case "add":
                shop.add(name, to_int(to_float(count)))
            case "take":
                shop.take(name, to_int(to_float(count)))
    catch e:
        print(e.kind, "->", e.message)
print(shop.items)
```

出力:

```text
Shortage -> pear: have 2, need 9
ValueError -> bad count for fig: 0
{"apple": 2, "pear": 2}
```

```sprint
# 例2: 成績の集計（パイプ・内包表記・ラムダ）
let scores = [
    {name: "Aoi", math: 91, eng: 78},
    {name: "Ren", math: 64, eng: 88},
    {name: "Yui", math: 45, eng: 52}
]

func total(s):
    return s.math + s.eng

func passed(list):
    return [s for s in list if total(s) >= 120]

func names(list):
    return list.map(s => s.name).join(", ")

print(scores |> passed |> names)
let rank = {(s.name): total(s) for s in scores}
for name, points in rank:
    let grade = match points:
        case p if p >= 160 => "A"
        case p if p >= 120 => "B"
        case _ => "C"
    print(f"{name}: {points} ({grade})")
```

出力:

```text
Aoi, Ren
Aoi: 169 (A)
Ren: 152 (B)
Yui: 97 (C)
```

```sprint
# 例3: 信号機シミュレーション（coroutine・enum・defer）
import coroutine

enum Light:
    Red
    Yellow
    Green

func signal(cycles):
    defer print("signal off")
    for i in range(cycles):
        yield [Light.Green, 3]
        yield [Light.Yellow, 1]
        yield [Light.Red, 2]

let labels = {0: "STOP", 1: "CAUTION", 2: "GO"}
let time = 0
for [light, seconds] in coroutine.create(func(): signal(2)):
    print(f"t={time}s {labels[light]} for {seconds}s")
    time += seconds
print("total", time)
```

出力:

```text
t=0s GO for 3s
t=3s CAUTION for 1s
t=4s STOP for 2s
t=6s GO for 3s
t=9s CAUTION for 1s
t=10s STOP for 2s
signal off
total 12
```

## 言語の要点

| 項目 | 内容 |
|---|---|
| 構文 | `:` + インデント。コメントは `#`。`let` は可変、`const` は不変 |
| 型 | nil, bool, int(64bit), float, string(UTF-8), array, table, function, class, instance, module, iterator, coroutine, error |
| 制御 | `if/elif/else`, `while`, `for x in ...`（array, table, iterator, coroutine）, `match`, ラベル付き `break/continue` |
| 関数 | first-class、closure、default/rest引数、スプレッド呼出し、lambda `func(x): expr` / `x => expr`、パイプ `\|>`、内包表記 |
| class | 単一継承（`extends`。別moduleのclassも継承できる: `class B extends m.A`）、`override`、`super`、フィールドは宣言必須 |
| エラー | `throw` / `try-catch`、`defer`、`panic`（捕捉不可）、`assert` |
| 並行 | stackful `coroutine`（`yield`、`coroutine.resume/close`） |
| module | `import a.b`、`from a.b import x as y`、`export`。循環・未発見は実行前に ImportError |

## 標準ライブラリ

- **prelude**: `print len type to_string to_int to_float range error error_trace has delete deep_equal classof class_name is_instance`
- **gui**: 同梱module（Sprintで書かれバイナリに埋め込み）。ウィジェットとイベントループに加え、layout engine（`column`/`row`/`grid`/flex/`scroll`）、theme切替（dark/light）、仮想時計の`animate`、イベントの記録/再生、スナップショットhash検査、Tabs/Dropdown/TextArea/MenuBar/Tree/Table/Splitter/Spinner/RadioGroup/右クリックメニュー/tooltip/toast/modal dialog。ウィンドウは持たず、合成イベントで駆動して `draw()` で gfx canvas（PNG出力）に描く決定的なheadless GUI。`examples/gui/` 参照
- **gui の入力と編集**（2.4）: テキスト編集（選択・clipboard・undo/redo・単語移動・ダブル/トリプルクリック）、`mods`/`clicks` つきのイベント、`app.bind("Ctrl+S", fn)`、スクロールバー、折り返しLabel、`Flow`/`Stack`/`Expander`、ドラッグ＆ドロップ
- **guiplus**（2.4）: 描画中心のウィジェット集（`gui.Widget` を別moduleから継承）。`chart`（line/area/bar/scatter/pie/donut、凡例・格子・ホバー表示・選択）、`canvas_view`（お絵描き面）、`color_picker`（HSV）、`calendar`、アイコン19種・`toolbar`・`StatusBar`。整数演算のみで決定的。`examples/gui/gui_studio.sp` 参照
- **window / vfs / proc / wm**（2.6）: Sprint製の同梱module。ウィンドウのバックエンド層（headless・LinuxのネイティブX11・Win32を同梱、`--allow-window`。Win32はビルドだけ確認し、Windows上での動作は未確認）、メモリ上のファイルシステム、協調マルチタスクのカーネルとシェル、ウィンドウ/タスクバー/ターミナル/ポインタを持つデスクトップ。`examples/os/minios.sp` 参照。
- **gui の当たり判定とポインタ**（2.6）: `shape_ellipse/round/polygon/mask`、`set_through`、`Widget.pointer`、`App.show_cursor`（ソフトウェアポインタ）。
- **love**: LÖVE 11 の API を Sprint から使うmodule。ウィンドウ、毎フレームのコールバック、変形・半透明・画像・フォント・SpriteBatch・Mesh・ParticleSystem・Canvas の描画（OpenGL またはソフトウェア描画）、キーボードとマウス、`love.math` / `love.filesystem` など。`love.run({draw: draw}, {width: 640, height: 480})`
- **lovelua**: Lua で書かれた LÖVE のゲームを動かす（`sprint love`）。`conf.lua`、`require`、`.love` ファイル、独自の `love.run` に対応。例は `examples/love/breakout` と `examples/love/shadows`（3D と影）。確認に使った実際のゲームは4本（下の表）
  - LÖVE 11.5 のモジュールは全部ある: シェーダー、ステンシルと深度、`love.physics`（Box2D 相当を自作）、音（WAV / Ogg Vorbis / MP3 / FLAC の再生、エフェクト）、動画（Ogg Theora）、スレッド、ジョイスティック、圧縮テクスチャ、ウィンドウの操作（全画面・大きさ変更・アイコン・カーソル・相対マウス・ファイルのドロップ）、LÖVE と同じ既定の `love.run` / `love.handlers` / エラー画面 / `love.event.quit("restart")`
  - 本物の LÖVE 11.5 の出力と並べて確かめた。違いが残るところ: スレッドは本当の並列ではなく順番に進む、`os.getenv` は常に nil（ゲームから環境変数は見えない）、残響エフェクトは近似、録音デバイスは無い、`ffi` と `socket` / `enet` は無い、MSAA は OpenGL のときだけ、ガンマ補正モードは無い、専有全画面はデスクトップ全画面と同じ扱い、画面を回す `displayrotated` などスマートフォン専用の出来事は起きない。実物のゲームコントローラーと Windows の音・ウィンドウ操作は未確認
  - **GPU 描画**: ウィンドウを開いたとき OpenGL 3.3 以上があれば、それで描く（X11 は GLX、Windows は WGL。リンクはせず実行時に読み込む）。無ければ、GLSL を翻訳して CPU で動かすソフトウェア描画になる。3D に要るもの（独自の頂点形式の Mesh、深度バッファー、面の裏表、cube / array / volume テクスチャ、`shadow2D` による影の判定、深度だけの Canvas、MSAA）は両方で動く（MSAA は OpenGL だけ）
    - 本物の LÖVE 11.5 と画素を比べた差は、OpenGL では 255 段階中で最大 2（61 種類の描き方 800x600 と、影つき 3D の場面 2 つ）。ソフトウェア描画は図形の縁の画素が 0.6% ほど違う
    - 影つき 3D の場面（400x300、CPU で動く OpenGL の llvmpipe）は 1 フレーム 7.9 ms。本物の LÖVE は 6.4 ms、Sprint のソフトウェア描画は 173 ms
    - OpenGL 自体が CPU で動いている環境（llvmpipe など）では、単純な 2D はソフトウェア描画のほうが速いので、シェーダー・深度・MSAA を使うまで切り替えない。環境変数 `SPRINT_GPU=0` で OpenGL を使わない、`SPRINT_GPU=1` で必ず使う
    - 試したのは llvmpipe（Linux と、wine 上の Windows 版）だけで、本物のグラフィックカードでは未確認
  - 実際のゲーム4本に同じ入力を与えて本物の LÖVE 11.5（LuaJIT）と比べた結果。900 フレーム、OpenGL は CPU で動く llvmpipe、1 フレームの平均 ms（本物のグラフィックカードでは未測定）

    | ゲーム | LÖVE | Sprint | 比 | 絵の違い |
    |---|---|---|---|---|
    | Mr. Rescue | 6.0 | 6.7 | 1.11 | 無し |
    | Mari0 | 1.7 | 2.3 | 1.32 | 無し |
    | SNKRX | 8.3 | 9.9 | 1.19 | メニューと店は 255 段階中で最大 2。戦闘中はゲームが毎回違う動きをするので比べられない |
    | Techmino | 13.2 | 14.0 | 1.06 | 起動直後の通知の文だけ違う（通信のライブラリが無いため）。あとは 2 画素が最大 12 |

    関数 1 回の手間は、おおむね本物の 1〜3 倍（`love.math.random` は 3〜5 ns が 5〜6 ns、`draw` は 105 ns が 130〜157 ns）。`isDown`・`getWidth`・`setShader`・`getDimensions` などは本物より速い。大きく負けているのは乱数生成器オブジェクトの `rng:random`（3 ns が 45 ns）。`tools/bench/loveapi.py` で測れる
  - `require("ffi")` は中身の無いモジュールを返し、`pcall(require, "ffi")` は失敗する（ffi が無いときの代わりを持つライブラリはそちらを使う）
  - セーブデータは `~/.local/share/sprint-love/<identity>` に書く
- **lua**: Lua 5.1 / LuaJIT のソースを Sprint に翻訳して実行するmodule。メタテーブル、コルーチン、Lua のパターン、`bit`、`load`、`require` などに対応。Penlight・inspect・argparse を使った試験の出力は LuaJIT と一致
  - LuaJIT と違う点: 整数は 64 bit の範囲で正確（double の丸めを使う乱数などは値が変わる）、エラー文に変数名が入らない（`attempt to index a nil value (key 'x')`）、`pairs` は挿入順（x86-64 では、配列と名前付きの値が混ざった大きめの table は配列の部分が先）、`-0` になる整数の計算は `0`
  - 使えないもの: ffi、C module、`string.dump`、`newproxy` の型（表になる）、2段以上外側への `setfenv` / `getfenv`、ループの末尾か直後以外への `goto`、メタメソッド・`sort` の比較・`gsub` の関数の中での `yield`
  - 速さ: 12本の小さな試験では、LuaJIT より速いのは関数呼び出し・数値ループ・`pairs`・`gsub`・クロージャ・`sort`（0.4〜0.8倍の時間）。文字列はほぼ同じ、`math` は約1.2倍。遅いのはメソッド呼び出し（約1.5倍）、`ipairs`（約1.9倍）、表の読み書き（約2.8倍）、グローバル変数（約2.9倍）
- **itertools / strutil**: 同梱module（Sprintで書かれバイナリに埋め込み）。`itertools` は `enumerate` `zip` `take`/`drop` `chunks` `windows` `flatten` `unique` `group_by` `partition` `sum` `min_by`/`max_by` `sort_by` など、`strutil` は `pad_left`/`pad_right`/`center` `title` `words` `truncate` `wrap` `indent` `reverse` など
- **ffi**: 同梱module。Cの共有ライブラリ（`extern "C"` のC++も）を `ffi.open(nil).fn("sqrt", "double sqrt(double)")(2.0)`（または `ffi.cdef` で宣言して `bind`）のように呼べる。構造体・配列・コールバック（Sprint関数をqsortなどへ渡す）に対応。型安全の外にあるため `--allow-ffi` が必要で `--allow-all` には含まれず、`--deterministic` では使えない。x86-64 / AArch64 のみ（整数6・浮動小数8引数まで。構造体の値渡し/返却は x86-64 で16バイト以下＋大きい構造体の返却に対応）。`examples/ffi/ffi_demo.sp` 参照
- **gfx**: ソフトウェア描画canvas（整数のみの決定的ラスタライザ、5x7フォント、clip・角丸・グラデーション・AA線・`hash`/`diff`）。`c.save("out.png")` で PNG/PPM/BMP を出力（`--allow-write` 要）
- **math** / **str** / **table** / **io** / **sys** / **time** / **gc** / **coroutine**
- **json**: `json.parse(s)`, `json.stringify(v, indent=0)`（深さ512、RFC 8259）
- **random**: xoshiro256** + SplitMix64（仕様で固定。`random.seed(n)` 後は全処理系で同じ列）
- **fs**: `read_file write_file(atomic) append_file exists stat is_file is_dir list_dir make_dir remove`（`--allow-*` が必要、エラーの `data` に `{errno, op, path}`）
- **string メソッド**: `slice find contains starts_with ends_with count split split_lines trim upper lower replace repeat char_count char_at is_boundary codepoints`
- **array メソッド**: `append extend insert pop remove_at clear slice copy index_of contains reverse join sort each map filter reduce any all find`

`math.dot(a, b)` は 2 つの配列の内積を float で返します。要素がすべて float の配列は、x86-64 で AVX2 があれば AVX2 で計算します。足す順番が普通のループと違うため、結果の末尾の桁が変わることがあります（AVX2 の有無では変わりません）。実測では、1000 要素の繰り返しで Sprint のループの約 5 倍、100 万要素では約 1.3 倍の速さでした（大きい配列はメモリの読み出しが限界になります）。

## ソース構成

ソースは段階（カテゴリ）ごとのディレクトリに分けてあります。大きな翻訳単位は役割で分割し、
同じ段階の中で共有する関数だけを `*_int.h`（内部ヘッダ）に出しています（`vm.c` の解釈ループは
インライン展開を保つため1ファイルのままです）。

| ディレクトリ / ファイル | 役割 |
|---|---|
| `src/sp.h` `src/sprint.h` | 内部の共通ヘッダ / 公開のC埋め込みAPIヘッダ（SPEC §20） |
| `src/front/lexer.c` | 字句解析（INDENT/DEDENT） |
| `src/front/parser.c` `parse_expr.c` `parser_int.h` | 構文解析（arena AST）。式は `parse_expr.c` |
| `src/front/compiler.c` `compiler_int.h` | 2パスの駆動、関数・module・REPLスコープ |
| `src/front/cmp_util.c` `cmp_expr.c` `cmp_stmt.c` `cmp_class.c` `cmp_import.c` | 命令出力・名前解決 / 式 / 文 / class（別moduleから継承される情報も） / import・export |
| `src/front/disasm.c` `loader.c` | 逆アセンブラ / module探索・循環検出・依存先優先のコンパイル |
| `src/runtime/vm.c` `vm_core.c` | 解釈ループ（defer・例外・coroutine・native再入） / VM生成・エラー構築 |
| `src/runtime/value.c` `table.c` `format.c` `gc.c` | オブジェクト・文字列・array / 順序table / 文字列化と標準出力 / GC（mark-sweep） |
| `src/runtime/image.c` `sha256.c` `verify.c` | program image (.spc) の符号化・復号 / SHA-256 / verifier（命令境界・stack高さ・handler深さ等） |
| `src/runtime/embed.c` | C埋め込みAPI（SPEC §20）。host module・native object・コールバック・割り込み |
| `src/lib/lib.c` `lib_math.c` `lib_str.c` `lib_array.c` `lib_table.c` `lib_sys.c` `lib_co.c` | prelude・module登録 / math / str と文字列メソッド / arrayメソッド / table / io・sys・time・gc / coroutine |
| `src/lib/lib_ext.c` `lib_gfx.c` `lib_ffi.c` | fs・json・random など / gfx（canvas と PNG エンコーダ） / FFI（dlopen・レジスタ呼出し・コールバック） |
| `stdlib/*.sp` | 同梱module（guiplus・ffi・itertools・strutil・window・vfs・proc・wm）。ビルド時にCソースへ埋め込む（`tools/embedsrc.c`） |
| `stdlib/gui/NN_*.sp` | `gui` を役割ごとに分けた部品（core / basic / text / choice / menu / data / controls / layout / factories / app）。ビルド時に番号順に連結して1つのmodule `gui` として埋め込む（実行時のエラー行番号は連結後の位置） |
| `cli/` | CLI（`main.c`）、`tool_fmt.c`（fmt）、`tool_lint.c`（lint）、`repl.c` |
| `tests/cases/<分類>/` | 回帰テスト（`lang` `syntax` `class` `limits` `stdlib` `gfx` `gui`。`.sp` + `.out`/`.rc`/`.args`）。`tests/mods/*` は複数ファイル、`tests/fmt` `lint` `repl` `ffi` `embed` はツール別 |
| `examples/{basics,gfx,gui,ffi,embed}/` | 動く例（期待出力は `tests/examples/*.out`） |
| `docs/spec/` | 言語仕様（`SPEC.md` が目次。章ごとのファイル、§15 標準ライブラリは節ごと） |
| `tools/` | `embedsrc.c`、`fuzz_image.c`（imageの変異ファザ）、`bench/` |

## 速度

インタプリタは検証済みバイトコードを実行直前に「融合命令」へ最適化します（`LOAD_LOCAL+SMALLINT+ADD`、
`比較+JUMP_IF_FALSE`、`RANGE_NEXT+STORE_LOCAL` など。先頭1バイトだけを書き換えるので、命令長・行番号・
`.spc` イメージ・エラー位置は変わりません。整数でない/オーバーフローする場合は元の命令列に戻って実行します）。
実行制限 `--max-instr` は「後方jumpと呼出しの回数」を数えるステップ予算で、命令ごとの計数コストがありません。

融合命令を導入した当時の実測です（秒、小さいほど速い。**JIT 導入前のインタプリタ同士の比較**で、現在の性能は下の「Copy-and-Patch JIT」の節の表を見てください）:

| ベンチ | 最適化前 | 最適化後 |
|---|---|---|
| fib(35) 再帰呼出し | 1.95 | 0.49 |
| 1億回ループ | 6.75 | 1.35 |
| 300万回 クラス/メソッド | 1.58 | 0.78 |
| クロージャ2千万回 | 1.29 | 0.57 |
| 配列 300万要素 | 0.46 | 0.23 |
| テーブル+文字列キー | 0.81 | 0.41 |
| 文字列 join/split | 0.30 | 0.17 |

主な最適化: 融合命令（`for`/`while` の頭をジャンプ側でインライン実行、`self.x`、`a[i]`、`return x` なども融合。`--no-quicken` で無効化でき、テストは全ケースで有効/無効の出力一致を確認） / ステップ予算 / 呼出し・return の高速パス / 配列添字・メンバ参照の高速パスと
(クラス,名前)インラインキャッシュ（GCごとに破棄） / 小オブジェクトのサイズクラスプール /
組込みメソッドのハッシュ引き / 整数→文字列とCONCATの自前実装 / 32bit除算 /
`SpValue` を2語ストアで構築（ストアフォワーディング失敗の回避。x86では `-mtune-ctrl` も併用）。

組込みメソッドの呼出しキャッシュ・`array.append` のインライン化・整数 `==`/`!=` の高速化（内包表記ベンチ `tools/bench/comp.sp` で約25%短縮）、コンストラクタ高速パス（定数初期化のclassはinitを実行せず直接インスタンスを構築）、int除算/剰余のインライン化も加わり、クラス/メソッドのベンチは約30%、GC負荷ベンチは約40%短縮しました。

同梱moduleのsource hashを画像を書くときまで遅延し、キーワード判定と名前解決の `strlen` 呼出しを除いたため、`import gui` の起動は約15%速くなりました（モジュールが約30%大きくなった後でも）。ベンチ（`tools/bench/`）は2.2と同等かそれ以上で、`tools/bench/gui.sp`（GUIの描画・ソート・選択400回）を追加しています。

測り方は `tools/bench/`（`make bench`）。2つのバイナリの比較は `python3 tools/bench/cmp.py OLD NEW [RUNS]`（最小user CPU時間）。

### LuaJIT との比較（現在）

`python3 tools/bench/all.py`（同じアルゴリズムの Sprint 版と Lua 版 190 本、壁時間の最小値、4コアの x86-64 コンテナ、LuaJIT 2.1.1703358377、2026-12 測定）。比は Sprint ÷ LuaJIT で、**1 より小さいほど Sprint が速い**です。

- **幾何平均 0.762**（`-n 3` を2回行い、それぞれの最小値を採用）。比が 1 未満は 120 本、1.1 以下は 146 本、1.5 以下は 173 本、1.5 超は 16 本。出力の不一致は 0 本。この集計は `restargs`（後述）を除く 189 本です（`all.py` が最後に出す平均は `restargs` を含むので、これより小さくなります）。同じ測り方で、ひとつ前の版は 0.766（差は揺れの範囲）、その前は 0.801 でした。
- 下の表と小見出しの幾何平均も、`restargs` の行を除いてこの測定の値です。
- 特に遅いもの: `deferloop` 7.43（`defer`）、`labelled` 2.25（ラベル付きの `break` / `continue`）、`nested_tbl` 2.20（文字列キーの入れ子 table の更新）、`hanoi` 2.11（配列を更新する再帰）、`typeswitch` 2.00（`type()` の分岐）、`strorder` 2.00（文字列の大小比較）、`hashint` 1.94 / `knuc` 1.86（table が中心）。
- 速いもの: `oop_alloc` 0.01、`strcat` 0.02、`strbuild` 0.11、`strfind` 0.25、`rle` 0.26、`str` / `csv` 0.27。
- 0.05 秒未満の短いベンチは起動時間の影響とばらつきが大きく、個々の比は目安です。このベンチ群は本リポジトリで用意したもので、一般のプログラム全体の性能を示すものではありません。

#### 言語機能を中心に追加した 24 本（これらだけの幾何平均 0.902）

これまでのベンチでほぼ使っていなかった構文（`match`・`enum`・`defer`・パイプ・`super`・内包表記・f 文字列・`?.`・`in` など）を中心にしています。結果に関係なく全部載せています。Sprint の呼び出し深さの上限は 1024 なので、`mutualrec` は深さを 900 未満にしています。

| ベンチ | Sprint（秒） | LuaJIT（秒） | 比 |
|---|---|---|---|
| deferloop | 0.052 | 0.007 | 7.43 |
| optchain | 0.037 | 0.022 | 1.68 |
| mathminmax | 0.064 | 0.039 | 1.64 |
| records | 0.029 | 0.019 | 1.53 |
| strmethods | 0.071 | 0.047 | 1.51 |
| grid2d | 0.034 | 0.026 | 1.31 |
| dispatchtbl | 0.088 | 0.069 | 1.28 |
| floatacc | 0.056 | 0.049 | 1.14 |
| pipeline | 0.027 | 0.026 | 1.04 |
| mutualrec | 0.009 | 0.009 | 1.00 |
| enumstate | 0.093 | 0.108 | 0.86 |
| gencoro | 0.042 | 0.055 | 0.76 |
| tblcomp | 0.029 | 0.038 | 0.76 |
| superchain | 0.020 | 0.027 | 0.74 |
| matchdisp | 0.034 | 0.047 | 0.72 |
| inop | 0.042 | 0.059 | 0.71 |
| setops | 0.037 | 0.052 | 0.71 |
| pqueue | 0.049 | 0.070 | 0.70 |
| slicewin | 0.049 | 0.092 | 0.53 |
| closalloc | 0.019 | 0.036 | 0.53 |
| destructure | 0.015 | 0.031 | 0.48 |
| splitjoin | 0.037 | 0.084 | 0.44 |
| comprehension | 0.016 | 0.037 | 0.43 |
| fstrings | 0.029 | 0.080 | 0.36 |

#### さらに追加した 18 本（これらだけの幾何平均 0.751）

デフォルト引数・キーワード引数、例外、小さなオブジェクトの生成、入れ子の table、文字列と数値の変換などです。

| ベンチ | Sprint（秒） | LuaJIT（秒） | 比 |
|---|---|---|---|
| nested_tbl | 0.011 | 0.005 | 2.20 |
| enumzip | 0.003 | 0.002 | 1.50 |
| logic | 0.037 | 0.027 | 1.37 |
| toplevel | 0.009 | 0.008 | 1.12 |
| backtrack | 0.016 | 0.016 | 1.00 |
| powsqrt | 0.011 | 0.011 | 1.00 |
| sortby | 0.015 | 0.015 | 1.00 |
| polycall | 0.009 | 0.011 | 0.82 |
| chars | 0.004 | 0.005 | 0.80 |
| tostr | 0.024 | 0.031 | 0.77 |
| bigarr | 0.023 | 0.030 | 0.77 |
| tbliter | 0.002 | 0.003 | 0.67 |
| trycatch | 0.004 | 0.006 | 0.67 |
| dflargs | 0.005 | 0.008 | 0.62 |
| vecmath | 0.003 | 0.005 | 0.60 |
| globals | 0.007 | 0.013 | 0.54 |
| arrstack | 0.016 | 0.056 | 0.29 |
| strbuild | 0.004 | 0.035 | 0.11 |

#### 追加した 24 本（これらだけの幾何平均 0.705）

既存のベンチと処理内容が重ならないように選び、結果に関係なく全部載せています。

| ベンチ | Sprint（秒） | LuaJIT（秒） | 比 |
|---|---|---|---|
| varargs | 0.066 | 0.035 | 1.89 |
| lru | 0.188 | 0.115 | 1.63 |
| exceptions | 0.232 | 0.211 | 1.10 |
| kmeans | 0.088 | 0.086 | 1.02 |
| bloom | 0.140 | 0.139 | 1.01 |
| coins | 0.165 | 0.193 | 0.85 |
| cipher | 0.056 | 0.066 | 0.85 |
| rule30 | 0.103 | 0.125 | 0.82 |
| determinant | 0.082 | 0.101 | 0.81 |
| modpow | 0.103 | 0.129 | 0.80 |
| statemachine | 0.179 | 0.227 | 0.79 |
| astwalk | 0.077 | 0.098 | 0.79 |
| minimax | 0.041 | 0.060 | 0.68 |
| kmp | 0.173 | 0.259 | 0.67 |
| huffman | 0.147 | 0.224 | 0.66 |
| anagram | 0.106 | 0.170 | 0.62 |
| game2048 | 0.134 | 0.233 | 0.58 |
| lis | 0.100 | 0.186 | 0.54 |
| toposort | 0.131 | 0.263 | 0.50 |
| brainfuck | 0.049 | 0.102 | 0.48 |
| trie | 0.108 | 0.230 | 0.47 |
| floodfill | 0.137 | 0.310 | 0.44 |
| looksay | 0.010 | 0.032 | 0.31 |
| fmtlog | 0.062 | 0.204 | 0.30 |

#### 追加した 19 本（restargs を除く幾何平均 0.897）

演算子のオーバーロード・省略引数とキーワード引数・`finally`・`type()`・スプレッドなどを中心にしています。結果に関係なく全部載せています。`restargs` は Lua 版の書き方が LuaJIT にとって極端に遅い（3〜5 秒）ため、比は Sprint の速さを表しません。

| ベンチ | Sprint（秒） | LuaJIT（秒） | 比 |
|---|---|---|---|
| labelled | 0.009 | 0.004 | 2.25 |
| strorder | 0.004 | 0.002 | 2.00 |
| typeswitch | 0.010 | 0.005 | 2.00 |
| matrix3d | 0.003 | 0.002 | 1.50 |
| tryexpr | 0.011 | 0.008 | 1.38 |
| whilebreak | 0.012 | 0.009 | 1.33 |
| anyall | 0.004 | 0.003 | 1.33 |
| intfloat | 0.012 | 0.012 | 1.00 |
| opoverload | 0.002 | 0.002 | 1.00 |
| cache_get | 0.007 | 0.008 | 0.88 |
| finallyloop | 0.003 | 0.004 | 0.75 |
| memostr | 0.024 | 0.039 | 0.62 |
| objlist | 0.004 | 0.007 | 0.57 |
| nestedclos | 0.031 | 0.055 | 0.56 |
| multiret | 0.005 | 0.010 | 0.50 |
| methodkw | 0.004 | 0.008 | 0.50 |
| spreadcall | 0.013 | 0.028 | 0.46 |
| chaincmp | 0.013 | 0.046 | 0.28 |
| restargs | 0.016 | 3.266 | 0.00 |

### Copy-and-Patch JIT (2.9.0、2.10.0で関数呼出し、2.11.0でオブジェクトに対応)

x86-64 Linux では、熱くなった**ループ**を機械語にコンパイルします。方式は Copy-and-Patch です。あらかじめアセンブリで書いた小さな機械語片（ステンシル、`src/runtime/jit/stencils.S`）をバイトコードの順に`memcpy`し、スロットのオフセット・即値・分岐先の穴をパッチして繋ぐだけで、実行時にコード生成器を持ちません。

- 後方jumpが約40回実行されたループが対象です。変数の型（int / float / bool / array）をループ入口で一度だけ検査し、その仮定の下で型検査のない算術・比較・分岐・配列アクセス・`for x in array`・`array.append`・`len(array)`・`math.sqrt/sin/cos/exp/tan/atan` を並べます。型が分からない値（配列の要素）は使う場所で検査します。
- JITコードは本物のフレームと本物のoperand stackの上で動くため、ループを出る・仮定が外れる（オーバーフロー、0除算、範囲外index、型の不一致、ステップ予算切れ）ときは、**その命令の効果が起きる前に**インタプリタへ戻り、インタプリタが同じ命令をやり直します。意味論はインタプリタと一致します（`make test-jit` が全テストをしきい値1で、`tools/jitfuzz.py` が乱数プログラムで差分を確認します）。
- **2.10.0: 関数呼出し。** 約40回呼ばれた関数（引数の個数が固定、デフォルト値・可変長なし）は関数ごと機械語にコンパイルされ、コンパイル済み同士はネイティブの`call`で直接呼び合います（インタプリタと同じ`Frame`を積むので、エラートレース・コールスタック・step budgetは同一）。再帰、クロージャ（アップバリュー）、モジュール変数を書き換える関数も対象です。呼出し先が未コンパイル・組込み関数・引数の型が想定外・深さ上限などのときは、**呼出しの効果が起きる前に**ネイティブ呼出しの階層ごと巻き戻してインタプリタへ戻り、インタプリタが続きを実行します。
- **2.11.0: オブジェクト。** インスタンスのフィールド参照・代入（クラスをガードして固定スロットを直接読み書き）、メソッド呼出し（`obj.method(...)`は受け手のクラスをガードしてネイティブ呼出し）、`Class(...)`によるインスタンス生成（インタプリタの構築fast pathと同じ手順。割当てだけはCのヘルパを呼び、GCが走り得るのでスタックを整えてから呼びます）、`return`のコンストラクタフレーム対応が入りました。コンパイル済みコードが参照するクラスやメソッドはGCの根として保持されます。呼出し先が既知のときは、プロトタイプ検査だけで即値を使うネイティブ呼出し（自己再帰は直接`call`）に特化します。
- 例外・テーブルや文字列の操作・`print`などの組込み呼出しを含むコードはコンパイルされず、そのままインタプリタで動きます（遅くなりません）。`--no-jit` または環境変数 `SPRINT_JIT=0` で無効、`SPRINT_JIT_THRESHOLD=N` でしきい値、`SPRINT_JIT_DEBUG=1`（`2` で出口も）で経過をstderrに出します。SprintOS・非x86-64・`-DSP_NO_JIT` ではJITなしでビルドされます。

以下は過去の版の結果です（`tools/bench/cmp.sh`、Sprint 2.72.0、秒、各3回の最小の壁時間、同一マシン、4コアのコンテナ上。`JIT÷LuaJIT` と `JIT÷V8` は小さいほど Sprint が速い。C の欄は `tools/bench/c/` に C 版がある11本だけで、無いものは —）:

| bench | Sprint JIT | JITなし | Lua 5.4 | LuaJIT | V8 | C (-O3) | JIT÷LuaJIT | JIT÷V8 |
|---|---|---|---|---|---|---|---|---|
| loop | 0.13 | 0.57 | 0.77 | 0.26 | 0.16 | 0.08 | 0.51 | 0.82 |
| collatz | 0.20 | 1.18 | 1.70 | 0.42 | 0.83 | 0.14 | 0.48 | 0.24 |
| sieve | 0.19 | 0.34 | 0.71 | 0.22 | 0.42 | 0.03 | 0.89 | 0.47 |
| nbody | 0.20 | 0.56 | 0.50 | 0.20 | 0.23 | 0.20 | 0.98 | 0.86 |
| arr | 0.03 | 0.15 | 0.21 | 0.05 | 0.23 | 0.02 | 0.73 | 0.15 |
| matmul | 0.02 | 0.14 | 0.16 | 0.02 | 0.06 | 0.01 | 1.15 | 0.35 |
| fib | 0.05 | 0.43 | 0.55 | 0.08 | 0.11 | 0.02 | 0.70 | 0.46 |
| closure | 0.02 | 0.32 | 0.49 | 0.02 | 0.08 | <0.01 | 1.16 | 0.23 |
| oop | 0.02 | 0.51 | 0.80 | 0.01 | 0.10 | 0.03 | 1.81 | 0.16 |
| sort | 0.13 | 0.18 | 0.30 | 0.29 | 0.19 | — | 0.44 | 0.65 |
| str | 0.12 | 0.15 | 0.79 | 0.50 | 0.26 | — | 0.24 | 0.47 |
| strops | 0.05 | 0.06 | 0.18 | 0.11 | 0.11 | — | 0.43 | 0.46 |
| strcat | 0.05 | 0.06 | 2.25 | 2.35 | 0.14 | — | 0.02 | 0.34 |
| tbl | 0.18 | 0.21 | 0.44 | 0.12 | 0.21 | — | 1.45 | 0.84 |
| tblit | 0.11 | 0.24 | 1.47 | 0.13 | 0.27 | — | 0.81 | 0.39 |
| tokenize | 0.07 | 0.53 | 0.76 | 0.06 | 0.09 | 0.02 | 1.03 | 0.77 |
| minivm | 0.02 | 0.17 | 0.17 | 0.04 | 0.07 | 0.01 | 0.52 | 0.33 |
| wordfreq | 0.14 | 0.19 | 0.18 | 0.12 | 0.25 | — | 1.14 | 0.54 |

プロセスの起動だけで Sprint は約0.003秒、Lua 5.4 は約0.004秒、LuaJIT は約0.003秒、V8 は約0.028秒かかります。表の値はこの起動時間を含み、0.05秒以下の項目は測定の揺れ（±0.01秒前後）が大きいので、比は目安として読んでください。以前の表（2.31.1 時点）は別のマシンで測ったものなので、数値を直接比べることはできません。

**読み方（この測定で言えること）:**

- **JITなしでも Lua 5.4 と同等以上**です（minivm は同点、nbody と wordfreq だけ僅かに遅い）。
- **LuaJIT より速いか同等**: arr・collatz・fib・loop・minivm・sieve・nbody・sort・str・strcat・strops・tblit。特に strcat（約0.02倍）と str・sort・strops・collatz・loop・minivm は大きく上回ります。
- **LuaJIT より遅い**: closure（約1.2倍）・matmul（約1.2倍）・tbl（約1.5倍）・wordfreq（約1.1倍）、**oop は最大の差で約1.8倍**です（tokenize は約1.03倍でほぼ同等）。LuaJIT がインライン展開と割り当ての除去で消してしまう処理が残る課題です。
- **V8 との比較**では、この測定では18本すべてで Sprint(JIT) の方が短い時間でした。ただし V8 は起動に約0.028秒かかるため、0.1秒前後の短いベンチでは起動時間の差が大きく効いています。長く走るプログラムでの定常状態の速度を比べたものではありません。
- **C（-O3）との比**は、nbody で約1.0倍、oop で約0.5倍（どちらも0.03秒以下で測定の揺れの範囲です）、sieve は約6倍、fib・matmul は約3倍です（closure の C 版は0.01秒未満で比を出せません）。


- **2.11.1: 小さな最適化。** 書き込み先が整数型と確定している変数への整数演算ではタグの書き込みを省き、直前の演算結果がraxに残っている場合は次の演算・比較分岐の先頭のロードを省きます（結果は従来どおりメモリにも書くので、出口の挙動は変わりません）。fibなど呼出し中心のベンチで効果があり、パリティ分岐が支配的なcollatzではほぼ変わりません。

- **2.12.0: 局所変数の rbp 写し置き。** ループ領域・関数ユニットごとに、領域内で書き込まれ常に整数型の局所変数を最大1つ選び、その値を `rbp` にも保持します。メモリ側は常に最新のまま保つため、出口（インタプリタへ戻る処理）で書き戻す必要がなく、安全です。変数が最初のオペランドになる整数演算と比較分岐は、メモリを読まず `rbp` から取り、演算結果は `rbp` とメモリの両方へ書きます。ループ間で受け渡される値の依存連鎖がメモリ経由でなくなるため、sieve・collatz・closure が1〜2割速くなります。呼び出し先のユニットが `rbp` を使う場合は、そのユニットが入口で保存し戻りで復元します。`SPRINT_JIT_PIN=0` で無効化できます。

- **2.13.0: JITなしの高速化と浮動小数のレジスタ再利用。** インタプリタの頻出命令（量子化した融合命令と、LOAD_LOCAL・ADD・JUMPなどの基本命令）は、末尾でそれぞれ次の命令へ直接ジャンプする「スレッデッドディスパッチ」に変わりました（ラベルのアドレスを使うGNU拡張。ファイル内の `#pragma GCC diagnostic` で `-pedantic` の警告だけを局所的に抑えています）。1か所の `switch` に分岐が集まらなくなり、分岐予測が効いて、JITなしの collatz・loop・oop・sieve が1〜3割、arr が約3倍速くなりました。JIT側では、浮動小数演算の結果が `xmm0` に残っている場合に次の演算（`+` `*` は交換して）と `math.sqrt` の先頭ロードを省き、書き込み先がfloatと確定している演算ではタグ書き込みも省きます。nbody 0.35→0.26 秒。`tools/jitfuzz_float.py` で浮動小数式のランダム検証ができます。

- **2.14.0: 小さな関数のインライン展開。** 分岐・呼出し・アロケーション・モジュール変数アクセスを含まない短い関数（算術、`self.x` の読み書き、アップバリュー（クロージャ変数）の読み書き）は、呼出し側のコードの中へ展開します。呼出しの確認（関数のプロトタイプ・命令バジェット・フレーム数・スタック余裕）を1回行い、フレームを積まずに本体を実行します。展開した本体の途中でガードが外れると、その時点でインタプリタが積むはずのフレームを組み立ててから戻ります（`jit_finish`）。メソッド呼出し（`obj.m(...)`）も、受け手のクラスをガードした上で同様に展開します。`SPRINT_JIT_INLINE=0` で無効化できます。closureは約0.14→0.10秒。ランダム検証は `tools/jitfuzz_inline.py`（型・オーバーフローを途中で変えて、展開内の出口を意図的に起こします）。
- **2.15.0: メモリ削減。** `Array.sort` を作り直しました。既定の比較で全要素が整数のときは一時的な int64 キー配列でその場ソートし、それ以外は2本のバッファを往復するマージソートで、比較関数を使うときだけスナップショットを確保し、一時領域は使い終わり次第すぐ解放します。また、CLIでは glibc の `M_MMAP_THRESHOLD` を 256KB に固定し、大きな配列・文字列を解放と同時にOSへ返すようにしました（sieve のピークRSSは約133MB→81MB、Lua 5.4 は約134MB）。sort.sp のピークは約27MBで、Lua（約13MB）にはまだ届いていません。
- **2.16.0: 型が予測できるフィールド読み出しの融合。** `self.x` のようなフィールド読み出しで、フィールドの型（整数か浮動小数点）がコンパイル時に予測できる場合、型の確認・値の読み出し・レジスタへの保持を1つのステンシル（`ldfld_i`/`ldfld_f`）にまとめました。後続の算術が直前の値を再読み込みせず、別個の型ガードも不要になります。予測が外れた場合は通常の出口でインタプリタに戻ります。oopは約0.132→0.121秒、nbodyは約0.312→0.293秒。
- **2.17.0: レジスタ割り当て。** 型の分かっている純粋な値（フィールド、配列の要素、`+ - * /`、`math.sqrt` の結果）を、スタックスロットではなくマシンレジスタ（整数・ポインタ6本、`xmm` 7本）に置くようにしました。値は「保留中」の項目なので、ガードが外れたときは従来どおり再実行で戻れます（出口はレジスタを知りません）。代入したローカルはそのレジスタをミラーとして持ち続け（メモリが正本のwrite-through）、同じ基本ブロック内の読み出しはメモリに触れません。比較分岐・`SET_MEMBER`・`SET_INDEX` もレジスタの値を直接使います。また `range` ループの変数が rbp のミラーを持つ場合の余分なコピーを減らしました。matmulは約0.052→0.041秒、nbodyは約0.30→0.25秒、oopは約0.12→0.11秒。`SPRINT_JIT_REGS=0` で無効化できます。ランダム検証は `tools/jitfuzz_reg.py`。
- **2.18.0: インスタンス生成のインライン化とupvalueのレジスタ化。** `new`/コンストラクタ呼び出しのプール割り当て（サイズクラスのfree list）をスタブ内に展開し、ランタイム呼び出しを省きました。クロージャの upvalue 読み書きと、インライン展開した関数の `RETURN` もレジスタの値を直接扱います。oopは約0.113→0.098秒、closureは約0.111→0.096秒。インライン内でのローカル代入が呼び出し側の保留レジスタを誤って書き戻す不具合（`tools/jitfuzz_inline.py` で発見）も修正しました。x86-64のみ。
- **2.19.0: コンストラクタのインライン展開。** `Class(args)` の `init` が直線コード（フィールド代入・算術・upvalueのみ）なら、本体を呼び出し側に展開します。引数は保留中の値のまま新しいインスタンスの上のスロットへ直接書き、インスタンスの割り当ては「スロット数と既定値をコンパイル時に埋め込んだ」ヘッダ初期化＋展開済みの既定値ストアになりました（ランタイム側のループなし）。`init` の途中でガードが外れたときは、インタプリタ側に構築フレーム（`FK_CTOR`）を作って続きから再開します。展開できなかった場合は呼び出しと引数を元の位置に戻して従来経路へ戻ります。oopは約0.101→0.082秒。ゲートは `tests/cases/jit/jit_ctor.sp`。

**メモリ（2.11.0）**: オブジェクトヘッダを24→16バイトにし、GCの最小しきい値を4MB→1MBにしました（速度は変わらず）。起動直後は約2.3MB（Lua 5.4は約2.6MB）、oop 6.9→3.5MB、tbl 7.4→3.5MB。連結（`..`）が毎回4KBのスクラッチ配列をゼロ初期化していた無駄も除きました（tbl 0.36→0.21秒）。

### Lua 5.4 との比較

`tools/bench/cmp.sh`（Lua 5.4 版は `tools/bench/lua/`）で同じ処理を並べて測ります。最新の数値は上の表です（以前ここにあった 2.8.0 の比の表は、上の表と重複し古いので削除しました）。

実プログラム風のベンチ（2.31.0）: `tokenize.sp`（字句解析。述語関数・文字列の切り出し・表への追加）、`minivm.sp`（小さなバイトコードVM）、`wordfreq.sp`（`split`・文字列キーの表の更新・コールバック付き `sort`）、`tsieve.sp` / `tmatmul.sp`（`typed` 配列）。`cmp.sh` は `tools/bench/<名前>.sp` と `tools/bench/lua/<名前>.lua` が両方ある組を自動で並べます（`wordfreq.lua` は `//` を使うので LuaJIT では動かず、LuaJIT の欄は 0 になります）。

2.8.0 で追加: `LOAD_LOCAL k; <算術>`（`top op local`）・`x % m == k` を条件にした分岐・ループ末尾の `JUMP` から比較分岐への直行を融合命令にし、ディスパッチの範囲チェックを消し、テーブル/モジュールのメンバ参照にキャッシュを入れました、`math.sqrt/sin/cos/exp/tan/atan` を float 引数で呼ぶときの近道（collatz 1.95→1.5秒、nbody 0.9→0.58秒）。

主な変更: 長い文字列のハッシュを初回使用時まで遅延（`s = s .. "x"` の繰り返しが 31秒→2秒、二次的に遅かった致命的な点）、`s += x % k` / `s += x` / `a[i] = v` / `a[i][j]` / `x % k == c` / float演算・比較 / クロージャの `n += 1` などの融合命令、インタプリタ本体 (`vm.c`) のみ `-fno-strict-overflow` と関数単位のスタックcanaryを外す（他の全ファイルのハードニングは維持。理由は Makefile のコメント）。測定は共有VM上で±15%ほどぶれます。

## LPCC（同梱の C コンパイラ）

`lpcc/` は C11 コンパイラ LPCC（Low Power C Compiler）です。単一スレッド・単一パスで、任意の IR バックエンドを持ちます。`make build/lpcc` でビルドし、詳しくは [`lpcc/README.md`](lpcc/README.md) を参照してください。最近追加した主な言語機能:

- `_Complex` / `<complex.h>`、80ビット `long double`、`__int128`（`-O1` 以上）
- GNU 拡張: 文式 `({ ... })`、computed goto（`&&label` / `goto *p`）、`__attribute__((aligned))`、`#pragma pack`
- インラインアセンブル: AT&T 記法（`-hosted`）、テンプレート内のラベルとジャンプ、シンボル名の参照
- SIMD: `<immintrin.h>`（SSE2〜SSE4、AVX2、AES、PCLMUL、SHA）。128 ビットのベクトル変数は XMM レジスタに置かれます
- `#embed` と `lpcc --embed`、未使用の static / inline 関数の除去、`-O2`（コンパイル時間より生成コードを優先）

## 状況

仕様書 §0.6 に実装状況の表があります。未対応: カスタムアロケータ、`lint --alloc`、`Sprint.toml` の `[dependencies]`。

**性能版の番号規則:** 小さな速度改善はバージョンの小数第2位を `+0.01`（例: `2.31.x` → `2.32.0`）、速度が大幅に向上する大型更新は `+0.10`（例: `2.32.x` → `2.42.0`）とします。小刻みな更新では第3要素を `0` に戻します。

- **2.53.0: 複数Side Traceと参照型・非空Operand StackのSnapshot対応。** Root Traceごとに最大4本のSide Traceを型シグネチャ別に保持し、文字列・配列・テーブル・nil・関数参照をループ運搬ローカルとして特殊化できます。SnapshotはローカルとOperand Stackの両方をslot mapに含め、Traceが変更しないスタック値はVMスロットに保持したまま復帰時のSPを正確に戻します。非移動Mark/Sweep GCのルート走査と整合し、参照値のネイティブ書き戻し後にGCストレス実行しても値が維持されます。Rootあたり4本を超える未知シグネチャは安全にVMへフォールバックします。Side Traceは最大深度3まで子を生成し、Root配下の合計4本に制限します。専用ベンチ（`tools/bench/trace/multi_side_refs.sp`）はCPU 1コア固定・13回交互測定の中央値で旧版0.021122秒→新版0.012144秒、1.739倍（約73.9%高速）、出力一致でした。一般のloop / tsieve / matmulは差が約-0.8% / -0.2% / +1.2%で、概ね測定誤差内です。Side-of-Sideは最大深度3まで対応します。既存Operand Stack prefixを任意に書き換えるTrace命令は未対応です。
- **2.43.0: TraceJIT の Side Trace と多相ループ対応。** Root Trace の型ガードMISSをSnapshotで復元し、復帰したループ地点から別の数値型向けSide Traceを記録・コンパイルします。Side Traceは親Rootと独立したコード／Snapshotスロットを持ち、ネイティブリンク先で発生したMISSも失敗したTrace自身のSnapshotから親を特定します。Root/Side混在のキャッシュ負荷で70ループ地点・64枠の上限・LRU退避を検証しました。整数Root→浮動小数点Sideを交互に実行する専用ワークロード（`tools/bench/trace/side_trace_poly.sp`）は、CPU 1コア固定・9回交互測定の中央値でRoot-only版比約26.9倍（0.502秒→0.0187秒、同一出力）でした。通常のloop/tsieve/matmulは15回交互測定で中央値の差が+1.45% / -8.76% / +3.33%でしたが、MADが最大0.0128秒と大きく、汎用的な高速化とは扱いません。Side Traceは現時点でRootあたり1本、整数・浮動小数点・真偽値の数値系シグネチャ、空Operand Stackの出口を対象とし、Side-of-Sideと参照型の特殊化は未対応です。
- **2.33.0: Quickening の整数演算高速化。** 累積演算の演算種別を専用opcodeへ固定し、`LLI`即値加算・減算ストアを直接ハンドラへ分離しました。加算・減算のオーバーフロー検出はGCC組み込みへ変更し、x86-64では符号ビット演算列から `add/sub + seto` に短縮されます。配列書き込み専用化・分岐ヒントなど、測定で一貫した改善を確認できなかった案は採用していません。Quickening、通常JIT、TraceJITの回帰テストは各322/322です。
- **2.32.0: TraceJIT の既定オーバーヘッド削減。** 通常JITを使うだけの場合はTraceJITの記録を開始せず、`SPRINT_TRACE_JIT=1` が明示されたときだけ記録します。TraceJITは引き続き `make test-trace-jit` または環境変数で利用できます。前版とのCPU固定・7回交互測定では、loop / oop / wordfreq / matmul / strops / tbl の幾何平均で約1.38%改善しました。個別にはwordfreq約7.3%、tbl約4.4%改善し、他は概ね横ばい（一部は約2%の揺れ）です。すべての処理が一律に高速化したとは扱いません。
- **2.20.0: for-range の符号別ステンシル。** `range(a, b, 定数)` のステップが即値の整数定数（0以外、32ビットに収まる）のとき、`RANGE_NEXT` はステップの符号判定とメモリからの再ロードをやめ、正方向用・負方向用の専用ステンシル（`range_up` / `range_dn`、ステップは即値穴 H2）に切り替わります。ステップが定数と分からない場合（変数、領域がループ先頭から始まる場合、インライン本体）は従来の `range_next` のままです。オーバーフロー時に stop へ丸める意味は同じです。ループ単体で約3.4倍（30M反復で0.37→0.11秒、JITなし比）。
- **2.21.0: インライン本体内でのローカルのレジスタ写し。** これまで `cur_ic == 0` に限っていた `lc_*` ミラーを、インライン展開した本体（メソッド・関数・コンストラクタ）でも使います。ミラーのキーは呼び出しごとに別の範囲（`1000 * cur_ic + 局所番号`）を持ち、本体の `RETURN` で解放します。本体のローカルの読み取り回数は `inl_body` が数えます。意味は変わりません。**実測では速度はほぼ変わりませんでした**（oop 80→78ms、closure 93→95ms、誤差の範囲）。律速は `add`（割り当てを含むためインライン不可）の通常呼び出しと、結果・引数のスロット往復です。
- **2.22.0: 入れ子のインライン展開。** インライン展開したメソッド・関数の本体の中の `Class(args)`（クラスはモジュール変数、`LOAD_MODULE` + `CALL`）も、コンストラクタを展開します（1段まで。展開できないときは本体ごと展開を諦めて通常呼び出しに戻ります）。`JIctx` に親へのリンク（`parent`）を持たせ、出口の復帰（`jit_finish`）は外側から順に複数のフレーム（メソッド用と `FK_CTOR`）を作ります。フレーム上限は仮想フレーム2枚ぶんの余裕を残すよう `max_frames - 1` にしました。oop は約73→61ms（最小値）。新ファザー `tools/jitfuzz_ctor.py`（コンストラクタ展開と入れ子展開、型の入れ替え・オーバーフロー・エラー注入を含む）と、ゲート `tests/cases/jit/jit_nested_ctor.sp` を追加しました。
- **2.23.0: 解放パスの高速化とインライン呼び出しの資源検査の巻き上げ。** (1) GC のスイープで、外部記憶を持たないインスタンスのブロックを `free_obj` / `obj_release_block` を経由せずサイズクラスのプールへ直接戻します。(2) ループ領域のインライン呼び出しが毎回行っていた「フレームの余裕」と「スタックの余裕」の検査をやめ、領域に入るときに一度だけ検査します（`JRegion.inl_extent`、`jit_site`）。足りなければ領域に入らずインタプリタが実行するので、深さ上限のエラーは従来どおり同じ場所で出ます。関数ユニット（再帰しうる）は従来の検査のままです。新しい雛形は `ginln` / `ginlrn`（命令数の予算のみ）。(3) インライン展開したコンストラクタの `init` の戻り値は捨てられるので、その書き出しを省きました。oop は callgrind で 1 反復あたり約312→約260命令、時間は約62→53ms（最小値）。ゲートは `tests/cases/jit/jit_inline_depth.sp`（深さ上限ぎりぎりの再帰）。
- **2.24.0: クロージャ変数・range の刻み・インスタンスを持つモジュール変数。** (1) upvalue のレジスタ写し: 読み書きした upvalue の値とセルのアドレスをレジスタに保持し、同じ変数の次の読み出し（型ガードとセルへのポインタ連鎖）と書き込み（連鎖）を省きます（`n += 1; return n`）。どの upvalue への書き込みでも値の写しは捨て（二つのクロージャが同じセルを共有しうる）、インライン本体への出入りでは全て捨てます。(2) range の刻み: 領域がループの途中から始まる場合（`RANGE_PREP` が領域の外）、領域に入るときの刻みを即値としてコンパイルし、入口で `gimm` により値を検査します（違えばインタプリタへ）。(3) インスタンスを持つモジュール変数に型（`TY_INST` とクラス）を持たせ、領域の入口で `gcls_mod` により検査します。未初期化検査とメンバーアクセスごとのクラス検査が消えます。呼び出しの後は従来どおり型を捨てます。oop は 1 反復あたり約260→約232命令、closure は約57→約47命令（時間は約74→59ms）。ゲートは `jit_range_entry.sp`、`jit_modinst.sp`。
- **2.25.0: 文字列キーの表と文字列連結の JIT 化。** `t[k]` の読み書き（表・文字列）と `a .. b .. c` が JIT ループの中で止まらずにコンパイルされます（Cヘルパー呼び出し。扱えない形はインタプリタへ戻って同じ命令を実行します）。tbl ベンチは約2613M→2203M 命令、時間は約190→約170ms です。残りの時間は整数の文字列化・割り当て・ハッシュ・探索・GCという実行時の仕事で、ディスパッチではありません。ゲートは `jit_tblstr.sp`。
- **2.25.1: 文字列まわりの実行時コスト削減。** 整数の文字列化（2桁テーブル）と連結（桁数を先に数えて結果へ直接書く）を軽くしました。tbl は 2203M→約2030M 命令ですが、実時間は新旧交互の測定で差がなく（約165〜170ms）、速度改善とは言えません。8バイト単位のハッシュは命令数が減るのに約6%遅く（store-forwarding の待ち）、採用しませんでした。strcat の約950msは 1文字追記の二乗コピー（200k回で約20GB、メモリ帯域）が原因で、C側の最適化では縮みません。ゲートは `int_concat.sp`。
- **2.26.0: 数学関数と `len` の JIT 化。** `math.abs / min / max / clamp / floor / ceil / round / log / atan2 …` と、文字列・テーブルに対する `len` が、JIT ループの中で止まらずにコンパイルされます（C ヘルパー呼び出し。エラーや型の予測違いはインタプリタで再実行）。natcall ベンチは約413→約163ms。ゲートは `jit_natives.sp`。
- **2.27.0: テーブルの for-in の JIT 化。** `for k, v in table` / `for k in table` が JIT ループの中でコンパイルされます（C ヘルパー。反復中の変更などはインタプリタがエラーにします）。tblit ベンチは約121→約80ms。ゲートは `jit_tabfor.sp`。
- **2.28.0: モジュール変数のレジスタ入出力。** トップレベルのスクリプトで `x = x + d` のようにモジュール変数を回すループが、スタック経由の16バイトコピーをやめてレジスタで動きます（手書きの数値ループ 24→14ms、命令数 322M→193M。ローカル変数版 12ms にほぼ並ぶ）。インスタンスを持つ変数のロードも同様ですが、oop ベンチは割り当て（インスタンスの生成と GC）が支配的で、ほぼ変わりません。ゲートは `jit_modreg.sp`。
- **2.28.1: JIT の誤コンパイル修正（インライン化されたコンストラクタ）。** `a + P(x).v` のように、呼び出し元が `P(...)` の下に未確定の値（ローカル・定数・フィールド読み出し）を積んだままコンストラクタをインライン化し、その中のガードが（エラーなしで）外れると、インタプリタが古いスタックスロットを読んで誤った結果になることがありました。`do_construct` が、クラスの下にある項目を先にメモリへ書き戻すよう修正しました。他のインライン入口（`do_call`、`do_invoke_inst`、入れ子の呼び出し/コンストラクタ、ヘルパ呼び出しのステンシル）は監査して安全を確認済みです。ファザー `jitfuzz_ctor.py` に未確定オペランドの生成を加え、修正前のビルドで検出できることを確認しました。ゲートは `jit_pending_ctor.sp`。
- **2.29.0: 型付き配列 `typed`。** `import typed` で `typed.f64(n)` `typed.i32(n)` `typed.u8(n)`（ほかに `i8 u16 u32 i64 f32`）が使えます。要素を箱詰めせず1〜8バイトで持つ長さ固定の配列で、`a[i]` `len(a)` `for x in a` `fill` `copy` `slice` `to_array` `set_from` を備えます。整数は下位ビットへ切り詰め（`u8` に300→44）、`f32` は単精度へ丸めます。ホットループでは JIT が型タグ・クラスのガードと範囲検査のあと要素へ直接アクセスする機械語を出すので、ふつうの array より速く小さくなります（5,000,000 までの素数ふるい: array 0.236s / 78MB → `typed.u8` 0.055s / 12MB）。JIT を使わない場合もインタプリタに専用の高速パスがあります。ゲートは `jit_typed.sp` `typed.sp`、ファザーは `tools/jitfuzz_typed.py`（意図的に壊した JIT でミスマッチを検出することを確認済み）。仕様は §15.20。
- **2.30.0: 型付き配列のループとインライン化。** `for x in a` / `for i, x in a` が `typed` の配列でも使え、JIT もループを翻訳します（配列の添字ではなく `for` で回すコードが速くなる）。また、メソッドや小さな関数の本体の中の添字（`self.d[i]`、`arr[i] = v`）をインライン化できるようになり、通常の array でも typed でも、メソッド呼び出しごとの呼び出しコストが消えます（添字を呼ぶメソッドを回す手書きループで約2割短縮）。ファザー `tools/jitfuzz_inlidx.py` を追加しました。
- **2.31.0: 比較・`and` / `or` を「値」として使う関数の JIT 化。** `func is_digit(c): return c >= 48 and c <= 57` のように、比較の結果や `and` / `or` の結果を返す・変数に入れる・引数に渡すコードが、これまで「comparison used as a value」「and / or used as a value」でコンパイルされず、インタプリタで走っていました。今回、整数（6種）・浮動小数点（`< <= > >=`）の比較をレジスタ上で行って `setcc` で真偽値を作り、`not (a < b)` は条件を反転して同じ形で処理します（NaN でも正しい）。`and` / `or` は、評価した値をメモリのスタックに残して分岐し、合流点では「スタックの深さと、値がメモリにあること」を検査してから合流します（`ldep`）。さらに `x ?? y` / `x == nil` / `x != nil` の分岐（`DUP; NIL; NE; JUMP_IF_TRUE` の形）を、タグ比較1命令の新ステンシル `nilbr_t` / `nilbr_f` で翻訳します。実プログラム風の新ベンチ `tools/bench/tokenize.sp`（字句解析）は約0.84秒→約0.21秒（約4倍）になりました（Lua 5.4: 約1.05秒、LuaJIT: 約0.07秒なので、LuaJIT にはまだ約3倍の差があります）。`wordfreq.sp`（`split` と文字列キーの表）は約0.28秒で、Lua 5.4 の約0.25秒とほぼ同じです。残る時間は文字列の割り当て・ハッシュ・探索という実行時の仕事です（`??` の JIT 化では変わりませんでした）。ゲートは `jit_boolval.sp` と `jit_nilbr.sp`、ファザーは `tools/jitfuzz_bool.py`（ミューテーションで、cc 表・反転・`or_pop` の分岐の向き・nil 分岐の向きの取り違えをすべて検出することを確認済み）です。配列リテラル（`[a, b]`）を含む関数・ループは従来どおり JIT 化されません。
- **2.31.1: ビルド・リーク・OS の修正（報告された4件）と、V8 との比較。** ①`make test-san` が赤になる lexer のリーク: 字句エラーで抜けるとき `Lexer.indent`（128 バイト）が解放されず、エラーのあとも動き続ける `repl` で LeakSanitizer に検出されていました。`lerr` が解放するようにし、同じ種類の `fmt` の途中トークン列（20480 バイト）の漏れも `lex_guarded` で直しました（`tests/repl/lexerr.in`、`tests/fmt_err/`）。②`tools/embedsrc.c`: 128 以上のバイト（UTF-8）を `char` 配列へ符号なしの値で書いていたため、stdlib に日本語が入るとオーバーフロー警告（`-Werror`）でビルドが壊れました。符号付きで書き出します。③Makefile: GCC 12/13 専用のフラグをコンパイラに問い合わせて付けるようにし（上記）、`-ftrivial-auto-var-init` が無いと出ていた `maybe-uninitialized` の箇所はローカル変数を初期化して警告そのものを消しました。④`os/os.mk`: ユーザプロセスのリンクを `os/tools/link_userland.sh` に移し、`musl-gcc -static-pie` が（古い `musl-gcc.specs` で）PT_INTERP 付きの動的 PIE を作ってしまう場合を検出して、`rcrt1.o` を明示した静的 PIE のリンクにやり直します。結果が ET_DYN で、PT_INTERP も DT_NEEDED もないことを毎回検査します（`SPRINT_FORCE_RCRT=1` で明示リンクを強制、`MUSL_LIB=DIR` で musl のライブラリの場所を指定）。ベンチ: `tools/bench/js/` に JavaScript 版を追加し、`cmp.sh` が V8（node）の列と `jit/v8` を出します。


- **2.63.0: Side-of-SideとGC回収間隔の最適化。** Side Traceは最大深度3の木構造を取り、Root配下のSide総数を4本に制限して、未知シグネチャを最深の互換Traceへ送ってSide-of-Sideを生成します。GCは動的Mark Stackの拡張失敗時にheap再走査へフォールバックし、Mark Stack拡張処理をcold/noinline経路へ分離しました。自動GC閾値を生存heapの3倍（最小1MiB、max heapで上限）に変更し、長時間GCベンチ（`tools/bench/gc_long.sp`）でCPU 1コア固定・25回交互測定の中央値を旧版0.383973秒→新版0.318452秒、1.183倍（実行時間約17.1%短縮）に改善。回収回数は529→276（約47.8%減）、出力一致。最大RSSは約8.6MiB→約12.1MiB（約3.5MiB増）で、256MiBおよび64MiBの仮想メモリ制約下でもベンチ完走。`SPRINT_GC_STRESS`、mark-stack故障注入fallback、`gc.stats().live_objects`も検証済み。
