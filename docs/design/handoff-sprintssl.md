# SprintSSL 引き継ぎ(2026-12)

## 作業場所
- リポジトリ: `/home/user/Sprint`(GitHub `kawanakatomoya374-pixel/Sprint`)
- **開発ブランチ: `ccr-4a4237ff-sjpcgc`**(この文書のコミットを含む。PR は頼まれるまで作らない)。同じ作業の元のブランチ `ccr-1a7448e8-jrnnvl`(`638d8fd` まで。以後の更新は入っていない)も origin に残っている。別系統として `claude/sprint-sprintos-handoff-9lkfcb`(SprintOS / JIT の作業。`docs/design/handoff-next-session.md`)があり、こちらとは混ぜない。
- 返答は日本語。コミット末尾に必ず:
  `Co-Authored-By: Claude Sonnet 5.5 <noreply@anthropic.com>` と `Claude-Session: https://claude.ai/code/session_01FXpEw1NcLtjiBiW2anCDnf`
- 機能ごとに「README(`sprintssl/README.md`)と計画(`docs/design/sprintssl-plan.md`)を更新 → 全テスト → コミット・push → 日本語で報告」。
- 検証に必要なツールのインストールは許可済み。Stop フックが未コミット変更を催促するので、コミットと push は都度行う。push が弾かれたら `git fetch origin <branch> && git merge --no-edit FETCH_HEAD` して再 push(過去に MIT License の追加コミットで 1 回あった)。

## 目標
Sprint 言語で書いた実用 TLS ライブラリ(TLS 1.2/1.3、レガシー 1.0/1.1、QUIC/HTTP/3、一般的な TLS ライブラリの機能)。OpenSSL / BearSSL / Go / aioquic と相互接続して検証。速度は重視(重い所は C / asm 可)。

## 実装したもの(すべて `sprintssl/` 配下、Sprint は `sp/`、C は `c/`)
- **暗号(C)**: AES(AES-NI + ビットスライス定数時間フォールバック)、AES-GCM、ChaCha20-Poly1305、SHA-1/2/3、HMAC、HKDF、HMAC-DRBG(失敗時は閉じる)、X25519 / Ed25519(51bit リム)、P-256 / P-384 / P-521(定数時間、固定基点コムテーブル、MULX/ADX 版 Montgomery、cpuid で切替)、RSA(CRT)、ML-KEM-768(X25519MLKEM768 ハイブリッド)、HPKE。
- **TLS 1.3**: HelloRetryRequest、再開(チケット)、KeyUpdate、クライアント証明書、0-RTT(アンチリプレイ)、ECH(GREASE と HRR 越え含む)、証明書圧縮(zlib / brotli / zstd、受信は自前デコーダ、送信は自前エンコーダ。順序はクライアント指定、`cert_send_algs` で上書き)、OCSP ステープル検証、ML-KEM。
- **TLS 1.2**: ECDHE + AEAD、拡張マスターシークレット、チケット(RFC 5077)。**TLS 1.0/1.1**(`legacy` で opt-in): AES-CBC-HMAC-SHA1(AES-NI 4 ブロック並列復号)、チケット、クライアント証明書。CBC のレコード検証は分岐なし(Lucky13 のパディング長の漏れは意図的な残存。コードに印あり)。
- **X.509 / 鍵**: 証明書パース・チェーン検証(名前制約、ポリシー、EKU、KU)、PEM/PKCS#8 鍵、ECDSA / EdDSA / RSA-PKCS1 / PSS。
- **QUIC**(`sslquic.sp`): パケット層、フレーム、ACK、損失回復、ストリーム、フロー制御、0-RTT、Retry、コネクションマイグレーション(パス検証)、preferred_address、ECN。aioquic と双方向で相互接続。
- **HTTP**: HTTP/2(HPACK、フロー制御、多重化)、HTTP/3(QPACK 静的・動的テーブル、サーバープッシュ、425)。
- **サーバー/クライアント**: TLS サーバー(ClientHello 解析、ALPN、SNI、クライアント認証、チケット鍵)、keylog、exporter。

