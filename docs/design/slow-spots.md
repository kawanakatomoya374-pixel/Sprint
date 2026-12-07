# 遅い箇所とオーバーヘッドの確定(マイクロベンチ 129 本、2026-12)

目的: 全ベンチで LuaJIT と同等にするため、操作ごとの遅さと原因を確定する。
道具: `tools/bench/micro/`(`defs.py` = 129 本の定義、`run.py` = 時間と命令数の比較、`why.py` = JIT が止まる理由の集計)。
手順: `PATH=<luajit のあるディレクトリ>:$PATH python3 tools/bench/micro/run.py -n 3 [--nojit] [--instr] [名前...]`、
`python3 tools/bench/micro/why.py [--bench] [名前...]`。LuaJIT は 2.1(ユーザー提供の zip をビルド)。

読み方の注意:
- ratio は Sprint ns / LuaJIT ns。LuaJIT は不変計算の巻き上げや割り当て消去でループ本体を丸ごと消すことがあり(約 0.8 ns = 空ループ)、
  その場合 ratio は大きく出るが、絶対値(Sprint の ns)が実コスト。割り当てを配列に逃がす `esc_*` は LuaJIT も実際に割り当てる。
- 測定は best-of-2、同一マシンの 1 回分。数 % 差は有意でない。1.3 倍未満は要再測定。

## 1. 全体
- 既存 105 本(`all.py -n 3`): geomean 0.789(Sprint が速い)。LuaJIT に負けるもの(>1.5 倍): coro 2.98、ackermann 2.76、knuc 1.99、hashint 1.79、hanoi 1.77、
  counters 1.75、perm 1.56、blur 1.56、strrev 1.55、fft 1.52、tokenize 1.52、oop 1.52。
- マイクロ 129 本中、Sprint が速い(ratio<1)もの: int 算術 0.43、`try` 0.34、float/sqrt 0.35〜0.5、フィールド書き込み、配列 get/set、`sort`(0.07)、
  `str_trim`、`str_split`、オブジェクト生成(escape あり 0.37)、`array_build16` など。**ホットな数値ループ、配列、オブジェクトは既に同等以上。**
- 遅いのは**次の 8 系統**に集約される。

## 2. 原因の系統(ratio は代表値、ns は Sprint の絶対値)

### A. 文字列キーのテーブル参照が遅い(13 本、5〜38 倍) — 参照は解決済み(tbl_str_get 37.6 -> 4.4 ns)。残り: tbl_str_set / tbl_get_miss / tbl_has_key / 変数キー、整数疎キー、float キー
`tbl_str_get` 39 ns(545 命令/2 回の参照)、`tbl_nested_get` 31 ns、`tbl_has_key` 27 ns、`tbl_get_miss` 19 ns、`tbl_str_set` 12 ns、`tbl_var_key_get` 14 ns、`tbl_insert_delete` 30 ns。
- 原因(callgrind): `get_index` → `table_get` → `t_find_sstr` を毎回通る(1 回の参照で約 140 命令)。`mc_get` のようなキャッシュ経路に乗らない。
- 追加の原因: `tbl_str_get` は領域 JIT が "non-numeric operands" で拒否(テーブルから読んだ値の型が不明で `+` をコンパイルできない)。トレース JIT も "path builder: unsupported"。
- 直し方: (1) `GET_INDEX`/`SET_INDEX` の定数文字列キー用 quickening(キー定数 → ノード位置のサイト別キャッシュ)。(2) JIT に「テーブル値の型ガード + フォールバック」を足す(型フィードバックを `t[k]` 結果にも適用)。
- `tbl_int_get` 4.7 ns/5.5 倍、`tbl_int_set_sparse` 20 ns/5.6 倍、`tbl_float_key` 33 ns/9.6 倍も同系統(整数キーの疎なテーブル、浮動小数キーは `t_find`/`hash_value`)。

### B. ネイティブ関数呼び出し(15 本、2〜50 倍) — 領域 JIT の len(string)/to_int(float)/type は解決済み(15 ns -> 2〜3 ns)。残り: トレース JIT 側の intrinsic、abs/min/max、sin
`type()` 15 ns/17.5 倍、`len(string)` 14 ns/17 倍、`to_int(float)` 17.7 ns/18 倍、`math.floor` 2.6 倍、`abs/min/max` 2.3 倍、`math.sin` 2.1 倍、`to_string` 1.1 倍。
- 原因: JIT コードからの呼び出しが共通ヘルパー `jh_nat`(1 呼び出し約 45 命令)+ 関数本体 + 戻り値の再ボックス化。`len` はトレース JIT が "native call: not len(array)" で拒否、`type` は "path builder: unsupported"、`min/max` は "call did not enter a function"。
- 直し方: `len(string)`、`type`、`to_int`、`floor`、`abs`、`min/max` を IR 命令(JIT の intrinsic)にする。残りは `jh_nat` を引数個数別の直呼びに(ボックス化を避ける)。

