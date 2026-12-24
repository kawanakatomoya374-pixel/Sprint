# Sprint Complete Syntax

Sprint の構文を 1 か所にまとめた参照書です。正本は `docs/spec/`（特に §3 字句、§4 構文、§11 制御フロー）で、ここは使う側から読めるように並べ直したものです。

- 「`sprint` の青いブロック」はすべて実際に動くコードで、`tools/check_syntax_doc.py` が全ブロックを実行して確かめます。実行しない書式の説明は `text` ブロックです。
- 版の印（2.1 など）は、その構文が入った版です。印のないものは 2.0 からあります。
- Sprint は **隠れた制御フローなし・隠れた割り当てなし**（spec §1.2, §1.3）を守ります。演算子オーバーロードやメタメソッドのような、見えないところでユーザーコードが動く構文はありません。

目次: 1 ソースと字句 / 2 リテラル / 3 変数と代入 / 4 演算子 / 5 文字列 / 6 条件と繰り返し / 7 match / 8 関数 / 9 class / 10 エラー・defer・with / 11 coroutine / 12 module / 13 糖衣構文の展開表 / 14 文法の早見表 / 15 コンパイルエラーになるもの

---

## 1. ソースと字句

```text
拡張子        .sp（BOM なしの UTF-8、改行は LF）
インデント    ASCII の空白 4 つ単位。タブは LexError
ブロック      「:」で始め、改行して 4 つ深くインデントする
行の継続      (), [], {} の内側では改行とインデントを無視する
識別子        ASCII のみ。[A-Za-z_][A-Za-z0-9_]*
```

```sprint
# 行コメント
#*
  ブロックコメント
*#
let total = (1 +
             2 +
             3)
print(total)
```

### キーワード

```text
and as assert break case catch class const continue defer elif else
export extends false for from func if import in let match nil not or
override pass panic return super throw true try while yield
```

文脈キーワード（普通の名前としても使える）: `enum`, `finally`, `with`, `init`, `self`。キーワードは `.` の直後のメンバ名、table リテラルのキー、名前付き引数の名前としても書けます（`t.match`、`{match: 1}`）。

### 空のブロック

空のブロックは書けません。何もしないときは `pass` を使います。

```sprint
func nothing():
    pass
nothing()
```

---

## 2. リテラル

| 種類 | 例 |
|---|---|
| `nil` / 真偽 | `nil` `true` `false` |
| 整数（64 bit） | `42` `0xFF` `0b1010` `0o17` `1_000_000` |
| 浮動小数点（binary64） | `3.14` `1e9` `2.5E-3` `1_0.5_0` |
| 文字列 | `"text"` `'text'` `"""複数行"""` `r"\n は 2 文字"` `f"x = {x}"` |
| array | `[1, 2, 3]` |
| table | `{a: 1, "b c": 2}` |

- 数字の `_` は桁の間に 1 個ずつだけ置けます。
- `1.` と `.5` は存在しません（`1.0`、`0.5` と書きます）。`077` のような 0 で始まる 2 桁以上の 10 進数もエラーです。
- 数値リテラルは符号を含みません（`-1` は単項 `-` と `1`）。

```sprint
print(42, 0xFF, 0b1010, 0o17, 1_000_000, 3.14, 1e3, 2.5E-3)
print(0xFF_FF, 0b1010_0101, 1_0.5_0)
```

### array と table

```sprint
let a = [1, 2, 3]
let t = {name: "sprint", "two words": 2, 3: "three", (1 + 1): "two"}
let x = 5
let shorthand = {x}            # {x: x}（2.3）
print(a[0], t.name, t["two words"], t[3], t[2], shorthand.x)
```

table リテラルのキーは、裸の名前（文字列キー）、文字列、整数、`(式)` のどれかです。

### 添字とスライス

`^n` は末尾から数えた位置です（`a[^1]` は最後の要素。負の添字 `a[-1]` はありません）。

