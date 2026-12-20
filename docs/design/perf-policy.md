# 速度改善の方針

- **採否:** 1% でも速くなる変更は入れる。可能性のある案はまず試し、遅くなったものはバグ扱いで入れない。
- **測り方:** 命令数(valgrind callgrind)で見当をつけ、実測(ベスト・オブ・N)で確認する。どのベンチも明確に遅くしない。
  巨大なインタプリタ関数 `run_loop_plain` は、命令を足すだけでコード配置が変わり ±10% 動く。命令数だけで採否を決めない。
- **想定環境:** 1 コア・メモリ 512 MB の最悪環境で最高の性能を出す。
  確認は `ulimit -v 524288; taskset -c 0 python3 tools/bench/all.py` (全ベンチが動くこと、LuaJIT との比)。
- **PGO:** 標準ビルドは PGO なしのまま(`make pgo` は別ターゲット)。
- **試して捨てた案(再試行しない):**
  `pc`/`sp` のレジスタ固定、`LOAD_LOCAL` 2 連の融合、`module.native()` の直接 invoke、`OP_YIELD` の JIT 出口化、
  `exec_save/exec_load` の構造体コピー化(0.09% で基準未満)。

- `SPRINT_TRACE_MIN_ITERS` を 16 から 0/4/8 に下げる案（却下）: sparse 214→160 ms、unionfind 234→141 ms と速くなるが、bst 281→421、bsearch 668→814、nbody_obj 51→84、hof 46→94 などが遅くなる（幾何平均 +1〜3%）。回転数の閾値では入口コストの差を判別できないので、全体には採用しない。

- トレースJITの整数キー表の読み書きと `v == nil`（採用）: 最初の版はヘルパー呼び出しで `histo` が 23→31 ms と遅くなり却下した。読みと「既存の整数エントリの上書き」をトレース内のインラインのプローブスタンシル（`tr_tget_i`、`tr_tset_i`）にしたところ、`histo` は命令数 -4%、`unionfind` は 228→161 ms、`dijkstra` は -7%、他は命令数が同一。挿入や型の変更だけがヘルパー（`tr_ccall`）に行く。設計メモ: 読みの hit/miss は記録された nil 分岐から決める、モジュール変数の作業領域は slot_count+8 以降に置く（サイドトレースが mod 変数を増やすため）、nil 即値は比較の直前だけで許す、variant の hop 判定は窓方式にする。`hashint` は挿入と更新の混在で variant が切り替わり続け、領域JITに降格するため変わらない。

- `hashint` の variant 降格を外す実験（却下）: 降格を無効にして挿入パスと更新パスのトレース連鎖を走らせると 134→164 ms と遅くなる。挿入と更新が混在するループは、トレース1本では扱えず、領域JITのほうが速い。直すには1本のトレース内に分岐（挿入と更新の両パス）を持てる設計が要り、サイド出口でレジスタを渡すだけでは足りない。

- 短いループの「トレース対領域JIT」の実測 A/B（却下）: 入口が16反復未満のトレースを降格する代わりに、rdtsc で 1反復あたりのサイクルを両方測って速いほうを残す案。`sparse` は 211→163 ms と速くなったが、`fannkuch` +18%、`mandel` +13%、`nsievebit` +14%、`rle` +45% と悪化した（トレース 6〜25倍速と測れたのに実際は遅い）。領域側の測定は後端ごとのブリッジ呼び出し込みで膨らみ、トレース側は入口・出口の復元コストを償却できていないため、比較が信頼できない。入口と出口のコスト自体を減らす（スナップショット復元とプロローグの命令数）ほうが先。

- 範囲ループの `a[i±c]` の境界検査を入口の1回にまとめる案（却下）: `sor` は命令数 -10% だが実時間は 39.9→40.7 ms で変わらない（検査は分岐予測が当たり、メモリ読みの依存が律速）。他のベンチは命令数が同一。実時間で確認できないので入れない。

## 採用: ループ持ち越し配列要素の前進 (sp_tir_forward_arrays)

`a[i] = f(a[i-1], ...)` 型 (sor 等) で、ループの唯一のストアが `a[cur]` のとき、`a[cur-1]` のロードを
PHI に置換する。入口の PARAM (aux 0x40000000) が a[start-1] を一度だけ読む (境界・型検査、失敗は deopt)。
ストアは残すのでメモリは常に最新。入口検査は r10 = counter-off 上で行い、counter レジスタは変更しない
(最初の実装は deopt 時に counter を減らしたまま戻し、誤結果になった)。
結果: sor 40.5 → 26.5 ms (-34%)、他ベンチは有意差なし (knuc/dijkstra の差はノイズ、n=20 で同値)。
テスト: tests/cases/jit/jit_array_forward.sp (float/int/混在/start=0)。

## 採用: sp_fmt_int の4桁以下の近道
桁数をループでなく比較3回で求める。tbl: 命令数 -2.5%、wall 112.4 → 108.6 ms (best-of-15)。
残り6本 (coro/hashint/sparse/hanoi/tokenize/knuc) の実装難度の見立て: sparse=内側ループ12回の入口コスト(ネストしたトレース結合が必要=大)、
hanoi/coro=フレーム/コルーチン再設計(測定で棄却済み=大)、hashint=可変キー表の再設計(棄却済み=大)、tokenize/knuc=調査要。

## 棄却: 文字列ハッシュの語単位化 (FNV-1a → 8バイト乗算混合)
命令数は knuc で同等 (1208M vs 1209M)、wall は tbl +17%、str +12%、strfind +7% と悪化 (バケット衝突の増加と見られる)。方針により不採用。

## 調査結果: tokenize / knuc
- tokenize: 文字クラス分岐が多く、内側ループが短い (識別子 ~3文字) ため side trace への入出が支配的。入口コスト起因で sparse と同根。
- knuc: slice → 短文字列 intern (vm_new_string ~125命令) と表検索 2回 (t_find_sstr ~65命令) が支配。両者とも調整済みで小さな近道は残っていない。

## 採用: トレース min_iters 閾値 16 → 10
sparse の内側ループ (12回/入口) が閾値16未満でトレースから外され region/インタプリタで走っていた。閾値10で sparse 213 → 165 ms (-22%)、
knuc/hashint/sieve 等も有利 (ノイズ込み)。閾値 8 以下は fannkuch +5〜7%、4 以下は rle +28%・mandel +11% で不採用。他は n=15 で差なし。
ネストトレース(内側ループ展開)は経路ビルダが「各 pc は1回だけ通る」前提 (walk_dir) で、128+ステップの展開が要るため見送り。

## 採用(小): トレース退出時のモジュール変数書き戻しを書き込み済みのものだけに
パスビルダーが STORE_MODULE の集合 (mod_w) を求め、木全体で OR。sparse の命令数 -1.06%、wall -0.7% (退行なし)。

## ネストトレースの見積もり (採用せず)
sparse の入口1回あたり: jit_trace_site 本体 ~290命令 + jh_trace 49 + snapshot_restore 41 + trace_find 38 + decode 22 で、約半分が C ラッパー。
本格ネスト (内側ループを外側 IR にループとして埋め込む) は、IR が「単一ループ・PHI は先頭・deopt は反復開始状態へ復元」を前提にしており、
内側 deopt で外側の途中状態を再構成するスナップショット、CSE/hoist/regalloc のループ境界対応、side trace の木構造が全部必要で、1セッションの範囲を超える。
現実的な代替: (a) 入口ラッパーの高速経路 (同一サイト・同一フレームの再入場でガード類を省く)、(b) 定数回の内側ループの展開 (経路ビルダの再訪 pc 対応が必要)。

## 採用: トレース入口ラッパーの高速化 (jit_trace_site)
- 世代カウンタ trace_gen (トレース追加/削除/降格で増加): 直近 root の検索結果と、各トレースの出口リンク計算を世代が同じ間はキャッシュ。
- sp_jit_snapshot_restore / decode_token を static inline 化 (ヘッダへ移動)。
結果 (sparse, 命令数): 3054M → 2669M (-12.6%)、wall 162 → 141 ms (-14%)。全ベンチ n=7〜20 で退行なし (dijkstra/sort はノイズ)。

## 採用: JIT が取れないループは back edge でフックを呼ばない (jit_off ビット)
トレースが棄却され region も JS_FAIL (確定) のループヘッダを proto->jit_off に記録し、JIT_HOOK を丸ごと飛ばす。
従来は他のループの region が成功している (jp->nok > 0) と jhot=1500 の間引きが効かず、毎反復 jit_trace_site + jit_site (~140命令) を呼んでいた。
pop+append マイクロ: 131 → 95 ms (-28%)、stack 194 → 180、strrev 51 → 47。命令数: unionfind 同値 (他は退行なし)。

## 採用: トレース内 append の修正 + INVOKE の pop 近道
- tr_append_fast / tr_append_fast_pk は `cmpb $H1` (8bit即値に32bit穴) で ta_stencil が必ず失敗し、`a.append(x)` を含むループはトレースが一切コンパイルされなかった。HB0 (バイト穴) に変更。
- INVOKE の append/pop 判定が memcmp 呼び出し (38命令/回) だったのを文字比較に、array.pop() にインライン近道を追加 (h_pop)。
結果: pop+append マイクロ 94 → 79 ms、stack 200 → 180 ms、sieve/strfind/strrev/matmul 等 -10〜-28%、richards/tblit は命令数同値 (差はノイズ)。
テスト: tests/cases/jit/jit_append_trace.sp (成長・型混在・条件付き append)。

## 採用: array.pop() のトレース化 / パスバリアントの重複排除 / ホップ降格の復活
- path builder: `a.pop()` を ALEN → ISUB → ALOAD(last) + 長さ書き込み (ASTORE imm 0x1000、反復末尾で `mov len` のスタンシル tr_setlen) に変換。pop の後の同一反復内の配列アクセスは棄却。
- 同じ経路 (pc列ハッシュ) を二度記録した場合はバリアントを追加せずチェーンを完了扱いにする (stack: 5本 → 2本)。
- ホップ過多で降格したトレースは、region JIT が確定失敗したときに復活 (jit_trace_revive) し、以後ホップ方針の対象外にする。
結果: stack 195 → 41 ms (-79%、LuaJIT 約62 ms より速い)。他は命令数同値かノイズ (hashint/montecarlo/richards は n=15 で差なし)。
注: ホップ上限を 65536 に上げる案は particles が 15 → 45 ms (3倍悪化) のため棄却 (256 のまま)。
テスト: tests/cases/jit/jit_pop_trace.sp。

## 採用: 連結結果のハッシュ遅延 + 1バイト文字列キャッシュ
- concat_fast の結果は string_finish (FNV 〜3サイクル/バイト) をやめ hash=0 (キー利用時に str_hash が計算)。strrev で命令数 -23%。
- vm_new_string の len==1: VM.ch1[256] (intern 済み、GC の intern_sweep で死んだものを消去) で hash と探索を省く。strrev さらに -10%。
結果: strrev 51.6 → 37.3 ms (-28%)。tbl/knuc/str/csv は同値〜微改善。

## 採用: 定数除算/剰余の可変シフトを即値シフトに (imod_m / imod_m_np / ifdiv_m)
- `mov $H3,%ecx; shr %cl,%rax` を `shr $imm8,%rax` (HB3 バイト穴) に。counters で命令数 -1.1%、壁時計 20.1 → 19.8 ms。
## 不採用 / 調査結果: counters (LuaJIT 比 約1.8倍)
- 領域 JIT で inner は ginln でインライン化済み (ホットループ約85命令)。インライン時の ILEFT 減算を外しても 19.77 → 19.58 ms で、律速ではない。
- 残る差は for-in の要素種別分岐、スロット経由の値コピー/タグ書き込み、モジュール変数の毎回書き戻し。解消にはトレース JIT 側で upvalue と関数要素の for-in を扱う必要がある (トレースは "unsupported bytecode" / "for-in: element type" で拒否)。

