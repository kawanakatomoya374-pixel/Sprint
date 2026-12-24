### 15.15 ffi（2.2、同梱module）

`import ffi`。LuaJITのFFIに似た形で、Cの共有ライブラリの関数を呼び、生メモリを読み書きし、Sprintの関数をCへコールバックとして渡す。`extern "C"`で公開した関数はC++製でも呼べる（C++の名前修飾・例外・テンプレートそのものは扱わない）。ソースは同梱module（`ffi`は予約名）で、下層はbuiltin module `_ffi`である。

**安全性（重要）**: これは言語の型安全・決定性の**外**にある。宣言の誤り、不正なaddress、ライブラリの不具合は処理系ごとの異常終了になり得る。このため:
- capability `ffi`（`--allow-ffi`、埋め込みでは`SP_CAP_FFI`）がなければ、`ffi`と`_ffi`のどの関数もPermissionErrorになる（`ffi.sizeof`・`ffi.offsetof`・`cdef`のような純粋な宣言操作を除く）。`--allow-all`には含まれない。
- `--deterministic`では`ffi` capabilityを与えても常にPermissionError（§19.3）。
- 対応ABIはSystem V x86-64とAAPCS64（AArch64、可変長引数はレジスタ渡しのLinux規約）。それ以外のplatformでは、ffiの呼出しは`RuntimeError`になる。
- Sprint側のerrorとpanicの規則（§12）は変わらない。Cのコードがpanicや例外を越えて戻ることはない。

**呼出し規約（MUST）**: 整数・pointer系の引数は先頭6個、浮動小数点は先頭8個がレジスタで渡り、それを超える分はスタックで渡る（スタック渡しの合計は最大16ワード、超過は`ValueError`）。構造体の値渡し・値返しはSystem V x86-64とAAPCS64に対応する（AAPCS64は後述）。System V x86-64では: 16バイト以下の構造体はeightbyteごとに整数/SSEへ分類（`ffi`が構造体のlayoutから自動で行う）してレジスタで渡し・返し、16バイトを超える構造体の**返却**は隠しpointer（呼出し側が確保）で行う。16バイトを超える構造体の**引数**はMEMORYクラスとしてスタックへコピーして渡す（レジスタが足りないときも構造体全体をスタックへ）。`long double`を含む構造体の値渡しは対応しない（`ValueError`）。値渡しの引数には`ffi.new`で作った`Struct`を渡す（数値などはTypeError）。**AAPCS64**（AArch64）: 引数はx0〜x7とv0〜v7（8個ずつ）で渡り、超過分は8バイトのスタックスロット（最大64ワード）。16バイト以下の構造体は連続するxレジスタ（足りなければ構造体全体をスタック）、float/doubleだけの1〜4メンバの構造体（HFA、入れ子・配列も展開）はメンバごとにvレジスタ、16バイトを超える非HFAは呼出し側がコピーを作ってそのpointerを渡す。返り値は16バイト以下がx0:x1、HFAがv0〜v3、それより大きいものはx8の隠しpointer。AArch64の`long double`はIEEE binary128（16バイト）で、1個のqレジスタ（v0〜v7、超過分は16バイト境界のスタック）で渡り、返り値はv0。可変長引数（`...`）は、固定引数の後の値を既定の拡張で渡す（int→64bit整数、float→double、string→`char*`）。

**型コード**（`_ffi`の署名`"ret:arg,arg,..."`で使う。`ffi`はC宣言から導く）: `v`（返り値のみ）`i8 u8 i16 u16 i32 u32 i64 u64 f32 f64 p s`。`p`はaddress（intで表す。nil=0、stringはそのバイト列、bufferは先頭）、`s`は`char *`（引数ではstring、返り値ではstringへの複製か、NULLならnil）。整数引数は範囲を切り詰める（`u64`の大きい値は負のintになる）。floatをintへ渡すとTypeError。

