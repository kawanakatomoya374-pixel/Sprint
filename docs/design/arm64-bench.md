# 実機 arm64 での測定手順

qemu-user では正しさ(出力の一致)しか確認できず、速度は測れない。ここでは実機、特に **Android 端末** で測る手順をまとめる。
Android は arm64 の Linux カーネルなので、静的リンクした musl 版のバイナリがそのまま動く(iOS のような「実行可能メモリの禁止」はない)。

## 0. 先に知っておくこと

- Sprint の JIT は、匿名メモリを `mmap` → 機械語を書く → `mprotect(PROT_READ|PROT_EXEC)` → `__builtin___clear_cache` で実行する。
  Android でも `adb shell` から起動したプロセスと Termux では許可される。許可されない環境では JIT のコンパイルが失敗し、インタプリタに戻るだけで結果は変わらない(速度が出ない)。
- 実機で最初にやるのは **速度ではなく正しさ** の確認。qemu は命令キャッシュの整合性や W^X の方針をモデル化しないので、実機で初めて出る不具合がありうる。
- 測定値は SoC ごとに大きく違う。機種名と SoC をいっしょに記録すること。

## 1. 方法 A(推奨): adb で静的バイナリを送る

必要なもの: ホストに `adb`、`zig`(`python3 -m ziglang` でも可)、x86 の `build/sprint`(基準出力の生成用)。端末は「開発者向けオプション → USB デバッグ」を有効にして接続する。

```sh
make arm64-static ZIG="python3 -m ziglang"      # build/sprint-a64-static (musl, 静的)
tools/arm64/adb-bench.sh 5                       # 5 回の最良値。名前を足すと一部だけ測る: ... 5 fft hashint
```

`adb-bench.sh` がやること:

1. バイナリ、`tools/bench/*.sp`、`tests/cases` を `/data/local/tmp/sprint-bench` に送る。
2. 先に `device-tests.sh` で JIT のテスト群(`tests/cases/jit` と `lang`、しきい値 1 と 40)を実行し、失敗があれば警告する。
3. `device-bench.sh` で各ベンチを JIT あり / なしで測る。出力は `bench  jit_ms  nojit_ms  speedup  check`。
   `check` は JIT あり・なしの出力の一致と、x86 版の出力(`expected.md5`)との一致を示す。`ok` 以外は結果が壊れている。

`/data/local/tmp` 以外(アプリ専用領域や SD カード)に置くと、実行権限が付かないことがある。

## 2. 方法 B: Android だけで完結(Termux、PC 不要)

PC なしで、端末の中でビルドから測定まで行う。**この手順は実機で未検証**(私は端末を持っていないため)。詰まったら出力を教えてほしい。

1. Google Play ではなく **F-Droid か GitHub 版の Termux** を入れる(Play 版は更新されておらず、パッケージが取れない)。
2. Termux で:
   ```sh
   pkg install clang make git
   git clone <このリポジトリ> && cd Sprint
   git checkout ccr-4a4237ff-sjpcgc          # arm64 対応のブランチ
   sh tools/arm64/termux-bench.sh 5          # ビルド → テスト → ベンチ(5 回の最良値)
   ```
   ビルドは数分かかる。内部では `make arm64-native CC=clang` を使う。
3. 結果の表をそのままコピーして記録する。

注意: Termux のアプリ領域は `adb shell` と実行メモリの扱いが違う場合がある。`jit_ms` と `nojit_ms` がほぼ同じなら JIT が効いていない可能性があるので、方法 A(adb)でも測って比べる。

## 3. 測定の作法

揺らぎが大きいので、次を守る。

- **充電しすぎない・熱を持たせない**: 熱でクロックが落ちる。ケースを外し、ベンチの間に 30 秒ほど空ける。連続して測るなら画面は消さない(スリープでコアが切り替わる)。
- **機内モードにして、他のアプリを閉じる。** 省電力モードは切る。
- **大コアに固定する**: big.LITTLE では小コアに載ると数倍遅い。
  ```sh
  adb shell 'for c in 0 1 2 3 4 5 6 7; do echo $c $(cat /sys/devices/system/cpu/cpu$c/cpufreq/cpuinfo_max_freq); done'
  adb shell 'taskset f0 sh /data/local/tmp/sprint-bench/device-bench.sh ...'   # f0 = コア 4-7 (最大周波数のコアのマスクに合わせる)
  ```
  `taskset` が無い端末では、そのまま測って数回の最良値を取る。
