# 引き継ぎ: Sprint / LPCC (2026-12-24 時点)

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
1. `make -j4 test` / `make -j4 test-jit` / `make -j4 debug test-san`(現在 962 件すべて成功)
2. `make fuzz-trace`、`python3 tools/jitfuzz.py build/sprint`、`python3 tools/jitfuzz_float.py 1 500 build/sprint`、`python3 tools/jitfuzz_inline.py 1 1000 build/sprint`、`python3 tools/jitfuzz_named.py 1 700 build/sprint [比較用バイナリ]`、`python3 tools/jitfuzz_calls.py 1 400 build/sprint [比較用バイナリ]`
3. `make test-san-nopool-stress WERROR="-w"`(その後 `make -j4` で戻す)
4. ベンチ: `python3 tools/bench/all.py -n 5 [名前...]`(`tools/bench/NAME.sp` と `tools/bench/lua/NAME.lua` の組。比は Sprint ÷ LuaJIT)。悪化に見えるものは、新旧のバイナリを交互に測って確かめる(全体計測だけでは5割ほど揺れることがある)
5. JIT やトレースを変えたら AArch64 版も確かめる: `make arm64-native CC=aarch64-linux-gnu-gcc HOSTCC=cc` のあと `qemu-aarch64 -L /usr/aarch64-linux-gnu build/sprint-a64-native run --deterministic` で `tests/cases/jit/*.sp` を実行する。x86 専用の関数を足したら `src/runtime/jit/trace_a64_stubs.inc` に代わりを置く(無いとリンクに失敗する)。ステンシルを変えたら `make jit-regen` に加えて `make jit-regen-a64 ZIG=<zig>` も必要(GNU as では組み立てられない。`pip install ziglang` の zig で動く)

調査用の環境変数: `SPRINT_JIT_DEBUG=1|2`、`SPRINT_TRACE_JIT_DEBUG=1`、`SPRINT_TRACE_JIT=0`、`SPRINT_JIT_INLINE=0`、`SPRINT_JIT_STATS=1`、`SPRINT_GC_STRESS=1`、`--no-jit`、`sprint disasm`。

## 直近に終わったこと
- **LÖVE 互換**: `stdlib/love/`(描画と API)、`stdlib/luafront.sp`(Lua → Sprint の翻訳)、`stdlib/lua.sp`(Lua の標準ライブラリ)、`stdlib/lovelua.sp`(ゲームの起動)、`src/lib/lib_lua.c`(メタテーブル、パターン、実行時のコンパイル)。`sprint love DIR` と `sprint lua FILE`。Lua の規則は `vm->lua` が立っているときだけ働く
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
| deferloop | 6.4倍 | `defer` の登録と実行の手間 |
| labelled | 2.3倍 | トレースは作られるが、抜ける回数が多く領域 JIT に戻される |
| nested_tbl / optchain | 2.2倍 / 1.7倍 | 文字列キーの table の操作がまだトレースに載らない(大きな作業) |
| knuc / hashint | 約2倍 | 整数キーの table の検索が中心 |
| typeswitch / strorder / varargs / hanoi | 約2倍 | 順に、`type()` の分岐、文字列配列がトレースに載らない、可変長引数の配列の確保、配列を更新する再帰関数の呼び出し |
| fft | 1.5倍 | 最初の段の反復が短いのでトレースが領域 JIT に戻され、反復が長い段でもそのまま |

調べ方のこつ: `SPRINT_JIT_DEBUG=2` の `jit: exit` の行を数えると、毎回コンパイル済みコードから抜けている場所がわかる(`ray` と `game2048` はこれで見つけた)。

Lua から翻訳したコードで遅いところ: 要素の多い整数キーの table(LuaJIT の配列部にあたるものが無い)、`math.floor` などのネイティブ呼び出し(1回 約 10 ns)、グローバル変数(`G["x"]` の検索)。

## 未確認・注意
- 全体の幾何平均は 0.766(`-n 3` を2回行った最小値、`restargs` を除く189本。ひとつ前の版は 0.801)。README の表もこの測定の値(`restargs` の行だけ以前の値)。
- `cipher` は交互測定で約12%遅くなった(0.048s → 0.054s。LuaJIT 比は 0.9 未満)。以前は途中で抜けてループ単位のコードに移っていたが、今は関数単位のコードのまま走る。変数のレジスタ固定の違いと見ているが未確定。
- `str` は交互測定で1〜3%遅く見えた(揺れと区別できていない)。
- 名前付き引数のコンストラクタ呼び出し(`Point(y=1, x=2)`)は、まだ `$ncall` を通る。
- 短いベンチ(0.05 秒未満)はばらつきが大きい。
- `restargs` は Lua 版だけが約 5 秒かかるので、集計から除いている。
