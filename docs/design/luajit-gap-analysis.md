# LuaJIT / LuaJIT Remake の高速化の仕組みと、Sprint に足りないもの(2026-12)

読んだソース: LuaJIT 2.1 (`github.com/LuaJIT/LuaJIT`、`src/` の `vm_x64.dasc`、`lj_record.c`、`lj_opt_*.c`、`lj_snap.c`、`lj_asm.c`、`lj_ffrecord.c`、`lj_jit.h`)、
LuaJIT Remake (`luajit-remake/luajit-remake` の `annotated/bytecodes/*.cpp`、README)。Sprint 側は `vm_loop.inc`、`trace_ir.c`、`jit_trace.c`、`jit.c` の該当箇所。
区分: 【確認】= ソースで読んで確認、【実測】= 今回 Sprint で計測、【推定】= 未測定の見積もり(採用前に perf-policy の条件で測る)。
LuaJIT 自体のビルドは今回できなかったため、LuaJIT 側の数値は新規測定なし(`tools/bench/all.py` の既存結果は `bench-luajit-gap.md` と `luajit-study.md`)。

## 1. LuaJIT のインタプリタが速い理由【確認】(命令数はハンドラのアセンブリを数えたもの)

| 仕組み | 内容(`vm_x64.dasc`) | Sprint との差 |
|---|---|---|
| 固定 32 ビット命令 + レジスタ VM | op 8 ビット、A 8 ビット、B/C または D(16 ビット)。デコードは `mov; movzx; movzx; add; shr; jmp [DISPATCH+OP*8]` の 6 命令(`ins_NEXT`、`vm_x64.dasc:210` 付近)。ディスパッチ表は専用レジスタ。 | Sprint は可変長バイト列のスタック VM。1 バイトコード当たり PUSH/POP の 16 バイトストアとロード、`rd16` の組み立てが入る。 |
| 8 バイト値(NaN タグ) | 1 値 = 1 ワード。コピー・比較・スタック帯域が半分。 | Sprint は 16 バイト `SpValue`。64 ビット整数を持てる利点と引き換えに、帯域・キャッシュが 2 倍。 |
| 呼び出しは約 10 命令(`ins_callt` 込みで数えた) | `BC_CALL`: 関数をロード、タグ比較、`lea BASE`、`mov [BASE-8], PC`、callee の `pc` をロード、デコード、ジャンプ。**フレームは 2 ワード**(関数 + 戻り PC/フレーム種別)。スタック余裕の検査と hotcall カウントは callee 側の `FUNCF` に 1 回だけ。 | Sprint の `OP_CALL` は callee 形状検査、`nframes < max_frames`、スタック端、`TICK()`(命令予算)、`cp->pure`、nil 埋めループ、**Frame 7 ストア**、`cp->junit`/`jcall` を毎回実行(`vm_loop.inc:581-640`)。【実測】`fib(27)` `--no-jit` で 1 呼び出し(本体込み)約 200 命令。 |
| 戻りも短い | `RET1`: 結果を `[BASE-8*2]` に 1 ストア、戻り PC の下位ビットで種別判定、`BASE` を引き、`KBASE` を再ロード、`ins_next`。 | Sprint の `OP_RETURN` は `fr->kind`、`nh`/handlers 検査、`sp` 再計算、`LOAD_FRAME`。 |
| 命令の複製ディスパッチ | 各ハンドラ末尾に `ins_next` を複製(分岐予測が命令ごとに独立)。コメントに「共通 1 箇所だと 10〜30% 遅い」。 | Sprint も computed goto(`dtab`)で同等。ただし配置に敏感(perf-policy)。 |
| 文字列キー参照は 8 命令 | `BC_TGETS`: `hmask & str->sid` でノード、キー比較、値ロード、nil 検査。**キャッシュ不要**(文字列はインターン済みでハッシュが `sid` に入っている)。 | Sprint の `T_TABLE` 文字列キーは `mc_get`(`(t,name)` ハッシュ表のキャッシュ)を経由し約 40 命令。`coroutine.status` のようなモジュール関数参照が毎回これを通る【実測: coro で 9.2%】。 |
| 組み込み関数 58 本をアセンブリで直実装 | `ffunc`: `math_sqrt/log`、`string_byte/sub/char`、`bit_*`、`type`、`next`、`ipairs_aux`、`pcall`、`coroutine_resume/yield/wrap_aux` など。C 呼び出し規約・引数配列の組み立てなしで動く。 | Sprint のネイティブは `nat->fn(vm, argc, argv, ret)`。呼び出しは巨大な `call_general` を通り、`append`/`pop`/HOF/文字列メソッドの判定が先に走る(`vm_loop.inc:650-760`)。 |
| ホットカウンタ | pc をハッシュした 2 バイトカウンタをループ命令/関数ヘッダで減算(`hotloop`/`hotcall`、1 ストア + 条件分岐)。 | Sprint は `TICK()` 予算と `jcall` を別々に持つ。 |

