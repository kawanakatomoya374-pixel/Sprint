# LuaJIT Remake (Deegen) 調査と Sprint への適用(2026-12)

調査対象: `/tmp/ljr/luajit-remake-master`(Lua 5.1 向け、インタプリタとベースライン JIT を LLVM で自動生成)。
Sprint 側の確認元: `src/runtime/vm_loop.inc`, `vm.c`, `sp.h`, `gc.c`, `jit.c`, `docs/design/memory-gc.md`。
注記: 「未確認」はソースの該当箇所を精読していない、または Sprint で計測していないもの。効果の数値はすべて推定で、計測値ではない。
LJR 自身の主張(README): インタプリタは LuaJIT より 34.6% 速く PUC Lua 5.1 の 2.85 倍。JIT 層は作業中、GC は未実装(README の Caveats)。

## 0. 前提: 何が違うか
- LJR は「バイトコード意味記述(`annotated/bytecodes/*.cpp`、C++)から LLVM でインタプリタ・JIT を生成する」システム。コード生成器(`deegen/`)が本体で、そのまま持ち込めるのは**設計判断**であり実装ではない。
- Sprint は C11 で手書きのスタック VM(16 バイト `SpValue`、`sp.h:203`)。LJR はレジスタ VM で 8 バイト TValue(`drt/tvalue.h`、詳細エンコードは未確認)。
- Sprint は既に: computed goto、quickening(`OP_Q_*`)、クラス IC(`vm.c:214` `ic_find`)、世代別・非移動 GC、トレース JIT、領域 JIT、`jit_pure`(再帰整数関数のネイティブ化)、パック配列を持つ。LJR の利点の多くは Sprint が別の形で持っている。

## 1. インタプリタ設計

### 1.1 テイルコール方式のディスパッチ + レジスタ固定(`deegen/deegen_register_pinning_scheme.cpp`, `fps_generate_interpreter_function_entry_logic.cpp`)
- 内容: 各バイトコードを独立関数にし、末尾呼び出し(GHC 呼び出し規約、`musttail`)で次の命令へ。VM 状態(stack base, pc, 型タグ定数など)を固定レジスタで引き回す。ループ全体のレジスタ割付が壊れるのを避け、各ハンドラを個別に最適化できる。
- Sprint の現状: 1 関数の巨大 `switch` + `goto *dtab[*ipc]`(`vm_loop.inc:247`)。`sp`, `pc`, `base`, `ipc`, `left` が 1 関数内でレジスタ圧に晒される。
- 推定利得: 数 %〜10%(LJR 側のブログ主張。Sprint での値は未計測)。
- 適用: C11 では `musttail` は clang 限定。GCC ビルドを維持するなら不可。clang のみ許す条件付きビルドなら可能だが、ハンドラ約 400 個の書き換えが必要。
- リスク: 大(移植性、トレース記録・JIT フック `JIT_HOOK`/`TRACE_STEP` との結合)。工数大。**優先度低**。まず `perf stat` で分岐ミス・スピルを確認してから。

### 1.2 遅い経路の分離(`deegen/deegen_ast_slow_path.cpp`, `annotated/bytecodes/table_get_by_id.cpp`)
- 内容: バイトコード記述の中で `EnterSlowPath<F>` と書くと、生成器が遅い経路を別関数に切り出し、速い経路に必要なレジスタだけを持つようにする。コールドコードを `.text` の別領域へ。
- Sprint の現状: 手書きで `goto q_deopt` や関数呼び出しに分離済み(例 `OP_Q_LOCAL_GETM`)。ただし `OP_CALL`(`vm_loop.inc:577`)のように速い経路が長い(フレーム設定、pure/JIT 入口判定まで含む)ハンドラがある。
- 推定利得: 小(1〜3%)。`cp->pure` / `junit` 判定を `cold` 関数に追い出し、`__builtin_expect` と `__attribute__((cold))` を付けるだけで足りる可能性。
- リスク: 小。工数小。

