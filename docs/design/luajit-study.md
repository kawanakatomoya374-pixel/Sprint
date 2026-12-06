# LuaJIT 2.1 / LuaJIT Remake との対比(2026-12)

## 継続トレース(ループ出口 → 次のループ)の設計
LuaJIT では専用の仕組みはなく、**サイドトレースの一般形**で実現している。
- ループ出口もただの guard 出口。出口がホットになると `lj_trace_hot…` がその位置から記録を始める(`J->parent`/`J->exitno` が設定される)。
- 記録は関数の戻り・呼び出しをまたいで続き、**コンパイル済みループの先頭 op(`JFORL`/`JITERL`/`JLOOP`)に着いた時点で `lj_record_stop(LJ_TRLINK_ROOT, そのルート)`** で終わる(`rec_loop_jit`)。
  同じ `startpc` に戻れば `LJ_TRLINK_LOOP`。
- トレース間の受け渡しはレジスタではなくスタックスロット(終端の snapshot を書き戻し、リンク先の entry が読み直す)。
- ネイティブ関数の手前で終わるときは `LJ_TRLINK_STITCH`(C 関数をインタプリタで実行して、直後から新しいトレースが始まる)。

Sprint で同等にするには: (1) 記録を「ループの EXIT snapshot の pc」から始める(今は deopt/miss と back-edge 起点のみ)、
(2) 終端条件を「ルートトレースがある header に到達」にする、(3) IR 構築/emit が `header`/`backedge_pc`/phi を前提にしているので、
ループ無しトレース(phi なし、末尾が EXIT + native link)を許す、(4) `link` 条件(exit_pc == 次の header、nmod==0、side_count==0)を緩める。
(3) が大きい。さらに今回、リージョン JIT が「長いトレースを持つ関数」を関数ごとコンパイルして htrace で呼ぶ変更(perf-policy 参照)で
sha256 の glue はほぼ解消した(0.025→0.013 s)ため、継続トレースの追加利益は小さく、着手は保留。

## 現状の対 LuaJIT(tools/bench/all.py -n 3、105 本、出力一致)
geomean 0.79(Sprint が速い)。LuaJIT に負けているもの: coro 2.85、ackermann 2.64、tokenize 1.96、knuc 1.96、counters 1.86、
hanoi 1.86、oop 1.81、strrev 1.77、hashint 1.73、fft 1.54、blur 1.50、nbody_obj 1.49、ray 1.44。
FFI 呼び出し(ffi_sqrt)は Sprint 0.041 s 対 LuaJIT 0.050 s で既に速い。起動時間は同等(1.1 ms 対 1.2 ms)。

## 確認済みの Sprint 側の既存最適化(LuaJIT 相当)
store→load forwarding(フィールド/配列)、ループ不変ロード hoist、allocation sinking、bit-width narrowing、CSE、snapshot/deopt、サイドトレース/バリアント。

## 未確認・今後の候補(未計測、効果は主張しない)
- coro: yield をトレースできない(LuaJIT も同様だが切り替えが軽い)。
- ackermann/hanoi: 深い再帰。トレースが再帰を扱わない(LuaJIT は up/down/tail-recursion を `LJ_TRLINK_*REC` で扱う)。
- hashint/knuc/tokenize: 表アクセスとネイティブ呼び出し(LuaJIT の `LJ_TRLINK_STITCH` 相当がない)。
- fft/blur/nbody_obj: float 配列、レジスタ割当。