**宣言**: `ffi.cdef(src)`はCの宣言を登録する。関数prototype（`...`可）、`struct`（入れ子・固定長配列メンバ・`const char *`）、`enum`（定数は`ffi.consts`へ）、`typedef`（関数pointer型を含む）、`size_t`・`uint8_t`などの標準名。構造体のlayoutはCの規則（自然境界、末尾padding）で、`ffi.sizeof`・`ffi.offsetof`で確認できる。

| 関数 | 内容 |
|---|---|
| `ffi.open(name = nil)` | 共有ライブラリを開く（`dlopen`）。`nil`は実行中のprogram（libc・libmなど）。失敗は`IOError`。返す`Lib`は`addr(name)`（symbolのaddress）`fn(name, decl = nil)`（`decl`は`"double sqrt(double)"`のような宣言。省略時は`cdef`の宣言）`bind(names)`（名前→関数のtable）を持つ |
| `ffi.fn_at(address, decl)` | 関数pointerを関数にする（宣言は`"int(int, int)"`の形も可） |
| `ffi.callback(decl, fn)` | Sprintの関数`fn`をC関数pointerにする（`Callback`: `addr()` `release()`）。System V x86-64とAAPCS64ではレジスタを超える引数（スタック渡し。x86-64は最大16ワード）も受け取れ、構造体を値で受け取る/返すこともできる（引数は`Struct`のコピー、返り値は`Struct`かフィールドのtable。16バイトを超える構造体は隠しポインタ経由。構造体を取るコールバックの引数は4個まで）。同時に有効なのは最大4096個（実行時に生成する小さな入口スタブを使う。解放したスロットは再利用される）。`fn`でerrorが起きると、そのコールバックを起こした呼出しからerrorが伝わる。**宣言した関数pointer引数に関数を直接渡すと、その呼出しの間だけ自動でcallbackにする** |
| `new T` / `new T[n]` / `new T[n] [..]` / `new T {..}` / `new T[] [a, b]` / `new "unsigned char"[16]`（2.4） | `ffi.new`の短縮形（`import ffi`が必要）。`new T[n]`は`n`が整数リテラルなら`ffi.new("T[n]")`、それ以外は`ffi.new("T[?]", n)`。`new T[] [a, b, c]`は配列リテラルの要素数で長さを決める。型名は`struct`/`unsigned`などの語を続けて書くか、文字列で書く。直後の`{..}`/`[..]`は初期値。`new`は文脈キーワード（`new`という名前の変数も使える） |
| `ffi.new(type, init = nil)` | `"struct P"`/`"P"`（`Struct`）、`"int[8]"`（`Arr`）、`"double"`（要素1の`Arr`）を割り当てる。0で初期化され、GCされる |
| `ffi.array(code, n, init = nil)` / `ffi.cstr(s)` / `ffi.view(address, code, n)` | 型付き配列 / NUL終端の`char`配列 / 既存メモリの窓（範囲検査はnだけ） |
| `Arr` | `get(i)` `set(i, v)`（範囲外は`IndexError`）`count()` `to_array()` `fill_from(xs)` `str()` `addr()` |
| `Struct` | `s.x` / `s.x = v`（`get`/`set`と同じ属性記法。`Struct`自身のメンバ`addr`・`size`・`get`・`set`などと同名のメンバは`get`/`set`で。`__get`/`__set`フック、§6クラス）`get(name, i = nil)` `set(name, v, i = nil)`（入れ子は`Struct`、配列メンバは`Arr`、`char *`はstring）`str(name)` `to_table()` `addr()` `size()` |
| `ffi.cast(type, address)` | addressを構造体の窓として見る。`T *`を返す宣言の関数は、返り値を自動で`Struct`にする |
| `ffi.string(x, n = nil)` / `ffi.addr(x)` | addressや配列からstringへ / 値（int・view・buffer）からaddressへ |
| `ffi.asm(code, decl)` | 機械語（0〜255の整数のarray）をC ABIの関数にする（アセンブラのソースからは`asm.function(src, decl)`、§15.21）。`--allow-asm`が別に要る（`--allow-ffi`では足りず、`--deterministic`では常に拒否） |
| `ffi.at(type, address)` / `lib.var(name, type)` | アドレス（またはライブラリのグローバル変数）をCの型のビューにする。スカラ・ポインタは1要素の`Arr`（`get(0)`/`set(0, v)`）、`"int[8]"`は`Arr`、構造体/unionは`Struct`。`cdef`は`union`と`T x : n`のビットフィールドも受け付ける（レイアウトはSysV、`get`/`set`がマスクと符号拡張を行う） |
| `ffi.gc(view, fn)` / `ffi.collect()` | `fn(address)`を、`view`（`ffi.new`や`ffi.cast`などが返す`Arr`・`Struct`）が回収された後に呼ぶ。`view`を返す。GCは終了処理を待ち行列に積むだけで、実行は次の`ffi.collect()`（`ffi.new`・`ffi.array`・`ffi.gc`が自分で呼ぶ）。プログラム終了時に残った終了処理は実行されない |
| `ffi.copy(dst, src, n)` / `ffi.fill(dst, byte, n)` / `ffi.errno()` / `ffi.set_errno(v)` | `memmove` / `memset`（address、`Arr`、`Struct`、bufferを渡せる）と、Cライブラリの`errno`の読み書き |
| `ffi.sizeof(type)` `ffi.alignof(type)` `ffi.offsetof(type, field)` `ffi.abi()` `ffi.NULL` `ffi.consts` `ffi.os` `ffi.arch` | `ffi.os`は`"linux"`など、`ffi.arch`は`"x64"` / `"arm64"` |
| `ffi.C` / `ffi.load(name)` | 実行中のprogram / 共有ライブラリの`Namespace`。`ffi.C.sqrt(2.0)`のように`cdef`したprototypeの関数を直接呼べる（enum定数・`var(name, type)`も）。`ffi.load("m")`は`libm.so`（`.so.6`など）を探す |
| `ffi.typeof(type)` / `ffi.istype(type, obj)` | C型を値にする（`CType`: `new(init)` `cast(v)` `size` `align`。`new`・`cast`・`sizeof`にも渡せる）/ `obj`がその型か（構造体のlayout・配列の要素型と長さ・ポインタの要素型・スカラの数値種別） |
| `ffi.new("T[?]", n, init)` / `ffi.new("struct P[n]", [{...}])` | 可変長配列 / 構造体の配列（`StructArr`: `a[i]`が`Struct`の窓） |
| `ffi.cast(type, v)` | `"struct P"`は`Struct`の窓、`"int *"`・`"void *"`・`"char *"`は`Ptr`（`p[i]` `p[i] = v` `p + n` `p - n` `p - q` `p.str()` `p.is_null()` `p.addr()`）、`"uint8_t"`・`"double"`などはCの規則で変換した数値 |
| `ffi.metatype(type, mt)` | 構造体に`mt`の`__index`（メソッドのtableか`function(self, key)`）・`__newindex`・`__add` `__sub` `__mul` `__div` `__mod`（左右どちらが構造体でも）・`__len`・`__tostring`（`s.tostring()`）を与える |
| `ffi.tonumber(x)` / `ffi.copy(dst, "text"[, n])` | 数値はそのまま、ポインタ・viewはアドレス / 文字列のコピー（`n`省略時はNULも書く） |
| `a[i]` / `len(a)` | `Arr` `StructArr` `Ptr`で使える（クラスの`__index` `__setindex` `__len`、§10）。数値の要素・フィールド（`a[i]`、`s.x`）はインタプリタがSprintコードを介さずに直接読み書きする（`Arr`の添字は約20ns）。ビットフィールド・文字列・入れ子・範囲外・型違いは通常の経路でエラーになる。コンパイル済みコード（JIT）はこの読み書きをまだインライン化しない |

