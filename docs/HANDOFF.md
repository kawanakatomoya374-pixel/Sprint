# 引き継ぎ: Sprint / LPCC (2026-12-24 時点)

次のセッションは、この文書を読んでから始めてください。返事は日本語でします。

## 目的と方針
- Sprint の実行速度を LuaJIT と張り合える水準にする。「完全に LuaJIT 以上」は求められていない(言語の制約は共有済み)。
- 効果を測れた変更だけ残す。測定値は悪化も含めて正直に報告する。
- LPCC(`lpcc/cc/`)の目標は、GCC -O2 に近い出力と TCC に張り合うコンパイル速度。C11 準拠を保つ(セルフホスト)。

## リポジトリと運用
- Sprint: `/home/user/Sprint`。作業ブランチは `lpcc-work`、プッシュ先は `ccr-4a4237ff-sjpcgc`(`git push origin HEAD:ccr-4a4237ff-sjpcgc`)。PR は頼まれない限り作らない。
- SprintOS: 別リポジトリ。`os/` にチェックアウトする。プッシュは許可を得てから。
- テストが通ってからコミットする。`git commit -a` は使わない。
- 自分で起動したプロセス以外は止めない。`lpcc/tests/run.sh` は同時に2本走らせない。

## 検証手順
1. `make -j4 test` / `make -j4 test-jit` / `make -j4 debug test-san`(現在 904 件すべて成功)
2. `make fuzz-trace`、`python3 tools/jitfuzz.py build/sprint`、`python3 tools/jitfuzz_float.py 1 500 build/sprint`、`python3 tools/jitfuzz_inline.py 1 1000 build/sprint`
3. `make test-san-nopool-stress WERROR="-w"`(その後 `make -j4` で戻す)
4. ベンチ: `python3 tools/bench/all.py -n 5 [名前...]`(`tools/bench/NAME.sp` と `tools/bench/lua/NAME.lua` の組。比は Sprint ÷ LuaJIT)

調査用の環境変数: `SPRINT_JIT_DEBUG=1|2`、`SPRINT_TRACE_JIT_DEBUG=1`、`SPRINT_TRACE_JIT=0`、`SPRINT_JIT_INLINE=0`、`SPRINT_JIT_STATS=1`、`SPRINT_GC_STRESS=1`、`--no-jit`、`sprint disasm`。

## 直近に終わったこと
- `math.dot`(AVX2)、演算子オーバーロードと省略引数の JIT 化、`x ** 2` のトレース対応
- ベンチを 190 本に追加(README の表は 2026-12 の全体測定。`deferloop` と `finallyloop` の行だけは個別の再測定)
- 組み込みメソッドの `defer` を JIT 化(`deferloop` 0.146s → 0.060s)
- 関数内の単純な `finally` をその場に展開(`finallyloop` 0.038s → 0.006s)。新しい命令は `FINALLY_BEGIN` と `RETHROW_WITH`。対象外の形は従来どおり関数呼び出し
- 演算子フック内のエラーで呼び出し元の行番号が古かったバグを修正
- ルート直下の誤コミットファイルを削除し、ファザーの一時ファイルをリポジトリ外に変更

## 残っている遅いところ(LuaJIT 比)
| ベンチ | 比 | 原因と必要な作業 |
|---|---|---|
| methodkw | 約47倍 | `x.put(1, c=5)` は `$ncall` で配列と table を毎回作る。JIT で引数を並べ替える改造が必要 |
| mutualrec | 約18倍 | 相互再帰の末尾呼び出し。トレースバックや深さ上限の仕様をどうするか、先に利用者に相談する |
| deferloop | 約8倍 | `defer` の登録と実行の手間 |
| typeswitch | 約4倍 | `type()` でトレースが外れる。region JIT のままでは効果が小さい |
| pipeline | 約4倍 | `filter` / `map` を呼ぶ関数がコンパイルされない |
| nested_tbl | 約3倍 | 文字列キーの入れ子 table の更新 |

## 未確認・注意
- 全体の幾何平均(README の 0.897、`restargs` を除く)は、`defer` / `finally` の変更前に測ったもの。
- 短いベンチ(0.05 秒未満)はばらつきが大きい。
- `restargs` は Lua 版だけが約 5 秒かかるので、集計から除いている。