- 回数は 5 以上にして **最良値** を使う(`device-bench.sh` の第 3 引数)。
- 比較は同じ端末の中で行う。「JIT あり / なし」の比(`speedup`)は端末間でも比べやすい。絶対時間は SoC に依存する。

### 例: POCO X7 Pro (Dimensity 8400-Ultra, Cortex-A725 x 8)

8 コアすべてが A725 だが周波数が違う(約 3.25 GHz x1 / 3.0 GHz x3 / 2.1 GHz x4)。どのコア番号がどれかは `cpuinfo_max_freq` で確認してから固定する。

```sh
adb shell 'for c in 0 1 2 3 4 5 6 7; do echo cpu$c $(cat /sys/devices/system/cpu/cpu$c/cpufreq/cpuinfo_max_freq); done'
# 例: 3.0 GHz の 3 コア(cpu4-6)だけを使う → マスク 70。最速の 1 コア(cpu7)だけなら 80。
adb shell 'taskset 70 sh /data/local/tmp/sprint-bench/device-bench.sh /data/local/tmp/sprint-bench/sprint /data/local/tmp/sprint-bench/bench 5'
```

Sprint の実行は 1 スレッドなので、最速コア(マスク 80 相当)に固定した値と、スケジューラ任せの値の両方を取ると、実使用での差が分かる。
HyperOS の省電力設定(バッテリー → 制限なし)と、充電中でないこと(充電中は発熱でクロックが落ちやすい)も確認する。

## 4. 記録するもの

`docs/design/bench-<日付>-arm64-<機種>.txt` として次を残す:

- 機種名、SoC(`adb shell getprop ro.product.model` / `ro.soc.model`)、Android のバージョン、使ったコア(周波数)。
- `device-tests.sh` の結果(passed / failed)。
- `device-bench.sh` の出力そのまま。
- 余裕があれば比較対象: Termux で `pkg install lua54 luajit` し、同じベンチの Lua / LuaJIT 版があれば同じ端末で測る。

## 5. 既知の注意

- `tests/cases/lang/mathfast.sp` の `math.exp(1)` は libm(musl / glibc / bionic)で最後の桁が変わりうる。実機でこのテストだけ落ちても JIT の不具合ではない。
- 実機で `device-tests.sh` が落ちたら、`SPRINT_JIT=0` と `SPRINT_TRACE_JIT=0` を順に付けて切り分け、`SPRINT_TRACE_JIT_DEBUG=1` / `SPRINT_JIT_DEBUG=1` の出力を添えて報告する(qemu で再現するかも確認する)。

## Profile-guided build on the device
`sh tools/arm64/device-pgo.sh [quick|full]` (Termux: `pkg install clang llvm libcompiler-rt`) builds an instrumented interpreter, trains it on the
benchmarks (quick: 25 of them, full: all) and the language tests, rebuilds with `-fprofile-instr-use`, and prints best-of-3 times of the plain -O2
build against the profile build, with and without the JIT, plus an output check. The result is `build-pgo/use/sprint-a64-native`. On x86 the same
technique gave about 7% (see docs/design/bench-luajit-gap.md); the phone numbers are not measured yet.

## PGO measured on the device (POCO X7 Pro, `device-pgo.sh quick`, best of 3, ms)

With the JIT most benchmarks move by less than 2%; the gains are bintrees 519 -> 462, sort 157 -> 145 and tbl 245 -> 226 (the C runtime: GC, tables).
Compiled code is not affected by PGO. Without the JIT, tak, bintrees, oop_alloc and richards gain about 11-13% but nbody and mandel lose 3-5%.
Decision: PGO is not part of the default build; `tools/arm64/device-pgo.sh` stays for anyone who wants it.