```sprint
let a = [10, 20, 30, 40, 50]
print(a[0], a[^1], a[^2], a[1:3], a[:2], a[3:], a[^3:^1])
a[^1] = 99
print(a)
let s = "hello"
print(s[1:4], s[^1])
```

---

## 3. 変数と代入

```sprint
let x = 1               # 宣言（再代入できる）
const PI = 3.14         # 定数（再代入はコンパイルエラー）
let y                   # 初期化子なしは nil
x = 2
x += 5
x ..= "!"               # 文字列連結の複合代入
print(x, PI, y)
```

複合代入は `+= -= *= /= //= %= ..= **= &= |= ^= <<= >>=` です。`a[i] += 1` の `a` と `i` は 1 回だけ評価されます。

### 分割代入（2.1）

```sprint
let [a, b] = [1, 2]
let [head, ...rest] = [1, 2, 3, 4]
let {x, y: why} = {x: 10, y: 20}
let [p, q = 5, [r]] = [1, nil, [9]]
let {u, z = 2, ...others} = {u: 1, v: 3, w: 4}
print(a, b, head, rest, x, why, p, q, r, u, z, others.v)
```

- 既定値 `= 式` は、要素やキーが **無いとき** だけ評価します（`nil` が入っていればそのまま）。
- 末尾の `...名前` は残りを新しい array / table に集めます。

### 多重代入（2.3）

```sprint
let a = 1
let b = 2
a, b = b, a            # 入れ替え
let pair = [7, 8]
let x = 0
let y = 0
x, y = pair            # 右辺が 1 つなら添字で分解
print(a, b, x, y)
```

### `??=`（2.3）

```sprint
let cfg = {}
cfg.port ??= 8080      # nil のときだけ代入
cfg.port ??= 9090
print(cfg.port)
```

### walrus `:=`（式の中で代入）

```sprint
func f(n):
    return n * 2
if (n := f(3)) > 5:
    print("big", n)
```

`:=` は丸括弧の中の式として使います。

### スコープ

- ブロックごとに新しいスコープです。`if`・`while`・`for` の本体、`match` の各 `case` も同様です。
- 同じスコープで同じ名前を 2 回 `let` するとコンパイルエラーです。内側のスコープでは外側の名前を隠せます。
- 関数は外側の変数を closure として捕捉します（§8）。

---

## 4. 演算子

優先順位（強い順）:

| 優先 | 演算子 | 結合 |
|---:|---|---|
| 1 | `()` `[]` `.` `?.` `?[]` | 左 |
| 2 | `**` | 右 |
| 3 | 単項 `-` `~` | 右 |
| 4 | `*` `/` `//` `%` | 左 |
| 5 | `+` `-` | 左 |
| 6 | `..`（連結） | 左 |
| 7 | `<<` `>>` | 左 |
| 8 | `&` | 左 |
| 9 | `^` | 左 |
| 10 | `\|` | 左 |
| 11 | `==` `!=` `<` `<=` `>` `>=` `in` `not in` | 連鎖 |
| 12 | `not` | 右 |
| 13 | `and` | 左・短絡 |
| 14 | `or` | 左・短絡 |
| 15 | `??` | 左・短絡 |
| 16 | `\|>` | 左 |
| 17 | `x if c else y` | 右 |
| 18 | `func(...): e`、`x => e`、`(a, b) => e` | — |

代入は式ではなく **文** です（`a = b = c`、`f(x = 1)` の形の代入、`if x = 1:` はエラー。`f(x = 1)` は名前付き引数として別の意味になります。§8）。

```sprint
print(7 / 2, 7 // 2, 7 % 3, 2 ** 10, 2 ** 3 ** 2, -2 ** 2)
print(6 & 3, 6 | 3, 6 ^ 3, ~6, 1 << 4, 256 >> 2)
print("a" .. "b" .. 1)
print(1 < 2 < 3, 3 > 2 > 2)          # 連鎖: 中央は 1 回だけ評価（2.3）
print(not false, true and false, nil or "default", nil ?? "fallback")
print(2 in [1, 2], "a" not in {a: 1}, "ell" in "hello")
print(1 if true else 2)
```