## このセッション後半の仕事(直近のコミット)
| コミット | 内容 |
|---|---|
| `4ba6e37` | brotli/zstd 証明書圧縮の送信側(自前エンコーダ。静的辞書・文脈モデルなし) |
| `091ecc8` | AES-NI CBC |
| `b82f082`, `b5d66fb`, `305cfb8`, `81aa47b` | プロトコルファジング、DoS 上限、定数時間検証、libFuzzer(C) |
| `b9b86a1`, `fc9ba86`, `722aaee`, `ce12d0e` | **Sprint コードのカバレッジ誘導ファジング(`tools/covfuzz`)** |
| `16f7793` | BearSSL との速度比較ベンチ(`tools/bench_tls`) |
| `ac21287`, `06bcb5d` | レコード層の速度改善 |

### 検証・堅牢化
- `tests/fuzz_proto.sp`(`make fuzz-sprintssl ROUNDS=40 SEEDS=10`): TLS 1.3/1.2 の各メッセージ変異(ワイヤ上と暗号化前の平文。`Conn.fuzz_hook` はテスト専用)、QUIC データグラム・フレーム、H3 / H2 / QPACK / HPACK。
- DoS 上限: ハンドシェイクメッセージ長(サーバー 131072 / クライアント 1048576)、連続する空レコード 32、データなしレコード 64/`read()`、QUIC `Reasm` 断片 1024、ACK 遅延クランプ、QUIC 可変長整数の検査(`rvi()`)。テストは `sprintssl/tests/dos_test.sp`(`--max-heap 268435456`)。
- C のデコーダ(brotli / zstd / zlib)・AEAD・CBC・ML-KEM・EC・Ed/RSA の libFuzzer ターゲット(`tools/libfuzz/run.sh`)。長時間実行(10 ターゲット × 10 分、約 6600 万回)で、zstd FSE 記述のオーバーランを 1 件修正した以外は無し。
- 定数時間: valgrind による ctgrind(`sprintssl/tests/ct_test.sh`、`ct_more.c`)、dudect 風タイミング(`make test-sprintssl-timing N=200000`)。
- **`tools/covfuzz`(新規)**: VM を `-DSP_COVSTEP` でビルドすると命令辺をカウンタに記録(`src/runtime/vm_loop.inc` の `COVSTEP`)、libFuzzer に登録。1 つの VM でターゲットスクリプトを実行し、`fuzz.register` したコールバックを入力ごとに `sp_call`。JIT オフ、決定的モード、1 入力 2000 万命令の予算(超過は hang として abort)。ターゲット(`tools/covfuzz/targets/*.sp`): x509、hpack、qpack、h2、clienthello、quicframes、h3、tls_client。実行: `sh tools/covfuzz/run.sh [秒] `(`TARGET=h2` など、`JOBS`)。シードは `build/sprint run --allow-read=sprintssl --allow-write=build/covfuzz tools/covfuzz/seeds.sp` で作る(x509 のシードは PEM から DER を取り出して `build/covfuzz/corpus/x509/` に置く)。コーパスはコミットしていない。**8 ターゲット × 30 分(約 7600 万回)で見つかった問題は HTTP/2 の空ヘッダー名(トレーラー)の `IndexError` 1 件のみ**(修正済み、`h2_test.sp` に回帰テスト)。
  - 注意: 埋め込みの `bundled.c`(`make -s all` で再生成)に Sprint モジュールが入っているので、`sprintssl/sp/*.sp` を直したら **`make -s all` を先に実行**してから covfuzz を走らせる。そうしないと古いコードを試す。
  - h3(150/秒)と tls_client(500/秒)はハンドシェイクが重く遅い。quicframes は 500 入力ごとに接続を作り直すので完全には決定的でない。

