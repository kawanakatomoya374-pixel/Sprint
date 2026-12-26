# 引き継ぎ: Sprint / LPCC (2026-12-26 時点)

次のセッションは、この文書を読んでから始めてください。返事は日本語でします。

## 目的と方針
- Sprint の実行速度を LuaJIT と張り合える水準にする。「完全に LuaJIT 以上」は求められていない(言語の制約は共有済み)。
- 効果を測れた変更だけ残す。測定値は悪化も含めて正直に報告する。
- LPCC(`lpcc/cc/`)の目標は、GCC -O2 に近い出力と TCC に張り合うコンパイル速度。C11 準拠を保つ(セルフホスト)。

## リポジトリと運用
- Sprint: `/home/user/Sprint`。最新の作業は `claude/cool-turing-hgj91s` にある(`ccr-4a4237ff-sjpcgc` の続き)。プッシュ先はセッションの指定に従う。PR は頼まれない限り作らない。
- SprintOS: 別リポジトリ。`os/` にチェックアウトする。プッシュは許可を得てから。
- テストが通ってからコミットする。`git commit -a` は使わない。
- 自分で起動したプロセス以外は止めない。`lpcc/tests/run.sh` は同時に2本走らせない。

## 検証手順
1. `make -j4 test` / `make -j4 test-jit` / `make -j4 debug test-san`(現在 1262 件すべて成功)
2. `make fuzz-trace`、`python3 tools/jitfuzz.py build/sprint`、`python3 tools/jitfuzz_float.py 1 500 build/sprint`、`python3 tools/jitfuzz_inline.py 1 1000 build/sprint`、`python3 tools/jitfuzz_named.py 1 700 build/sprint [比較用バイナリ]`、`python3 tools/jitfuzz_calls.py 1 400 build/sprint [比較用バイナリ]`。ほかに `jitfuzz_{bool,ctor,inlidx,reg,typed}.py SEED COUNT BIN`、`jitfuzz_ffi.py`、`jitfuzz_resume.py BIN COUNT SEED`、`jitfuzz_stores.py FROM TO BIN`。1本数秒なので、**各 3000 本ほど回す**(300 本では見つからない誤りが 3000 本で見つかった)。作業ファイルをその場に書くものがあるので、別のディレクトリで実行する
3. `make test-san-nopool-stress WERROR="-w"` と `make test-san-nopool-jit WERROR="-w"`(その後 `make -j4` で戻す)。後者は、コンパイル済みコードが書いていないスタック位置を GC に見せていないかも調べる(`stack_verify`)。JIT で GC が動きうる命令を足したら必ず回す
4. ベンチ: `python3 tools/bench/all.py -n 5 [名前...]`(`tools/bench/NAME.sp` と `tools/bench/lua/NAME.lua` の組。比は Sprint ÷ LuaJIT)。悪化に見えるものは、新旧のバイナリを交互に測って確かめる(全体計測だけでは5割ほど揺れることがある)
5. JIT やトレースを変えたら AArch64 版も確かめる: `make arm64-native CC=aarch64-linux-gnu-gcc HOSTCC=cc` のあと `qemu-aarch64 -L /usr/aarch64-linux-gnu build/sprint-a64-native run --deterministic` で `tests/cases/jit/*.sp` を実行する。x86 専用の関数を足したら `src/runtime/jit/trace_a64_stubs.inc` に代わりを置く(無いとリンクに失敗する)。ステンシルを変えたら `make jit-regen` に加えて `make jit-regen-a64 ZIG=<zig>` も必要(GNU as では組み立てられない。`pip install ziglang` の zig で動く)

調査用の環境変数: `SPRINT_JIT_DEBUG=1|2`、`SPRINT_TRACE_JIT_DEBUG=1`、`SPRINT_TRACE_JIT=0`、`SPRINT_JIT_INLINE=0`、`SPRINT_JIT_STATS=1`、`SPRINT_GC_STRESS=1`、`--no-jit`、`sprint disasm`。

WASM: `make wasm ZIG="python3 -m ziglang"` のあと `make test-wasm`(直列で15分以上)。一覧は `tools/wasm/known_failures.txt`(34 件: 実際の C 呼び出し、libm の丸め、`/etc` の違い)。