`long double`（コード`"f80"`、16バイト）はx86-64ではx87の80ビット拡張型、AArch64ではIEEE binary128。x86-64では引数はスタック渡し（16バイト境界）・返り値は`st(0)`、AArch64では上記のqレジスタで、関数・コールバック・構造体メンバ・配列に使える。Sprintの浮動小数はdoubleなので、値は出入りでdoubleに丸められる。`long double`を含む構造体の値渡しは未対応（エラー）。

関数に`Struct`・`Arr`・bufferを渡すと、そのaddressが渡る。Cが保持し続けるメモリは、Sprint側の値（`Arr`など）が生きている間だけ有効である。libraryは閉じない（`dlclose`しない）。

```sprint
import ffi
ffi.cdef("double sqrt(double); void qsort(void *b, size_t n, size_t sz, int (*cmp)(const void *, const void *));")
let c = ffi.open(nil)
let libc = c.bind(["sqrt", "qsort"])
print(libc.sqrt(2.0))
let a = ffi.array("i32", 4, [3, 1, 4, 2])
libc.qsort(a, 4, 4, (p, q) => ffi.view(p, "i32", 1).get(0) - ffi.view(q, "i32", 1).get(0))
print(a.to_array())            # [1, 2, 3, 4]    sprint run --allow-ffi demo.sp
```