- `/` は常に float、`//` は切り捨て除算（整数どうしなら整数）です。
- `..` は文字列連結で、数も文字列に変換して連結します。
- `or` / `and` は値を返します（`nil or "default"` は `"default"`）。`??` は左が `nil` のときだけ右を取ります（`0 ?? 1` は `0`）。
- 整数のオーバーフローはエラーです（折り返しません）。

### オプショナル連鎖（2.3）

```sprint
let user = {profile: nil}
print(user?.profile, user.profile?.name, user?["missing"])
```

`a?.b` と `a?[k]` は、`a` が `nil` なら `nil`（続きは評価しない）、そうでなければ通常のメンバ・添字アクセスです。

### パイプ `|>`（2.2）

```sprint
func double(x):
    return x * 2
func plus(x, n):
    return x + n
print(5 |> double)
print(5 |> plus(3) |> double)       # plus(5, 3) |> double
print("x" |> (s => s .. s))
```

`x |> f(a)` は `f(x, a)`、`x |> f` は `f(x)` です。右辺は呼出し・メンバ・括弧式です。

---

## 5. 文字列

```sprint
let name = "world"
print("tab\there", 'single', "quote \" and \u{3042} and \x41")
print(r"raw \n stays")
print(f"hello {name}, 1+2={1 + 2}, braces {{ }}")
print("""line1
line2""")
```

- エスケープ: `\\ \" \' \n \r \t \0 \xHH（00〜7F） \u{H…}`。
- `r"..."` は生文字列で、エスケープを解釈しません（2.3）。
- `f"..."` の `{式}` は左から右へ 1 回ずつ評価され、`to_string` と `..` の連結と同じ意味です（2.1）。同じ引用符を式の中では使えません。
- 文字列を `for` で回すとコードポイント（整数）が順に来ます。

---

## 6. 条件と繰り返し

### if / elif / else

```sprint
let n = 5
if n < 0:
    print("neg")
elif n == 0:
    print("zero")
else:
    print("pos")
```

条件は truthiness で判定します（`nil` と `false` が偽）。

### `if let` / `while let`（2.3）

```sprint
let d = {a: 1}
if let v = d["a"]:
    print("found", v)
else:
    print("none")

let queue = [3, 2, 1]
func next():
    if len(queue) == 0:
        return nil
    return queue.pop()
while let item = next():
    print(item)
```

`if let x = e:` は `e` を 1 回評価し、`nil` でなければ `x` を束縛して本体を実行します。

### while / for

```sprint
let i = 0
while i < 3:
    i += 1
print(i)

for x in [10, 20]:
    print(x)
for k, v in {a: 1}:
    print(k, v)
for idx, v in ["x", "y"]:
    print(idx, v)
for j in range(0, 10, 4):
    print(j)
for [a, b] in [[1, 2], [3, 4]]:
    print(a + b)
for n in [1, 2, 3, 4] if n % 2 == 0:
    print("even", n)
```

反復できるもの: array、table、iterator、coroutine、文字列。`range(stop)`、`range(start, stop)`、`range(start, stop, step)` は割り当てなしで回ります。

### ラベル・break・continue・ループの else

```sprint
outer: for i in range(3):
    for j in range(3):
        if j == 1:
            continue outer
        if i == 2:
            break outer
        print(i, j)

for x in [1, 2, 3]:
    if x == 9:
        break
else:
    print("no break")
```

`else` は、ループが `break` されずに終わったときだけ実行されます。

### 内包表記（2.2）

```sprint
print([x * 2 for x in [1, 2, 3]])
print([x for x in range(10) if x % 2 == 0])
print([[i, j] for i in range(3) for j in range(i)])
print({k: len(k) for k in ["a", "bb"]})
```

