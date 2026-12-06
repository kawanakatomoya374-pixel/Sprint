# 次セッションへの引き継ぎ(2026-12)

## 作業場所
- リポジトリ: `/home/user/Sprint`(GitHub `kawanakatomoya374-pixel/Sprint`)
- **ブランチ: `claude/sprint-sprintos-handoff-9lkfcb`**(最新 `0999bdd`、push 済み。PR は頼まれるまで作らない)
- 返答は日本語。`/home/user/claude-workspace` は参照のみ。`.claude/` はハーネスのディレクトリでコミットしない。
- コミット末尾に必ず:
  `Co-Authored-By: Claude Sonnet 5.5 <noreply@anthropic.com>` と `Claude-Session: https://claude.ai/code/session_01FXpEw4iAQfbu2icrFZphHr`
- SprintOS の制約: Sprint 言語のみ、ドライバは uio のみ、検証済みの変更だけ残す。回帰対象は os-linux-test / os-guard-test / os-jvm-test。
- テスト: `sh tests/run_tests.sh`(現在 656 件パス・失敗 0)。`SPRINT_JIT_THRESHOLD=1` と `SPRINT_JIT=0` でも通すこと。sprintelf のフィクスチャは run_tests.sh が自動生成する。
- stdlib は実行ファイルに埋め込み。`stdlib/*.sp` を直したら再ビルド。`stencils.S` を直したら `make jit-regen`(`stencils.h` はコミット対象。ビルドだけでは再生成されない)。

## 性能ポリシー(`docs/design/perf-policy.md`)
- 採用条件: **命令数 1% 以上減 かつ wall 時間でも確認**(基準版と交互に best-of-N。`/tmp/alt2.py` `/tmp/alt3.py` は /tmp なので消えている可能性。
  `python3` で `subprocess` を交互に回し min と median を出す 20 行程度。`valgrind --tool=callgrind --callgrind-out-file=/dev/null` で命令数)。
- 遅くなったら不採用(バグ扱い)。**実験は採否にかかわらず perf-policy.md に記録**。既定の `make` は PGO なし。
- 注意: ディスパッチ関数(`vm_loop.inc`)はコード配置に敏感。命令数が同じでも wall が ±10% 動く(ラベルを 5 個足して navier/blur が +10%、1 ラベルに共有して回避)。
- 注意: 16B の `movups` でスロットをコピーすると、直前に 8B×2 で書いた値のストア転送が効かず大きく遅くなる(nbody_obj +166% など)。
- 比較ベンチ: `python3 tools/bench/all.py -n 3`(105 本、LuaJIT 比。現在 geomean 0.79 = Sprint が速い)。手元に `/usr/local/bin/luajit` あり。
  LuaJIT 2.1 ソース `/tmp/claude-0/ljsrc/LuaJIT-2.1`、LuaJIT Remake `/tmp/ljr/luajit-remake-master`(/tmp なので消えていたら
  `/root/.claude/uploads/*/` の zip から再展開)。

## このセッションで終わったこと
FFI(long double、構造体値渡しコールバック、`s.x`)、Asm(elf_object、vpmov、FP16/BF16)、trace JIT の bit 幅 narrowing(sha256 -2.6% 命令)、
インタプリタの整数ビット演算インライン(sha256 -35%、rc4 -27%、`--no-jit`)、GC のメジャー閾値(gc_long -15%)、
**リージョン JIT が「長いトレースを持つ関数」を関数ごとコンパイルしてループ先頭でトレースを呼ぶ**(sha256 0.025→0.013 s)、
インスタンスのメンバ参照の per-site キャッシュ(`vm->sic`、命令アドレスをキー。OOP 系 `--no-jit` -7〜-14%)、`OP_CALL` の callee 形状チェックを 1 比較に(fib -6%)、
gui_wm と sprintelf のテスト修正。調査メモ: `luajit-study.md`、`luajit-remake-study.md`。