結論: LuaJIT の呼び出し・戻り・テーブル参照が速いのは、**フレームが小さく、検査が callee 側 1 箇所に集約され、値が 8 バイト**だから。
Sprint の差の大半は「1 バイトコード当たりの glue」と「フレーム/検査の数」で、個々のハンドラのアルゴリズムではない。

## 2. LuaJIT の JIT が速い理由【確認】

### 2.1 記録と構造
- **記録は関数呼び出し・戻りをまたいで続く**(`lj_record_call`/`lj_record_ret`、`framedepth`)。呼ばれた Lua 関数はトレースにインライン展開され、関数ごとの境界は IR に残らない。スナップショットがフレームを復元する。
- **再帰**: `LJ_TRLINK_UPREC/DOWNREC/TAILREC`(`lj_record.c:1000-1100`)。`callunroll=3`、`recunroll=2` で再帰を展開し、戻りは `IR_RETF` ガード(戻り先 pc を比較)で受ける。ackermann/hanoi/fib のような関数トレースはこれが本命。
- **STITCH**(`lj_ffrecord.c:110`)。トレース内で「記録できない C 関数」に当たったら、そこでトレースを終え、C 関数をインタプリタで実行し、直後(continuation `lj_cont_stitch`)から新しいトレースを始める。tokenize/knuc/hashint の「native call で記録停止」に直結する。
- **組み込み関数 80 本の記録関数**(`recff_*`)。`math.*`、`string.sub/byte/len/char`、`table.insert/concat`、`ipairs/pairs/next` などを **IR 命令/CALL ノードとして**表現する。STITCH は残りの副作用のある関数だけに使う。
- 継続トレース: ループ出口はただの guard 出口。出口がホットになると側トレースが始まり、**コンパイル済みループの先頭 op(`JFORL/JITERL/JLOOP`)に達したらその場で `LJ_TRLINK_ROOT` で終わる**(`rec_loop_jit`、`lj_record.c:662`)。
- パラメータ(`lj_jit.h:108`): `hotloop=56`、`hotexit=10`、`tryside=4`、`maxside=100`、`maxsnap=500`、`maxrecord=4000`、`loopunroll=15`。

### 2.2 最適化パイプライン
- **FOLD**(`lj_opt_fold.c`、2666 行): 命令を emit する度に、(op, 左オペランドの op, 右オペランドの op) をキーとした**ルール表**で定数畳み込み・代数簡約・再結合を行う。後処理ではなく**オンライン**。
- **CSE は命令種別ごとのチェーン**(`J->chain[op]`)。ガードも CSE の対象で、同じガードは 2 回目以降が消える。
- **FWD/DSE**(`lj_opt_mem.c`、1018 行): 配列/ハッシュ/フィールド/upvalue の load 転送、store 除去。別名解析はキー定数の違い・割り当て起点・テーブル別名で判定。ループをまたぐ転送は PHI 再結合(`t[i-1]`)で扱う。
- **LOOP パス**(`lj_opt_loop.c`): 記録した 1 反復分を、オペランドを置換しながら**もう一度 emit**する(copy-substitution)。1 回目が pre-roll、2 回目がループ本体になり、**不変なガード・算術・ロードは 2 回目の emit で CSE/FWD に食われて自然に消える**。コメント曰く従来の LICM は動的言語ではガードが制御依存を作るため効かない。
  この方式だと個別の「hoist パス」は不要で、すべての最適化がループをまたいで効く。
- **NARROW**(`lj_opt_narrow.c`): 数値を整数に狭める(for ループ添字、比較、`math.floor` 後)。**SINK**: 割り当て・store の sinking(エスケープしない `{x, y}`)。**SPLIT**: 64 ビットを 32 ビット対に分解(32 ビットホスト用)。
- **スナップショット**: 変更のあったスロットだけを持つ疎な形式。出口スタブは共有され、出口ごとのコードは小さい。
- **レジスタ割り当て**(`lj_asm.c`): IR を**後ろ向き**に走査して割り当て、遅延 spill、rematerialization(定数/アドレスの再生成)、`ra_rename` で PHI/出口の合流を合わせる。ループ内の reg 圧に強い。