LPCC: `LPCC_NATIVE=build/lpcc sh lpcc/tests/run.sh`(275 件)、`sh lpcc/tests/selfhost.sh`、`python3 lpcc/tests/bench/run.py [-i]`(39 本。`-c "gcc 旧版のパス build/lpcc"` で新旧比較)。LPCC は Sprint に埋め込まれているので、変えたら Sprint のテストも回す。

## 直近に終わったこと
- **LPCC の強化**(39 本の C ベンチ、gcc -O2 = 1 の幾何平均): 実行時間 1.73〜1.79 → **0.98**(起動時間込みなので数%有利に出る)、命令数 1.85 → **1.09**。SQLite は 856M → 599M 命令(gcc 556M)、Lua は 376M → 204M(gcc 185M)。
  - 代償: コンパイル時間は約1.4倍(SQLite 270 → 370ms。いったん 420ms になり、出力の質を保ったまま 12〜15% 戻した。TCC は 64ms)。「TCC の 4 倍以内」(約 256ms)は未達。残りは分岐予測ミスが全パスに薄く広がったもので、試したことは `lpcc/IR_PLAN.md` にある。速いコンパイルが要るときは `-fno-ir`(TCC の 1.1〜1.8 倍)。
  - 残る差: `strfn`(glibc は AVX2)、`rec`、`lex`、`json`、`nbody`、`tree`。パスの説明と調べ方は `lpcc/IR_PLAN.md`
- **誤った結果を返すバグを3種類修正**(どれも以前の版から既定の設定で起きていた):
  - 反復の最後にある配列書き込みの検査が失敗すると、合計などが二重に足された(`stloc` と `ta_coalesce_phi`)。書き込みを先に済ませてから退避先を更新する。テスト `store_checks`、ファザー `jitfuzz_stores.py`(旧版は 3000 本中 386 本で誤り)
  - 比較の結果を値として使う式(`t[i] = i % 3 == 0`)の再開位置。テスト `resume_compare`、ファザー `jitfuzz_resume.py`
  - トレースの中で nil(無いキー)や組み込み関数を値として使うと 0 になった。テスト `trace_nothing`
- **GC が解放済みの物体を辿ることがあるバグを修正**(以前の版から):
  - JIT が、値を書いていないスタック位置まで公開していた(要素への書き込み、一部の組み込みメソッド、インライン展開中の外側)。`em()` で未記入の位置を nil にする。新しく公開するステンシルを足すときは `em()` の一覧にも足す
  - トレースの出口で物体を作り直す C 呼び出しが、実数のレジスタを保存していなかった(`ta_float_regs`)
  - `ffi`: 構造体を値で受け取るコールバックの包み関数が、呼び出し中に回収されえた
