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
1. `make -j4 test` / `make -j4 test-jit` / `make -j4 debug test-san`(現在 907 件すべて成功)
2. `make fuzz-trace`、`python3 tools/jitfuzz.py build/sprint`、`python3 tools/jitfuzz_float.py 1 500 build/sprint`、`python3 tools/jitfuzz_inline.py 1 1000 build/sprint`、`python3 tools/jitfuzz_named.py 1 700 build/sprint [比較用バイナリ]`、`python3 tools/jitfuzz_calls.py 1 400 build/sprint [比較用バイナリ]`
3. `make test-san-nopool-stress WERROR="-w"`(その後 `make -j4` で戻す)
4. ベンチ: `python3 tools/bench/all.py -n 5 [名前...]`(`tools/bench/NAME.sp` と `tools/bench/lua/NAME.lua` の組。比は Sprint ÷ LuaJIT)

調査用の環境変数: `SPRINT_JIT_DEBUG=1|2`、`SPRINT_TRACE_JIT_DEBUG=1`、`SPRINT_TRACE_JIT=0`、`SPRINT_JIT_INLINE=0`、`SPRINT_JIT_STATS=1`、`SPRINT_GC_STRESS=1`、`--no-jit`、`sprint disasm`。

## 直近に終わったこと
- メソッドの名前付き引数をコンパイル時に配置(新しい命令 `INVOKE_NAMED`。合わない受け手は `$ncall`)。同じモジュールのクラスが持つ同名メソッドの仮引数が一致し、名前が仮引数の順のときだけ効く。`methodkw` 約42倍 → 0.45倍
- 数値・真偽値の既定値を省略した呼び出しをトレースに取り込む(`dflargs` 2.27倍 → 0.64倍)
- `math.dot`(AVX2)、演算子オーバーロードと省略引数の JIT 化、`x ** 2` のトレース対応
- ベンチを 190 本に追加(README の表は 2026-12 の全体測定。`deferloop` と `finallyloop` の行だけは個別の再測定)
- 組み込みメソッドの `defer` を JIT 化(`deferloop` 0.146s → 0.060s)
- 関数内の単純な `finally` をその場に展開(`finallyloop` 0.038s → 0.006s)。新しい命令は `FINALLY_BEGIN` と `RETHROW_WITH`。対象外の形は従来どおり関数呼び出し
- 演算子フック内のエラーで呼び出し元の行番号が古かったバグを修正
- ルート直下の誤コミットファイルを削除し、ファザーの一時ファイルをリポジトリ外に変更

## 残っている遅いところ(LuaJIT 比)
| ベンチ | 比 | 原因と必要な作業 |
|---|---|---|
| mutualrec | 約7倍(前回の測定では約18倍) | 相互再帰の末尾呼び出し。トレースバックや深さ上限の仕様をどうするか、先に利用者に相談する |
| deferloop | 約8倍 | `defer` の登録と実行の手間 |
| opoverload | 約6倍 | 演算子のオーバーロード。原因は未調査 |
| typeswitch | 約4倍 | `type()` でトレースが外れる。region JIT のままでは効果が小さい |
| pipeline | 約4倍 | `filter` / `map` を呼ぶ関数がコンパイルされない |
| nested_tbl | 約3倍 | 文字列キーの入れ子 table の更新 |

## 未確認・注意
- 全体の幾何平均は 0.845(`-n 3`、`restargs` を除く189本。同じ環境で変更前は 0.876)。README の個別の行は、`methodkw` / `dflargs` / `deferloop` / `finallyloop` 以外は前回の測定値。
- `str` は交互測定で1〜3%遅く見えた(揺れと区別できていない)。
- 名前付き引数のコンストラクタ呼び出し(`Point(y=1, x=2)`)は、まだ `$ncall` を通る。
- 短いベンチ(0.05 秒未満)はばらつきが大きい。
- `restargs` は Lua 版だけが約 5 秒かかるので、集計から除いている。