## 3. LuaJIT Remake の追加の仕組み【確認】
- バイトコードをオペランド形状ごとに**特殊化して生成**(`call_bytecodes.cpp` は `numArgs` 0〜5 ごとに別バイトコード、`numArgs` を命令内の即値として扱える)。
- **遅い経路を `EnterSlowPath` で別関数化**。速い経路に必要なレジスタだけを持たせ、高速パスのコード量を最小にする(`CallOperationImpl`、`ArithmeticOperationImpl` の数値 2 引数経路が先頭)。
- 呼び出しは **in-place**(引数が既に callee フレームの位置にある)。Sprint の `cfv + 1` も同形で、ここは同じ。
- テーブルは**隠しクラス**(Structure)+ **サイトごとの IC**(バイトコードの直後のメタデータ)。`TableGetById` は構造 ID 比較 + スロット直読み。
- ベースライン JIT = **コピー&パッチのステンシル**(IC を命令内に書き換え)。DFG 層は作業中。GC は未実装。
- 結論: LJR の利点のうち Sprint がそのまま取れるのは「遅い経路の分離」と「サイトごとの IC」と「引数個数での特殊化」。8 バイト値・テイルコール・自動生成は費用対効果が悪い(`luajit-remake-study.md` と同じ結論)。

## 4. Sprint に足りないもの(根拠付き)

1. **呼び出し/戻りの重さ**【確認+実測】。上記のとおり callee 側 1 箇所の検査ではなく、毎回 8 個ほどの検査と 7 ストア。fib で 1 呼び出し約 200 命令。LuaJIT の呼び出し+戻りはハンドラを数えると 30 命令未満(LuaJIT 側の実測はしていない【推定】)。
   → ackermann 2.64、hanoi 1.86、oop 1.81。
2. **ネイティブ/組み込み呼び出しの経路が長い**【確認】。`GET_MEMBER`(約 40 命令)+ `call_general` の多段判定 + `SYNC`/`GCP` + 関数ポインタ呼び出し。LuaJIT は ffunc(asm)か IR の CALL。
   → coro 2.85(切り替えは 9% だけ【実測】)、tokenize 1.96、knuc 1.96、mathfn。
3. **トレース JIT の native 呼び出し対応**【確認】。記録が "call did not enter a function" で止まる。`jit_pure` の知識で一部の純粋ネイティブは扱えるが、STITCH も IR の CALL ノードも無い。
4. **再帰トレース無し**【確認】。関数入口を起点にするトレースが無く、再帰は `jit_pure`(整数のみ)か関数 JIT に頼る。
5. **最適化がバッチ式で、ループ最適化が個別の特殊パス**【確認: `trace_ir.c` に「loop-carried fields」「loop-carried array element」「loop-invariant array reads」「redundant bounds checks」「register pressure」が別々のパスとして存在、CSE も記録後の `tir_cse(ir, dup, rep)`】。LuaJIT の「オンライン FOLD+CSE+FWD と LOOP の再 emit」の組み合わせに比べ、(a) 不変ガードの巻き上げ、(b) 不変算術の巻き上げ、(c) ループ間転送が部分的。
   → fft 1.54、blur 1.50、nbody_obj 1.49、ray 1.44。
6. **レジスタ圧**: `regalloc.c` は 59 行。float 固定は `pin` で最大 3 個。LuaJIT は後ろ向き割り当てで pin 無しに数十値を扱う【確認(LuaJIT 側)/ 推定(Sprint 側の損失)】。
7. **値が 16 バイト**【確認】。`hashint`(60 万キー、キャッシュミス支配)は構造的に不利。エントリ 16B キー + 16B 値に対し LuaJIT は 8B + 8B + next。

## 5. Sprint が既に LuaJIT より有利な点(伸ばす方向)
- 64 ビット整数をそのまま持つ(LuaJIT は double + 32 ビット `bit.*`)。ビット演算系はトレースで追いつけば優位。
- 世代別 GC(LuaJIT は増分マーク&スイープ)。割り当て主体で有利(bintrees、gc_long)。
- 領域 JIT(関数・ループに依らず分岐込みでコンパイル)。LuaJIT のトレースは分岐が多い/NYI があると失敗するが、Sprint はそこをメソッド JIT でカバーできる。
- 既に全 105 本 geomean 0.79。遅れているのは約 13 本で、上の 1〜7 に分類できる。