- **連続した整数キーの table は索引を持たない**(`table_run`。要素の位置をキーから計算する)。トレースの中で読み・上書き・末尾への追加をその場で行う(追加は x86 のみ。1要素 19 → 5 ns)
- 文字列キーの table の読み書きをトレースに取り込んだ(`SP_TIR_UCELL`。要素の並びを検査して番地を直接使う)
- Lua: メタテーブル経由のメソッド、`#t`、`math.floor`、グローバル変数、`ipairs` / `pairs` をトレースに取り込んだ(メソッド 66 → 5.7 ns、グローバル関数の呼び出し 12 → 1.2 ns、`ipairs` 14 → 1.3 ns)
- `ffi` / `asm` は C を呼べない環境(WASM・Windows)でも import でき、アセンブラは動く。WASI と Windows でも OS の乱数を使う。Node 22 が多数のファイルを開くプログラムで落ちる件は `tools/wasm/run.js` で回避
- **LÖVE 互換**: `stdlib/love/`(描画と API)、`stdlib/luafront.sp`(Lua → Sprint の翻訳)、`stdlib/lua.sp`(Lua の標準ライブラリ)、`stdlib/lovelua.sp`(ゲームの起動)、`src/lib/lib_lua.c`(メタテーブル、パターン、実行時のコンパイル)。`sprint love DIR` と `sprint lua FILE`。Lua の規則は `vm->lua` が立っているときだけ働く
- **LÖVE の GPU 描画**: `src/lib/gpu.inc`（OpenGL 3.3 core。`gl_draw.inc` の `draw` / `flush` / 消去が `G.on` のときここへ来る）、`glx.inc` / `wgl.inc`（コンテキスト作成。`win.ctl("gl", vsync)` と `"nogl"`）、`stdlib/love/48_window.sp` の `use_gpu` / `want_gpu`
  - 絵は CPU 側（`Canvas.px`、`Tex`）と GPU 側（`GTex`）の両方にあり、どちらが新しいかを覚えていて、使う側が要るときだけ写す。CPU から触る前は `canvas_sync` / `tex_sync`、大きさだけ見るときは `canvas_raw`（`canvas_peek` は書き込みとみなして写す）
  - 小さな描画は集めて一度に送る。状態を変える前に `gpu_settle()`（`SET` マクロが、値が変わったときだけ呼ぶ）
  - `SPRINT_GPU_CHECK=1` で GL のエラーを表示。`make test-x11` が OpenGL とソフトウェア描画の絵を比べる（`tests/x11/gpu`）
  - LÖVE の `setDepthSampleMode` はテクスチャの値が先（影の判定は `gequal`）
  - wine はこの環境では `env -i` で環境変数を空にしないと落ちる。`env -i PATH=… HOME=… DISPLAY=… SPRINT_GPU=1 wine build/sprint.exe love DIR`
  - 画面に直接描いているあいだは `GTex.home` が 1（裏のバッファにある）/ 2（表示済み）。読むときや深度・ステンシルが要るときに `gpu_leave()` がテクスチャへ写す
- **実際の大きなゲームでの比較**(Mr. Rescue、Mari0、SNKRX、Techmino): `love.run` を差し替えて時計・乱数の種・入力を固定し、同じフレームの絵を PNG で保存して画素を比べ、`update` / `draw` / `present` の時間を別々に測った。絵が違うときは、`love.graphics` の関数を全部包んで呼び出しの列を書き出し、最初に違うフレームを探すと早い。結果は README の表、見つかった違いの回帰テストは `tests/cases/love/lua_games`、関数ごとの時間は `tools/bench/loveapi.py`
- **LÖVE の関数 1 回の手間を減らしたとき(`loveapi.py`)に分かったこと**
  - プログラム中の名前(定数の文字列)は `vm_perm_string` が必ず共有する。以前は 16 文字までで、しかも新しい名前が続くと共有を休む規則(`iq_off`)に巻き込まれ、`love` を読み込んだあとのゲームの名前がライブラリの表の鍵と別の物になり、トレースが `t["name"]` をことごとく断っていた
  - ループ自身の関数の上位変数もトレースに載る(`SP_TIR_UCELL` の `a` が 0。関数は `vm->frames` の一番上から取る。x86 だけ)。以前は `local m = love.math` と書いた関数のループが一つも載らなかった
  - `obj:method()`(ホスト側のクラスの物)はクラスを確かめて定数の関数にする
  - `do_construct`: めったに呼ばれないコンストラクタ(`font ??= Font()`、キャッシュに無いとき)を含む関数は、その場所だけインタプリタに任せて残りをコンパイルする。以前は関数まるごと断っていた
  - `love.math.random` の状態は `VM.love_rng`(64 個先まで作っておく。途中の状態は `at[]` から戻す)。`math.random` と同じ仕組みでトレースに載る
  - 行列は書き換えない配列。`_love.turn` / `place` / `tint` が「作る・描き先に渡す」を 1 回の呼び出しで済ませる。`...` の引数は呼ぶたびに配列を作るので、よく呼ばれる関数では使わない
  - 測るときは項目ごとに `love.graphics.flushBatch()` を先に呼ぶ。溜めた頂点を送る時間が、たまたま一杯になった項目に乗るため