### C. 文字列操作(21 本、2〜107 倍)
`str_upper` 156 ns/107 倍、`str_repeat` 78 ns/48 倍、`str_codepoint_sum` 16.5 倍、`str_contains` 15.6 倍、`str_starts_with` 15 倍、`str_to_int` 17 倍、`str_find` 11 倍、`str_cmp_lt` 23 倍(19 ns)、`str_eq` 9.4 倍、`str_slice` 7.4 倍、`str_concat_small` 3.3 倍。
- 原因(callgrind): `str_upper` は `case_impl` + `string_finish`(ハッシュ/インターン)で 48%+20%、`str_cmp_lt` は `compare` + `memcmp`(280 命令/回)、`str_eq` は 105 命令/回(同一文字列の高速経路が働いていないか未確認)。
  メソッド呼び出しは `INVOKE` の `lib_invoke_string_method_id` を毎回経由し、JIT は "call did not enter a function"。
- 直し方: 文字列 `==` はインターン済みなら 1 比較、`<` は長さ+先頭 8 バイトの高速経路、`contains`/`starts_with`/`find` は JIT intrinsic、
  `upper`/`repeat` は結果文字列を直接確保して埋める(2 回コピーしない)。`case_impl`/`string_finish` の 1 バイトあたりの処理を SIMD 化。

### D. 呼び出し規約の特殊形(8 本、5〜77 倍) — 調査済み(2026-12): `f(i)` で既定値を使う呼び出しは、領域 JIT が「既定値付きの被呼び出し側」を拒否するためループごとにインタプリタへ出る(1 反復 450 命令、実行の 91 % が run_loop_plain)。
  直すには既定値なしの全引数版ユニット(本体のみ)が要る。バイトコードは pc 相対だがデバッグ/例外表が pc を持つため、コピーでは足りず、フロントエンドが本体のみの隠し Proto を出す必要がある。構造変更なので後回し。
`call_varargs` 70 ns/77 倍(rest 配列を毎回確保、`array_push` 22 命令/要素)、`call_spread` 36 ns/37 倍、`call_default_arg` 37 ns/41 倍(446 命令/回、一般経路 `call_general`)、
`call_multi_return` 25 ns/15 倍(Lua の多値返却に対応する書き方として配列を返している。配列確保 `array_from`+`new_obj_z` が約 60% で、言語機能の比較としては厳密でない)、`call_nil_ret` 6.8 倍、`call_early_return` 2 倍、`destructure` 1.9 倍。
- 原因: `OP_CALL` の高速経路は「引数個数が一致し既定値・rest なし」のみ(`cfast`)。それ以外は `call_general` に落ち、領域 JIT は "callee shape" で拒否。
- 直し方: 既定値付き関数を「引数個数ごとの入口」に展開(欠けた分を既定値で埋める小さな prologue をバイトコードに生成)、rest は長さ固定の呼び出し点でスタックから直接配列を構築、
  spread は長さが分かる配列を直接スタックに展開して高速経路へ。

### E. 再帰・深い呼び出し(5 本、2.9〜13 倍) — 調査済み(2026-12): 領域 JIT 内の自己再帰は約 72 命令/呼び出し(呼び出し ~33: 検査 6 + Frame 8 ストア、戻り ~10、本体 ~28)で、現行の Frame 方式の下限に近い。
  数 % の削り方(uev/kind/dbase の遅延初期化)は出口でインタプリタがフレームを読むため危険。実質的な改善は (1) 自己末尾呼び出しをループにする(関数ユニットの入口状態の型整合が必要)、(2) LuaJIT 式の再帰トレース(Frame を持たない)で、どちらも構造変更。
  recursion 系は後回しにして D / C を先に進める。
`tail_call` 15.6 ns/呼び出し(13 倍。LuaJIT は 1.2 ns)、`recursion_deep` 16.7 ns(7.7 倍)、`recursion_fib` 2.9 倍、`call_mutual_rec` 3.5 倍、実ベンチ ackermann 2.76、hanoi 1.77。
- 原因: 1 呼び出しあたり約 70〜100 命令(`OP_CALL` の検査 8 個 + Frame 7 ストア + 戻りの検査)。末尾呼び出しの最適化が無く、フレームを積み続ける。`jit_pure` は整数のみの関数にしか効かない。
- 直し方: `luajit-gap-analysis.md` の優先 A(検査の集約と Frame の軽量化)、末尾呼び出しは同一フレームを再利用するバイトコード(`OP_TAIL_CALL`)を導入。