## 6. LuaJIT を超えるための計画(利得は【推定】、採否は perf-policy の条件)

### 優先 A: 呼び出し・ネイティブ呼び出しの経路短縮(インタプリタ、小〜中工事)
1. `OP_CALL` の検査を callee 側へ寄せる: 「`cp->cfast == argc+2`」と「スタック余裕」を 1 比較に畳み、`nframes`/`ileft`/`stack_end` を 1 つの限界ポインタ(`vm->frame_limit`)に統合する。Frame のうち `kind/dbase/uev` は必要時のみ書く(nil 埋めは callee 側へ)。見込み: 呼び出し 20〜40% 減、fib/ackermann/hanoi で 10〜25%。
2. **ネイティブ呼び出しの quickening**: `OP_CALL` の callee が `nat` なら `OP_Q_CALL_NAT` に書き換え、`nat->fn` を直呼び(`call_general` を通さない)。引数チェックは `NativeDesc` の min/max を 1 比較に。モジュール関数参照(`coroutine.status` など)は `GET_MEMBER` を**サイトごとの IC**(命令に 2 バイト索引を足す、または `vm->sic` の拡張)に。見込み: coro 15〜25%、モジュール関数の多い系で数 %。
3. 上記を測ってから、`SYNC()`/`GCP()` を「GC/エラーに入りうるネイティブだけ」に限定する(純粋ネイティブの属性を `NativeDesc` に持たせる)。

### 優先 B: トレース JIT にネイティブ呼び出しを持ち込む(中工事)
1. 純粋ネイティブ(`len`、`math.*`、`s.slice`、`s.find`…)を IR の `CALL_PURE` ノードとして記録。CSE と DCE が効く(`jit_pure` の分類を流用)。
2. 副作用のあるネイティブには LuaJIT 式 STITCH: トレースをネイティブ呼び出しの手前で終え、インタプリタに戻し、直後に新しいトレースを開始する。`Trace.link_kind = STITCH` を足し、出口の snapshot が戻り先 pc を持つ。
3. 狙い: tokenize、knuc、hashint(キー生成部)。見込み 1.5〜2 倍(対象ベンチ)。

### 優先 C: ループ最適化をオンライン化する(大工事。まず小さく試す)
1. 完全移行の前に、現在の `tir_cse` を「ループ本体を 2 回 emit して 2 回目だけ CSE する」実験で代替できるか、1 本のベンチ(fft)で試す。ガード・算術・load の不変式が消えるか(命令数 -X%)を測る。
2. 効けば個別 hoist 群を段階的に置き換える。効かなければ `tir_cse` にガード CSE を足す小改良に留める。
3. 並行して: 後ろ向きレジスタ割り当て(rematerialization、遅延 spill)。`pin` の上限 3 個を外すだけでも float 配列系に効く可能性(要測定)。

### 優先 D: 再帰(大工事、A 次第で不要になるかもしれない)
- A の結果を見る。A で再帰呼び出しが 2/3 に縮めば、ackermann/hanoi の差は 2.6/1.9 から 1.8/1.3 付近まで落ちる(推定)。それでも足りなければ、関数入口起点のトレース + `RETF` ガードを導入する(LuaJIT の `DOWNREC/UPREC`)。

### 優先 E: メモリとキャッシュ(hashint 向け、中工事)
- 整数キー専用ハッシュ(キー 8B、値 16B を別配列に分けるか、タグだけ別バイト配列)。LuaJIT の 24B ノード(キー 8、値 8、next 4+パディング)に対し、キャッシュ当たり密度を上げる。

### やらないこと
8 バイト値化、全面レジスタ VM 化、32 ビットポインタ、テイルコールディスパッチ、LLVM ステンシル自動生成、全テーブルへの隠しクラス導入(`luajit-remake-study.md` と同じ理由)。

## 7. 先に測るべきこと(着手前)
- 上位 10 バイトコードの 1 回当たり命令数(callgrind の `--dump-instr=yes` を `OP_*` ラベルで集計)と、LuaJIT の同等バイトコードの命令数(`vm_x64.dasc` の該当ハンドラを数える)。差が最大のものから直す。
- coro: `GET_MEMBER`、`call_general`、`co_resume` の 1 呼び出し当たり命令数(今回は全体比のみ)。
- 呼び出し: 7 ストア・5 検査それぞれを外した場合の命令/wall(1 つずつ A/B)。