- そのとき JIT で直したこと(どれも「コンパイル済みコードから毎回抜ける」が原因):
  - `t["x"] == 1` の左が nil のことがあるとき、数だと決めつけた検査で抜け続けた。抜けた時の型が数でも文字列でもないことも `sfb` に残し(nil は 0xff)、`g_hint_other` として一般の比較にする
  - `_love` の関数を呼ぶ関数はコンパイルされなかった。失敗しても何も変えず、プログラムを呼び戻さないものを `love_pure_native` に並べてある(足すときはこの条件を守る)
  - Lua からの呼び出しで、既定値のある引数を省くと毎回インタプリタに戻った(`lua_args_go` が `defk` で埋める)
  - `is_instance` に対応。引数の今の値のクラスに無いメソッドやフィールド(別の種類の値のための枝)があっても、関数全体を諦めない
  - 大きな関数のコンパイル時間: `run_tail` の記憶、出口の表 `exh`、ループ先頭の印 `heads`
  - `stdlib/love` でよく呼ばれる関数の中にクロージャを書かない(引数がセルに入り、呼ぶたびに確保が起きる)。モジュール変数を多く使う処理は別の関数に分ける(`g_push` と `push_all`)
- 翻訳の誤りは実際のコードで見つかる。Ubuntu のパッケージ `mrrescue`(LÖVE のゲーム)、`lua-penlight`、`lua-inspect`、`lua-argparse` を取り出して試すとよい
- 整数で始まり途中から小数になる値(`x = 100` のあと `x = x + v * dt`)で、コンパイル済みコードが毎回抜けていたのを修正。32回抜けたら今の型でコンパイルし直す(表のフィールド更新で 40ms → 9ms)。古いコードは `JRegion.older` に残す
- `make windows` と `make wasm` が今の zig(0.17.1)で通らなくなっていたのを修正。Windows の窓に `resize` と `set_raw` を追加(ビルドだけ確認。この環境では Wine が起動しない)
- **誤った結果を返すバグを修正**: 数値だけになった非パック配列(一度でも文字列などを入れた配列)で記録したトレースが、パック配列を違う配置で読み、合計などが狂っていた。原因は `sp_tir_elide_tags`(`trace_ir.c`)。以前の版から既定の設定で起きていた。テストは `trace_boxed_ints`
- 関数単位のコードにも型フィードバックを追加(`unit_recompile`)。呼び出しの戻り値の型が推測と違ったら、その場でコンパイルし直す(`ray` 0.35s → 0.11s)
- 配列リテラルに配置の手がかりを付け、`append` の容量拡張・配置変更をコンパイル済みコードの中で処理(`game2048` 0.35s → 0.13s)
- 文字列キーの小さい table を、その場で検索(ステンシル `hget_ts` / `hset_ts`。x86 のみ)。`optchain`・`nested_tbl` が約35%短縮、`enumstate` が2倍速
- トレースの中の `try` / `finally`(`trycatch` 2.7倍速、`finallyloop` 2倍速)
- 記録の途中でループを抜けた場合、完全な1周分だけを使うか記録し直す(`superchain` 2.8倍速)
- `const X = リテラル` と、`Name.Member` としてだけ使う非公開の enum を、コンパイル時に値へ置き換える
- `type(v) == "array"` などの分岐の中では、その型を `len(v)` の手がかりに使う(`typed_branch`)
- 関数を64バイト境界に揃える(`-falign-functions=64`)。領域 JIT の内側ループの先頭も揃える。前回の `anagram` と `closure_fn` の悪化は解消(どちらも変更前より速い)
- 相互再帰する整数関数を1つのネイティブ関数群としてコンパイル(`mutualrec` 7.25倍 → 1.00倍)
- 演算子メソッドをトレースに取り込む(`opoverload` 6.35倍 → 1.00倍)
- トレースの呼び出し先を、クロージャの実体ではなく関数の定義で照合(`pipeline` 3.7倍 → 1.04倍、`anyall` 3.3倍 → 1.33倍)
- `in`、`type()`、文字列の等値比較をコンパイル済みコードで処理(`inop` 2.1倍 → 0.73倍、`typeswitch` 4.0倍 → 1.8倍)
- トレースのループ先頭を64バイト境界に揃える。それまではコード長が少し変わるだけで `loop` や `conv` が1〜4割変動した
- `--max-instr` の上限がすり抜けることがあるバグと、トレースで生成を省いた物体に別名があると書き込みや同一性が失われるバグを修正
- AArch64 版がリンクできなくなっていた(2026-12-22 の `98aaefa` から)のを修正。qemu で JIT のテスト 118 件が一致
- メソッドの名前付き引数をコンパイル時に配置(新しい命令 `INVOKE_NAMED`。合わない受け手は `$ncall`)。同じモジュールのクラスが持つ同名メソッドの仮引数が一致し、名前が仮引数の順のときだけ効く。`methodkw` 約42倍 → 0.45倍
- 数値・真偽値の既定値を省略した呼び出しをトレースに取り込む(`dflargs` 2.27倍 → 0.64倍)
- `math.dot`(AVX2)、演算子オーバーロードと省略引数の JIT 化、`x ** 2` のトレース対応
- ベンチを 190 本に追加
- 組み込みメソッドの `defer` を JIT 化(`deferloop` 0.146s → 0.060s)
- 関数内の単純な `finally` をその場に展開(`finallyloop` 0.038s → 0.006s)。新しい命令は `FINALLY_BEGIN` と `RETHROW_WITH`。対象外の形は従来どおり関数呼び出し
- 演算子フック内のエラーで呼び出し元の行番号が古かったバグを修正
- ルート直下の誤コミットファイルを削除し、ファザーの一時ファイルをリポジトリ外に変更