---

## 7. match

```sprint
func describe(v):
    match v:
        case 0:
            return "zero"
        case 1 | 2 | 3:
            return "small"
        case 10..20:
            return "teens"
        case [x, y] if x == y:
            return "pair of " .. to_string(x)
        case {kind: "circle", r: r}:
            return "circle " .. to_string(r)
        case "hi":
            return "greeting"
        case _:
            return "other"
print(describe(0), describe(2), describe(15), describe([4, 4]))
print(describe({kind: "circle", r: 3}), describe("hi"), describe(99))
```

- 上から順に試し、最初に一致した `case` の本体だけを実行します（fallthrough なし）。どれにも一致しなければ `MatchError` です。
- パターン: リテラル、`_`、名前（常に束縛）、`lo..hi`（両端を含む範囲）、`p1 | p2`、`[p, ...]`、`{key: p}`。名前は既存の変数と比べません。比べたいときはガード `case x if x == limit:` を使います。
- `case ... if 条件:` のガードが偽なら次の `case` へ進みます。

### 式としての match（2.2）

```sprint
let n = 3
let label = match n:
    case 1 => "one"
    case 2 => "two"
    case _ => "many"
print(label)
```

---

## 8. 関数

```sprint
func add(a, b = 10, ...rest):
    return a + b + len(rest)
print(add(1), add(1, 2), add(1, 2, 3, 4))
```

- 既定値は呼出しのたびに評価されます。可変個の引数は最後の `...名前` で受け、array になります。
- `return` の値を省くと `nil` です。
- 関数は第一級の値です。再帰、相互再帰、closure が使えます。

### 無名関数・アロー関数（2.2）

```sprint
let inc = x => x + 1
let add = (a, b = 10) => a + b
let k = () => 42
let sq = func(x): x * x           # 本体は 1 つの式
print(inc(1), add(1), k(), sq(5))
print([1, 2, 3].map(x => x * x))
let curry = a => b => a * b
print(curry(3)(4))
```

### closure

```sprint
func counter():
    let n = 0
    func step():
        n += 1
        return n
    return step
let c = counter()
c()
print(c())
```

### spread 呼出しと名前付き引数

```sprint
func f(a, b, c = 3):
    return a * 100 + b * 10 + c
let args = [1, 2]
print(f(...args), f(1, 2, c = 9), f(1, b = 5))
```

- `f(...配列)` は配列を位置引数に展開します（最後に 1 個）。
- `名前 = 式` の名前付き引数は位置引数のあとにだけ置けます。重複・存在しない名前は `TypeError` です。

### 複数の戻り値

```sprint
func divmod2(a, b):
    return [a // b, a % b]
let [q, r] = divmod2(17, 5)
print(q, r)
```

### 関数宣言の位置

`func` 宣言は文で、ブロックの中にも書けます。`export func` はモジュールの最上位だけです。

---

## 9. class

```sprint
class Point:
    let x = 0
    let y = 0

    func init(self, x, y):
        self.x = x
        self.y = y

    func length2(self):
        return self.x * self.x + self.y * self.y

class Point3 extends Point:
    let z = 0

    override func init(self, x, y, z):
        super(x, y)
        self.z = z

    override func length2(self):
        return super.length2() + self.z * self.z

let p = Point3(1, 2, 3)
print(p.length2(), p.x, p.z)
```

- フィールドは `let 名前 = 既定値` で宣言します。宣言していないフィールドへの代入はエラーです。
- コンストラクタは `init(self, ...)` で、第 1 引数は必ず `self` です。`ClassName(args)` で生成します。
- 継承は `extends`、上書きは `override func` です。`super(...)` は `init` の中で親の `init` を呼び、`super.メソッド(...)` は親のメソッドを呼びます。
- クラス宣言と `export` は、モジュールの最上位にだけ書けます。