### 1.3 隠しクラス(Structure)+ インライン IC(`runtime/structure.h`, `table_object.h`, `deegen/deegen_ast_inline_cache.cpp`, `api_inline_cache.h`)
- 内容: Lua テーブルを隠しクラス(Structure)+ butterfly(`runtime/butterfly.h`:名前付きプロパティが負側、配列が正側)で表現。`TableGetById` は構造 ID とスロット番号を**バイトコード直後のメタデータ**に持つ**サイトごとの IC**。複数の IC エントリ(ポリモーフィック)を持てる。構造の遷移木に sqrt 分割のアンカーハッシュ(`structure.h:11-41`)を使い、遷移後の検索を O(1) にする。
- Sprint の現状:
  - `T_INSTANCE`: クラス固定スロットで、`vm->ic[IC_SIZE]` という**VM グローバルの直接マップ IC**(キーは cls と name のハッシュ、`vm.c:214`)。サイトごとではなく、衝突で追い出される。
  - `T_TABLE` のキー参照: `mc_get`(メンバキャッシュ、`vm.c:233` 付近、詳細未確認)。隠しクラスは無い。
- 提案: (a) インスタンス用 IC を**サイトごとのインライン IC**(`OP_Q_LOCAL_GETM` の operand に `cls`+`slot` を書き込む、quickening 済み命令の直後に 16 バイト)へ。ハッシュ計算・比較・間接ロードが消える。(b) テーブルについては、文字列キーのテーブルに隠しクラスを入れる変更は影響が大きい(トレース JIT の `ALOAD`/フィールド処理、`table.c`、GC)。LJR の方式をそのままは勧めない。
- 推定利得: (a) OOP 系(oop 1.81、nbody_obj 1.49、ray 1.44 — `luajit-study.md` の対 LuaJIT 比)のインタプリタ側で 5〜15%。トレース/領域 JIT 側は既にクラスを定数化している可能性が高く、効果は限定(未確認)。
- リスク: (a) 小〜中(quickening の書き換え時に命令長が変わらないこと、GC は `cls` が生きていること)。工数小〜中。**ベネフィット/工数 上位**。

### 1.4 呼び出し IC(`deegen/deegen_call_inline_cache.cpp:441-1078`, `drt/` の `call_inline_cache` 周辺)
- 内容: コールサイトごとに、(i) 固定の FunctionObject を直接呼ぶ IC、(ii) 同じ CodeBlock のクロージャを呼ぶ IC を持つ。ベースライン JIT ではコード内を書き換える(自己書き換えコード:`jmp ic_miss_slowpath` → `jmp first_direct_call_ic`)。DirectCall ではコードブロックのロード・型検査・引数個数検査を省ける。
- Sprint の現状: `OP_CALL` は毎回 `cfv->type == T_FUNCTION`、`cp->nparams`、`has_rest`、`ndefaults`、`nframes`、スタック余裕、`nrequired` を検査(`vm_loop.inc:580-585`)。クイック化された呼び出し命令があるかは未確認。
- 提案: 呼び出しサイトを `OP_Q_CALL_FAST`(callee の `Proto*` を operand にキャッシュ。`cf->proto == cached` なら、アリティ・rest・既定値の検査をスキップ)に quicken。検査は 1 回の比較に縮む。
- 推定利得: 呼び出し主体のベンチ(ackermann 2.64、hanoi 1.86 の差)で数 %〜10%。ただしこれらは `jit_pure` が効く場合は無関係。
- リスク: 小。工数小。**上位**。

### 1.5 バイトコード形式とメタデータ(`deegen/deegen_bytecode_metadata.cpp`, `deegen_bytecode_operand.cpp`)
- 内容: バイトコードは固定幅のオペランド(スロット番号、定数、即値)、IC やプロファイル用のメタデータは別領域(サイトごと)に確保。
- Sprint の現状: 可変長バイト列(`rd16(ipc + n)`)、スタック VM。オペランドのデコードが多い(`rd16` はアンアラインド読み)。
- 適用: スタック VM をレジスタ VM に変えるのは Sprint の全層(トレース記録、領域 JIT)に波及するので**非推奨**。メタデータ領域の分離は 1.3(a) の実装の一部として足りる。