## 残っている遅いところ(LuaJIT 比)
| ベンチ | 比 | 原因と必要な作業 |
|---|---|---|
| deferloop | 6〜7倍 | `defer` の登録と実行の手間 |
| labelled | 2.3倍 | トレースは作られるが、抜ける回数が多く領域 JIT に戻される |
| nested_tbl / optchain | 2.2倍 / 1.7倍 | 文字列キーの table。トレースには載るようになったが、この2本の形(入れ子の更新、`?.`)は速くなっていない(未調査) |
| knuc / hashint | 約2倍 | 整数キーの table の検索が中心 |
| typeswitch / strorder / varargs / hanoi | 約2倍 | 順に、`type()` の分岐、文字列配列がトレースに載らない、可変長引数の配列の確保、配列を更新する再帰関数の呼び出し |
| fft | 1.5倍 | 最初の段の反復が短いのでトレースが領域 JIT に戻され、反復が長い段でもそのまま |

調べ方のこつ: `SPRINT_JIT_DEBUG=2` の `jit: exit` の行を数えると、毎回コンパイル済みコードから抜けている場所がわかる(`ray` と `game2048` はこれで見つけた)。

Lua から翻訳したコードで遅いところ(1回の ns。括弧は LuaJIT): `#t` 7(0.5)、`a[#a+1] = v` 6.5(3.4〜4.4)、`p:get()` 2.7(0.6)、継承したメソッド 6.5(0.6)。大きい table はヒープ上限(既定 256 MB)に先に届く(1000 万要素で超える)。

## 未確認・注意
- 全体の幾何平均は 0.762(`-n 3` を2回行った最小値、`restargs` を除く189本。ひとつ前の版は 0.766 で、差は揺れの範囲)。README の表もこの測定の値。`all.py` が最後に出す平均は `restargs` を含むことがあり(そのときは約 0.74)、そのまま比べると良く見えてしまう。
- `cipher` は交互測定で約12%遅くなった(0.048s → 0.054s。LuaJIT 比は 0.9 未満)。以前は途中で抜けてループ単位のコードに移っていたが、今は関数単位のコードのまま走る。変数のレジスタ固定の違いと見ているが未確定。
- `str` は交互測定で1〜3%遅く見えた(揺れと区別できていない)。
- 名前付き引数のコンストラクタ呼び出し(`Point(y=1, x=2)`)は、まだ `$ncall` を通る。
- 短いベンチ(0.05 秒未満)はばらつきが大きい。
- `restargs` は Lua 版だけが 3〜5 秒かかるので、集計から除いている。