## 速度(BearSSL 0.6 との比較。`tools/bench_tls/`)
測定条件: 同一プロセス内でクライアントとサーバーをメモリバッファで接続、TLS 1.2 ECDHE-ECDSA P-256 AES-128-GCM、同じ証明書チェーン、2.1 GHz Xeon の共有 VM(4 vCPU)、数回(±15% 程度揺れる)。`sprint run --allow-read=sprintssl --allow-clock tools/bench_tls/sprintssl_bench.sp [12|13] [ハンドシェイク数] [バルクバイト数]` と `bearssl_bench.c`(コンパイル方法はファイル先頭のコメント。BearSSL 0.6 ソースが必要)。

| 項目 | SprintSSL | BearSSL 0.6(標準構成) |
|---|---|---|
| ハンドシェイク(両側、チェーン検証込み) | 2.0〜2.6 ms(TLS 1.3 も約 2.8 ms) | 7.4〜7.9 ms |
| 一括転送 TLS 1.2(ペイロード) | 約 410〜570 MiB/s(改善前 270〜290) | 670〜750 MiB/s |
| 一括転送 TLS 1.3 | 約 350〜410 MiB/s | 該当なし |

- ハンドシェイクは Sprint が約 3 倍速い(P-256 の MULX/ADX 版)。BearSSL は asm の曲線実装を足せば縮む可能性あり。
- 生の GCM は Sprint 側の C が 16 KB で 3.9 µs(約 4 GB/s)で、BearSSL の 5.5 µs より速い。一括転送の差は GCM 本体ではなかった。
- 今回見つけて直した原因: ①GC がごみをまとめて解放するたびに glibc がヒープ末尾を返し、次の 16 KB 確保でページを触り直す(`typed.u8(16000)` 5〜6.8 µs。CLI の `mallopt(M_TRIM_THRESHOLD 16MiB, M_TOP_PAD 1MiB)` で 1.1〜1.9 µs)、②AEAD の結果を一時バッファ経由でコピーしていた(`typed_u8_new_nz` で直接書く)、③`ssltls.sp` のレコード 1 つあたり約 10 回の 16 KB コピー。
- 新しい AEAD ネイティブ引数(`sslcore_sp.c` の `aead_common` のコメント参照): `gcm_seal` / `chacha_seal(key, nonce, aad, data[, prefix[, trailer]])`(prefix は結果の先頭、trailer は TLS 1.3 の内側タイプ)、`gcm_open` / `chacha_open(key, nonce, aad, data[, off, len[, strip]])`(入力バッファ内の範囲をその場で開く。strip=1 で `[type, plaintext]` を返す)。
- 失敗した試み(破棄): AES-GCM の 8 ブロック並列 CTR + Karatsuba GHASH は既存の 4 ブロック版より遅かった(3.9 → 8.8 µs)。
- 残りの差(TLS 1.2 で約 1.3〜1.8 倍)は、16 KB レコード対あたり約 40 µs のうち暗号 22 µs 以外(Sprint のループ、コルーチン切替、確保)。縮めるにはレコードの組み立てと暗号を C 側にまとめるしかないが、費用対効果は低いと判断して止めた。
- **未測定**: RSA、ChaCha20-Poly1305、aarch64、BearSSL に asm 曲線を足した場合、実運用の TCP 往復込みの負荷。