### 1.6 値表現(`drt/tvalue.h`)
- 内容: 8 バイト TValue。double は直接、その他は上位ビットのタグ + 48 ビットポインタ/整数で表現(詳細エンコードは未確認)。Lua は整数型が無いので double 主体。
- Sprint: 16 バイト `{type, as}` で int64 と double を区別。メモリ・キャッシュ帯域は 2 倍だが、64 ビット整数がそのまま使え、型検査は 1 バイト比較。パック配列(`memory-gc.md`)で数値配列の 8 バイト化を既に実施。
- 結論: 8 バイト化は全面書き換えで**非推奨**。

## 2. ベースライン JIT(`deegen/deegen_baseline_jit_impl_creator.cpp`, `fps_process_bytecode_definition_for_baseline_jit.cpp`, `deegen_stencil_*.cpp`, `deegen_jit_slow_path_data.*`)
- 内容: **Copy-and-Patch**。ビルド時に各バイトコードの C++ 実装を LLVM で機械語(ステンシル)にコンパイルし、再配置情報から「穴」(オペランド、分岐先、IC 領域)を抽出する。実行時は、バイトコードごとにステンシルを `memcpy` し穴を埋めるだけ。遅い経路は別領域(`deegen_jit_slow_path_data`)に置き、速い経路にはレジスタ固定で型検査済みのコードだけを置く。型特化(`deegen_type_based_hcs_helper.cpp`、`tvalue_typecheck_optimization.cpp`、proven type specialization:`test_proven_type_specialization.cpp`)で、型が証明された命令は検査を省く。DFG 層(`fps_process_dfg_*`)は作業中(完成度は未確認)。
- Sprint の現状: **既にステンシル方式**(`src/runtime/jit/stencils.S`, `stencils_a64.S`, `jit/regalloc.c`、領域 JIT `jit.c`)。LJR との差は、LJR がステンシルを LLVM から自動生成するのに対し、Sprint は手書きアセンブリであること。階層は `tiered-jit.md`(未再読)。
- 取り入れるもの:
  1. 穴の型付け: 即値・定数アドレスをステンシル内の定数として埋める(Sprint は実施済みか未確認)。
  2. **遅い経路を別領域へ**: ステンシル内の冷たい経路を、領域末尾の共有 stub に追い出す(i-cache 密度)。`jit.c` が既に行っているかは未確認。
  3. 証明済み型による検査省略: 領域 JIT で型メモ(`Obj.xt` 等)の伝播を広げる。トレース JIT は既にガード最適化を持つ。
- 推定利得: 2 は 2〜5%(未計測)。ステンシル生成の自動化(LLVM から)は、Sprint が C11 で外部依存を避ける方針なら**非推奨**。
- リスク: 中。工数中。

## 3. GC / アロケータ / メモリ

### 3.1 セグメント化アロケータ(`runtime/vm.h:113-300` ほか)
- 内容: サイズクラスごとのフリーリスト(コンパイラスレッド用と実行スレッド用)、4KB チャンク、**32 ビット短縮ポインタ**(12GB のユーザヒープ + 2GB の SPDS 領域、ベースアドレス 32GB 整列、`vm.h:502-504`)。ポインタが 4 バイトなので、隠しクラス・文字列・テーブルのヘッダが小さい。
- Sprint の現状: `Obj` リスト + 非移動 GC(`gc.c`)。オブジェクトのアドレスが機械語に埋め込まれる。
- 提案: 32 ビットポインタ化は 16 バイト `SpValue` では利得が小さく、全面改修になるため**非推奨**。サイズクラス別フリーリストは、すでに malloc を使っているなら小オブジェクトの割り当て速度とメモリ断片化に効く可能性(Sprint の割り当て経路は未確認。`vm.c`/`value.c` を要確認)。
- 推定利得: 割り当て主体のベンチ(trees など)で 5〜15%。要プロファイル。
- リスク: 中(GC のスイープ・オブジェクトリストとの整合)。工数中。

### 3.2 GC 本体
- LJR は **GC 未実装**(README、`runtime_utils.h:19` の `WriteBarrierSlowPath` は `unimplemented`)。`m_cellState` のバイト(色)を使う設計の予定は見えるが、参考にできる実装は無い。Sprint の世代別スティッキーマーク GC のほうが先に進んでいる。**得るものなし**。