### 演算子フック

メソッドを定義すると、通常の経路が失敗したときにだけ使われます。

| メソッド | 呼ばれる式 |
|---|---|
| `__index(self, k)` / `__setindex(self, k, v)` | `x[k]` / `x[k] = v` |
| `__add` `__sub` `__mul` `__div` `__floordiv` `__mod` `__pow` `(self, o)` | `x + o` など |
| `__radd` など | `o + x`（右辺だけがインスタンス） |
| `__len(self)` | `len(x)` |
| `__get(self, name)` / `__set(self, name, v)` | 属性の読み書き |

```sprint
class Vec:
    let x = 0
    func init(self, x):
        self.x = x
    func __add(self, o):
        return Vec(self.x + o.x)
print((Vec(1) + Vec(2)).x)
```

フックは、そのメソッドを定義したクラスのインスタンスにだけ働きます。詳しくは仕様の §10 を参照してください。

### enum

```sprint
enum Color:
    Red
    Green
    Blue = 10
    Alpha
print(Color.Red, Color.Green, Color.Blue, Color.Alpha)
```

メンバは 0 から数え、`= 整数` を書くとそこから続きます。`Color` は `{Member: 値}` の table です。

---

## 10. エラー・defer・with

### error 値と throw / try / catch / finally

```sprint
func risky(n):
    if n < 0:
        throw error("ValueError", "negative")
    return n * 2

try:
    risky(-1)
catch e:
    print(e.kind, e.message)
finally:
    print("cleanup")
```

- `throw` できるのは error 値だけです（`error(kind, message)` で作ります）。
- `catch` の名前は省略できます。`catch` を省略して `finally` だけも書けます。
- `finally` は、正常終了・`return`・`break`・`continue`・エラー伝播のどれで抜けるときにも最後に 1 回実行されます。
- `finally` の中の `return` は外の関数から戻りません。中で宣言した名前は外に見えません。
- 関数内の `finally` が代入・式・`if`・ループだけなら、関数を作らずにその場で実行するので速くなります。この場合、`finally` の中で起きたエラーのトレースバックには `<anonymous>` の行が出ません。`return`・`let`・`func`・`try`・`match`・`defer`・`yield` を含む `finally` とモジュール直下の `finally` は、これまでどおり関数として呼びます。

### try 式

```sprint
func risky(n):
    if n < 0:
        throw error("Neg", "neg")
    return n * 2
let a = try risky(4) else -1
let b = try risky(-4) else -1
let c = try risky(-4)
print(a, b, c)
```

`try e else d` は `e` が失敗したときに `d` を返し、`else` を省くと `nil` を返します。

### defer

```sprint
func work():
    defer print("done")
    for i in range(2):
        defer print("end of iteration", i)
    print("body")
work()
```

- `defer 呼出し` は、書いた文と同じブロックの終了時に、登録の逆順で実行されます。
- `defer` の式は呼出しで終わる必要があります。spread や `super` 呼出しは使えません。
- 引数は登録の時点で評価されます。呼べない値や引数の数の誤りも、登録の時点でエラーになります。
- 関数の中の `defer` と `with` は、関数呼出しも割り当ても増やさず、出口ごとにその場へ展開されます（意味は変わりません）。

### with（2.5）

```sprint
class Resource:
    let name = ""
    func init(self, name):
        self.name = name
        print("open", name)
    func close(self):
        print("close", self.name)

func use():
    with a = Resource("a"):
        with b = Resource("b"):
            print("using", a.name, b.name)
        print("only a")
    return "done"
print(use())
```

`with f = e:` と本体は、新しいブロックの中の `let f = e`・`defer f.close()`・本体と同じ意味です。ブロックを抜けるとき（`return`・`break`・`continue`・エラーを含む）に `f.close()` が実行されます。`with` は文脈キーワードなので、`let with = 1` のような名前も書けます。