### F. 割り当て(4 本) — 確保コストは削減済み(tbl_new_small 872 -> 404 命令、arr_new_small 325 -> 285)。割り当て消去(escape しないリテラルの除去)はトレース JIT の IR 化が必要で未着手
`tbl_new_small` 69 ns/65 倍(872 命令)、`arr_new_small` 25 ns/22 倍、`tbl_new_small` と `arr_new_small` は escape しない割り当て。
- 原因: LuaJIT は割り当て消去(sinking)で 1 ns まで消す。Sprint はトレース JIT に消去があるが(`no sinkable object` はその判定)、領域 JIT は `NEW_TABLE` を `malloc`/`free` + `table_init_small` + `t_rebuild` で毎回確保(callgrind で上位 5 関数が約 45%)。
  `NEW_ARRAY`(0x44)はトレース JIT が "unsupported bytecode" で拒否。
- escape する場合(`esc_array3` 0.48、`esc_table2` 1.19、`esc_object` 0.37、`esc_string` 0.88、`esc_closure` 1.19)は **同等以上**。**実際の割り当てコストは問題ではない**。
- 直し方: `NEW_ARRAY`/`NEW_TABLE` をトレース JIT で IR 化、小テーブルの確保を `table_init_small` と `t_rebuild` の 1 回で済ませる(2 段階の再構築をやめる)。

### G. コルーチン(解決済み: 生成 + resume/status の専用 quickening)
- **生成コスト(解決)**: 以前は `co_create_run` 7.8 µs/24 倍、`co_for_in` 7.7 µs/23 倍。原因はコルーチン 1 個ごとの `mmap`+`munmap`(4000 個で各 4000 回)と全体 `memset`。
  解放したブロックを最大 64 個のスレッドごとのプールに戻して再利用するようにした(`7fab778`、`perf-policy.md` 参照)。**co_create_run 209 ns(LuaJIT 比 0.82)、co_for_in 229 ns(0.70)**。mmap は 3125 回 → 99 回。
- **resume/yield の往復(未解決)**: 実ベンチ `coro` は 0.21 s 対 LuaJIT 0.069 s(約 3 倍)のまま。分解すると:
  - `coroutine.status` の呼び出し単体は LuaJIT と同等(3M 回で 0.117 s 対 0.113 s)。**呼び出し経路は原因ではない**。
  - `resume`+`yield` の往復は Sprint 77 ns 対 LuaJIT 28 ns(0.232 s 対 0.085 s、3M 往復)。callgrind で 1 往復 710 命令:
    `run_loop_plain` が 69%(ループ本体、`INVOKE` の復号、`YIELD` の「全フレームの種別を走査する」ループ、JIT フック)、`exec_save`+`exec_load` が各 7.3%(計 104 命令/往復、15 フィールドを 2 組)、
    `mc_get` 5.8%(`coroutine.resume` のメンバ参照)、`co_resume` 3.1%、`proto_jit_off` 3.1%。
  - `exec_save`/`exec_load` の inline 化(命令 -0.8%)は不採用済み。個々の小改善は合わせても 15〜25% 程度の見込みで、LuaJIT 並み(往復 28 ns)には届かない。
- 並みに近づけるには構造の変更が要る: (1) `vm->sp`/`vm->frames` などを `ExecState` へのポインタ参照にして切り替えをポインタ 1 本の差し替えにする(JIT スタンシルが `VM` のオフセットを焼き込んでいるため大工事)、
  (2) `resume`/`yield` を専用バイトコードにして `INVOKE`+native の経路を通さない、(3) `YIELD` のフレーム種別走査を「FK_NORMAL 以外のフレームを積む時に counter を増やす」方式に変える(O(深さ) → O(1))。
  3 は小工事で、深いフレームから `yield` する場合に効く。