## 言語・VM 側の速度改善(参考)
- Sprint 言語本体の JIT / VM 最適化(トレース JIT、純粋関数のコンパイル、`array.sort`、テーブル、GC しきい値など)は別系統のブランチ・文書にある: `docs/design/handoff-next-session.md`、`perf-policy.md`、`tiered-jit.md`、`slow-spots.md`、`luajit-study.md`。ベンチは `python3 tools/bench/all.py -n 3`。
- 本ブランチで VM / ランタイムに入れた変更: `vm_loop.inc` の `COVSTEP`(通常ビルドでは何もしない)、`vm_new_native_obj_nz` / `typed_u8_new_nz` / `typed_u8_truncate`(ゼロ埋めなし確保、長さの短縮)、CLI の `mallopt`(trim しきい値)。埋め込み API は `src/sprint.h`(`sp_vm_new` / `sp_compile` / `sp_run` / `sp_call` / `sp_ref` / `sp_register_module`)。
- Sprint 言語の癖: 配列の `==` は深い比較ではない、配列の `+` は不可(`sslcore.concat`)、ラムダは式のみ、`int()` は無く `to_int`、型付き配列の `slice` は範囲外で IndexError、文字列の `slice(0, 1)` も空文字列で IndexError(`starts_with` を使う)、スクリプトは `./build/sprint run [--max-heap BYTES] --allow-read=sprintssl FILE [ARGS]`。**`sprintssl/sp/*.sp` を直したら `make -s all`**(バンドルの再生成。忘れると変更が効かない)。ビルドは `-Werror` と厳しい警告(スタック使用量、`frame-larger-than 20480`、`maybe-uninitialized` など)。

## テスト(現状すべて通過)
- `sh tests/run_tests.sh`(747 件)
- `make test-sprintssl BRSSL=$S/ref/bear/bearssl-0.6/build/brssl GOSERVER=$S/gosrv/goserver GOCLIENT=$S/gosrv/goclient GOH2=$S/gosrv/goh2 OPENSSL35=$S/ossl/inst/bin/openssl`(`S=/tmp/claude-0/s/233515370875/scratchpad`、`LD_LIBRARY_PATH=$S/ossl/inst/lib`。`GOMLKEM` は付けない。実行前に `pkill -f goserver; pkill -f s_server`)。**`$S` 配下は /tmp なので消えている可能性あり**。無ければ BearSSL 0.6、Go 1.24(goserver / goclient / goh2 は `sprintssl/tests/interop/*.go` からビルド)、OpenSSL 3.5(brotli/zstd 有効)を再構築する。
- `make test-sprintssl-a64`(aarch64 クロス + qemu)、`python3 sprintssl/tests/interop_quic.py ./build/sprint`(aioquic)、`sh sprintssl/tests/ct_test.sh`(valgrind + Wycheproof)、`sh sprintssl/tests/accel_test.sh`(ハードウェア経路とポータブル実装の突き合わせ)、`make fuzz-sprintssl`、`make test-sprintssl-timing`、`sh tools/libfuzz/run.sh [秒]`。
- 長い待ちには `sleep` ではなく Monitor かバックグラウンド実行(`until` ループ)を使う。

## 正直に言える残りの穴
- **外部監査なし**。実績もなし(BearSSL との最大の差)。
- 定数時間の測定は混雑した共有 VM 上の dudect のみ(ChaCha-Poly の |t| 3〜9 はノイズ疑い、静かな機械で再測定が必要)。aarch64 の定数時間は未測定。CBC の Lucky13 パディング長の漏れは意図的に残している。
- Sprint 側のカバレッジ誘導ファジングは 8 ターゲットを実装したが、h3 / quicframes はまだカバレッジが伸びていた。数時間規模の実行と、構造化入力(メッセージ単位の変異)は未実施。
- 速度は BearSSL に対し、一括転送でなお 1.3〜1.8 倍遅い。メモリ・サイズは Sprint VM 上で動く分、BearSSL より桁違いに重い。

## 次の候補(優先度順の目安)
1. covfuzz を数時間回す(h3、quicframes、tls_client)と、構造化入力(メッセージ番号 + 置換バイト列)の変異器。
2. RSA / ChaCha20-Poly1305 / aarch64 の速度測定と、必要なら C 側への移行。
3. レコードの組み立て + 暗号を C にまとめる(一括転送をさらに縮めたい場合)。
4. 静かな機械での dudect 再測定、aarch64 の定数時間測定。
5. 外部のレビュー・監査の手配(最大の信頼性の穴)。