### assert / panic

```sprint
assert 1 + 1 == 2, "arithmetic works"
print("assert passed")
```

`assert 条件, メッセージ` は条件が偽のとき `AssertionError` を投げます。`panic 式` は回復できない致命的エラーです。

---

## 11. coroutine

```sprint
import coroutine

func count_up(limit):
    let i = 1
    while i <= limit:
        yield i
        i += 1

let co = coroutine.create(func(): count_up(3))
let out = []
for x in co:
    out.append(x)
print(out)
```

- `yield 式` は文です（式の中には書けません。`let v = yield x` の形は書けます）。`yield` を含む関数は coroutine の中で動きます。
- coroutine は `for` でそのまま回せます。API は `coroutine` module（`create`、`resume`、`status` など）です。

---

## 12. module

```text
import net.http                  # 名前 http に束縛
import net.http as h             # 名前 h に束縛
from net.http import get, post as send
export let VERSION = "1.0"       # 最上位だけ
export func hello(): ...
export class Foo: ...
```

- `import` / `from ... import` は、ファイルの先頭の連続した import 群にだけ書けます。
- `export` は `let`・`const`・`func`・`class` の前に、モジュールの最上位で書きます。
- module の初期化は、プログラム開始時に 1 回だけ、決まった順序で行います。
- パッケージは `Sprint.toml`（`name`、`version`、`entry`、`[dependencies]`）で定義します。

---

## 13. 糖衣構文の展開表

| 構文 | 展開（意味） |
|---|---|
| `x => e` | `func(x): e` |
| `a \|> f(b)` | `f(a, b)` |
| `if let x = e: B` | `let $t = e; if $t != nil: let x = $t; B` |
| `while let x = e: B` | `while true: let $t = e; if $t == nil: break; let x = $t; B` |
| `for x in E if C: B` | `for x in E: if C: B` |
| `with f = e: B` | `{ let f = e; defer f.close(); B }`（ブロックで包む。関数内ではその場に展開） |
| `a < b < c` | `a < b and b < c`（`b` は 1 回評価） |
| `a, b = b, a` | 右辺をすべて評価してから左から代入 |
| `x ??= e` | `x` が `nil` のときだけ `x = e` |
| `f"a{e}b"` | `"a" .. to_string(e) .. "b"` |
| `{x}` | `{x: x}` |
| `a?.b` | `a` が `nil` なら `nil`、そうでなければ `a.b` |
| `try e else d` | `e` が失敗したら `d` |
| `try:` … `finally:` | `defer` で包んだ展開（関数内の単純な `finally` はその場に展開） |

---

## 14. 文法の早見表

文法の完全な EBNF は `docs/spec/04-syntax.md` §4.1 にあります。ここでは文の種類を一覧にします。

```text
単純文   pass | let | const | import | from | export | 代入 | 多重代入 | ??= | 式文
         return | break [名前] | continue [名前] | throw | defer | assert | panic | yield
複合文   if/elif/else | while [else] | for [else] | try/catch/finally | match
         with | func | class | enum | ラベル付きループ（名前: while/for）
```

---

## 15. コンパイルエラーになるもの（抜粋）

- 空のブロック（`pass` を使う）。
- `defer` の式が呼出しで終わらない、`defer` に spread がある。
- ブロックの外の `return`、ループの外の `break` / `continue`、存在しないラベル。
- 関数の中や途中の `import`、最上位以外の `class` / `export`。
- 同じパターンの中で同じ名前を 2 回束縛する。
- `match` で `case _` より後ろに `case` がある。
- lambda の本体に文を書く（本体は 1 つの式）。
- `a = b = c`、`f(x = 1)` を代入として使う、`if x = 1:`。
- `;` `!` `++` `--` `@` `$` `` ` `` など存在しない記号。

実行時のエラーは `error[Kind]: メッセージ` と呼出しの跡（trace）で報告されます。