### H. 配列の高階関数と走査(8 本、2〜13 倍) — index_of / reverse は解決済み(0.43 / 0.70 倍)。each/reduce は 1 要素 約 60〜115 命令がコールバックの呼び出し(E と同根)
`arr_each_closure` 11 µs/1000 要素(12.7 倍。クロージャ呼び出しが 11 ns/要素)、`arr_index_of` 5 倍(`value_eq` → `num_cmp` が 1 要素 100 命令)、`arr_reduce` 2.9 倍、`arr_reverse` 2.5 倍、
`arr_nested_loop_2d` 2.2 倍、`tbl_keys_iter` 2.9 倍、`range_step` 2 倍、`table_build8` 2.3 倍。
- 原因: `index_of`/`contains` は型別の高速走査が無い(全要素 `value_eq`)。`each/reduce` は 1 要素ごとに `vm_call`(約 50 命令)。`for k in table.keys(t)` は配列化してから走査。
- 直し方: int/float/string の型別高速走査。`each`/`map`/`filter`/`reduce` は `_hof`(Sprint 実装)を JIT がインライン展開する(`hof` ベンチも同じ根)。`range` の step 付きは JIT 対応。

## 3. 実ベンチの遅さとの対応(`why.py --bench`)
| ベンチ | 比 | JIT が止まる理由 | 系統 |
|---|---|---|---|
| coro | 2.98 | `YIELD` 非対応、native 呼び出し | G |
| ackermann / hanoi | 2.76 / 1.77 | 関数トレースが無い(再帰) | E |
| knuc | 1.99 | `call did not enter a function` ×12、`for-in state` | B、C、A |
| hashint | 1.79 | `for-in state is not (array, index)`(テーブル走査) | A |
| counters | 1.75 | `MAKE_CELL`(クロージャのキャプチャ)非対応 | D |
| strrev | 1.55 | `call did not enter a function`、領域 JIT "non-numeric operands" | C |
| fft | 1.52 | 命令 0x62、`member access: receiver is not a known instance` | A/D |
| tokenize | 1.52 | `no sinkable object`(関数呼び出しが残る) | B、E |
| ray | 1.29 | `call did not enter a function` ×12、`invoke: nonmodule arity` | B、D |
| tbl | 1.43 | `path builder: unsupported` ×12(テーブル操作) | A |

## 4. 優先順位(効果 = 影響するベンチ数 × 差、工数)
1. **G コルーチン**: 完了(生成 25 倍 → 0.8 倍、`coro` ベンチ -39 % 命令)。yield 側のフレーム走査の O(1) 化は任意の残り。
2. **A 文字列キーのテーブル参照の quickening + JIT の型ガード**(中工事): テーブルを使う全ベンチ(knuc、hashint、tbl、tokenize、多数の実プログラム)。
3. **B ネイティブ関数の intrinsic 化と `jh_nat` の軽量化**(中工事): `len`/`type`/`to_int`/`floor`/`abs`/`min`/`max`。
4. **E 呼び出しの検査集約 + 末尾呼び出し**(中〜大工事): ackermann、hanoi、再帰全般。
5. **D 既定値・rest・spread 呼び出しの高速経路**(中工事)。
6. **C 文字列比較・検索の高速経路**(小〜中工事)。
7. **F `NEW_ARRAY`/`NEW_TABLE` のトレース JIT 対応と小テーブルの確保**(中工事)。
8. **H `index_of`/`contains` の型別走査、HOF のインライン化**(小〜中工事)。

## 5. 未解決・確認が必要なこと
- 測定は best-of-2。着手前に各項目を `-n 5` 以上で再測定し、命令数(`--instr`)で裏を取る。
- 数 ns の項目(`call_nil_ret` 3.3 ns、`tbl_int_get` 4.7 ns)は LuaJIT が 1 ns 未満なので ratio は大きいが、絶対コストは小さい。実ベンチへの寄与を見てから着手する。
- LuaJIT 側が別機能で遅いもの(`str_trim`、`sort`)は Sprint が勝っている。ここは維持する。


## 4. 進捗(2026-12 後半、`run.py -n 2`、130 本)
geomean 1.612 (<=1.1: 61、1.1-2: 23、>2: 46)。解決: 文字列キーの参照/書き込み(A)、len/to_int/type(B)、文字列比較(C)、小さいテーブル/配列の確保(F の確保コスト)、index_of/reverse(H)、コルーチン(G)。
残る上位(ratio): call_varargs 66、str_upper 43、call_default_arg 40、call_spread 32、tbl_new_small 30(割り当て消去が必要)、tbl_has_key 28、str_repeat 23、arr_new_small 22、tbl_get_miss 20、
call_multi_return 19、str_contains 17、str_codepoint_sum 16、str_to_int 16、tbl_insert_delete 16、str_starts_with 15、arr_each_closure 11、str_find 10。
系統別の次の手: D(varargs/default/spread、フロントエンドの全引数版 Proto)、F(トレース JIT の割り当て消去)、E(再帰トレース)、文字列メソッドの IR 化(トレース JIT)、`has`/miss の intrinsic。