### 3.3 テーブル/文字列レイアウト
- テーブル: Structure + butterfly(上記 1.3)。配列部が連続で、名前付きプロパティは 8 バイト TValue のスロット。
- 文字列: `HeapString`(`vm.h:66` 付近に `m_high` の言及)。グローバルな文字列インターン(`test_global_string_conser.cpp`)。Sprint もインターン済み(`str_hash_peek`)。
- 結論: Sprint のインスタンス(クラス + `slots[]`)は LJR の Structure に近い。差は IC がサイトごとかどうか(1.3)。

## 4. コルーチン・再帰・呼び出し
- コルーチンは `CoroutineRuntimeContext` が自前のスタックを持つ(`vm.h:745-753`)。フレーム(`StackFrameHeader`)はスタック上に連続配置、呼び出し側が引数を被呼び出し側のフレームとして直接書き込む(コピー無しの呼び出し規約)。詳細は未確認(`runtime_utils.h`、`deegen_ast_make_call.cpp` の精読が必要)。
- Sprint: コルーチンスタックは mmap、既定 4096 スロット(約 4KB/コルーチン、`memory-gc.md`)。`luajit-study.md` で coro は対 LuaJIT 2.85 倍遅い(最大の差)。
- 取り入れる候補:
  1. **スタックの遅延確保**: mmap の最小サイズを小さくし(例 1 ページ未満の初期サイズ + 必要時に拡張)、生成コストと RSS を下げる。拡張は `vm->stack_end` との比較(`vm_loop.inc:585`)で既に検出できる。ただしスタックが再配置されるとポインタ(`base`、`sp`、オープンな upvalue)の更新が必要。
  2. 切り替えを軽く: `yield`/`resume` で保存する状態(`nframes`, `handlers`, `dbase` 等)を最小にする。現状の保存量は未確認。
- 推定利得: coro ベンチの生成・切り替え 20〜40%(未計測の推測)。
- リスク: 中(スタック再配置)。工数中。

## 5. 優先順位(利得 / 工数)

| 順位 | 項目 | 推定利得 | 工数 | リスク |
|---|---|---|---|---|
| 1 | サイトごとのインライン IC(インスタンス)(1.3a) | 5〜15%(OOP 系、インタプリタ) | 小〜中 | 小〜中 |
| 2 | 呼び出し IC(`Proto*` をキャッシュした quicken)(1.4) | 数 %〜10%(呼び出し系) | 小 | 小 |
| 3 | `OP_CALL` の遅い経路を `cold` に分離(1.2) | 1〜3% | 小 | 小 |
| 4 | コルーチンの初期スタック縮小・切り替え量削減(4) | coro 20〜40%(推測) | 中 | 中 |
| 5 | 割り当て: サイズクラス別フリーリスト(3.1) | 5〜15%(割り当て主体) | 中 | 中 |
| 6 | JIT の冷たい経路を領域末尾へ(2-2) | 2〜5% | 中 | 中 |
| 7 | テイルコールディスパッチ(1.1) | 数 %〜10% | 大 | 大 |
| 非推奨 | 8 バイト値、レジスタ VM 化、32 ビットポインタ、LLVM ステンシル生成、隠しクラスのテーブル全面導入 | — | 大 | 大 |

実施する前提として、(1) 各項目は `tools/bench/all.py` で測り、効果が 3% 未満なら取り下げる、(2) 1.3 と 1.4 は quickening 命令の追加なので `SPRINT_GC_STRESS=1` と `SPRINT_JIT_THRESHOLD=1` での全テストが必要(`memory-gc.md` の検証手順)。

## 6. 未確認の事項
- LJR の TValue のビット配置、フレームレイアウト、呼び出し規約、コルーチン切り替えの実装詳細(ソース精読をしていない)。
- LJR の JIT 層(DFG 含む)の完成度、ベンチ結果(README 以外)。
- Sprint の `OP_CALL` に quicken 版があるか、領域 JIT の冷たい経路の配置、割り当て経路の実装、コルーチン切り替えの保存量。
- 上記の推定利得はすべて未計測。