## 今やるべきもの(優先順)
1. **コルーチン(coro が LuaJIT 比 2.85 倍遅い、最大の差)**: 切り替えコストを実測(`SPRINT_...` ではなく callgrind)。初期スタックの縮小、切り替えで保存する状態の削減、`yield` 周りの割当を調べる。
2. **深い再帰(ackermann 2.64、hanoi 1.86)**: 1 回の呼び出しが約 100 命令(うち呼び出し+戻りで約 55)。内訳は callee のロードと型・proto チェック、予算 `ileft`/フレーム深さ/スタック端の 3 チェック、
   Frame の 7 ストア、引数コピー。下の「設計変更」のフレーム軽量化が本命。
3. **ネイティブ呼び出しをまたぐトレース(tokenize 1.96、knuc 1.96、hashint 1.73)**: LuaJIT の `LJ_TRLINK_STITCH` 相当(トレースを C 関数の手前で終え、インタプリタで実行して直後から新トレース)。
   現状 "call did not enter a function" で記録が止まる。
4. **`OP_CALL` の `jit_pure`/`junit` チェックを cold 関数へ**(見込み 1〜3%)。
5. float 配列(fft 1.54、blur 1.50)、nbody_obj 1.49、ray 1.44: レジスタ割当と bounds check の hoist。
6. メモリ: ヘッダ縮小、収集ごとの `ic`/`mc`/`sic` memset 削減、`new_obj_z` のインライン零クリア(いずれも未計測)。
7. 残件: jit_trace.c の debug 出力 "alloc fails at inst" の削除、AVX-512 VBMI2/IFMA。

## 継続トレース(ループ出口 → 次のループ)について
リージョン JIT の変更で sha256 の glue が消えたので優先度は下げた。設計メモは `luajit-study.md`。LuaJIT はループ出口を普通のサイド出口として扱い、
記録を関数の戻り・呼び出しをまたいで続け、コンパイル済みループ先頭に着いたら `LJ_TRLINK_ROOT` でリンクして終わる(`lj_record.c` の `rec_loop_jit`)。
Sprint では、(1) 出口 pc からの記録開始、(2) 「ルートのある header で終了」、(3) IR 構築/emit が `header`/`backedge_pc`/phi 前提なのでループなしトレースを許す(ここが大きい)、
(4) `link` 条件(exit_pc == 次の header、nmod==0、side_count==0、スタック/ローカル数一致)の緩和、が必要。

## LuaJIT / LuaJIT Remake からのいいとこ取り(設計変更が要るが速くなる案)
効果の数字はすべて**未測定の見積もり**。必ず上の採用条件で測ってから採用すること。

### A. フレームの軽量化と呼び出し規約(再帰・呼び出し全般、見込み: 呼び出し 20〜40% 減)
- 現状は 0x30 バイトの Frame レコードを毎回 7 ストアして積む(fn, base, pc, kind, dbase, uev×2)。LuaJIT は 1 ワード(戻り先 pc とフレーム種別)で、関数は frame の隣のスロットにある。
- 案: kind/dbase/uev を「必要になったときだけ書く」(例外・ハンドラ・クロージャキャプチャが無い関数は zero 書き込みを省く)。self-recursion では fn/proto を静的に既知として frame に書かない。
  トレースバックと GC は `base` と戻り pc から復元できるようにする。`vm->ileft`/`nframes`/スタック端の 3 チェックは、再帰深さの上限を 1 つの「境界」スタックポインタに畳む。
- LuaJIT Remake は frame の `base` から callee 情報を引き、呼び出し側で arity チェックを済ませた専用エントリ(arity 一致のエントリポイント)に直接 call する。Sprint の `ucall_s*` はこれに近いが、callee の型/proto 比較が毎回残る。
  call site ごとに「callee = 定数」が分かる(モジュール変数が再束縛されないことをバージョンで保証)なら比較ごと消せる。