## 採用: トレース JIT で closure 配列の for-in と proto ガード
- for-in の要素が関数でも通す。配列由来 (ALOAD) の関数値を呼ぶときは識別ガードの代わりに proto ガード (CGUARD aux=6, SFunc.proto を比較) を使い、upvalue セルは関数値越しに読む (UCELL)。proto が変わると deopt/側トレースへ。
- 32 closure の for-in 呼び出し: トレース 13.2 ms vs 領域 JIT 19.0 ms (-30%)。テスト jit_closure_array.sp 追加。
## 調査結果: counters (8 closure) はトレースでも伸びない
- 内側ループは 1 入場あたり 8 反復で、入場コスト (jit_trace_site 約265命令 + トレース prologue) が支配的 (min_iters=10 で region に降格; 降格させなくても 19.56 vs 20.39 ms)。
- 外側ループのトレースに内側 8 反復をアンロールする案は、(1) walk_dir / pc 単調増加の前提と FOR_PREP 未対応でパス構築の作り直しが要る、(2) 配列由来の 8 個のセルは互いに alias し得るため、遅延書き込みの neguard が 50 個超 (上限 16) 要る、ので見送り。

## 採用: モジュール変数が配列のとき、タグガード + ポインタをレジスタへ (region JIT の LOAD_MODULE)
- 従来は LOAD_MODULE が 16B をスロットへコピーし、GET/SET_INDEX が毎回 未初期化/配列タグ検査 + 要素種別分岐をしていた。配列値なら cmp tag; jne exit; mov payload,reg の EK_REG(TY_ARR) にして、レジスタ上配列用の特化パス (範囲検査 + 型付き要素アクセス) を使わせる。
- perm 24.7 → 18.9 ms (-23%)。tmatmul / unionfind / dijkstra も改善。他ベンチの命令数は不変 (memo, lzw, csv, heapsort, fannkuch, bintrees 確認)。テスト jit_module_array.sp 追加。

## 採用: トレース入場の近道 (jit_trace_site)
- トレース自身のループ出口 (EXIT スナップショット) で返ってきた通常ケースは、結果トークン・再開 pc・sp を TraceRegion に覚えておき (fast_tok/fast_pc/fast_sp)、hop 会計・スナップショット検証・リンク再計算・デバッグ分岐を飛ばして戻る。
- counters (トレースを残した場合) の命令数 -8%、sparse -8.5% (186 → 180 ms)。他のネストトレース系 (tmatmul, floyd, fannkuch, lzw, nbody_obj, particles) は不変。
## 不採用: 降格しきい値 (min_iters) を下げる
- 10 → 6/4/0: counters は -4% 程度だが、mandel +2〜13%、rle +40%、fannkuch(0) +11% で悪化。10 のまま。残る入場コストは jit_trace_site 約200命令 + jh_trace 約50 + トレース prologue。領域から直接トレースを呼ぶ設計にしない限りこれ以上は小さい。

## 採用: 整数キーのテーブルで「不在」を二度探さない (memo)
- hget_ti: 探索が空きスロット (-1) に当たったら不在が確定。vm->lk_* に (table, e=-1, key, version) を記録して nil を書き、C ヘルパー (jh_getidx) を呼ばない。
- hset_ti: 同じく空きスロットで lk_* に不在を記録してからヘルパーへ。jh_setidx は lk の不在記録で table_insert_int_absent に直行する (再帰などで lk が無効な場合の jh_setidx も、探索後に不在なら table_set を呼ばず直接挿入)。
- memo 命令数 300.2M → 218.5M (-27%)、壁時計 64.2 → 55.9 ms (LuaJIT 46.5)。hashint -6.9%、unionfind -4.6%。tbl / wordfreq / knuc は不変。テスト jit_table_int_absent.sp 追加。

## 採用: 呼び出しスタンシルの局所 nil 初期化を展開 (ucall_s_f1..8 / ucall_k_f1..8)
- UCK_BODY の局所変数ゼロ詰めループ (1個あたり約7命令) を、個数別 (1..8) の movups 直書きにし、フレームの UEV も同じゼロレジスタで1命令に。H4 = 引数分のバイトオフセット。
- perm 命令数 254.3M → 221.8M (-12.8%)、壁時計 交互40回: 最小 18.9 → 17.4 ms、中央値 21.9 → 18.8 ms。memo 命令 -4%。fib 不変。

## 採用: トレースで `if cond: a[i] = v` を述語付きストアにして1本に統合 (floyd)
- 従来は記録した方向のガード + 逆方向は別トレース (variant) への hop。分岐が不規則だと hop (入場/出場 約100命令) が支配的だった。
- ブロックが LOAD_LOCAL/SMALLINT と SET_INDEX 1個だけで合流点に落ちる形なら、記録方向に関わらずブロックを歩き、GUARD_TRUE に新フラグ SP_TIR_GUARD_PRED (出口でなく「直後の配列ストアを条件付きに」) を付ける。エミッタは述語を setcc で実体化し、ペンディングストア (境界検査・型検査・書き込み) を `test; jz` で飛び越す。述語付きがあると配列フォワーディングは無効。
- floyd 命令数 125.5M → 84.4M (-33%)、壁時計 最小 12.3 → 11.2 ms / 中央値 14.5 → 13.0 ms。bsearch -2.9%、sieve/heapsort 不変。テスト jit_cond_store.sp 追加。

### Predicated blocks: several stores and conditional integer local updates (adopted)
`if cond: <stores>` blocks (up to 4 SET_INDEX / STORE_LOCAL, loads and small ints only) are now one trace for both directions.
Each array store gets its own predicate guard; a local integer update becomes `x + (v - x) * b2i(cond)` (new IR op `b2i`, the
comparison register already holds 0/1). Max-scan micro benchmark (random data, 50% taken): 0.226 s vs 0.236 s best, median
0.25 s vs 0.35 s (no more hops between variants); LuaJIT 0.41 s. Callgrind of bitops/bintrees unchanged. Test: jit_cond_update.
### Recursive-frame guard consolidation (not adopted)
ILEFT is an unsigned countdown, so a decrement-then-test form would wrap on exit; merging frame-count/stack checks needs a new
VM limit field. Saves at most 1-2 of ~40 instructions per call and an earlier experiment on ILEFT showed no wall gain: skipped.

### 純粋再帰関数: 引数を push/pop でなく並列 mov で渡す (採用)
jit_pure の自己呼び出しで引数 2〜3 個を rdi/rsi/rdx へ並列 move (循環時のみ push/pop)。ackermann best-of-15 0.052 → 0.048 s (-8%)、fib/tak 差なし。
全ベンチ比較 (LuaJIT 比) の最遅: coro 2.81 / hanoi 2.74 / ackermann 2.39 / hashint 1.77 / counters 1.74 / strrev 1.59 / fft 1.57 / base64 1.56。
hanoi は 1 呼び出し 106 命令 (フレーム push 22 + 引数コピー 20 + ガード 10 + 配列 += の二重検査 16)。LuaJIT 並みには遅延フレームが要る。

## 調査: LuaJIT 比の遅い順と原因 (全 70 本、best-of-3)
coro 2.81 / hanoi 2.74 / ackermann 2.39 / hashint 1.77 / counters 1.74 / strrev 1.59 / fft 1.57 / base64 1.56 / oop 1.50 / perm 1.49 / closure 1.48 / unionfind 1.47 / bitops 1.44 / knuc 1.43 / strfind 1.39 ...
原因の分類 (SPRINT_TRACE_JIT_DEBUG の拒否理由を全ベンチで集計):
- 呼び出し系 (hanoi/ackermann/coro): リージョン JIT の再帰呼び出しが 1 回 ~106 命令 (フレーム push 22 + 引数コピー 20 + ガード 10 + `a[i] += k` の配列二重検査 16 …)。LuaJIT 並みには遅延フレームか引数レジスタ渡しが要る。
- fft: 内側 range ループ @254 の記録が「1 回目の反復で抜ける」(half=1) 不規則な経路で、外側 while のリージョンが先にそれを呑み込むため再記録されず、トレースにならない (再記録を試したが外側リージョンが先にコンパイルされ無効だったので取り下げ)。
- mandel: 内側 while は平均 4.4 反復でトレースが降格され、リージョンコードが 34 命令/反復 (t, zr, zi, i をフレームへ毎回書き戻す)。書き戻しの遅延 (出口スタブで書く) が効く。
- bitops: ループを含む呼び出し先 (popcount) をトレースに入れられない (leaf コンパイラは前方ジャンプ・STORE_LOCAL・ビット演算に未対応)。
- 文字列系 (strfind/strcat/csv/tbl/json ...): トレースが文字列操作を持たない (path builder: unsupported 17 本)。
- hashint: 順序付きハッシュ (索引→エントリの 2 段参照) がキャッシュミス 2 回/アクセス。

### 棄却: リージョン JIT の浮動小数ローカルの書き戻し遅延
上限見積り: ピン留めされた float ローカルの STORE_LOCAL のメモリ書き込みを全部消した (結果は不正になる) 試験で mandel 0.381 → 0.374 s (-2%)。
ストアはストアバッファに吸収され、律速は浮動小数の依存連鎖なので、出口スタブでの書き戻し遅延 (全出口・ヘルパー呼び出しの不変条件を変える大改造) は採用基準 1% を実質満たさず見送り。

### 採用: `a[i] += v` の二重検査省略 (リージョン JIT)
DUP2 / GET_INDEX / 単純な算術 / SET_INDEX の並びで、読みが確認した境界と要素型を書きで再検査しない (同じローカルの配列・添字、要素型一致)。
hanoi: 命令数 5336M → 5135M (-3.8%)、wall best-of-11 0.358 → 0.326 s (-9%)。テスト jit_index_update (範囲外・float・型変更)。
棄却: ST_mov / ST_movk を movups (16B) にする案。hanoi -14%・tak -25% だが richards が 2 倍遅い (8B 2 本で書いた直後の 16B ロードが store-forwarding 失敗)。
棄却: 型既知のローカルを引数へコピーするとき tag を即値にする (ST_movt)。hanoi 命令数 -3% (5135M → 4984M) だが wall は 0.325 → 0.333 s で差なし (律速は命令数でなく依存連鎖/ストア)。
棄却: 引数コピーだけ 16B (movups) にする (materialize 経由 / ucall 引数直コピー両方)。hanoi 差なし (0.336 → 0.328 / 0.319 → 0.318 s)、ray は悪化傾向。全 ST_mov を movups にした場合の hanoi -14% は他のコピー経路の寄与で、richards 2 倍悪化の原因 (store-forwarding) と不可分だった。
hanoi の 1 呼び出しは 6.5 ns ≈ 100 命令 / ストア ~25 本 (IPC 4〜5 でストアポート律速)。LuaJIT (3.7 ns) に並ぶにはフレーム書き込みの総量 (fn/base/kind/dbase/uev/pc/nframes) を減らす遅延フレームが必要で、命令単位の削り (movt -3%, 二重検査 -4%) は wall に出にくい。