## C++のバインディング生成（`tools/cxxgen.sp`）

C++そのものはFFIで扱えない（名前修飾・例外・テンプレート・vtable）ため、ヘッダから`extern "C"`のラッパーとSprintモジュールを生成する。

```
sprint run --allow-read=. --allow-write=. tools/cxxgen.sp --module geo --lib build/libgeo.so --out build shapes.hpp
c++ -std=c++17 -shared -fPIC -Itests/ffi/cxxgen -o build/libgeo.so build/geo_wrap.cpp shapes.cpp   # ラッパー＋自分のソース
```

`--out`に`NAME_wrap.cpp`（C++側）と`NAME.sp`（`import NAME`で使う）ができる。

- **クラス**: クラス1つがSprintのclass1つになる。コンストラクタ（`Point(3.0, 4.0)`）、const/virtualメソッド、オーバーロード（引数の個数と型で選ぶ）、既定引数、`close()`。単一継承は派生クラスが基底のメソッドを持つ（仮想関数は派生側が呼ばれる）。staticメソッドは`Class_name`、名前空間の自由関数と列挙（`Kind.Rect`、非scopedは`Blue`も）はモジュールの関数・定数になる。
- **型**: 整数・`float`/`double`・`bool`・列挙・`const char *`・`std::string`（値・参照）・数値ポインタ・`void *`・クラス（ポインタ・参照・値）・`std::vector<E>` / `std::set<E>` / `std::unordered_set<E>`（Sprintのarray。setは引数で重複を除き、戻り値は要素の並び）・`std::map<K, V>` / `std::unordered_map<K, V>`（Sprintのtable）。`E` / `V`は数値・`bool`・`std::string`・クラス（値または`T *`）、`K`は数値・`bool`・`std::string`。クラスの値を返すvector / mapはSprint側が各要素を所有し（コピーを`new`する）、`T *`や参照で返したものは所有しない（コンテナが生きている間だけ有効）。引数は`const`参照か値、戻り値は値か参照で、コピーして渡す（Cの側の変更は戻らない）。mapのtableは順序を持たず、キーは数値か文字列。値で返したクラスはSprint側が所有し、`close()`か回収（`ffi.collect()`時）で`delete`される。ポインタ・参照で返したものは所有しない。
- **`std::optional<T>` / `std::pair<A, B>`**: optionalは値か`nil`、pairは2要素のarrayとして渡し・受け取る（`T` / `A` / `B`は数値・`bool`・`std::string`・クラスの値）。
- **`std::tuple<...>` / `std::variant<...>`**: tupleは2〜4要素のarrayとして渡し・受け取る（要素は数値・`bool`・`std::string`・クラスの値）。variantは2〜4個の選択肢（数値・`bool`・`std::string`）を持ち、Sprintの値をそのまま渡す（`int`は整数の選択肢、`float`は浮動小数点の選択肢に当たり、整数しか選択肢にない値でなければ型が合うものを先頭から選ぶ）。戻り値は入っていた値になる。
- **`std::shared_ptr<T>` / `std::unique_ptr<T>`**（`T`は生成対象のクラス）: shared_ptrを返すと、Sprintのオブジェクトは共有所有の1票を持ち、`close()`か回収で手放す（戻り値を使わないときも票が残るので、不要なら`close()`する）。引数に渡すと、Sprintが所有するオブジェクトはその場で共有所有に移り、以後はC++側が保持していても安全に使える。借りているだけのオブジェクト（ポインタや参照で受け取ったもの）は、所有権を持たない`shared_ptr`になる。`unique_ptr`を返すと受け取ったSprint側が所有し、引数に渡すとSprintのオブジェクトは空になる（以後使えない）。
- **コールバック（`std::function<R(A...)>`）**: 引数に渡すSprintの関数が`ffi.callback`で呼べるC関数になる（`nil`なら空の`std::function`）。`A`は数値・`bool`・列挙・文字列・クラス（`T *`・参照。借り物として渡る）、`R`は`void`・数値・`bool`・列挙。`const std::function<..> &`で受ける引数はその呼び出しの間だけ有効で、終わると解放する。値で受ける引数（`on_event(std::function<..>)`のようにC++側が保持するもの）は解放しない（リークは仕様）。x86-64のみ（AArch64は`ffi.callback`が未対応）。
- **演算子・公開フィールド・既定引数・定数**: `+ - * / %`と`[]`は`__add`などになり、`== != < > <= >=`と単項`-`は`op_eq`・`op_lt`・`op_neg`、`()`は`op_call`、`& | ^ << >>`は`op_and`など、`=`は`op_assign`、`+= -= *= /=`は`op_iadd`などのメソッドになる。publicなデータメンバーは`get_x()` / `set_x(v)`と、`obj.x`の読み書きになる。既定引数は個数ごとに1つずつラッパーを作る（既定値の式は評価しない）。`constexpr`・`const`の整数定数（`1 << 2`や他の定数を使った式も可）はモジュールの`export let`になる。`inline namespace`・`namespace { }`・`extern "C" { }`・`using` / `typedef`の別名・`[[nodiscard]]`などの属性・`*_API`マクロ（`--strip NAME`で追加）・`= delete` / `= default`・`std::string_view`に対応する。
- **テンプレート**: 実体化を`--inst`で指定する（`--inst "geo::Stack<int, 4>"`、別名は`--inst "Stack<std::string, 2>=Stack_string"`、関数は`--inst "twice<int>"`）。クラステンプレートは型引数を置き換えた1つのクラスになり、名前は既定で`Stack_int_4`（`Name_` + 型引数）。関数は`twice_int`。既定のテンプレート引数は省略でき、ヘッダ内の`Stack<int>`という型もこのクラスとして扱う。テンプレートの本体はヘッダにある必要がある（`.cpp`にあるものは別途明示的実体化が要る）。可変長テンプレートとメンバーテンプレートは未対応。
- **例外**: C++の例外はラッパーで捕まえ、Sprintでは`CxxError`（`e.message`が`what()`）として送出される。
- **未対応**（警告を出して飛ばす）: 可変長・メンバーテンプレート、`std::ostream`を取る`<<`、それ以外の標準ライブラリ型（`std::any`・`std::array`など）、`shared_ptr`を要素にしたコンテナ、private/protectedのメンバー。多重継承・仮想継承の派生クラスは全ての基底のメソッド・フィールドを持ち、基底クラスの引数に渡すときはポインタが基底部分に補正される（`Duck`を`Swimmer &`に渡せる）。基底が公開でない・曖昧な場合はラッパーのコンパイルが通らない。