### B. インタプリタ: スタック VM → レジスタ風の融合(見込み: ディスパッチ 30% 減)
- Sprint はスタック型で 1 バイトコード約 25 命令の glue(`PUSH`/`NEXT`/`SYNC` など)。LuaJIT/LJR はレジスタ VM で 1 命令がオペランド 3 つを持つ。
- 全面書き換えは避け、量子化(quickening)の融合を増やす: `LOAD_LOCAL`+`LOAD_LOCAL`+二項演算、比較+ジャンプ(既にある)、`GET_INDEX`+`ADD`+`SET_INDEX`(`a[i] += x`)、フィールド `+=` など。
  ホットなバイトコード列を `tools/` のプロファイラで数え上げて上位から。1 個ずつ命令数+wall を測る(配置敏感)。
- LJR(Deegen)は slow path を別の関数に分け fast path を極小に保つ。`vm_loop.inc` でも slow op は `L_slow`→switch に寄せてあるが、`OP_CALL` などはまだ fast path が太い。

### C. インライン IC を命令に埋める(オブジェクト/フィールド/メソッド、見込み OOP 系 5〜15%)
- 今回は命令アドレスをキーにした 128 エントリ表(`vm->sic`)で代用した。本来は LJR のように IC を命令の隣(side buffer)に持つ。
  バイトコードに 2 バイトの IC 索引を足す(`GET_MEMBER`/`SET_MEMBER`/`INVOKE` を 3→5 バイト)。コンパイラ・disasm・verify・`op_len`・JIT の読み取りオフセット・量子化のパターン照合(`+3`/`+6` 固定)を全部直す必要がある。
  衝突のない完全な per-site になり、メソッド呼び出し(`INVOKE`)にも同じ仕組みを使える。

### D. トレース JIT(LuaJIT の `lj_opt_*` との差)
- 再帰トレース(`LJ_TRLINK_UPREC/DOWNREC/TAILREC`): ackermann/hanoi のような関数は loop が無いのでトレース対象外。関数トレース(関数入口を起点)を許すと再帰を展開できるが、IR/スナップショットが「ループ」前提なので大工事。まず A で関数 JIT 側を軽くする方が安い。
- STITCH(上の優先順 3)。ネイティブ関数の多くは「純粋(副作用なし)」なので、`len`/`math.*`/`s.slice` などをトレース内で IR の CALL ノードとして扱い(`jit_pure` の知識を流用)、stitch は副作用のある呼び出しだけに限る手もある。
- 2 つ目の最適化パス(LuaJIT の LOOP パス = ループ不変式の巻き上げ+前置ペイロード): Sprint は `hoist_loads`/`forward_*` があるが、不変な算術・比較・ガードの巻き上げが完全ではない。
- snapshot の疎化(LuaJIT は snapshot をスロット差分で持つ): trace の出口コードサイズとメモリ(`trace-memory-v2.md`)に効く。

### E. coroutine
- LuaJIT は coroutine を専用の `lua_State`(スタック+フレーム)として持ち、切り替えは状態ポインタの差し替えだけ。Sprint の coroutine は別スタックを確保して `co_resume` で入れ替える。
  初期スタックを小さく始めて伸長(再配置のリスクあり: スタック上のポインタ `base`/`sp`/Frame.base を相対化する必要)、`yield` の戻り値/引数の受け渡しで配列を作らない、が候補。まず callgrind で `coro` の内訳を取る。

### F. 取り込まない方がよいもの(LJR 調査の結論)
8 バイト値(NaN-boxing)への全面変更、全面レジスタ VM 化、32 ビットポインタ、LLVM によるスタンシル生成、全テーブルへの hidden class。GC は LJR が未実装なので得るものがない。

## 既知の落とし穴
- `SYNC()` を `get_member`/`set_member` のスロー経路の前に置く(`__get`/`__set` フックが演算スタックを破壊するため)。
- 量子化された命令は命令長を変えられない(オペランドの空きバイトがない)。
- Proto/VM の既存フィールドのオフセットを動かさない(JIT スタンシルが焼き込む)。追加は末尾、またはパディングの穴に。
- trace の entry guard は loop ラベルの手前で一度だけ評価される。ラベル前のレジスタに載った定数をガードで使わない(per-use const と r10 比較経路を使う)。
- 機械の時間計測はノイズが大きい。`tools/bench/suite.py` は当てにならない。交互実行で最低 11〜31 回。