### 採用: leaf コンパイラのループ・ローカル・ビット演算対応 (jit_pure.c leaf_compile_loop)
ループを持つ整数ヘルパー (popcount / gcd / collatz / isqrt ...) を C ABI のネイティブ関数にし、リージョン JIT とトレース (leaf モード) から呼ぶ。
ローカル 9 個までをレジスタ (rdi rsi r8 + callee-saved)、STORE_LOCAL、+ - * & | ^ ~ neg、定数シフト、比較+条件分岐の融合、後方ジャンプ (予算 2^20 回で「redo」=インタプリタが再実行; 副作用なし)、
`%` `//` (床除算。2 の冪はマスク/sar、正の定数はリージョンと同じ逆数乗算、その他は idiv。0 と -1 は redo)。
bitops 0.220 → 0.097 s (LuaJIT 0.183 を超える)、gcd 0.141 → 0.102、collatz 0.248 → 0.226、isqrt 0.035 → 0.030、桁和 (%10 //10) 0.036 → 0.028。
最初の版は定数除数に idiv を使い collatz 2.7 倍・isqrt 3.5 倍・桁和 2 倍遅くなった (idiv の遅さ) ため、2 の冪と逆数乗算を追加して解消。テスト jit_leaf_loop。

### 採用: find_bytes を SSE2 の先頭/末尾バイト同時比較にする (lib.c)
strfind は命令の 92% が find_bytes + memcmp (素朴な 1 バイト走査 + 候補ごとに memcmp 呼び出し)。needle の先頭・末尾バイトを 16 位置同時に比較し、両方一致した位置だけ検証する。
strfind 0.524 → 0.183 s (LuaJIT 0.403 s の 0.45 倍)。strops/wordfreq は差なし。テスト str_find_scan (長さ 1〜25 の needle、先頭/末尾/重なり、start 位置)。
他の文字列ベンチの上位は vm_new_string (インターン + ハッシュ、strsplit 21%・wordfreq 15%・csv 10%) と sp_fmt_int / concat_fast。トレースの文字列対応より、ライブラリ側のホットスポットの方が効く。

### Rejected: jit_trace_site entry micro-optimisation (conv/mandel/counters/perm/sparse)
Hoisting the validity checks and the debug-env test out of `jit_trace_site` changed nothing measurable
(conv +0.7%, mandel/counters/perm ±0.01% instructions): the compiler already folds them. The remaining
entry cost (~260 instructions on conv) is the module copy-in/write-back, the signature test, the
demotion bookkeeping and the fast-completion token; shrinking it further needs a different design
(keeping the inner trace live across outer iterations), not check removal. Reverted.

### Rejected: word-at-a-time string hash
An 8-byte multiply-mix hash (overlapping tail loads) cut instructions 4% on csv, 1% on wordfreq/tbl but made
tbl 16% slower in wall time (wide loads over freshly written narrow stores cannot be store-forwarded), strsplit +3% instructions.
A hybrid (FNV below 16 bytes, wide above) left wordfreq/strsplit flat, tbl +2%, csv -3%: not clearly better. FNV-1a stays.

### Adopted: decimal digit count by bit length (sp_udigits)
`sp_fmt_int` and the concat length pass counted digits with loops; now one clz, one multiply and one compare against a
power of ten. Instructions: strcat -5.6%, str -2.2%; wall (alternating min): strcat 35->32 ms, str 85->80 ms.

### Rejected: dropping the Frame.uev stores in the call stencils
Frames of kind FK_NORMAL never read uev, so the JIT call stencils (UCK_BODY, ucall_s0) can skip zeroing it if the GC marks uev only
for kind != 0. Instructions: hanoi -2.0%, ackermann/coro flat. Wall time (alternating, taskset, two baselines): hanoi 0.32 -> 0.35 s
(+10%), reproducibly, although fewer stores were issued. The call path is not limited by store count alone; a lazy-frame design
(no Frame push for self-recursion, rebuilt on exit) remains the only route to a large gain and needs the exit paths
(errors, GC roots, backtraces, coroutines) to reconstruct frames from the native stack. Not started: its risk exceeds the ~20%
expected on hanoi/ackermann. Reverted.

### Rejected: libc-free small copies in concat_fast (put_parts)
Overlapping word moves instead of memcpy for runs <= 16 bytes: instructions strcat -1.2%, lzw -1.1%, roman -1.4%, str -0.5%; wall time (alternating
min of 15) strcat 35->34, roman 24->23, lzw 30->30, str 92->95 ms: inside the noise and not confirmed. The remaining concat cost is the
allocation (new_obj_z ~50 instructions per string) and the per-call length pass, not the copy. Reverted.

### Adopted: re-entry cells for traced loops (BridgeCell)
After a trace has run once through the full `jit_trace_site` path and left at its own loop exit, a per-site cell (valid while
`cell.gen == trace_gen + 1`) lets the next entries skip the lookups and checks: module copy-in/write-back, accounting and the
fast completion are done in `jit_trace_bridge`; anything unusual (other exit token, hops, entries near the 4096 demotion window)
falls back to the shared `jit_trace_after`. Two cells: one per `htrace` bridge in region code (stencil passes it in r9), one embedded in
each TraceRegion for the interpreter hook path. Gain (instructions / alternating wall, min): conv 5969M -> 5456M, 0.465 -> 0.342 s (-26%);
sparse 2442M -> 2134M, 0.177 -> 0.146 s (-17%). mandel/counters/perm unchanged (mandel's inner loop is demoted: ~4.4 iterations per entry).
Tests: 616 passed / 3 known failures, also with SPRINT_JIT_THRESHOLD=1.

### Adopted: the htrace stencil calls the bridge directly
The stencil tests `BridgeCell.gen` and calls `jit_trace_bridge` itself (r9 = cell); only a non-fast result goes through `jh_trace`
(via `cell.pending`). Saves the jh_trace call (~46 instructions per entry). conv 5486M -> 5193M instructions (-5.3%),
wall 0.334 -> 0.311 s; sparse 0.145 -> 0.133 s. Tests unchanged (616 / 3 known failures, also with SPRINT_JIT_THRESHOLD=1).
Remaining entry cost on conv: ~130 instructions in the bridge (module copy-in 26, accounting, frame/proto lookups), vs ~660 for the loop body.

### Adopted (item 3 reverted, see below): V8/Octane-style benchmarks, register spilling, inlined mask reads, functions whose loops are traces
New benchmarks (sp / lua / js, outputs identical in all three): splay, navier, sha256, blur, rc4. First comparison vs LuaJIT: sha256 6.45x (outlier),
blur 1.40, navier 1.06, rc4 0.67, splay 0.53.
sha256 findings and fixes:
1. A trace with 12+ live loop-carried values was rejected (no spilling). `sp_tir_spill_phis` + IR ops LDLOC/STLOC keep up to 8 loop-carried
   integers in their frame slots (retried from the optimised IR until the allocator succeeds; the slot is the iteration-start value, which is what a deopt restores).
2. The region JIT could not inline `rotr` (bit operations were missing from `inl_candidate`, and reads of a module variable were unsupported): added both
   (a number the region never stores to is read from its module slot, type guarded at use).
3. A function compiled as a whole region swallowed its traced loops. A function whose loops already have traces is now left to them (loops are entered from the interpreter).
sha256: 0.115 s -> 0.034 s (LuaJIT 0.018). Tests 616 / 3 known failures, also with SPRINT_JIT_THRESHOLD=1.

Full-suite check (min and median both >= 4%): item 3 (skipping the whole-function region when its loops have traces) made sudoku 3.8x, nbody_obj 2.0x,
msort +53%, bsearch +40%, ray +8% slower: function regions beat traces whenever the loops are short or call-heavy. It is now opt-in
(`SPRINT_UNIT_TRACE_SKIP=1`), off by default. Without it sha256 is 0.115 -> 0.082 s (items 1 and 2 alone); the rest of the gap is the quality
of the function-region code with `rotr` inlined. Everything else in the suite is unchanged. A narrower rule (loops that run many iterations per call) is open.

### Narrowed rule (pending full-suite check): skip the whole-function region only when the traced loops ran >= 64 iterations per call
`jit_trace_inner_ticks >= 64 * jit_thresh` at function compile time. sha256 0.113 -> 0.034 s; sudoku, nbody_obj, msort, bsearch, ray unchanged in spot checks. Tests 616 / 3 known.

## GUI: canvas.hash 4-lane FNV (採用)
- cm_hash は直列 FNV-1a(乗算レイテンシ律速, 画素あたり約4cyc)。画素 i%4 の4レーンに分け最後に畳み込み。命令数 -7% だが wall は gui.sp 0.119→0.078s (-34%)、guidraw 変化なし。
- ハッシュ値は変わる(等値比較用途のみ。jit_canvas_calls.out の絶対値を更新)。

## Trace JIT: bit-width narrowing (32-bit rotate, redundant masks), constant-aware CSE, load CSE (採用)
sha256 (V8/Octane-style bench) vs LuaJIT 2.45x; its loops are `((x >> n) | (x << (32 - n))) & M` and `(a + b) & M` on 32-bit words held in 64-bit ints.
1. A loop-invariant bit mask (2^k - 1, a module variable like `M`) the trace only reads becomes a constant (entry guard `slot == mask`), made at each use
   (a constant before the loop label would not survive in its register); `x & 0xFFFFFFFF` is a 32-bit register move; the entry test against a
   mask that does not fit imm32 goes through r10.
2. `sp_tir_narrow` (trace_ir.c): upper bounds on bit lengths with an optimistic fixpoint for loop-carried phis (a phi stays <= 32 bits when every
   back-edge value does); `x & (2^k-1)` with width(x) <= k is dropped, and the rotate idiom with width(x) <= 32 becomes ISHR aux=1 (ror32:
   mov r32 + ror r32,imm). The phis a rewrite relied on get entry guards `0 <= phi <= 0xFFFFFFFF` (a failing guard just leaves to the interpreter).
3. CSE: equal integer constants are one operand (so `i - 15` repeated matches), and array loads are merged until the next store/leaf call.
Measured: sha256 rounds loop -12 % instructions (callgrind: 14.0M -> 12.3M per 3000 blocks), total 67.2M -> 65.4M (-2.6 %), wall 0.031 -> 0.029 s
(alternating best of 21); blur, dijkstra, fft, conv, rc4, navier, perm, oop_alloc, mathfn, bignum, gc_long unchanged (within noise). Tests 650 / 3 known
failures, also with SPRINT_JIT_THRESHOLD=1; tests/cases/jit/jit_narrow.sp covers entry values above 2^32, negatives, and a changing mask.
Remaining sha256 gap (0.029 vs LuaJIT 0.016): ~1/3 of the instructions are the interpreter running the glue between the traces of `block`
(array loads/stores of h, the `& M` updates) and the trace entries; closing it needs stitching of exits into the next loop's trace.

## Interpreter: integer bit operations inline (採用)
OP_BAND/BOR/BXOR/SHL/SHR called `bitop()` for every execution (~30 instructions with the call). They now have a dispatch-table entry (one shared label)
and an inline int/int path (shift counts 0..63; everything else still goes to `bitop`). --no-jit: sha256 0.913 -> 0.595 s (-35 %), rc4 0.61 -> 0.445 s (-27 %);
navier / blur / fft / dijkstra / bintrees / splay / nbody_obj / sudoku within +-5 % (layout noise; navier is +0.1 % in instructions).
A first variant with five separate labels made navier +10 % / blur +13 % in wall time at equal instruction count (code layout of the dispatch function): not adopted.
## GC: major threshold floor (live + 2 nursery windows)

Problem: for a heap smaller than the nursery, `gc_major_next` = max(2*live, 4MB) was already reached after one window (live + 4MB), so
every collection was a full major one (gc_long: 189 collections, nearly all major, ~29% of run time in GC).

Change: `gc_major_next` is at least `live + 2*gc_nursery` after a major collection, so small heaps alternate cheap minors with rare majors.

| bench | base wall (best) | new wall (best) | RSS base -> new |
|---|---|---|---|
| gc_long | 0.295 s | 0.252 s (-15%) | 12.9 -> 14.5 MB |
| bintrees | 0.543 | 0.540 | 32.5 -> 32.6 MB |
| splay | 0.221 | 0.228 (noise: identical instruction count 1.007G) | 23.9 -> 24.1 MB |
| memo / tokenize / oop_alloc | unchanged within noise | | unchanged |

Adopted. Tests: 653 pass, only the 3 known failures; SPRINT_GC_STRESS and SPRINT_GC_VERIFY runs clean.

Not tried / not adopted: inline zeroing in `new_obj_z`, skipping per-collection ic/mc memsets and const re-marking, header/layout shrinking. Not measured, so no claim.

## Region JIT: functions whose loops run as traces are compiled around the traces (採用)
A function whose loops the trace JIT already runs long (inner ticks >= threshold*64) used to be rejected by the region JIT ("its loops run as traces"),
so everything outside the loops (argument loads, result stores, the code between loops) stayed in the interpreter. It is now compiled as a function
and its loop headers call the traces through the existing htrace bridge (the same stitching the loop regions already used). Functions whose loops are
short or call-heavy keep the old behaviour (own native loops, no bridge): lifting the reject unconditionally made sudoku +64 % and nbody_obj +190 %.
sha256: 0.025 -> 0.013 s (-46 %, block() glue was ~4.5k interpreted instructions per call). sudoku, nbody_obj, msort, dijkstra, blur, fannkuch, fib,
editdist, bfs, bintrees, splay, coro: within +-3 % (noise, checked in both orders). Tests: 653 pass (the 3 known failures), also with SPRINT_JIT_THRESHOLD=1.

## Region JIT: 16-byte slot copies with movups in the mov/movk/ldmod stencils (不採用)
Copying a 16-byte slot with one movups load/store pair instead of two 8-byte pairs removed 9.5 % of hanoi's instructions (27.47M -> 24.85M) and made hanoi
5 % faster, but nbody_obj +166 %, richards +177 %, dijkstra +27 %, fannkuch +21 %, ray +16 %: a slot that was just written as two 8-byte stores cannot be
store-forwarded into a 16-byte load. Slower = bug; reverted. (stencils.h is committed: `make jit-regen` after editing stencils.S.)

## Interpreter: per-site member cache (採用)
GET_MEMBER / SET_MEMBER / Q_LOCAL_GETM looked up the global (class, name) cache: load the name constant, hash it, probe, compare the name. A second,
128-entry table keyed by the address of the instruction (`vm->sic`, last member of VM so native-stencil offsets stay put; cleared at every GC with the
other caches) answers a hit with one index computation and two compares, and falls back to the global cache on a miss. Bytecode is not widened:
the quickened instruction has no spare operand bytes, which is why the site is keyed by address instead of stored in the instruction.
--no-jit (alternating best-of-11): oop_field -11 % wall / -16 % instructions (12.50G -> 10.50G), oop_add -7 %, richards -7 %, ray -11 %, shapes -8 %,
poly -9 %, oopv_chain -9 %, bst -14 %, splay -10 %. Default (JIT) mode: unchanged within noise (gc_long, bintrees, splay -2..-5 %). Tests: 653 pass
(3 known failures) also with SPRINT_JIT_THRESHOLD=1.

## Interpreter: OP_CALL checks the callee's shape with one compare (採用)
The plain-call fast path loaded and compared five Proto fields on every call (nparams, has_rest, ndefaults, nrequired, and nlocals + max_stack + 8 for the stack-room test).
`Proto.cfast` (0 = not computed, 1 = no plain call, 2 + n = exactly n arguments, no defaults, no rest) and `Proto.cneed` are filled on the first call (`proto_cfast_init`, vm.c) and
the path now tests `cfast == argc + 2` and `cfast`/`cneed`'s stack room. First version put the two ints at the end of struct Proto: fewer instructions but hanoi +4-5 % wall (a
call then touches a second cache line). They are now uint16_t fields in the padding after `ndefaults`, next to nparams, so no offset (the JIT stencils bake some) moves.
--no-jit instructions: tak -3.2 %, fib -3.4 %, ackermann -3.1 %, hanoi -1.7 %. Wall (alternating): fib -6 %, ackermann -2..-5 %, oop_add -5 %, bst -3 %, msort -2 %, sudoku -2 %,
ray -2 %; tak, richards, queens within noise; hanoi +1.5..2.5 % (5-argument calls; instructions are lower, so this is layout). Default (JIT) mode: within noise
(dijkstra -11 %, nbody_obj -5 %). Tests: 656 pass with default, SPRINT_JIT_THRESHOLD=1 and SPRINT_JIT=0.

## Coroutine: 切り替えコストの内訳と exec_save/exec_load のインライン化 (不採用)
tools/bench/coro.sp (callgrind, 2.677G 命令): 切り替え自体(exec_save+exec_load)は各 4.4 % で計 8.7 %。残りは通常のインタプリタ処理で、
`coroutine.status`/`resume` のモジュールメンバ参照 (mc_get) 9.2 %、native 呼び出し、ループ本体。LuaJIT との差の主因は切り替えではなく、
モジュール関数呼び出しと JIT 非対象のループにある。exec_save/exec_load を static inline (sp.h) にしたところ 2.677G -> 2.655G (-0.8 %)。
採用条件の 1 % に届かないため不採用。次の候補: `coroutine.xxx` のメンバ参照を呼び出し箇所ごとにキャッシュ (mc_get 9 % 分)、native 呼び出しの経路短縮。

## Coroutine: 解放したスタックブロックの再利用プール (採用)
`coroutine.create` ごとに mmap(約 100 KB)、解放ごとに munmap + 全体 memset をしていた(strace: 4000 個で mmap 4013 回、munmap 4002 回)。
`co_block_free` が最大 64 個をスレッドごとのプールに戻し、同じサイズの次の `vm_new_coroutine` がそれを再利用する(syscall も memset も無し)。
GC もインタプリタもブロックの使用中の部分(stack < sp、frames < nframes、handlers < nh、drecs < ndr、dvals < ndv)しか読まず、どれも生きる前に書かれるので、古い内容は観測されない。
`vm->bytes` の会計とヒープ上限の検査は従来どおり(再利用でも加算)。`vm_free` がプールを解放する。
micro (LuaJIT 比、best-of-3): co_create_run 5.9 µs -> 209 ns (25.3 倍 -> 0.82 倍)、co_for_in 7.7 µs -> 229 ns (0.70 倍)、co_resume_yield 変化なし(48 ns)。
mmap 3125 回 -> 99 回。tools/bench/mem/coros.sp (2 万個を保持) は 0.078 s -> 0.075 s で変化なし。
tests: 654 pass (FFI 17 件は build/libctest.so をビルドして実行)、SPRINT_JIT_THRESHOLD=1 と SPRINT_JIT=0 でも 654 pass、コルーチンを使う 5 ファイルは SPRINT_GC_STRESS=1 SPRINT_GC_VERIFY=1 でも出力が同じ。
残り: tools/bench/coro.sp (生成ではなく resume/status の呼び出し経路が主) は 0.205 s -> 0.212 s で変化なし。

## Coroutine: `resume`/`status` 専用 quickening (OP_Q_INVOKE_CO_RESUME / OP_Q_INVOKE_CO_STATUS) (採用)
引数 1 個の `X.resume(co)` / `X.status(co)` の INVOKE を専用オペコードに書き換え。初回の汎用経路で `co_fns[1]`/`co_fns[2]` と確認できたら `vm->sic` (kind=3) にモジュールを記録し、
以後は T_MODULE + T_COROUTINE + 状態 SUSPENDED を確かめて native 呼び出しを介さず直接 `do_resume`(status は文字列を直接 push)。条件が外れれば汎用経路へ戻る。
tools/bench/coro.sp: 2677M -> 1635M 命令 (-39 %)、wall 0.196 s -> 0.121 s。resume のみのループ 212.9M -> 161.9M。
他ベンチへの影響 (base vs new、callgrind): JIT 時の命令数は fib/oop/richards/nbody_obj/fannkuch/tokenize/sha256 でほぼ同一 (±0.00 %)、bintrees +0.4 %、ray -1.4 %。
--no-jit は ±0.4 % 以内 (richards -2.3 %、oop -1.7 %、fib +0.2 %)。wall は交互計測でノイズ範囲(median 差は run 間の揺れ)。レイアウト起因の退行は見られず。
tests: 657 pass (既定、SPRINT_JIT_THRESHOLD=1、SPRINT_JIT=0)、新規 tests/cases/lang/coroutine_invoke_quick.sp、GC_STRESS+VERIFY でもコルーチン系の出力一致。

## 文字列キーのテーブル参照: サイト別エントリ位置キャッシュ + 小テーブルのポインタ走査 (採用)
遅い箇所 A。`t["b"]` 1 回が約 130 命令だった(`get_index` → `table_get` → `t_find_sstr`、`mix64` と型検査込み)。
(1) インタプリタ `OP_GET_INDEX`/`OP_SET_INDEX`: T_TABLE + T_STRING キーのとき `vm->sic`(kind=4、slot=エントリ位置)に前回見つかった位置を持つ。
    当該エントリのキーが同じ SString であれば値を直接読む/上書きする(別テーブルでも同じ形なら当たる)。ミスは `table_find_sstr`、キー無し参照は nil。
    書き込みは既存キーかつ非 nil のみ(新規キー・削除は従来経路)。`sic` は GC ごとにクリアされる。
(2) `t_find_sstr`: ハッシュ索引の無い小テーブルでは `mix64` を呼ばない。JIT ヘルパー `jh_getidx` は小テーブルで SString ポインタの一致走査を先に行う。
micro (命令/試行): tbl_str_get 547 -> 305 (-44 %)、tbl_nested_get 465 -> 265 (-43 %)、tbl_var_key_get 216 -> 135 (-38 %)、tbl_str_set 176 -> 162、
tbl_has_key 439 -> 423、tbl_get_miss 174 -> 185 (+6 %: キー無しの参照は新しい分岐の分だけ増える)。JIT ループ(`acc += t["b"]`)は 33.7M -> 20.5M (-39 %)。
他ベンチ(命令数): oop/richards/ray/bintrees/hashint/counters/tokenize/json は ±0.02 % 以内、knuc -0.7 %。
tests: 662 pass (既定、SPRINT_JIT=0、SPRINT_JIT_THRESHOLD=1)、新規 tests/cases/lang/table_strkey_site_cache.sp (削除後の再利用、再構築、別テーブル、キー変化、GC_STRESS+VERIFY で一致)。
残り: tbl_str_get 等は領域 JIT が "non-numeric operands" で拒否するためインタプリタで動く(305 命令の大半はループ側)。次は JIT に `t[k]` の結果の型フィードバックを足す。

## 領域 JIT: 定数文字列キーの `t[k]` / `t.k` の結果に型ヒント (採用)
`do_get_index_h` が、コンパイル時にテーブルがそのキーで持っている値(`&ents[e].val`)を結果のヒントにする(オペランドのマテリアライズ前に取得。以後の使用は従来どおり実行時に型ガードされる)。
これで `t["b"] + t["c"]` が "non-numeric operands" で拒否されなくなる。
micro (命令/試行): tbl_str_get 305 -> 196 (元 547)、tbl_nested_get 265 -> 165 (元 465)。tsg (`acc += t["b"] + t["c"]` 20 万回): 110.1M -> 39.9M 命令、wall 8.8 ms -> 4.5 ms。
他ベンチ(命令数): oop/richards/ray/bintrees/hashint/counters/tokenize/json/fannkuch/nbody_obj は ±0.02 % 以内、knuc -0.7 %。tests 662 pass (既定、JIT=0、THRESHOLD=1)。
残り: 参照ごとに `jh_getidx` を呼ぶ(約 80 命令)。JIT 内でエントリ位置をガードして直読みするインライン化が次。

## 領域 JIT: 定数文字列キーの `t[k]` を JIT 内で直読み (stencil `hget_sk`) (採用)
コンパイル時にキーがあったエントリ位置(H4=添字、H3=バイトオフセット)を stencil に埋め込み、実行時は「T_TABLE か、nent > 添字、そのエントリのキーが T_STRING で同じ SString ポインタか」を確かめて値を直接読む
(`jh_getidx` 呼び出し無し)。外れたら従来のヘルパー(`jh_getidx`)にフォールバックするので、削除・再構築・別テーブル・キー無しでも結果は同じ。`make jit-regen` で stencils.h を再生成(layout.h に `L_TAB_NENT`)。x86 のみ(`SP_JIT_X86`)。
micro (命令/試行、ns): tbl_str_get 547 -> 64 命令 (37.6 -> 4.4 ns、LuaJIT 1.5 ns)、tbl_nested_get 465 -> 57 命令 (31 -> 3.9 ns)。tsg (`t["b"] + t["c"]` 20 万回): 110.1M -> 13.5M 命令 (-88 %)。
他ベンチ(命令数): oop/richards/ray/bintrees/hashint/counters/tokenize/json/fannkuch/nbody_obj/sha256 は ±0.02 % 以内、knuc -0.7 %、json -0.03 %。wall は交互計測でノイズ範囲。
tests: 665 pass (既定、JIT=0、THRESHOLD=1)、新規 table_strkey_jit_inline.sp (別位置、削除→nil、再設定、索引付きテーブル、float 混在、GC_STRESS+VERIFY 一致)。

## 領域 JIT: 定数文字列キーへのスカラー書き込みを JIT 内で直接 (stencil `hset_sk`) (採用)
`hget_sk` の書き込み版。コンパイル時のエントリ添字(H4)を埋め込み、実行時は T_TABLE、値がスカラー(int/float/bool: 書き込みバリア不要。nil=削除や参照型はヘルパー)、nent > 添字、キーが同じ SString、を確かめて値を直接書く。外れればヘルパー(`jh_setidx`)。
micro tbl_str_set: 162 -> 49 命令、11.5 ns -> 3.06 ns (LuaJIT 2.70 ns、1.13 倍)。tss (`t["b"] = i % 100` 20 万回): 33.1M -> 10.5M 命令。
他ベンチ(命令数): 直前の版と同一(knuc/hashint は +数十命令)。tests 665 pass (既定、JIT=0、THRESHOLD=1)、table_strkey_jit_inline.sp に書き込みケース追加(別位置、新規キー、nil 削除、参照型/float/bool、GC_STRESS 一致)。

## 領域 JIT: len(string) / to_int(float) / type(既知型) の intrinsic 化 (採用)
B 系。native 呼び出しは `jh_nat`(約 45 命令 + 本体 + 戻り値の再ボックス化)を経由していた。
- `len(x)`: x が文字列(ヒント)なら stencil `slen`(T_STRING ガード + 長さフィールド読み出し、外れたらインタプリタ)。
- `to_int(x)`: x が float(型確定)なら stencil `f2i`(cvttsd2si、NaN/無限大/範囲外は INT_MIN になるので `neg; jo` でインタプリタへ戻り、エラーはインタプリタが報告)。
- `type(x)`: x の型が int/float/bool と確定(ガード済み)なら呼び出しを消して型名の定数文字列(EK_K)にする。
micro (命令/試行、ns): native_len_string 101.6 -> 23.6 (15.3 -> 2.26 ns)、to_int_float 119.6 -> 30.6 (14.4 -> 2.84 ns)、native_type 138 -> 73 (15.4 -> 6.4 ns。残りは `== "int"` の `jh_eqv`)。
他ベンチ(命令数): 12 本とも直前の版と同一(±10 命令)。tests 668 pass (既定、JIT=0、THRESHOLD=1)、新規 native_intrinsics_jit.sp(他コンテナで同じ箇所、NaN/inf/範囲外のエラー、GC_STRESS 一致)。

## 領域 JIT: 定数文字列同士の `==` / `!=` をコンパイル時に畳む (採用)
`type(i) == "int"` は type() の畳み込み後に「定数文字列 == 定数文字列」になるため、`do_eq_helper` で両方 EK_K の文字列なら結果の bool 定数を push する(`jh_eqv` 呼び出し無し)。
micro native_type: 73 -> 約 30 命令(b_type 20 万回: 28.3M -> 5.9M 命令、元 138 命令/回)。他ベンチ 14 本は命令数が完全に同一。tests 668 pass(3 モード)、native_intrinsics_jit.sp に ==/!= の真偽両方を追加。
メモ: abs/min/max は領域 JIT が既に専用 stencil を持つ(約 25 命令/回)。floor は 30 命令/回。これ以上は IR 化(トレース JIT)側の課題。

## 領域 JIT: 文字列の順序比較 (< <= > >=) と文字列 ==/!= の高速化 (採用)
C 系。領域 JIT は文字列の `<` を "non-numeric comparison" で拒否し、ループごとインタプリタで動いた(`compare` + memcmp、約 280 命令/回)。
片方が文字列(定数または文字列ヒント)のとき、`do_eq_helper` が `jh_slt/sle/sgt/sge`(両方 T_STRING でなければ 0 を返してインタプリタへ)を呼ぶ。`not (a < b)` は `a >= b`。
`jh_eqv/jh_nev` は文字列同士なら ポインタ一致 → 長さ → 双方にあるハッシュ → memcmp の順で判定(`value_eq` を介さない)。
micro: str_cmp_lt 280 -> 104 命令 (17.1 -> 8.1 ns)。st.sp (==, <, starts_with を含むループ) 138.1M -> 61.6M 命令。str_eq の jh 部分 約 106 -> 89 命令/回(内容が等しい場合は memcmp が必要)。
他ベンチ(命令数): 14 本とも ±40 命令以内。tests 671 pass (3 モード)、新規 string_order_jit.sp(4 演算 x 境界、定数、バブルソート、型違いのエラー、==/!= の長さ・ハッシュ違い、GC_STRESS 一致)。

## 文字列: upper/lower の SSE2 化、repeat の倍々コピー、JIT 経由の文字列メソッドで GC が走らない不具合の修正 (採用)
- `case_impl` を 16 バイト単位(SSE2: 符号付き比較で a..z / A..Z を判定してマスク加算)にした。変化なしの場合の先頭探索も同様。
  micro str_upper: 880 -> 735 命令(-16 %)、2M 回ループの wall 0.2239 -> 0.2048 s (-8.5 %、交互計測)。残りは `string_finish` のバイト単位 FNV(コメントの注意どおり触らない)と割り当て。
- `sm_repeat`: 1 バイトは memset、それ以外は 1 回コピーして倍々に増やす(memcpy 回数 n -> log2 n)。大きい n で効く(小さい micro では変化なし)。
- **不具合修正**: 領域 JIT のヘルパー `jh_strmethod` / `jh_slice` は割り当てるのに GC を起動しなかった(インタプリタは `GCP()` で起動)。
  JIT 済みループで `s.repeat(40)` を 50 万回回すと GC 0 回のまま "heap limit exceeded (268435456 bytes)" になった。両ヘルパーに `bytes >= gc_next` の検査を追加(jh_slice は結果をスタックスロットへ格納した後に検査)。
  影響: knuc の命令数 +0.95 %(slice 呼び出し 250 万回 x 約 4 命令)、wall は交互計測で差なし。正しさの修正なので 1 % 基準の例外として採用。
- tests: 680 pass(3 モード)、新規 str_case_simd.sp(長さ 0〜69、境界文字、非 ASCII)、str_repeat_doubling.sp、jit_string_method_gc.sp(修正前は MemoryError)。

## 小さいテーブルリテラルのエントリをオブジェクトブロック内に置く (採用)
F 系。`{"x": i, "y": 2}` は STable と entries を別々に確保(malloc/free + `t_rebuild`)していた(1 個 約 750 命令、うち malloc/free が約 25 %)。
`vm_new_table(cap)` は cap が 1〜4 のとき STable + cap 個の TEntry を 1 ブロックで確保し(`h.icap` = cap、`ents` = 直後)、配列の inline 要素と同じ流儀にした。
`table_inline(t)`(`icap != 0 && ents == t+1`)で判定: `t_rebuild` は inline の ents を realloc/free せず(成長時は外へ移す)、GC の解放・サイズ計算・プール返却(`obj_hdr_size`、`obj_size`、sweep の hs)が inline 分を含める。索引無しの inline テーブルは解放が即プール返却になる。
micro tbl_new_small: 872 -> 404 命令 (69 -> 29 ns、LuaJIT 1.19 ns)。nt.sp (20 万回): 151.7M -> 85.6M 命令 (-44 %)。
他ベンチ(命令数): json -3.0 %、richards -0.0005 %、ray +0.4 %、bintrees +0.13 %、他は ±0.1 % 以内。wall は ray/bintrees/json とも交互計測でノイズ範囲。GC 回数は mem/bigtbl、mem/live で不変。
tests: 680 pass(3 モード)、新規 table_inline_entries.sp(成長、削除、保持、大きいテーブル、GC_STRESS+VERIFY 一致)。

## `array_from`: inline の新規配列は relayout を呼ばない (採用)
`[i, 2, 3]` のような同型スカラーの配列リテラルは packed(8 バイト要素)にする。inline ブロック(icap 個の SpValue 分)は新規で空なので `array_relayout` は何も変換しない関数呼び出しだった。inline なら `xt` を先に設定して直接書く。
micro arr_new_small: 325 -> 285 命令 (22 -> 19 ns)、na.sp 65.1M -> 58.5M (-10 %)。他ベンチは命令数が同一(±数命令)。tests 683 pass(3 モード)。
未了(F の本丸): トレース JIT の割り当て消去(NEWINST のようにテーブル/配列も IR 化)。`NEW_ARRAY` は "unsupported bytecode"、`NEW_TABLE` は "path builder: unsupported" で拒否。IR 命令、スナップショットでの再構成、FLOAD/ASTORE の追跡が要り、規模が大きい。

## 配列: index_of / contains の型別走査、reverse の型別入れ替え (採用)
H 系。`am_index_of` は全要素を `value_eq(array_get(...))`(1 要素 約 35 命令)で比較していた。
int 配列 x int のキー、float 配列 x float のキーは 8 バイト payload の直接比較、boxed 配列 x 文字列は ポインタ → 長さ → ハッシュ → memcmp。それ以外(int と float の混在、型違い)は従来の `value_eq`。
`am_reverse` は 1 要素ごとの memcpy x3 をやめ、packed は int64、boxed は SpValue の直接スワップ(要素は配列内にとどまるので書き込みバリアは不要)。
micro: arr_index_of 35461 -> 3934 命令/1000 要素 (1494 -> 222 ns、LuaJIT 514 ns の 0.43 倍)、arr_reverse 27184 -> 4648 (1133 -> 367 ns、0.70 倍)。
tests 686 pass(3 モード)、新規 array_index_of_reverse.sp(packed int/float、文字列、混在、空、int と float の相互一致 `[3,..].index_of(3.0)`、1001 要素、GC_STRESS 一致)。

## 領域 JIT: `has(table, key)` を専用ヘルパー `jh_has` で (採用)
`has` は "call of a builtin" で拒否され、ループごとインタプリタで `n_has` → `table_get` を通っていた(1 回 約 420 命令)。
`emit_nat_h(..., TY_BOOL, jh_has)`: テーブル + 文字列(小テーブルはポインタ走査 → `table_find_sstr`)または int キーを直接引き、他の型・非テーブルはインタプリタへ(エラーはそちらが報告)。
micro tbl_has_key: 423 -> 82 命令 (27.7 -> 4.1 ns)。hk.sp (20 万回) 85.3M -> 16.9M。他ベンチの命令数は不変。tests 686 pass(3 モード)、table_strkey_jit_inline.sp に has() と不在キー参照のケース追加。
不採用: `jh_getidx` の小テーブル走査を 1 パス化(ポインタ + 長さ/ハッシュ/memcmp を同時に)。不在キーの参照は 37.7M -> 24.1M (-36 %) になったが、knuc +1.6 %、wordfreq +0.8 %(内容は同じでもポインタが違うキーが多く、`key_bytes_eq` の短文字列比較を使う `table_find_sstr` より memcmp 呼び出しの方が遅い)。2 パス目だけインライン化する版も knuc +0.9 %。元の「ポインタ走査 → table_find_sstr」に戻した。

## D: literal default arguments (adopted)

`func f(x, y = 10)` called as `f(i)` ran the default prologue in the interpreter and kept the callee out of compiled code (units required full arity).
`proto_const_defaults` recognises prologues whose every default is a single literal (SMALLINT/CONST/NIL/TRUE/FALSE + STORE_LOCAL) and caches the values in `Proto.defk`.
The interpreter call stores them directly and enters at the body (`default_pcs[ndefaults]`); `jit_call_hot` compiles such functions as units starting at the body; the JIT `do_call` materialises the missing defaults after its exit point and uses the ordinary unit call.
`call_default_arg` loop (200k calls): 90.1M -> 11.2M instructions. fib/sc unchanged. Tests: call_default_literal_jit. Non-literal defaults, rest parameters and self-calls keep the old path.
Remaining in D: varargs (`call_varargs`), spread (`call_spread`).

## D: rest-parameter array built with array_from (adopted)

The call path built the rest array with vm_new_array + one array_push per extra argument. `array_from` fills it in one pass (packed when the types agree).
`call_varargs` loop (200k calls, 3 extra args): 191.7M -> 164.5M instructions (-14%). Still ~820 instr/call: the callee has no compiled unit (rest functions stay on the interpreter call path), so the remaining cost is the generic call plus the allocation.
Not done: units for rest functions, and `call_spread` (~480 instr/call, generic CALL_SPREAD path). Both need a JIT-side call form; left for later.

## C: starts_with / ends_with / contains / find(one argument) as dedicated JIT helpers (adopted)

These INVOKEs went through jh_strmethod -> jh_nat -> the library method (argument checks, error plumbing) and produced an untyped result.
Dedicated helpers (`jh_sstarts/jh_sends/jh_scontains/jh_sfind`) check both operands are strings (else the interpreter repeats the call and reports the error), do the compare inline, and the result is typed BOOL/INT so the following branch needs no tag test.
200k-iteration loop on a 30-byte string: contains 55.3M -> 41.9M instructions (-24%; the remainder is find_bytes), starts_with 30.9M -> 17.5M (-43%). Test: str_search_jit.

## A/C rest: tbl_get_miss and str_to_int (adopted)

- `jh_getidx`: after the pointer scan fails on a tiny index-less table (<=4 entries) and the key is hashed, one pass over the entries rules out a hit when every string entry has a hash that differs (or a different length); only a candidate or an unhashed key goes to `table_find_sstr`. Miss loop (200k): 37.7M -> 27.9M (-26%). knuc 1185.98M -> 1184.32M, wordfreq 773.75M -> 772.75M (no regression; the earlier rejected variant ran on every lookup, this one only after the pointer scan missed).
- `parse_int_text`: fast path for an optional '-' and 1..18 plain decimal digits; everything else (prefixes, '_', overflow range, errors) takes the general path. `to_int("12345")` loop: 51.0M -> 35.8M (-30%). Test: str_to_int_fast.

## C: for-in over s.codepoints() in compiled loops (adopted)

The region compiler refused `for c in s.codepoints()` ("for-in over a non-array"), so the loop ran in the interpreter (~220 instr per element).
`jh_cpnext` (stepped through the existing ST_tnext stencil) handles exactly the codepoints iterator class: ASCII bytes are returned without decoding, other bytes go through the class's own `next`; a different class, a wrong variable count or a non-iterator leaves for the interpreter, which reports as before. The iterator cannot fail and runs no Sprint code.
20-char string x 20000: 79.7M -> 42.2M instructions (-47%). Test: str_codepoints_jit. Remaining cost is the helper call per element (~50 instr in the helper itself).

## A rest: integer delete, in-place compaction, float keys (adopted)

- `t[k] = nil` with an integer key in compiled code: `table_delete_int` (one search, no generic key dispatch). `t_rebuild` with an unchanged capacity and only dead entries compacts the entries and refills the index in place (no malloc/free), and re-hashes integer keys directly. `tbl_insert_delete` (200k): 79.9M -> 68.3M (-14.5%).
- Float keys (`t[x + 0.5] = v`, reads too) made the compiled SET_INDEX/GET_INDEX leave for the interpreter on every trip; the helpers now take them (NaN still leaves, so the interpreter reports it; an integral float becomes the int key as before). `tbl_float_key` (200k): 91.7M -> 55.5M (-39%). The remaining cost is the generic `t_find`/`hash_value` for floats.
- `tbl_int_set_sparse` (218 instr/trip) is dominated by growth of a 100k-key table (rehash, cache misses); nothing cheap found, left alone.
- Regression check: with the float branches inline in jh_getidx/jh_setidx knuc went 1184.3M -> 1192.3M (+0.7%) and wordfreq +0.4%; moving them into noinline helpers (jh_getfloat/jh_setfloat) gives knuc 1182.2M, wordfreq 771.7M (both slightly below the base). The integer-key rehash shortcut in t_idx_insert measured nothing and was dropped. Test: table_churn_float_jit.

## Array methods in compiled loops (adopted)

Measured with callgrind on all 130 micros (share of instructions executed inside the interpreter loop): median ~0%; only 10 are above 30%, all of them loops the region compiler refuses (try, spread/varargs, coroutines, closure creation, and array methods other than `append`).
`a.pop()` and `b.insert(0, x)` made the whole loop fall back ("invoke: nonmodule arity"). Now:
- `jh_apop`: pops in place (an empty array leaves for the interpreter, which raises). `arr_append_pop` (300k trips): 128.3M -> 25.1M (-80%).
- `jh_arrmethod` for the array methods that run no Sprint code (insert, remove_at, clear, capacity, slice, copy, index_of, contains, reverse, reserve, extend; callbacks such as map/each/sort/join are excluded): re-checks the receiver, runs the collector if due, calls the library method; an error leaves for the interpreter, which repeats the call and raises. `arr_insert_front`: 186.9M -> 85.0M (-55%). arr_reverse -6.8%, arr_index_of -6.2%, arr_extend_copy -1.0%, arr_slice unchanged; knuc/wordfreq unchanged.
Test: array_pop_jit. Still refused (next): `try` (op 0x69), closure creation (op 0x12), coroutine ops, for-in over a coroutine.

## try blocks in compiled loops (adopted)

`try` made the whole loop fall back (op 0x69/0x6a unsupported). TRY_BEGIN / TRY_END now compile to a helper each (`jh_try_begin` pushes the Handler exactly as the interpreter does, with the operand-stack top as `sp` and the catch target as a code offset; `jh_try_end` pops it). The catch code is never compiled: it is reached only when the interpreter unwinds to the handler after an error left compiled code, and the loop is re-entered at its next back-edge.
A unit containing a `try` refuses `return` (the interpreter's RETURN pops the frame's handlers; compiled returns do not). Loop regions leave for the interpreter at a return anyway.
User-code calls inside the try are allowed (follow-up): compiled calls are nested native calls over the Frame array, and any error leaves compiled code through an exit that drops the native stack and continues the interpreter on the innermost Frame, so unwinding to the handler uses the same Frame/Handler records as always (the first version refused these calls out of caution; the tests show no difference from the interpreter, also with SPRINT_JIT_THRESHOLD=1 over the whole suite).
`try_nothrow` (300k trips): 55.6M -> 21.7M (-61%). knuc/wordfreq unchanged. Test: try_jit (division by zero, index errors, nested try, break/continue inside try, an error raised in a catch, a try around a user call that stays interpreted).
Next: allow user-code calls inside try (needs the callee-error path to unwind through compiled frames), closure creation (op 0x12), coroutines.

## Closures and captured locals in compiled loops (adopted)

MAKE_CELL (0x12), LOAD_CELL, STORE_CELL and CLOSURE made any loop that creates a closure or touches a captured local fall back. Each is now one helper on the interpreter's own slots (the stack is published first; MAKE_CELL and CLOSURE run the collector when due; a malformed cell or upvalue leaves for the interpreter, which reports it; refused inside inlined calls).
Closure objects with up to 64 upvalues keep the upvalue pointers in their own block (`Obj.icap` = count; one allocation instead of two; the GC sweep returns such blocks, and functions without upvalues, straight to the pool).
`closure_create` (300k): 285.3M -> 118.4M (-58%); `esc_closure`: 380.9M -> 151.4M (-60%). knuc 1182.5M, wordfreq 771.9M (unchanged). Test: closure_jit (loop-variable capture, shared mutable capture, nested closures, >3 upvalues, 50k closures with GC, closures inside try). The sanitizer run (`make test-san`) was still going when this was committed.
Next: coroutine ops and for-in over a coroutine.

## to_int helper and BridgeCell ownership (adopted)

- `jh_toint` (int passes, in-range float truncates, string parses with `sp_parse_int_text`; everything else and every error leaves for the interpreter): `to_int("12345")` loop 35.8M -> 29.8M (-17%).
- The sanitizer suite (`make test-san`) failed 51 tests before this work, all from one LeakSanitizer report: the re-entry cells of traced inner loops (`BridgeCell`, calloc'd in `walk`, once per fixpoint round) were never freed. They are now owned by the compile (`bridge_cell_new`) and handed to the region, which frees them in `region_reset` / `region_free`.

## Binary size (adopted)

- Bundled stdlib sources are LZ4-compressed at build time (`tools/embedsrc.c`) and unpacked on first import (`bundled_unpack`, bounds-checked): embedded data 729KB.
- Stencil tables (`jst_code/jst_rel/jst_tab`) were duplicated in every TU that included stencils.h; now declared `extern` with one definition (`JST_DEFINE` in jit.c).
- `make min` writes `build/sprint-min` (stripped). Unstripped 5.79MB -> 5.19MB; stripped 2.115MB -> 1.505MB.
- Tried and rejected: `-ffunction-sections -Wl,--gc-sections` (~25KB only). knuc 1182.5M instr (unchanged), 710 tests, gc-stress and embed pass.
- Left: `font_ja_bits` (120KB) could be compressed.

## call_spread in compiled code (adopted)

- `f(x, ...arr)` of a function known when compiled (no rest/defaults, `junit` present): `jh_spread` checks the callee, the array type, `len == nparams - nb`, and every guard of the `ucall_k` stencil that follows (tick, frame limit, stack need), then copies the elements into the argument slots; a failed check leaves for the interpreter, which repeats the instruction. The checks come first because the first element overwrites the array's slot, so a later exit could not be repeated.
- `f3(...a3)` loop 486M -> 202M instructions per 1M calls (-58%). knuc 1182.5M, wordfreq 771.9M (unchanged). 713 tests, gc-stress pass.

## call_varargs in compiled code (adopted)

- Functions with a rest parameter (no defaults) now get a unit (`jit_call_hot`), and the interpreter enters it when `nargs >= nparams` (the rest array and nil locals are built first, as for a plain call).
- Calls from compiled code to a known rest function: `jh_mkrest` (callee check, the same pre-checks as `jh_spread`, GC check, `array_from` into the first extra slot), then an ordinary `ucall_k` with `nparams + 1` arguments.
- `va(i, 1, 2)` loop 813.8M -> 369.0M instructions per 1M calls (-55%). knuc 1182.5M, wordfreq 771.9M (unchanged); 716 tests also with `SPRINT_JIT_THRESHOLD=1`, gc-stress pass.
- Left: the remaining ~340 instructions per call are the array allocation and its collection.

## Literal allocation (adopted) and the remaining slow spots (analysed, not changed)

- Table literals whose keys are distinct constant strings / integers (checked when compiled) skip the duplicate scan (`table_init_distinct`, flag 0x10000 in the helper's count): `tbl_new_small` 396 -> 306 instructions per trip (-23%).
- `array_from` builds literals of up to 4 elements in one step (header zeroed, elements written once, no `vm_new_array` layer): `arr_new_small` 276 -> 240 (-13%), `esc_array3` -10%.
- knuc 1182.5M, wordfreq 771.9M (unchanged); 717 tests, gc-stress pass.
- `tbl_int_set_sparse`: compiled code is ~70 instructions per store (inline hash probe, which already overwrites existing integer entries); with 1003 keys (cache resident) it costs 4.2 ns/op, with 100003 keys 20 ns/op. The difference is cache misses (index 1MB + 32-byte entries 3.2MB, two dependent misses per store, where Lua's array part has one in 1.6MB). Closing it needs a dense-integer array part, which conflicts with insertion-ordered iteration. Not done.
- Allocation sinking of array/table literals (F): the trace IR can sink instances (`NEWINST`, exits re-materialise them) but not arrays/tables; `NEW_ARRAY` is rejected by the path builder (0x44). Doing it needs a virtual-array object kind in the path builder plus exit materialisation in the backend; a larger project than the helper-level trimming above. Not done.
- Recursion (E): unchanged from the earlier analysis (~72 instructions per compiled self-call, near the floor of the Frame design).

## Sunk array literals in the trace JIT (adopted)

- `OP_NEW_ARRAY` (1-8 integer / float / bool elements) is no longer a reason to reject a trace: the literal becomes a virtual value (`NEWINST` with the top bit of `imm` set, marked virtual, so no code and no register) whose elements are SSA values. `a[k]` at a constant index in range is the element itself, `len(a)` is a constant, and the literal may sit in a body-local slot (a slot the trace does not read before writing; dead at the loop header, as for every other value). Anything else that uses it (a variable index, a store into it, a call, a member access, a loop-carried slot) keeps it from being sunk: the builder fails the trace, and a final scan over the IR rejects any instruction that still names the virtual array. Exits restore the loop-top state from PHIs and parameters, so no exit ever needs the array.
- `arr_new_small` (`let a = [i, i, i]; acc += a[1]`): 1199M -> 45.8M instructions per 5M trips (-96%); an array returned by an inlined callee and read in the caller is sunk too (`through_calls` in `tests/cases/lang/sunk_array_jit.sp`).
- knuc 1182.5M, wordfreq 771.9M (unchanged); 722 tests, `test-trace-jit`, `test-trace-ir`, gc-stress pass.
- Limits: slots that `trace_dead_slots` cannot prove dead at the header (e.g. in a function with try/catch around the loop, or a variable declared outside the loop) are not sunk; elements must be numeric or bool; table literals are not sunk (string keys need string constants in the trace IR, which has none).

## Sunk table literals in the trace JIT (adopted)

- `OP_NEW_TABLE` with 1-8 distinct constant string keys and numeric / bool values is sunk like an array literal (`VObj.arr == 2`, `NEWINST` with bit 62 set). A string constant is an integer-0 placeholder that remembers its `SString` (`skey[]`); `t["k"]` on a sunk table finds the key by content and yields the value, `len(t)` is a constant. A placeholder that any instruction still names (a read of a real table with a string key, string arithmetic, ...) fails the trace, so real tables and strings are never mis-traced.
- `tbl_new_small` (`let t = {"a": i, "b": 2}; acc += t["a"]`): 1530M -> 45.8M instructions per 5M trips (-97%). knuc 1182.6M, wordfreq 771.8M (unchanged); 725 tests, `test-trace-jit`, `test-trace-ir`, gc-stress pass.
- Same limits as sunk arrays (the literal must sit in a slot the trace proves dead at the loop header; no stores into it, no escapes). New test: `tests/cases/lang/sunk_table_jit.sp`.

## Dead-slot analysis with try/catch (measured, not changed)

`trace_dead_slots` gives up on functions containing try / defer. Counted over all 114 programs in `tools/bench` (a temporary message when the analysis failed for a traced loop): zero failures. Teaching it about handler edges would change nothing measurable there, so it is left as is.

## sort with a comparison function (adopted)

- `array.sort(cmp)` called the comparator through the generic `vm_call` (96 instructions of its own per compare); it now uses `vm_call_prepped` (callee checked once): `arr_sort_cmp` 679M -> 615M (-9.5%).
- When the array holds only ints and the comparator is a leaf integer predicate (`func(x, y): x > y`, compiled by `jit_leaf_compile`), the same merge sort runs on plain ints and calls the compiled predicate directly; a call the predicate cannot answer (overflow) abandons that attempt and the general path sorts as before (the predicate has no side effects, so the result is the same): 615M -> 104M (-83% in total, 6.5x). Test: `tests/cases/lang/sort_leaf_cmp.sp` (stability, overflow, non-int arrays, erroring comparator; identical with `--no-jit`).
- knuc 1182.6M, wordfreq 772.0M (unchanged); 728 tests, gc-stress pass.
- Re-measured the 130 micros afterwards (ns per trip, Sprint only; luajit is not installed here). What is left is spread thin: HOF callbacks 3-7 ns per element (`arr_each_closure` 110 instructions per call, `arr_reduce` 57), `tbl_for_in` 5 ns per entry, `recursion_fib` 4 ns per call, `try_throw` 0.6 us, coroutines 0.15 us per switch; no single spot above ~3x LuaJIT remains by estimate.

## extend with packed arrays, table iteration step (adopted)

- `a.extend(b)` where both arrays are packed with the same element type copies the elements in one `memcpy` (it pushed them one by one, 34 instructions each): `arr_extend_copy` 1076M -> 72M (-93%). Test: `tests/cases/lang/array_extend_fast.sp` (self-extend, float / bool / mixed / string / empty receivers).
- `jh_tnext` (the compiled `for k, v in table` step) walks the entry array itself instead of going through `table_next` with two temporaries: `tbl_for_in` 1955M -> 1275M (-35%). knuc 1180.2M (-0.2%), wordfreq 771.9M; 731 tests, gc-stress pass.
- HOF callbacks (`each`, `reduce`, `map`): profiled, all time is in compiled code (the `_hof` loop and the lambda, ~55 instructions per call each), i.e. the Frame-based call floor noted under E; nothing to trim in C.

## Calls of pure recursive functions from compiled code (adopted)

- A function the pure compiler (`jit_pure.c`: self-recursive integer arithmetic, no frames) has accepted was only entered natively from the interpreter's CALL. A compiled call site to such a function now calls `jh_pure` (callee check, one tick, `jit_pure_enter`); a refusal (non-int argument, budget, overflow) leaves for the interpreter, which repeats the call. `recursion_fib` 533M -> 144M instructions (-73%), `recursion_deep` 302M -> 81M (-73%), `tools/bench/ackermann.sp` -4%. knuc / wordfreq unchanged; 732 tests, gc-stress pass. Test: `tests/cases/lang/pure_call_jit.sp`.

## 採用: インタプリタの整数キー表 GET_INDEX/SET_INDEX の近道 + 読み位置ヒント (2026-12-08)
`GET_INDEX`(table, int)は `get_index`→`table_get` を経由せず `table_find_int` を直接呼び、欠落キーは nil。
`SET_INDEX`(table, int, 非 nil)は既存キーの上書きだけ近道で、`vm->ihint`(直前の整数キー読みで見つけたエントリ位置)をまず試す。
キーをエントリ側で再確認するので、別テーブル・削除・リビルドの後でも安全(tests/cases/lang/table_int_hint.sp)。
結果(`--no-jit`): hashint 命令数 1857M→1714M (-7.7%)、histo wall -2〜3%(2 回とも)、hashint wall は不変(メモリ待ち律速)。他ベンチの命令数は同一。
調査: 全 105 ベンチの実行バイトコード頻度は LOAD_LOCAL 16.6%、LOAD_MODULE 8.8%、Q_JUMP_RN 4.7%、STORE_LOCAL 3.9%、CALL 3.3%。
計測用に `SP_OPSTAT`(`opstat_note` を外部で定義する)の足場がある。

## 採用: インタプリタの float 同士の比較 (< <= > >=) の近道 (2026-12-08)
`OP_LT/LE/GT/GE` で両辺が float のとき `compare()`/`num_cmp()` を呼ばず IEEE 比較を直接行う(NaN は全部 false で、従来の unordered 結果と同じ。tests/cases/lang/float_compare_nan.sp)。
`--no-jit` の wall(交互 best-of-9、直前版比): minmax -17.7%、mandel -13.7%、nbody_obj -6.3%、mathfn は不変。minmax の命令数 3116M→2462M (-21%)。
融合命令(`Q_LLI_*` など)は float で毎回 deopt して非融合の命令列に戻る。float 用の融合形(LOAD_LOCAL, LOAD_LOCAL, 比較/算術)は未実装で、次の候補。

## 棄却: 整数キー表の近道を noinline 関数へ出す / `-falign-labels=16|32|64` (2026-12-08)
整数キー表の近道を入れると命令数は同一のまま oop_field +19%、nqueens_bits +5% と配置だけで遅くなる(float 比較の追加で戻った)。
対策として (1) 近道を `noinline` 関数へ出す: 配置は直らず(oop_field +11%)hashint の命令数が +4%。(2) `-falign-labels`: 16/32/64 は
ベンチごとに ±10% 以上、向きがばらばら。全 104 本の交互比較(n=5、基準版比)で labels=32 は geomean -0.9% だが floyd +73%、tblit +28%、oopv_ctor +29%、matmul -30% と
幅が大きく、効果とみなせない。どちらも不採用。配置の影響は 1 本の実測では判断できない: 判断は全ベンチの交互比較(/tmp/aball.py 相当)で行う。

## 試作・棄却: Wasm3 / Deegen 方式の命令ごとの関数 + 末尾呼び出し (2026-12-08)
パッチ: `docs/design/spikes/tailcall-handlers.patch`(`patch -p1`、clang の `musttail` 必須、`-DSP_TC` と `CC=clang-18`)。
内容: ホットな 23 命令(LOAD/STORE_LOCAL、CONST、SMALLINT、ADD/SUB/MUL、比較 4 種、JUMP 系 3 種、Q_LLL_*、Q_*_L、Q_LLI_*)だけを
別関数のハンドラにし(状態は引数レジスタ、次の命令は `musttail`)、未対応の命令や型は「その命令の pc と sp を返して」今のループに戻す。
`SPRINT_TC=0` で無効化できる。結果(`--no-jit`、clang-18、交互 median n=7、同一バイナリで TC=0 と TC=1 を比較):
- mandel 3.59→2.99 s (-17%、clang 基準版比 -8%): ホット命令だけが続くコードでは効く。
- nbody_obj +44%、fannkuch +28%、sieve +9%(基準版比 +31%、+32%、+29%): 非ホット命令(GET_INDEX、メンバ参照、呼び出し)と交互になると、
  切り替え(関数呼び出しと復帰、`vm->ileft` の出し入れ)で悪化する。loop(融合命令 1 個)も +12%。
- 同じソースで TC を無効にしたバイナリも clang 基準版より +3〜18% 遅く、巨大関数の配置の揺れは別の形で残る。
結論: 混在コードで勝つには全 180 命令をハンドラ化(ループ全体の書き直し + JIT フック、例外巻き戻し、`TICK`、`SYNC` の作り直し)が前提で、
そこまでの効果は未確認。gcc 13 では `musttail` が使えず clang 専用になる。現状では採用しない。

## 採用: 呼び出しのフレーム書き込みを減らす (2026-12-08)
- 通常フレーム(FK_NORMAL)の `Frame.uev`(16 B)を書かない。`uev` は FK_DEFER_UNWIND と FK_CTOR のフレームでしか読まれないので、GC のマーク(`mark_exec`、`exec_children`)をその 2 種に限った。
  インタプリタの `OP_CALL` 高速パスと、JIT の `ucall_s0` / `UCK_BODY` から 2 ストアを削除。
- JIT の呼び出しのフレーム数チェックを `nframes` の読み込み + `jit_fmax` との比較から、`r15`(現在のフレーム)と `vm->jit_flim`(= `&frames[jit_fmax - 1]`)のポインタ比較 1 回に。
  `inc ecx; mov nframes` は `incl nframes`。`jit_flim` は `jit_fmax` と同じ箇所で更新(`jit_site`、`jit_run`)。VM 構造体のレイアウトが変わるので `make jit-regen` と
  `make jit-regen-a64 ZIG="python3 -m ziglang"`(qemu-user と libc6-arm64-cross が要る)で `layout*.h` と `stencils*.h` を再生成済み。
- 結果: hanoi(JIT 有り)命令数 5134M→4933M (-3.9%)、wall -3.7%(n=15 交互)。`--no-jit` fib 命令数 -1.5%、hanoi wall -7.5% min。他は有意差なし。
- 確認: 通常/`SPRINT_JIT=0`/`SPRINT_JIT_THRESHOLD=1` で 753 件、arm64(qemu)340 件、defer/class/err 系を `SPRINT_GC_STRESS=1` で JIT 有無とも差分なし。
- 調査: 呼び出し 1 回の内訳は、hanoi(JIT)で約 100 命令: 引数コピー約 20(16 B スロットを 8 B×2 で 4 命令/個)、ガード約 18、フレーム書き込み約 14。
  引き継ぎ文書の「呼び出し 20〜40% 減」という見積もりはこの構造のままでは届かず、今回の削減は 1 呼び出しあたり約 4 命令。
  次の候補: 引数コピーを式の結果から直接スロットへ(コピーを消す)、`ILEFT` の cmp + dec の統合、`kind`/`dbase` を 1 ストアに。

## arm64 移植メモ (2026-12-08)
arm64 の領域 JIT ステンシルは x86 の 221 個のうち 98 個から始め、`f2i iabs imax imin slen hget_sk hset_sk hget_ti hset_ti` を移植した。
抜けているステンシルがあっても、その命令を含む領域は「stencil not available」でコンパイルされずインタプリタで動くだけで、結果は変わらない。
`jit.c` の生成側が `#if SP_JIT_X86` で囲まれていた箇所のうち、ステンシルが揃った 5 箇所(abs/min/max、文字列 len、`to_int`、文字列キー/整数キーの表読み書き)を arm64 でも有効にした。
検証は qemu-user(`QEMU_LD_PREFIX=/usr/aarch64-linux-gnu qemu-aarch64 build/sprint-a64 ...`)で、`tools/arm64/test.sh` はバイナリを直接実行する前提なので `sed` で qemu 経由に差し替えて使う。
再生成は `make jit-regen-a64 ZIG="python3 -m ziglang"`。qemu では速度を測れないので、arm64 の性能は未測定(実機が必要)。

## AArch64 status (2026-12-08, stage 2)

Region JIT: stencil-based, compiles everything the x86-64 region compiler compiles except where an x86-only raw-emit path is hit (those
regions fall back to the interpreter; none show up across tests/cases/{jit,lang,class,syntax,stdlib} with `SPRINT_JIT_DEBUG=1`).
Done in this stage:
- comparisons used as values: `a64_icmpv_*` (six int conditions) and `a64_fcmpv_*` (`mi/ls/gt/ge` and their inverses, so `not (a < b)` is
  right for NaN); the x86 path used register temporaries, which do not exist on arm64 (`reg_on` is x86-only).
- calls: the generic `ucall_s` / `ucall_k` stencils replace the `*_f1..f8` unrolled-fill variants; no rbp pinning (`pick_pin` is x86-only),
  so the `*_p` stencils are never emitted.
- leaf functions: `jit_leaf_compile` for expression leaves (straight-line `+ - * == != < <= > >=`, `and`/`or`, forward jumps, overflow
  redo) in `jit_pure_a64.c`, called through `leaf1..3`. Loop leaves (`leaf_compile_loop`) are not ported.
Not done: TraceJIT (`tr_*`, jit_trace.c) and its bridges (`htrace`), `gcls_mod`, loop leaves. Everything is verified under qemu-user only
(`make test-arm64`); native arm64 performance has not been measured.

## AArch64 TraceJIT status (2026-12-08)
- The trace lowering in `jit_trace.c` is shared with x86; `src/runtime/jit/trace_a64.inc` is the AArch64 "atom" layer. It translates the x86 register numbers and condition nibbles the lowering passes, and tracks whether the last flag-setting instruction was an overflow check or a float compare so that jo/jb/ja map to the right condition. Enable with `-DSP_A64_TRACE` (the Makefile default for `make arm64`).
- Ported: integer/float ALU, comparisons, guards, divisions, array/field/instance access, pending array stores (including pop, append and table writes through helpers), string byte loads, leaf-function calls, GC poll, instance allocation (`ta_new_inst*`), helper calls (`ta_ccall`).
- Atoms that are not ported are generated failing stubs (`trace_a64_stubs.inc`), so such a loop is simply not trace-compiled and runs in the region JIT or the interpreter.
- Over `tests/cases/jit` + `tests/cases/lang`, all 528 traces that compile on x86 also compile on arm64 (qemu). `make test-arm64` passes 352/352, and the jit tests are clean under `SPRINT_GC_STRESS=1`.
- Side traces and links already compile on arm64 with the same counts as x86 in `jit_trace_side` (8) and `jit_trace_cache` (32).
- Inline `table[int]` probes (read and in-place write) and the in-capacity array append are emitted inline (`ta_tget_i`, `ta_tset_i`, `ta_append_inline`); the C helpers handle the slow cases. The `htrace` bridge from region code (loop traces entered from region-JIT code) is ported. Native arm64 performance has not been measured.
- The arm64 loop-leaf compiler (`leaf_compile_loop` in `jit_pure_a64.c`, the counterpart of the x86 one) compiles small integer functions with loops (gcd, popcount, collatz ...) as native leaves, so traces call them instead of inlining them. With it, the trace-compile counts over the jit and lang tests match x86 exactly (`jit_leaf_loop.sp` and `jit_leaf_loop_a64.sp` cover it).

## AArch64 region-JIT register temporaries (2026-12-08)
- The region JIT's register path (`c->reg_on`: typed values, locals mirrors, upvalue mirrors, fused compare+branch, typed-array access) is no longer x86-only. `src/runtime/jit/raw_a64.inc` implements the raw-code primitives `x_mem`, `x_rr`, `x_jx`, `x_jt`, `x_movi`, ... for AArch64: each x86 opcode form the handlers use is translated to the equivalent instruction(s), x86 register numbers are mapped (pool rsi rdi r8..r11 -> x24..x29, xmm1..7 -> d8..d14, scratch rax rcx rdx -> x0..x2), and condition codes are mapped by the flag state (`c->afl`: `I` integer, `M` imul overflow via smulh, `F` fcmp where unordered keeps the x86 meaning).
- The stencil prologues save x27/x28 and d8..d15 (frame 160 bytes) because the pool lives in callee-saved registers the stencils never touch. `SPRINT_JIT_REGS=0` switches the path off. The pinned-local (rbp) path stays x86-only.
- Checked with qemu: `make test-arm64` 354/354 (incl. threshold-1 runs) and every `tools/bench` output equal to the x86 build; under qemu the register path cuts run time by 10-30% on counters, blur, tmatmul, mandel, fft.

## Interpreter dispatch statistics and fusion (2026-12-08)
- `tools/opstat/build.sh` builds `build/sprint-opstat`, an interpreter that counts executed opcodes and consecutive pairs / triples (`SPRINT_OPSTAT_TOP=n build/sprint-opstat run --no-jit file.sp`). Averaged over 112 benchmarks (`--no-jit`) the most frequent opcodes are LOAD_LOCAL 16%, LOAD_MODULE 8%, Q_JUMP_RN 4.5%, STORE_LOCAL 3.4%, CALL 3.1%; the most frequent pairs LOAD_LOCAL LOAD_LOCAL 4.0%, LOAD_MODULE LOAD_LOCAL 2.1%, Q_JUMP_RN LOAD_MODULE 2.0%, LOAD_LOCAL CALL 1.6%. No triple exceeds 0.7%.
- `OP_Q_LOAD2` (two plain local loads, one dispatch) took the first one: hanoi -20%, tak -8%, 0..4% elsewhere (x86, `--no-jit`). The remaining pairs are 1-2% each and several are already covered by fused forms, so further fusion gains stay around 1% per op; the interpreter's call path (about 200 instructions per fib call, six bytecodes) has no single hot spot left.
- Code that inspects bytecode after quickening must read `p->ocode` (class.c's constructor-shape analysis did not and broke when the second byte pattern changed).

## JIT coverage survey (x86, threshold 1)

Rejection reasons were aggregated over `tools/bench/*.sp` and `tests/cases`:

- Trace JIT: the most frequent unsupported bytecodes were CONCAT, TRY_BEGIN, MAKE_CELL, FOR_PREP, RANGE_PREP, NOT, CALL_SPREAD, YIELD, CLOSURE.
  `not cond` feeding a branch is now compiled (the guard is inverted; no IR node needed).
- Region JIT already handles NOT, CONCAT, RANGE_*/FOR_*; a loop nest whose outer trace is rejected still runs as one region.
- On the benchmark set the only frequent region failure is "inline: module variable" (an inline attempt of a non-class call, harmless).
  The remaining ones (class not analysed, member of a non-instance, nonmodule arity) occur in GUI code only.
- Not JIT-able by design: exceptions (TRY_BEGIN/THROW), coroutine switches (YIELD), I/O and impure natives.

- 領域JITの `hset_ti` で「直前の get が記録した lk_*」を使い 2 回目のプローブを省く実験（却下）: hashint は命令数 -5.3%（547M→518M）だが、実時間は 0.153→0.152 s（600011 キー）、0.037→0.037 s（4001 キー、キャッシュ内）で変化なし。ループ全体が 1 反復約 177 命令で、LuaJIT の約 2 倍。表操作のプローブではなく、領域 JIT がバイトコードごとにスロット（16 バイト値 + 型タグ検査）を介して動くことが支配的。直すには挿入・更新の両パスを 1 本のトレースに入れる必要がある（上の variant 降格の記録を参照）。

## 採用: 配列の別スロットの書き込み後の読み出し（トレース）

トレースの組み立ては「同じ反復で配列に書いた後の配列読み出し」を一律に拒否していた（`counts[0] += 3; counts[1] += 2` が領域 JIT に落ちる）。
配列要素の書き込みだけが原因（フィールド・upvalue・append・pop などの書き込みが無い）で、読み出しの添字も書き込みの添字も同じ配列の定数で、すべて異なるときは通す（`trace_const_i64`）。
結果: `counts[0] += 3; counts[1] += 2` のループ 24M 回 0.12→0.050 s、それを関数呼び出し越しにしたもの 0.15→0.050 s（LuaJIT 0.015 s）。
全 105 本の出力は一致、基準版との交互計測（best-of-7）で他のベンチに有意差なし。テスト: `tests/cases/jit/jit_array_disjoint.sp`（`--no-jit` の出力と一致、`SPRINT_JIT_THRESHOLD=1` でも一致）。
再帰呼び出しを含むループ（`f(n-1, counts)`）は "call nesting" で拒否されたままで、残りの差（hb: 0.13 s 対 LuaJIT 0.0125 s）はここにある。

## 採用: 同じ反復内の配列スロットの store→load 転送（トレース）

直前の項目に続けて、同じ配列・同じ定数添字（または同じ SSA 値）に書いた値を同じ反復内で読むとき、書いた値をそのまま使う（述語付きの書き込みと、型が配列の要素型と違う書き込みは対象外）。
`w[0] += 1; w[0] += 2; w[1] = w[0] * 2` のループ 24M 回: 0.18→0.046 s。105 本の出力は一致、交互計測で悪化なし。
試して捨てた案: トレースの関数入れ子の上限 3→7（再帰を含むループ `f(n-1, counts)` が通るようになるが、インライン展開で整数レジスタが足りずネイティブ化に失敗、効果なし）。

## 採用: 配列読み出しを未反映の書き込みと推測で非重複にする（トレース）

書き込みは反復の最後に行うので、同じ反復で書いた配列を読むときは「その書き込みが読むスロットを覆わない」ことだけが条件。
同じ配列の添字が両方定数で異なる場合は証明済み。それ以外は推測し、ガードを入れる: 別の配列値なら `neguard`（2 つの参照が異なること）、同じ配列で添字が違う値なら `icmp.ne` + deopt ガード（外れたらインタプリタが反復をやり直す）。
同じスロットと分かっている読み出し（添字が同じ SSA 値、または同じ定数）は従来どおり拒否する（転送できない型のとき）。
結果: 蝶形演算 1 段（`re[b] = re[jj] - xr; re[jj] += xr`、b = jj + half）の 400×16384 回 0.060→0.027 s（LuaJIT 0.023 s）。
`tests/cases/jit/jit_array_disjoint.sp` に、添字が重なる場合（`shift(sh, 0, 9)`）と同じ配列を 2 引数で渡す場合を追加（`--no-jit` と一致）。
fft/blur/ray のベンチ本体はこの変更では変わらない（拒否理由は別: fft はネストした `range`、ray は呼び出し、blur は 3 重ループ）。

## 却下: ray のホットループをトレースに通すための緩和（効果なし）

`ray` の内側ループ（`for s in spheres: t = s.hit(origin, d) ... if t > 0.0 and t < best: best = t; bs = s`）は「call did not enter a function」で拒否される。
実際の拒否位置は `Sphere.hit` の中の `math.sqrt(disc)`（インライン展開された関数の中、`lvl == 0` の条件）だった。この条件を外すと次の拒否に進む:
(1) `if bs != nil:`（参照の nil 比較）が述語付き条件ブロックの条件として使えない、(2) 回転数 4 の `for s in spheres` の記録で「for-in: no element to sample」。
float 比較を条件ブロックに許す緩和も試したが拒否位置は変わらなかった。いずれも ray の実時間は 0.52→0.55 s（ノイズ範囲）で、反映せず戻した。
ray を速くするには、(a) 参照の nil 比較を述語に使う、(b) 回転数の少ない内側ループの 0 回目の記録、(c) 述語ブロックの float 比較、の 3 つが揃う必要がある。

## 調査: fft の「降格が永続」は原因ではなかった（変更なし）

`demoted fft@122 (4096 entries ran 4093 iterations)` の @122 はバタフライではなく、ビット反転の `while m >= 1 and j >= m:`（1 回の入口で約 1 反復）。降格は正しく、`SPRINT_TRACE_MIN_ITERS=0`（降格なし）では fft の大きい段だけの版が 0.084→0.098 s と遅くなる。
バタフライの `for jj in range(half)`（@254）は半周期が大きい段ではトレースになっている（ir=62）。
fft の時間配分（開始サイズを変えて計測）: 全 17 段 0.184 s、size=64 から 0.098 s、size=1024 から 0.081 s。つまり半分近くは半周期 1〜32 の小さい段にあり、そこでは外側の `while k < n:` の本体に `for jj in range(half)` が入れ子になっていて、トレースは入れ子の `range`（OP_RANGE_PREP）を扱えず（`unsupported bytecode 0x62`）、領域 JIT で走る。
直すなら「入れ子の内側ループを、記録した回転数をガードして展開する」トレースの拡張が要る。降格の可逆化では効果が出ない。

## 却下: 「1 回転で抜けた最初の記録」を永久ブロックしない（fft のバタフライ @254）

fft のバタフライ `for jj in range(half)`（@254）は、最初の記録が半周期 1 の段に当たり、「1 回転で抜けて外側ループが戻ってきた記録」（`steps[i].pc < header`）になって `trace IR build rejected path`、そのまま永久に記録禁止になっていた。
この種の失敗（記録が対象ループの 1 反復になっていない）を「ループのせいではない」として、記録済み印（`seen`）を外して次の入口で再記録させる実験をした: @254 は大きい段で 62 命令のトレースになるが、
(1) 直後の 4096 入口の窓が小さい段（平均 4 反復 < 10）で降格される（永続）、(2) 失敗した再記録が 41 回走る。fft は 0.18 s のまま、serialize 0.072→0.168 s、csv 0.089→0.125 s、blur 0.055→0.071 s、tak 0.135→0.166 s と悪化したので戻した。
fft を LuaJIT に近づけるには、再記録ではなく、(a) 小さい回転数のループを入れ子ごと 1 本のトレースにする（外側 `while k < n` の本体に `for jj in range(half)` を回転数ガード付きで展開）、(b) 降格を可逆にして、後半の大きい段でトレースに戻す、の両方が要る。
