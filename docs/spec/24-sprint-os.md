# 24. Sprint OS (ブート可能なOS)

起動方法は2通り（どちらも同じカーネルで、`make os-test` / `make os-img-test` が同じ検査を行う）:

- `make os`（または `make os-iso`）で `build/os/sprintos.iso`（GRUB / Multiboot2、x86-64）を作る。必要: `musl-tools`, `grub-pc-bin`, `xorriso`, `mtools`、テストに `qemu-system-x86`。
- `make os-img` で `build/os/sprintos.img` を作る。**ブートローダーも Sprint 製**（`os/boot/sprintboot.sp`。GRUB・外部アセンブラ・Cのブート処理は使わない）。生のディスクイメージで、`make os-img-run`（QEMU、`-drive format=raw`）で起動する。必要なのは `musl-tools` と `qemu-system-x86` だけ。

## Sprint 製ブートローダー（os/boot/sprintboot.sp）

`import asm`（§15.21）で組む。構成は2段:

1. **ステージ1**（MBR、512バイト）: INT 13h 拡張でステージ2を 0x8000 へ読む。
2. **ステージ2**（リアルモード）: A20 を有効にし、VBE で 1024x768x32 のリニアフレームバッファを設定し、ACPI RSDP を探し（EBDA、0xE0000〜0xFFFFF）、E820 のメモリマップを集め、Multiboot2 の情報構造（コマンドライン・メモリマップ・フレームバッファ・RSDP タグ）を 0x30000 に作る。続いてカーネルの `PT_LOAD` セグメントを、ディスクから 1 MiB 以上へ読み込む（バウンスバッファ経由。コピーの間だけ unreal モードで ES を 4 GiB 幅にする）。最後に 32 ビット保護モードへ移り、GRUB と同じ規約（`eax = 0x36d76289`、`ebx` = 情報構造）でカーネルの Multiboot2 入口へ飛ぶ。

カーネルの ELF は**イメージ生成時に Sprint が解析**する（`fs.read_bytes`）。各セグメントをセクタ境界に置き、(LBA, 配置先, ファイルサイズ, メモリサイズ) の表をステージ2に埋めるので、16ビットのローダーは ELF を理解しなくてよい。カーネルのコマンドライン（`init=...`）もイメージ生成時の引数である。

## UEFI（os/boot/uefiboot.sp、`make os-uefi`）

`build/os/sprintos-uefi.img` は GPT のディスクイメージで、FAT32 の EFI System Partition を持つ（`\EFI\BOOT\BOOTX64.EFI` と `\SPRINTOS.BIN`）。**イメージ生成からローダーまで全部 Sprint**: ローダーは `asm` モジュールで組んだ x86-64 の EFI アプリ（Microsoft ABI）で、`os/boot/uefi_pe.sp` が PE32+ に包み、`os/boot/diskimg.sp` が GPT（CRC32 付き）と FAT32 を書く。QEMU では OVMF（`apt install ovmf`）で起動する（`make os-uefi-run`、`make os-uefi-test`）。

ローダーは次を行う: GOP で 1024x768 のモードを選び、構成テーブルから ACPI RSDP を探し、`SPRINTOS.BIN`（カーネルの `PT_LOAD` セグメントを連結したもの。アドレスと大きさの表はローダーが持つ）を起動元のボリュームから読み、Multiboot2 の情報構造（コマンドライン・フレームバッファ・RSDP・メモリマップ）を 1 MiB 未満に作り、`ExitBootServices` を呼ぶ。その後、低メモリに置いた小さなトランポリンが、32 ビット保護モードへ降りてページングとロングモードを切り、カーネルのセグメントを所定のアドレスへコピーして（bss をゼロ埋めし、UEFI のページテーブルを壊す心配がない）、`eax = 0x36d76289`、`ebx` = 情報構造でカーネルの Multiboot2 入口へ飛ぶ。カーネルは BIOS / GRUB と同じものを使う。

**カーネルは再配置可能**: ファームウェアは自分の領域（OVMF は ACPI NVS を 8 MiB に置く）を持つので、カーネルを 1 MiB 固定には置けない。カーネルは `-Wl,-q`（`--emit-relocs`）でリンクされ、64 ビットの `kernel.elf` が再配置情報を保つ（`kernel32.elf` は `objcopy` で再配置セクションを除いた変換）。イメージ生成時に Sprint（`elf32.relocs`）が、イメージ内のアドレスを持つスロット（`R_X86_64_64` は 8 バイト、`R_X86_64_32/32S` は 4 バイト。PC 相対・TLS・絶対シンボルは対象外。約 9000 件）を表にして `SPRINTOS.BIN` の末尾に付ける。ローダーは `AllocatePages(AllocateMaxAddress, 4 GiB 未満)` でファームウェアが確保した空きブロックへセグメントを置き、トランポリン（ページングを切った 32 ビット）が表の全スロットに「新しい基点 − リンク基点」を足してから、新しい入口へ飛ぶ。カーネルの空きメモリ計算は、配置場所に依存しないよう、カーネルのイメージ（`__image_start`〜`_end`）と Multiboot2 情報だけを除外し、1 MiB 以上の残りを全部使う（以前は `_end` より上だけだった）。QEMU/OVMF（256 MiB）では約 192 MiB 付近に置かれて動く。

制約: 位置はファームウェア任せだが、4 GiB 未満の連続した空きブロック（約 24 MiB）が要る。Secure Boot 未対応。実機では未検証。

## ブートメニュー（os/boot/boot_menu.sp）

BIOS ローダーも UEFI ローダーも、カーネルを起動する前にメニューを出す（画面とシリアルポートの両方。画面は BIOS ではテキストモード、UEFI では ConOut）。メニューの内容はイメージ生成時の文字列で決める: `"TIMEOUT[/DEFAULT];ラベル|コマンドライン;..."`（`;` を含まない文字列は固定のコマンドラインで、メニューを出さずに起動する。テスト用イメージはこれ）。`make os-img` / `os-uefi` / `os-hybrid` のイメージは `OS_MENU`（既定: デスクトップ、セルフテスト、シリアルを止めたデスクトップの3項目、3秒）を使う。

キー（キーボードとシリアルの両方）: ↑↓（または `k` `j`）で選択、`1`〜`9` で選んで即起動、Enter で起動、`e` でコマンドラインを編集（Enter で起動、Esc で戻る。BackSpace、印字可能文字、最大127文字）。カウントダウン中に何かキーを押すと止まる。時間切れで既定の項目が起動する。

カーネルが解釈するコマンドライン: `init=NAME`（最初のユーザープログラム。既定 `boot`）と `quiet`（シリアルポートへの出力を止める。パニックと例外は出る）。シリアルコンソールの切り替えは、この `quiet` を含む項目と含まない項目をメニューに並べることで行う（メニュー自体は常に画面とシリアルの両方に出る）。`make os-menu-test` が、BIOS・UEFI・ハイブリッド（両方のファームウェア）で、数字キーによる選択、`quiet`、編集、カウントダウンを QEMU モニターのキー入力で確かめる。

## Secure Boot（UEFI）

UEFI ローダー（`BOOTX64.EFI`）は **Sprint 製の署名ツール**（`os/boot/authenticode.sp`、`os/boot/sbsign.sp`）で Authenticode 署名できる。鍵と証明書は外部で用意する（`openssl req -x509 -newkey rsa:2048 -nodes ...`）。署名は SHA-256 + RSA（PKCS#1 v1.5）の PKCS#7 SignedData で、イメージのハッシュ（チェックサム・証明書テーブルの項目・証明書データを除く）を `SpcIndirectDataContent` に入れ、`WIN_CERTIFICATE` として PE に付ける。RSA は `os/boot/bn.sp`（24 ビットの足、モンゴメリ乗算、中国人剰余定理）、ASN.1 / PEM は `os/boot/der.sp` で Sprint から実装し、署名の直後に公開指数で自己検証する。OpenSSL を使う `sbverify` が Sprint 製の署名を受け付けることを `make os-secureboot-test` が確かめる。

信頼の連鎖: (1) ファームウェアが `db` の証明書でローダーの署名を検証する（未署名・別の鍵は `Access Denied`）。(2) ローダーはカーネルのファイル `SPRINTOS.BIN` の **SHA-256 を自分で計算**し（x86-64 アセンブリ、`os/boot/sha256_asm.sp`。ホストで `os/boot/test_sha256.sp` がネイティブの `hash.sha256` と突き合わせる）、**署名されたローダーイメージの中に埋め込んだハッシュ**と比べ、違えば起動を拒否する（署名されたローダーが、そのカーネルだけを起動する）。(3) `SecureBoot` 変数が 1 のとき、メニューはコマンドラインの編集を許さない（選べるのはイメージ生成時に署名の中へ入れた項目だけ）。

`make os-secureboot-test`（要: OVMF の Secure Boot 版、`openssl`、`virt-fw-vars`（`pip install virt-firmware`）、`sbverify`（`sbsigntool`）、q35 + SMM の QEMU）は、鍵を作って OVMF の PK / KEK / db に登録し、次を確かめる: 署名したローダーが起動する、未署名と別の鍵はファームウェアが拒否する、カーネルを1バイト変えると署名済みローダーが拒否する、Secure Boot が有効ならメニューの編集ができず無効なら編集できる。`make os-secureboot-image` は、使い捨ての鍵で署名したハイブリッドイメージを作る（**テスト用の鍵**。実用には自分の鍵を使うこと。鍵の登録はファームウェアの設定か `virt-fw-vars` で行う）。

制約: BIOS 経路には Secure Boot はない。鍵の生成と登録は外部ツール任せ（Sprint が行うのは署名と検証）。署名アルゴリズムは SHA-256 + RSA のみ。Microsoft の証明書による署名（shim 経由）や、カーネル自体の署名は扱わない（カーネルはローダーに埋め込んだハッシュで守る）。実機では未検証。

## ハイブリッドイメージ（os/boot/hybridboot.sp、`make os-hybrid`）

`build/os/sprintos-hybrid.img` は **1本のディスクで BIOS と UEFI の両方から起動する**（イメージ生成・両方のローダーとも Sprint 製）。

| 場所 | 中身 | 使うのは |
|---|---|---|
| LBA 0 | 保護 MBR。ブートコードは BIOS ステージ1（446バイト以内）、パーティション表は 0xEE の1件（起動可フラグ付き） | BIOS が実行する。UEFI はコードを無視する |
| LBA 1〜33 | GPT ヘッダとパーティション表 | UEFI |
| パーティション1 | GPT の「BIOS boot」領域（LBA 2048〜）: BIOS ステージ2とカーネルのセグメント | ステージ1が読む |
| パーティション2 | ESP（FAT32）: `\EFI\BOOT\BOOTX64.EFI` と `\SPRINTOS.BIN` | UEFI ファームウェアが起動する |

どちらのローダーも同じカーネルの Multiboot2 入口に入る。カーネルは両方で同じもの（BIOS 側は 1 MiB に置き、UEFI 側は再配置して置く）で、カーネルのビルドは1つで済む。`os/boot/bios_loader.sp` / `uefi_loader.sp` / `elf32.sp` / `diskimg.sp` は、単独の BIOS イメージ（`sprintboot.sp`）・単独の UEFI イメージ（`uefiboot.sp`）・ハイブリッド（`hybridboot.sp`）が共有するモジュールで、単独イメージの出力はモジュール化の前後でバイト単位で変わらない。`make os-hybrid-test` は同じイメージを SeaBIOS で、続いて OVMF で起動して同じ検査を行う（`os-hybrid-run` / `os-hybrid-uefi-run` で手動起動）。

## JIT

カーネル（Ring 0）の Sprint VM も、ユーザープロセス（Ring 3）の Sprint VM も、x86-64 の JIT（領域 JIT・TraceJIT・純関数 JIT）付きでビルドされる。JIT コードは匿名 `mmap` のページに置く: ユーザー側は `mmap` が常に実行可能なページを返し（NX は使わない）、`mprotect` は成功を返す。コンテキストスイッチは `fxsave`/`fxrstor` で SSE の状態を保存するので、float を使う JIT コードも切り替えをまたいで壊れない。`make os-test` / `os-img-test` は、CPU バウンドのジョブ（4本）が 1 CPU で 4.5 秒未満で終わること（インタプリタだけだと約 7.8 秒、JIT で約 1.8 秒）を検査する。

## カーネルの mmap（修正）

`mmap` のエミュレーションは、要求サイズではなく**ページに切り上げた全体**をゼロで埋める。musl の malloc は mmap した領域の末尾（要求サイズの後ろ）のガードバイトを読むため、以前は前の持ち主のデータが残っていると、メモリ量が大きい環境（256 MiB 以上）で `free()` の整合性検査に失敗して止まっていた。

## 構成

- **薄いC/asm** (`os/boot`, `os/kernel`): 起動(32→64bit)、GDT/TSS/IDT、SYSCALL入口、トラップの保存/復帰、`hw` モジュール(ポートI/O、物理メモリpeek/poke、framebuffer、ctx切替)。
- **ポリシーは全てSprint** (`os/sprint`): `kmem`(物理ページ)、`vmm`(4段ページテーブルの構築/走査/解放)、`kelf`(ELFローダ)、`kproc`(プロセス/メモリ領域/要求時ページング)、`ksys`(Linux互換syscall表)、`osmain`(カーネル本体ループ)、`ps2`/`rtc`(ドライバ)。
- **Ring 3**: `os/user/umain.c` は同じSprintインタプリタを静的PIEでビルドしたもの（リンクは `os/tools/link_userland.sh`。`musl-gcc -static-pie` の結果が ET_DYN・PT_INTERP なし・DT_NEEDED なしの静的PIEであることを検査し、古い `musl-gcc.specs` で動的PIEになったときは `rcrt1.o` を明示して作り直す）。`os/user/*.sp` が各プロセスの中身で、**各ユーザプロセスは独立したSprint VM**。カーネルは `initrd.S` で組み込んだ ELF を `kelf` でロードする。
- **トラップモデル**: `hw.enter(ctx)` はユーザ空間へ入り、トラップ/syscall でベクタ番号(256=syscall)を返してカーネルのSprintループに戻る。

## 現状 (2.8.0)

動作 (すべて `make os-test` がQEMUで検証する):

- **プリエンプション**: LAPICタイマ (ベクタ0x20、10msスライス、TSCで校正) で `sched.sp` がラウンドロビン。状態は run/on/sleep/wait/zombie。
- **プロセス**: syscall 1000=spawn、1001=wait、35=nanosleep。`init=NAME` カーネルコマンドラインで最初のユーザプログラムを選ぶ (既定 `boot`)。
- **SMP**: ACPI MADTをSprintで解析し、INIT+SIPI(2回)でAPを起動 (`ap_tramp.S`)。大カーネルロック(BKL)の下でSprint VMへ1CPUずつ入る。ユーザ空間の計算は並列に走り、4本のCPU負荷ジョブは1CPU比で約半分の時間 (2CPU)。再スケジュールIPIはベクタ0x21。
- **Ring 3 デスクトップ**: `os/user/desktop.sp` が独立したSprint VMで、syscall 1002でフレームバッファを自分のアドレス空間にマップ (DEVICEビット: 解放対象外)、1003でPS/2入力、1005 poweroff、1006 meminfo、1008 rtc、1009 reboot。特権syscallは `p.gui` のプロセスだけ。描画は `gui` / `wm` / `proc` / `vfs` を使い、カーソルはハードウェア風に別描画。
- **IPC / 共有メモリ**: syscall 1010 shm_create、1011 shm_open、1012 shm_close (共有ページはDEVICEビットで解放対象外にし、`shm.sp` が参照を数えて最後のunmapで返却)。1013 msg_send(pid, buf, len)、1014 msg_recv(buf, cap, nonblock) (受信側は空なら `msgwait` でブロック、送信が直接起こす)。ユーザ側は `ipc` モジュール (`shm_create/open/close/read/write/get/set`, `send`, `recv`)。1CPU/2CPUの両方で往復200回が通る。
- 終了時に全物理ページが返却される。

テスト: `make os-test` は1CPU/2CPUで起動し、プリエンプション・待ち合わせ・ページ返却・2CPUの高速化を確認し、デスクトップISOでは起動・描画・マウスのダブルクリック・キーボード入力を確認する。実機では未検証。

未実装: AP側タイマの高精度化、細粒度ロック。旧Ring 0デスクトップは `os/legacy/` に退避してある。

## サーバ分離（マイクロカーネルへ）

カーネルに残すのは、メモリ（物理ページ・アドレス空間・共有メモリ）、スケジューラ、プロセス、メッセージ、そしてごく小さな「権限」だけ。ファイルシステムも GUI も、カーネルの外（Ring 3 のサーバプロセス）にある。

カーネルが持つ機構（どれも `os/sprint/sched.sp` / `ksys.sp` / `hw.c`、合わせて数十行）:

- **メッセージの送信元**: `msg_recv` は受信したメッセージと一緒に**カーネルが記録した送信元 pid** を返す（`ipc.recv_from()`）。サーバは要求の送り主を偽装されない。
- **名前登録**: syscall 1015 `ns_register(name)` / 1016 `ns_lookup(name)`。クライアントは `ipc.lookup("fs")`、`ipc.lookup("gui")` でサーバの pid を得る（登録済みの名前は取れない。死んだサーバの名前は取り直せる）。
- **I/O ポートの権限**: プログラム名ごとの表（`sched.sp` の `PORTS`）で、そのプロセスにだけ I/O ポート範囲を許す。TSS の I/O 許可ビットマップを、スケジュールするたびに CPU ごとに合わせる（`hw.iopb_set`）。ドライバプロセスは Ring 3 で `in`/`out` を実行する（`uio` モジュール）。それ以外のプロセスが触ると #GP で終了する。
- フレームバッファと入力は `p.gui` を持つプロセス（`guid`）だけ。

**ファイルシステムサーバ `fsd`**（`os/user/server/fsd.sp`）: ATA の PIO ドライバ（`uata.sp`、Sprint）と SprintFS をカーネルの外で動かす。起動時に 2 本の IDE チャネルを調べ、SprintFS として開ける最初のディスクを取り付け、`"fs"` として登録する。要求は 1 メッセージ 1 操作（タブ区切り、`stat/exists/list/read/write/truncate/mkdir/unlink/rmdir/rename/sync/statfs`、応答は `ok…` か `err<TAB>種別<TAB>メッセージ`）。ファイルの中身はクライアントが `attach` で渡した共有メモリ（64 KiB）を通す。クライアント側のライブラリは `fsclient.sp`（`connect()` / `read_file` / `write_file` / `listdir` / …）。カーネルは以前ディスクを自分で取り付けていたが、それは取り除いた。

**GUI サーバ `guid`**（`os/user/server/guid.sp`、旧 `desktop`）: フレームバッファと入力を持ち、`wm` のウィンドウシステムと内蔵アプリを動かし、`"gui"` として登録して他のプロセスのウィンドウを受け付ける。クライアントは `guiclient.sp` で、自分の canvas に描いて共有バッファへ書き（`canvas_to_shm`）、`present` を送る。`guid` はそのバッファを自分の canvas へ写して枠（タイトルバー・移動・最前面・閉じる）を付け、ウィンドウ内のポインタ・キー・テキストのイベントをメッセージでクライアントへ返す（`ptr` / `key` / `text` / `close`）。デモのクライアントは `gdemo.sp`（デスクトップの「Demo」アイコンで起動）。ターミナルの `dls` / `dcat` / `dput` は `fsclient` で `fsd` に問い合わせる。

検証: `make os-disk-test`（2 台目の ATA ディスクに SprintFS を作り、`fsd` をカーネルなしで動かして読み書き・300 KB 超のファイル・エラー種別を確かめ、書いた結果をホストが `fsck` で検査する）、`make os-img-test`（デスクトップ上で Demo を起動してクライアントのウィンドウが出る・ポインタとキーが届く・クライアントの画素が画面にある・ターミナルが `fsd` 経由でディスクのファイルを読む）。

**GPU サーバ `gpud`**（`os/user/server/gpud.sp`、C-OS の `virtio_gpu.c` の 2D 経路が土台）: VirtIO-GPU（QEMU の `virtio-vga` / `virtio-gpu-pci`）を Ring 3 から動かす。PCI 設定空間はポート 0xCF8/0xCFC（`PORTS` で許可）、レジスタは BAR の MMIO、キューとピクセルメモリは物理的に連続な DMA メモリで、カーネルが `gpud` だけに次の 2 つの機構を許す:

- syscall 1020 `mmio_map(phys, bytes)`: デバイスのレジスタをキャッシュ無効（PCD|PWT）で自分のアドレス空間へ写す。
- syscall 1021 `dma_alloc(bytes)`: 物理連続のページを確保して共有セグメントとして写し、物理アドレスを返す（`kmem.alloc_contig`）。

`gpud` は PCI を走査して virtio-gpu（0x1AF4:0x1050）を見つけ、virtio-pci の capability（common / notify）から modern インターフェースを開き（VERSION_1 のみ、3D なし）、control queue と cursor queue を作り、`GET_DISPLAY_INFO` の画面サイズで 2D リソース＋バッキング（1 エントリ）＋`SET_SCANOUT` を行う。`"gpu"` として登録し、`info`（画面のピクセルメモリを共有セグメントで返す）、`flush x y w h`（`TRANSFER_TO_HOST_2D` + `RESOURCE_FLUSH`）、`cursor_image` / `cursor_move`（ハードウェアカーソル）、`quit` を受ける。デバイスが無ければ `info` に `ENODEV` を返す。

`guid` は起動時に `"gpu"` に問い合わせ、あれば（`gdev.fb_use`）そのピクセルメモリを画面として描き、表示のたびに `flush` を送り、ポインタはハードウェアカーソルにする。無ければ従来どおりカーネルのフレームバッファ。`boot` が `fsd`・`gpud`・`guid` を順に起動し、終了時に `fsd`・`gpud` を止める。

検証: `make os-gpu-test`（`virtio-vga` 上で、`gputest` が 4 色の帯を描いて `flush` → QEMU の screendump にその画素が出る、矩形だけの `flush`、カーソル画像の受理。続けて通常の `boot` を `-vga none -device virtio-vga` で起動し、デスクトップが GPU サーバ経由で描かれ、ダブルクリックでターミナルが開き、ホストの画面にそのウィンドウが出る）。

**割り込み駆動の入力（`inputd`）**: キーボードとマウスはポーリングしない。カーネルは I/O APIC（`os/sprint/ioapic.sp`。MADT から場所と割り込みソースのオーバーライドを読む）を設定して、ドライバが取った入力をベクタ 0x40+n で CPU へ送り、割り込みが来るとその入力をマスクして、持ち主のドライバへ**メッセージ `irq<TAB>n`**（送信元 0）を送る。ドライバが機器を処理して `ipc.irq_ack(n)` を呼ぶとマスクを外す（レベルトリガの機器が割り込みを出し続けて嵐になるのを防ぐ）。CPU が `hlt` で眠っていても、割り込みはビットマスク（`hw.irq_take`）に残り、次のスケジューラ呼び出しで配られる。

- syscall 1030 `irq_register(irq, pci)`（プログラム名ごとの `IRQS` 表で許可。ISA の irq は MADT のオーバーライドで GSI に直す）、1031 `irq_ack(gsi)`。
- `msg_recv` に**タイムアウト**（r8、マイクロ秒）を追加。`ipc.recv_from(block, timeout_ms)`。
- `inputd`（`os/user/server/inputd.sp`、旧カーネル内 `ps2.sp`）は 8042 の割り込み（IRQ1/IRQ12）を有効にし、`"input"` として登録、`sub` で購読した GUI サーバへイベントを `in<TAB>…` で送る。`guid` は `ipc.recv_from()` で眠り、入力・クライアントの要求・20 ms のフレームタイマ（カーネルのタイマ割り込み）のどれかで起きる。カーネルから PS/2 のコードと `input` syscall は無くなった。

**ネットワークカードのドライバ `netd`**（`os/user/server/netd.sp`、割り込み駆動）: Intel E1000 / E1000E（82540EM・82574L など）を Ring 3 から動かす。PCI を走査して BAR0 を `mmio_map`、受信 32・送信 8 のディスクリプタリングを DMA メモリに置き、`IMS` で受信・リンク変化・送信完了の割り込みを有効にする。割り込みは `irq<TAB>n` のメッセージで届き、そこで `ICR`（読むとクリア）を読み、リングからフレームを取り出し、`irq_ack` して眠る。ポーリングはしない。PCI の割り込みピンがどの I/O APIC 入力につながるかはチップセットしだいなので（i440fx は BIOS の interrupt line = 10/11、Q35 は 16〜19）、それらすべてを待ち受け、カードにテスト割り込み（`ICS`）を出させて、実際に届いた入力を採用する。自己テストとして、最初の割り込みのあとゲートウェイ 10.0.2.2 への ARP 要求を送り、受信割り込みで返事を受ける。スタック用のフレームの受け渡し口を持つ（購読者は 1 つ、フレームは 1 つずつ）: スタックが共有セグメント（4096 バイト。前半 2048 が受信フレーム、後半 2048 が送信フレーム）を作って `sub<TAB>セグメントID` を送ると、netd は写像して `ok<TAB>MAC` を返す。受信したフレームは netd がセグメントへ置き `rx<TAB>長さ` で知らせ、スタックが読み終えて `ack` を返すまで次を渡さない（その間は 64 フレームまで netd が溜め、超えた分は捨てる。2 秒 ack が無ければ先へ進む）。送信は、スタックが後半へ書いて `tx<TAB>長さ` を送り、netd がリングへ写して `ok` を返す。`unsub` で解除。スタック側の口は `os/user/lib/netlink.sp`（`Link`）。検証: `make os-net-test`（`e1000` と `e1000e` の両方）。

**ネットワークスタック `netstack`**（`stdlib/netstack.sp`、全部 Sprint）: Ethernet、ARP（キャッシュ、ゲートウェイ経由の判定）、IPv4（チェックサム検査、DF 付きで送信。断片化は未対応で、断片は捨てる）、ICMP（echo 応答と `ping`）、UDP（ソケット、ポート割り当て）、DHCP クライアント（DISCOVER→OFFER→REQUEST→ACK。アドレス・マスク・ゲートウェイ・DNS・リース時間）、DNS クライアント（A レコード、名前圧縮、TTL つきキャッシュ）、TCP（能動・受動オープン、MSS オプション、再送タイマ（2 倍に伸ばし、最大 8 回）、go-back-N の再送、順序どおりの受信（順序外は捨てて ACK で位置を知らせる）、ウィンドウ広告、FIN・RST、TIME_WAIT は 1 秒）。固定ウィンドウで輻輳制御はしない。スタックは自走しない: 待つ呼び出し（`tcp_connect`、`tcp_recv`、`dhcp`、`resolve` …）がリンクを `poll` し、`poll(ms)` でも回せる。リンクは `send(frame)` と `recv(ms)`（フレームはバイトの array）を持つ任意のオブジェクトで、OS 上では `netlink.Link`。ホスト上の試験は `tests/cases/lang/netstack.sp`（2 つのスタックを仮想ケーブルで結び、片方で DHCP・DNS・UDP・TCP エコーのサーバーを動かす。フレームを 9 個に 1 個捨てても 20000 バイトが通る）。QEMU 上の試験は `os-net-test`: DHCP（10.0.2.15）、ゲートウェイへの ping、ホスト側の DNS サーバーへの問い合わせ、UDP エコー、ホストの TCP サーバーへ 40000 バイトを送って戻りを照合、QEMU の `hostfwd` でホストから入ってくる TCP 接続を受ける（ゲートウェイ 10.0.2.2 はホストのループバックに当たる）。

未実装: ソケット API をほかのプロセスへ出すサーバー（今は `nettest` のようにプロセス内でスタックを持つ）、輻輳制御・SACK、IP 断片化、IPv6。

## JIT の確認（カーネルとユーザプロセス）

x86-64 の JIT（領域 JIT・TraceJIT・純関数 JIT）は、カーネル自身の Sprint VM でもユーザプロセスの VM でもフルに有効（`SP_OS` / `SP_OS_USER` で機能を落としているところは無い）。確認のため、カーネルのコマンドラインに `kbench`（JIT ベンチマーク `stdlib/jbench.sp` をカーネル内で実行）と `nojit`（インタプリタだけにする）を付けられる。QEMU 上のカーネルで JIT あり / なし: 整数ループ 164 / 1350 ms、`fib(30)` 41 / 372 ms、オブジェクト呼び出し 62 / 3960 ms、配列 86 / 701 ms、浮動小数点 225 / 1733 ms（文字列・テーブルは実行時ライブラリが支配的で差が小さい）。`make os-jit-test` がこの比を検査する。ユーザプロセス側は `os-img-test` の「4 本の計算ジョブ（JIT で約 1 秒、インタプリタだと約 7.8 秒）」が検査する。

## SMP（最大 8 CPU）

`MAX_CPUS = 8`。ACPI の MADT で見つけた CPU を INIT + SIPI で起こし、各 CPU が自分のスケジューラループを回す。`make os-img-test` は 1・2・4・8 CPU で起動し、全 CPU がオンラインになること、ユーザコードが全 CPU で動くこと（CPU ごとの実行回数を `runs per cpu` に出す）、全物理ページが返ること、CPU が増えると 4 本の CPU 負荷ジョブが速く終わることを確かめる。

しくみ（CPU ごとのカーネル VM、ロックなし）: **各 CPU が自分の Sprint VM（自分のスケジューラ・プロセス表・実行キュー）でカーネルを動かす**。大カーネルロックは無い。プロセスは作られた CPU に属し（移動しない。`spawn` は最も負荷の低い CPU に置く）、CPU をまたぐものは C 側の共有部（`os/kernel/shared.c`、モジュール `k`）を通る:

- 物理ページ（ビットマップ＋ロック）、プロセス ID と持ち主の CPU の表、サービス名、共有メモリのセグメント（ページ表と参照数）、デバイス割り込みの持ち主、CPU の負荷。
- **メールボックス**: CPU ごとのリング。メッセージ（`msg_send`）、起動要求（`spawn`）、終了通知（`wait` の相手）を入れて、受け手へ IPI（ベクタ 0x21）を送る。受け手は `pick` の先頭で取り出す。
- AP は自分の TLS ブロックを持つ（Sprint の実行時が `_Thread_local` で持つトレース記録・JIT の作業領域、errno など）。libc の `malloc` のロックを有効にしてある。シリアル出力は 1 本ずつ。

検証: `make os-smp-test` — システムコールを連続で呼ぶ 4 プロセス（各呼び出しがカーネルの Sprint コードを走らせる）の所要時間。大カーネルロックの旧設計は 1/2/4 CPU で 11.2 / 9.2 / 12.0 秒（増やしても速くならない）、CPU ごとの VM は 11.9 / 6.0 / 3.0 秒（ほぼ直線的）。ホストの物理コア数（テスト環境は 4）を超える vCPU では QEMU の都合で伸びない。

修正した不具合（SMP の本当の欠陥）: プロセスが終わるとそのページテーブルを解放するが、**その CPU はトラップのあともそのプロセスの CR3 のままカーネルを実行していた**（待機中の `hlt` の CPU も、前に動かしたプロセスの CR3 を持ち続ける）。解放されたページが別のプロセスのために 0 クリアされると、カーネル自身の写像（PML4 の 0 番）が消え、カーネルが落ちる。以前の「2 CPU で約 1 割落ちる」現象と、4 CPU 以上で止まる現象の原因はこれ。いまはユーザからのトラップの入口（`cpu.S` の `save_user`）で必ずカーネルの CR3 に戻す。修正後、2 CPU のセルフテストを 20 回連続で通した。

## SprintSSL（TLS）

`sprintssl/` は独立したフォルダ（コピーして取り出せる）。速さに効く部分は C（`sprintssl/c/`、モジュール `sslcore`）、それ以外は Sprint（`sprintssl/sp/`）。インタプリタのビルドが `sprintssl/c/*.c` を取り込み、`.sp` は標準ライブラリと同じく同梱されるので、ホストでも SprintOS のユーザープロセスでも `import sprintssl` で使える。

- **C の核**: SHA-256/384/512、HMAC、HKDF、AES-GCM（128/256）、ChaCha20-Poly1305、X25519、Ed25519（署名と検証）、RSA 公開演算、ECDSA 検証と ECDH（P-256 / P-384）、乱数。Python の `cryptography` と RFC のテストベクトルで確認（`sprintssl/tests/kat_test.sp`）。
- **Sprint 側**: DER（`sslasn1`）、X.509（`sslx509`: PEM、署名検証（RSA PKCS#1 v1.5 / PSS、ECDSA、Ed25519）、チェーン検証、期間、ホスト名（SAN・ワイルドカード・IP）、CA と経路長）、TLS 1.3（`ssltls`: レコード層、鍵スケジュール、クライアント、テスト用の小さなサーバー、KeyUpdate）、入口（`sprintssl`: `connect`、`TcpTransport`（`netstack` の TCP を載せる）、`http_get`）。
- **確認**: `make test` が `sprintssl/tests/*.sp`（既知解、X.509 のチェーン、メモリ内のクライアント↔サーバー）を回す。`make os-net-test` は QEMU のゲスト（SprintOS）から、ホスト上の Python `ssl` サーバー（ECDSA P-256 + 中間 CA、RSA、Ed25519。200000 バイトの本文、信頼できないチェーンの拒否）と、**GitHub Pages**（`octocat.github.io`。ホストの TCP 中継を通すが、TLS はゲストと GitHub の間で完結し、実際の証明書チェーン Let's Encrypt → ISRG Root X1 を検証する）へ HTTPS で接続する。
- **限界**: TLS 1.2・再開・クライアント証明書・HelloRetryRequest・失効確認は無い。秘密のスカラーを使う ECDH は定数時間ではない。QEMU の既定 CPU には RDRAND が無く、乱数の質は呼び出し側が与える種（`sslcore.seed`）次第（テスト用）。ルート証明書の一式はまだ SprintOS に同梱していない（呼び出し側が渡す）。

## アプリのダウンロード（C-OS Apps）

`stdlib/cosapps.sp` は C-OS-APPS（GitHub Pages: `https://kawanakatomoya374-pixel.github.io/C-OS-APPS/`）のクライアント。形式は C-OS の `tools/linux_pack.py` / `sign_linuxpack.py` と同じ: マニフェスト（テキスト、`--SIG--` の行、128 桁の 16 進 = ECDSA P-256 の r‖s。署名対象は標識の前の本文の SHA-256）、`COSAPPS 1`（カタログ）と `COSLP 1`（パック）、zlib のチャンク（レコード: u16 パス長・パス・u8 種別・u64 ファイルサイズ・u64 オフセット・u32 長さ・データ。最後の `.manifest` がリンクと実行ビット）。C-OS リリース鍵（公開鍵 3 本）は `cosapps.sp` に埋め込み、実際の `catalog.manifest` / `linuxpack.manifest` が 3 本目の鍵で検証できることを確認した。

`catalog(src)` は署名を確かめてアプリ一覧を返し、`install(src, "apps/lua", sink)` はマニフェストの署名、チャンクのサイズと SHA-256、zlib（C の `sslcore.inflate`、Adler-32 つき）、レコードの範囲を確かめて `sink`（`MemSink`: メモリ上にファイルを組み立てる）へ渡す。パスに `..` や先頭の `/` があれば拒否する。`HttpsSource` は `sprintssl` で HTTPS 取得する。試験: `sprintssl/tests/cosapps_test.sp`（実データのコピー。1 バイト変えたカタログ・チャンク・マニフェストを拒否）、`os-net-test`（ゲストが GitHub Pages から実カタログ 14 件と Lua パック 2.4 MB を取得し、31 ファイル 5048159 バイトを展開）。

未実装: SprintFS へ書く sink と、インストール先（`root=`）の扱い、ファイルマネージャー（Windows 風 GUI）。

## ファイルマネージャー（Explorer）

Windows のエクスプローラーに似た GUI。ロジックと描画は `stdlib/explorer.sp`（`Explorer` クラス: OS に依存せず、gfx のキャンバスとバックエンド（ファイルシステム）を受け取り、guid のイベントを `event()` で受ける）、GUI クライアントは `os/user/app/filemgr.sp`（guiclient の窓 + fsclient）で、デスクトップの「Explorer」アイコンから起動する。

- **画面**: ツールバー（戻る・進む・上へ・新しいフォルダー・切り取り・コピー・貼り付け・削除・名前の変更・更新）、編集できるアドレスバー（クリックか Ctrl+L）、左のフォルダーツリー（展開・折りたたみ）、詳細リスト（名前・更新日時・種類・サイズ。見出しのクリックで並べ替え）、ステータスバー（項目数、選択数とサイズ、空き容量）。
- **操作**: クリック・ラバーバンド選択、矢印・Shift+矢印・Home/End・PageUp/Down・Ctrl+A、文字を打つと頭文字へジャンプ、Enter・ダブルクリックで開く、F2 でその場で名前の変更、Ctrl+Shift+N で新しいフォルダー、Delete は確認の窓、Ctrl+C/X/V（フォルダーは再帰。同名は「- Copy」「(2)」を付ける）、フォルダーへのドラッグ＆ドロップ（移動）、右クリックのメニュー、Backspace / Alt+←→↑。
- **バイナリ**: `ipc.shm_bytes` / `ipc.shm_put`（typed.u8）と `fsclient.read_bytes` / `write_bytes` を追加し、`fsd` の read / write をバイナリ安全にした（以前は UTF-8 の文字列だった）。
- **試験**: `tests/cases/stdlib/explorer.sp`（メモリ上の SprintFS に合成イベントを送る。移動・コピー・削除・並べ替え・アドレスバー・メニュー・ドラッグ）、`make os-explorer-test`（実際の `fsd` と SprintFS のディスクの上で 70000 バイトのバイナリのコピー・移動・名前の変更・削除をし、ホストがディスクを fsck して読み戻す。デスクトップのアイコンのダブルクリックで窓が開き、ディスクの内容が見える）。
- **アプリのインストール先**: `cosapps.BackendSink(fs, root)` がパックをファイルシステム（`explorer.VolumeBackend` や `fsclient`）へ直接書く。
- **未実装**: 日付（`fsd` が返す mtime をそのまま出すが、ホストで作ったファイルは空）、ファイルを開くアプリ（今はログに出すだけ）、ストア画面、Ctrl/Shift 付きのクリック（`guid` がポインタイベントに修飾キーを載せない）。

## Linux 互換層

x86-64 の Linux プログラム（musl / glibc、静的 PIE と動的リンク、スレッド、fork / exec）が SprintOS 上で動く。カーネルに Linux の知識は入れず、**人格サーバー `linuxd`**（`os/user/server/linuxd.sp`、全部 Sprint）が Linux の意味づけを持つ。C-OS の `cos_linux.c`（カーネル内の C）を参考に、サーバーとして作り直した。

**カーネルの仕組み（`lx_` システムコール 1040〜1054、`linuxd` だけが使える。`os/sprint/sched.sp` の `lx_syscall`、`os/sprint/kproc.sp`）**
- Linux プログラムは `handler`（= `linuxd` の pid）を持つ普通のプロセス。それが `syscall` 命令を実行すると、カーネルは処理せず `"番号<TAB>引数 6 個"` のメッセージを `linuxd` へ送り、プログラムは `lxwait` で止まる。`lx_reply` で結果を返すと再開する。**返信しなければ止まったまま**なので、`futex` や `wait4`・パイプの読み・`nanosleep` のようなブロックする呼び出しは、サーバーが返信を後回しにするだけで実現できる（サーバーは止まらない）。
- `lx_create`（空のアドレス空間）、`lx_map` / `lx_unmap` / `lx_protect`（遅延割り当ての領域）、`lx_write` / `lx_read`（他のプロセスのメモリとの間のコピー）、`lx_start`（rip / rsp を決めて走らせる）、`lx_fork`（メモリとレジスタの複製）、`lx_reset`（execve 用にメモリを捨てる）、`lx_clone`（メモリを共有するスレッド。共有するメモリは最後のスレッドが抜けるまで残る）、`lx_resume`、`lx_setfs`（スレッドポインタ）、`lx_setsp`、`lx_kill`。プログラムが落ちたり終わったりすると `"X<TAB>状態"` が `linuxd` に届く。プログラムは `linuxd` と同じ CPU に置かれる（プロセスの CPU 間移動がないため。他のプロセスのメモリを直接コピーするのに都合がよい）。
- `ipc` の隣に Sprint のモジュール `lx`（`os/user/udev.c`）。

**`linuxd` がやること**: ELF ローダー（PIE と `PT_INTERP`。固定アドレスの実行ファイルは 512 GiB 未満にカーネルの恒等写像があるため `-static-pie` / `-pie` が要る）、初期スタック（argv・envp・auxv）、ファイルディスクリプタ表（ファイル・ディレクトリ・コンソール・パイプ・`/dev/null` `zero` `urandom`。参照カウントで `dup` と fork を扱う）、パスと cwd、ファイルシステムは `fsd` 経由（`open` `read` `write` `pread` `lseek` `stat` `fstat` `newfstatat` `getdents64` `mkdir` `unlink` `rmdir` `rename` `ftruncate` `access` `readlink` `getcwd` `chdir`）、メモリ（`brk` `mmap` 匿名・ファイル `munmap` `mprotect` `mremap`）、プロセス（`fork` `vfork` `clone`（スレッドと posix_spawn 型）`execve`（`#!` つき）`wait4` `exit` `exit_group` `kill` `tgkill` `getppid`）、`pipe` `pipe2` `dup` `dup2` `fcntl`、`futex`（WAIT / WAKE / REQUEUE / CMP_REQUEUE / WAKE_OP / BITSET、タイムアウト）、`set_tid_address`（スレッド終了時に値を 0 にして起こす）、時刻・乱数・`uname`・`prlimit64` など。クライアントは `"run<TAB>パス<TAB>引数<US>…<TAB>環境<US>…"` を `"linux"` へ送る（`os/user/test/lxtest.sp` が例）。

**試験**: `make os-linux-test`（`os/tests/linux_test.py`）。musl-gcc で作った静的 PIE（hello、ファイル操作、fork / exec / パイプ / wait / sleep、pthread）と動的 PIE（musl の ld.so）、gcc で作った glibc の動的 PIE（`ld-linux-x86-64.so.2` + `libc.so.6` をディスクへ入れる）とその pthread 版が動き、ホストがディスクの結果を読み戻して fsck する。

**後から足したもの（C-OS の `cos_linux.c` を見ながら）**
- **待機の仕組み**: `poll` / `ppoll` / `select` / `pselect6` / `epoll`（レベルトリガー）/ `eventfd`。ブロックする呼び出しは「条件関数 + 期限」を `linuxd` に預け、何か起きるたびに見直して返信する。
- **シグナル**: `rt_sigaction`（`SA_SIGINFO` / `SA_RESTART` / `SA_NODEFER` / `SA_RESETHAND` / `SA_ONSTACK` / `SA_RESTORER`）、スレッドごとのマスクと保留、`rt_sigprocmask` / `sigpending` / `sigtimedwait` / `sigsuspend` / `pause` / `sigaltstack`、`kill` / `tkill` / `tgkill`、`alarm` / `setitimer`、SIGCHLD。ハンドラはゲストのスタックに siginfo・ucontext・FXSAVE のフレームを積んで呼び、`rt_sigreturn` でフレームから戻す（ハンドラが `rip` を書き換えても効く）。ブロック中の呼び出しは `EINTR` で中断（`SA_RESTART` なら `syscall` を再実行）。システムコールを呼ばない計算ループには、カーネルがタイマ割り込みで `linuxd` に知らせて配送する。CPU 例外（ページフォルト・ゼロ除算・不正命令）はカーネルが `"F"` メッセージで転送し、`SIGSEGV` / `SIGFPE` / `SIGILL` のハンドラ（`siglongjmp` で脱出するもの）か既定動作（終了）になる。カーネルには `lx_getctx` / `lx_setctx` / `lx_sigpend` を足しただけ。
- **ソケット**: `socket` / `socketpair` / `bind` / `listen` / `accept(4)` / `connect` / `send*` / `recv*` / `shutdown` / `getsockname` / `getpeername` / `setsockopt` / `getsockopt`。AF_UNIX（ストリームとデータグラム）とループバックは `linuxd` の中で完結（プロセス間の接続、`epoll` 可）。外のネットワーク（TCP クライアント・サーバー、UDP）は `stdlib/netstack.sp` を `linuxd` に載せ、`netd` のフレーム口（`PushLink`）につなぐ。起動時に DHCP を一度だけ待ち、あとは待たない（`netstack` に「非同期モード」を足した: ARP 待ちのパケットをキューに入れて、応答で送り、`tcp_connect_start` / `tcp_send_nb` / `tcp_recv_nb` / `tcp_close_nb`）。ノンブロッキング `connect`（`EINPROGRESS`、`SO_ERROR`）、`/etc/resolv.conf`（ディスクのファイル）で C ライブラリのリゾルバが動く。
- **/proc と /dev**: `/proc/self/{maps,status,stat,cmdline,environ,comm,limits,fd,cwd,exe}`、`/proc/{cpuinfo,meminfo,version,uptime,loadavg,stat}`、`/proc/sys/...`、`/dev/{null,zero,urandom,random,tty,console,stdin,stdout,stderr,fd}`。`maps` のために `linuxd` がプログラムのメモリ領域を記録している（`mmap` / `munmap` / `mprotect` / `mremap` / `brk`）。musl / glibc の `pthread_getattr_np` が動く。
- **その他**: `readv` / `preadv` / `pwritev` / `statx` / `statfs` / `mkdirat` / `unlinkat` / `renameat` / `readlinkat` / `faccessat2` / `sendfile` / `copy_file_range` / `close_range` / `getrlimit` / `time(s)` ほか。ファイル内容のキャッシュ（ライブラリの再読み込みを避ける）、パスのハッシュによる inode、`fsclient` が他プロセスのメッセージを捨てない修正、`munmap` で領域を分割するカーネルの修正。
- **試験（`make os-linux-test`）**: 上の各機能の C プログラム（musl と glibc）に加え、**ディストリビューションの実物**（`dash` のスクリプトが `sort` / `ls` / `sed` / `cat` / `head` / `tr` をパイプでつなぎ、**`curl`（約 30 個の共有ライブラリ）がホストの HTTP サーバーからページを取得**）が動く。

**未実装**: `AF_INET6`（IPv4 マップだけ）、`SCM_RIGHTS`（ソケットでのファイルディスクリプタ受け渡し）、`inotify`、`timerfd`、`memfd_create`、共有ファイルマッピング、マルチスレッドからの `execve`、固定アドレスの実行ファイル、ルートファイルシステムの同梱、`ptrace`、X サーバー級のアプリ。C-OS のアプリパック（Firefox など）の実行はまだ試していない。

## 設計方針: 最初に設計を固め、巨大化させない

C-OS は実装しながら学んだ失敗が積み重なって大きくなった。SprintOS は、**次の約束を先に決めてから**ドライバを書く（約束を破る実装は入れない）。

1. **ドライバはカーネルの外**。`gpud` `fsd` `netd` と同じく、Ring 3 のサーバとして動かし、カーネルが許すのは「PCI 設定空間・MMIO・DMA メモリ・割り込み」の 4 つだけ。ドライバの故障でカーネルを落とさない。
2. **1 つの層に 1 つの責任**。デバイス（レジスタとリング）→ クラスドライバ（USB の HID・大容量記憶など）→ 共通のブロック／入力サービス → クライアント、の 4 層。層をまたぐ近道は作らない。
3. **速い部分だけ C、残りは Sprint**。データを動かす内側のループ（リング処理、バッファ複写、チェックサム）は C（`udev.c` と同じ方式）。初期化・列挙・エラー処理・方針は Sprint。
4. **共通化してから足す**。DMA リング、PCI 走査、virtio の共通部分は 1 か所（`udev.c`／`uio`）に置き、デバイスごとに複製しない。新しいコントローラは「デバイス層だけ」を書く。
5. **規模の予算を先に置く**。1 ドライバ（デバイス層＋クラス層）は Sprint 約 1500 行・C 約 600 行を目安にし、超えそうなら設計を見直す（機能を足すのではなく、層を分け直す）。
6. **「送った」は成功ではない**。各ドライバは、実際のデータ（読み出したブロックの内容、受け取ったキーコード、画素）で合否を決める試験を持つ。試験できない機能は「未検証」と書き、完了とは報告しない。
7. **楽観的な能力フラグを置かない**。ホスト／デバイスの能力は、実際に問い合わせて確かめた結果だけを使う。

## USB（USB 1.0〜3.2 Gen2、すべて Sprint 製）

**サーバ `usbd`**（`os/user/server/usbd.sp`、デバイス層は `drivers/usb_*.sp` と速度部分の C）。USB のコントローラを 4 種類持つが、**上の層はコントローラの違いを知らない**。

| 層 | 中身 |
|---|---|
| コントローラ層（HCI） | xHCI（USB 3.x／2.0／1.x を 1 つで扱う、最優先）→ EHCI（USB 2.0 高速）→ OHCI／UHCI（USB 1.x、低速／フル速）。共通の窓口: `reset` `port_status` `submit(endpoint, TD)` `poll`。 |
| コア層 | 列挙（ポートのリセット、アドレス付与、デスクリプタ読み取り）、ハブ（USB 2.0／3.x、複数段）、速度の判定（Low 1.5M／Full 12M／High 480M／SuperSpeed 5G=3.2 Gen1／SuperSpeedPlus 10G=3.2 Gen2）、転送の 4 種（制御・バルク・割り込み・アイソクロナス）、エラーと再試行、取り外し。 |
| クラス層 | HID（キーボード／マウス／ブートプロトコル）、大容量記憶（BOT、続いて UASP）、ハブ、オーディオ（UAC 1.0）。 |
| クライアント | 入力は `inputd`、記憶は後述のブロックサービスへ。 |

実装順（各段で試験が通ってから次へ）: ① xHCI＋コア＋HID（QEMU の `qemu-xhci` にキーボード／マウス）→ ② 大容量記憶 BOT（`usb-storage` のディスクを読み、`fsck` で照合）→ ③ ハブ、取り外し → ④ EHCI → ⑤ UHCI／OHCI → ⑥ UASP、SuperSpeedPlus（Gen2）固有の扱い（レーン／Isochronous の拡張、`SuperSpeedPlus Isochronous Endpoint Companion`）。

速度部分（C）: TRB／TD リングの生成と回収、バルク転送の分割（TRB あたり 64 KiB 境界）、スキャッタ・ギャザー。割り込み駆動（MSI-X を優先、無ければ MSI／INTx）。ポーリングの空回りは禁止（`netd` の既知の問題を引き継がない）。

検証と限界: QEMU は xHCI／EHCI／UHCI を持つ。SuperSpeed（5G）までは QEMU 上で確かめられるが、**SuperSpeedPlus（10G, Gen2）の実速度は QEMU では確かめられない**。Gen2 は仕様どおりの実装を書き、実機で確かめるまで「未検証」と明記する。

## HDD・SSD・CD のドライバ（すべて Sprint 製）

**ブロックサービス**を 1 つ決める（`"blk"`、`fsd` が `uata.sp`／`uvblk.sp` を個別に持つ今の形をやめて統一する）。窓口: `list`（デバイスと容量・セクタ長・回転／非回転・取り外し可）、`read(dev, lba, n)`、`write`、`flush`、`trim`（SSD）。ファイルの中身は共有メモリで渡す（`fsd` と同じ）。ドライバはこの窓口の裏側だけを実装する。

| デバイス | 方式 | 状態 |
|---|---|---|
| ATA（IDE、PIO） | `uata.sp` | 実装済み（遅い。最終的には互換用に残す） |
| VirtIO-blk | `uvblk.sp`（DMA） | 実装済み |
| SATA HDD／SSD | AHCI（FIS、コマンドリスト、NCQ、`FLUSH CACHE`、`DATA SET MANAGEMENT`=TRIM、割り込み駆動） | 設計 |
| NVMe SSD | 管理キュー＋I/O キュー（MSI-X、キューは CPU ごと、`flush`、`DSM`） | 設計 |
| CD／DVD（光学） | ATAPI（`PACKET` コマンド、SCSI MMC: `READ(10)` `READ CAPACITY` `TOC` `START STOP UNIT`）。AHCI／IDE の上と USB の上の両方。ISO 9660（Joliet）の読み取り。書き込みは `burner.sp` が使う。 | 設計 |

実装順: ① `blk` の窓口に既存の 2 ドライバをつなぎ替える（挙動は変えない）→ ② AHCI（HDD／SSD、QEMU の `ich9-ahci`）→ ③ ATAPI（QEMU の `ide-cd`、ISO を読んで中身を照合）→ ④ NVMe（QEMU の `nvme`）→ ⑤ TRIM／NCQ の最適化。速度部分（コマンド生成、PRDT／PRP の組み立て、完了の回収）は C。

安全性（ファイルシステムの信頼性の前提）: 書き込みの順序は `flush` で区切り、電源断に強いこと（SprintFS のジャーナルと組む）。エラーは握りつぶさず `err<TAB>EIO` で返す。デバイスの取り外し（USB 記憶・光学メディア）は、実行中の要求を失敗にして、`fsd` の状態を壊さない。

検証: 各ドライバは、(a) 既知のパターンを書いて読み戻す、(b) ホスト側から `fsck`／`isoinfo` で照合する、(c) 範囲外・メディアなしのエラー、(d) 速度の測定値（MB/s と IOPS）を試験に出力する。

## 拡張プログラム（`.sp`）を標準の仕組みにする

ドライバ・ファイルシステム・プロトコルは、**同じ「拡張」の形式**で追加できるようにする。カーネルや既存サーバを書き換えずに、`.sp` を置くだけで増やせることが目的で、巨大化を防ぐ仕組みでもある。

- **拡張 = 1 つの `.sp` ＋ 宣言（マニフェスト）**。宣言は、種別（`driver` / `fs` / `proto` / `codec`）、一致条件（PCI の vendor:device／class、USB の class、ファイルシステムの識別子）、要求する権利（PCI 設定、MMIO の範囲、DMA の量、割り込み、ポート）、提供する窓口（`"blk"` `"net"` `"snd"` など）。宣言に無い権利は与えない。
- **読み込む側**は各サーバ（`usbd` `fsd` `netd` `sndd`）。起動時と、デバイスの接続時に、`/sys/ext/` の拡張を走査して、一致するものを子プロセスとして起動する（ドライバの故障は子プロセスで閉じる）。
- **署名**: 標準ではない拡張は、SprintSSL の署名検証（C-OS Apps と同じ ECDSA）を通ったものだけを読み込む。署名なしを許す設定は、開発用の明示的なスイッチにし、既定は拒否。
- **標準の拡張も同じ形式**: この文書のドライバ（AHCI、NVMe、xHCI、HDA、ext4、FAT32 …）は、最初から「標準で同梱された拡張」として作る。サーバ本体は窓口と共通部分（リング、PCI 走査、バッファ）だけを持ち、デバイスごとの知識を持たない。
- 速い部分の C は、拡張が **事前に用意された C の部品**（リング処理、チェックサム、複写）を呼ぶ形にする。拡張が任意のネイティブコードを持ち込むことはできない（JIT／C の部品は署名された標準のものだけ）。

## 音（HDA / USB Audio、Sprint 製）

**サーバ `sndd`**（窓口 `"snd"`: `list` `open(dev, rate, channels, format)` `write` `close` `volume` `mute`、PCM は共有メモリのリングで渡す）。

| 層 | 中身 |
|---|---|
| デバイス層 | Intel HD Audio（CORB／RIRB、コーデックの列挙、ウィジェットの経路、BDL と DMA、割り込み。QEMU の `intel-hda` + `hda-duplex`）、USB Audio Class 1.0／2.0（アイソクロナス転送、`usbd` の上。QEMU の `usb-audio`）。 |
| 共通層 | サンプルレート変換（C）、ミキシング（C、複数クライアントの同時再生）、音量、遅延の管理（アンダーラン検出）。 |
| クライアント | MP3 デコーダ（`sprintmp3`）、Linux 互換層の `/dev/snd`（後で）。 |

検証: 既知の正弦波を再生し、QEMU の `wav` 出力（`-audiodev wav`）をホストで解析して、周波数・振幅・欠落の無さを確かめる。実機のコーデック固有の癖（ジャックの検出など）は、実機で確かめるまで「未検証」。

## ネットワーク（NIC / Wi-Fi / TCP/IP、Sprint 製）

`netd`（今は E1000 とスタック `netstack.sp`）を、**NIC ドライバ（拡張）／IP 層／トランスポート／アプリ層**に分け直す。

- **NIC**: E1000／E1000E（実装済み）、VirtIO-net、RTL8139、RTL8168 系、Intel 1G（igb）を順に。受信／送信リングと複写は C、割り込み駆動（MSI-X）、チェックサム／TSO のオフロードは能力を実測してから使う。
- **IP 層**: IPv4（実装済み）と **IPv6**（近隣探索 NDP、SLAAC、ICMPv6、DHCPv6、拡張ヘッダ、フラグメント）を同じ窓口の下に置く。リンク層は ARP と NDP を別モジュールにする。
- **トランスポート**: TCP（SACK、窓拡大、輻輳制御、タイムスタンプ。速度部分は C）、UDP、ICMP。
- **アプリ層（すべて Sprint）**: DNS（A／AAAA、DoT は後）、DHCP、**HTTP/1.1（持続接続・チャンク）と HTTP/2（HPACK、ストリーム多重、フロー制御）**、TLS は SprintSSL（ALPN で `h2` を選ぶ）。
- **Wi-Fi（できれば）**: `wifid` を別サーバにし、IEEE 802.11 の管理層（スキャン、認証、関連付け）と WPA2-PSK／WPA3-SAE（暗号は SprintSSL の部品を再利用）を Sprint で書く。**チップごとのドライバはファームウェアの塊を必要とし、QEMU に Wi-Fi の模型は無い**ので、ここでは管理層・暗号・フレームの組み立てを、フレーム列の単体試験（既知のハンドシェイクの再現）で確かめる。実チップの動作は実機で確かめるまで「未検証」とし、完了とは報告しない。

検証: IPv6 は QEMU の `-netdev user,ipv6=on`、HTTP/1.1・HTTP/2 はホストのサーバ（`nghttp2`／Python）との相互接続、TCP は損失・並べ替えを入れた試験（`tc netem` 相当をホスト側の中継で）。

## ファイルシステム（FAT32 / ext2 / ext4、Sprint 製）

**共通の窓口**（`fsd` の `stat/list/read/write/...`）の下に、ファイルシステムを「拡張」として差す。SprintFS は標準のまま、他は `"blk"` から読む。

| FS | 範囲 |
|---|---|
| FAT32 | 長いファイル名（LFN）、クラスタ連鎖、FSInfo、`fsck` 相当の整合検査、読み書き（USB メモリ／SD の交換用）。exFAT は後。 |
| ext2 | 読み書き（ブロックグループ、間接ブロック、ディレクトリ、シンボリックリンク）。 |
| ext4 | まず**読み取り専用**（extents、htree ディレクトリ、フラグ検査、未対応の機能は読み込みを拒否）。次にジャーナル（jbd2）の再生、最後に書き込み。未対応フラグがあるボリュームは、黙って壊さず読み取り専用で開く。 |

ホストの `mkfs.vfat`／`mkfs.ext4`／`fsck` で作ったイメージを、Sprint が読み、Sprint が書いたものをホストの `fsck` が受理することで検証する。Linux 互換層の `mount` は、この窓口をそのまま使う。

## 実装の優先順位（案）

規模が大きいので、依存の順に並べる。**1 つずつ、試験が通ってから次**。

1. 拡張の仕組み（宣言・読み込み・署名）と `"blk"` の統一 → 2. AHCI、FAT32／ext2 → 3. xHCI＋HID＋大容量記憶 → 4. IPv6、HTTP/1.1、HTTP/2 → 5. HDA／USB Audio → 6. ext4、NVMe → 7. EHCI／UHCI／OHCI、Wi-Fi の管理層。

GPU（VirGL・Mesa、2D の完全化、WebP）は、この表と並行して進めるが、同時に複数のドライバを書き散らさない。

## ACPI（Sprint 製、段階的に）

今は `os/sprint/acpi.sp` が MADT（CPU・I/O APIC・割り込みの割り当て）だけを読み、停止は QEMU 専用のポート（`outw(0x604, 0x2000)`）に頼っている。次の順に広げる。**AML 解釈系は大きいので最後にし、予算（Sprint 約 2000 行）を先に決める**。

1. **テーブル**: RSDP → XSDT／RSDT → FADT（PM1 制御ポート、SCI の割り込み、`SLP_TYPa/b` の値）、HPET、MCFG（PCIe の ECAM 設定空間）、DSDT／SSDT の位置。チェックサム検査。
2. **電源**: FADT による正規のシャットダウン（S5）と再起動（リセットレジスタ）。QEMU 専用ポートへの依存を外す。電源ボタン（SCI → PM1 イベント）。
3. **AML 解釈系（最小）**: 名前空間、`Method`、`OperationRegion`、`_STA` `_CRS` `_PRT`（PCI 割り込みの経路）、`_S5`。バッテリー（`_BST`）・温度・蓋の検知はその後。未対応の命令は黙って無視せず、そのメソッドを無効にして報告する。
4. **S3 スリープ**（CPU・デバイスの状態保存を要するため、ドライバ側に `suspend`／`resume` の窓口を先に決める）。

検証: QEMU の `-machine q35`（ACPI あり）で FADT／MCFG の値を読み、S5 が止まること・電源ボタン（`system_powerdown`）が届くことを確かめる。AML は、ホストの `iasl` でコンパイルした小さな DSDT を渡して解釈結果を照合する。

## SSH クライアントと簡易ブラウザ（Sprint 製）

**SSH クライアント**（`ssh.sp`、SSH-2）: 鍵交換（curve25519-sha256）、ホスト鍵（ssh-ed25519、rsa-sha2-256）、暗号（chacha20-poly1305@openssh.com、aes128-gcm@openssh.com）、ユーザ認証（公開鍵、パスワード）、チャネル（シェル、`exec`、後で `sftp`）、`known_hosts` の検査（初回は指紋を表示して確認、変更されたら拒否）。暗号の部品は SprintSSL を共有し、ここで複製しない。端末は `ioctl`／pty が要るので、先に Linux 互換層ではなく Sprint の端末ウィンドウに直結する。検証は、ホストの `sshd`（ローカルで起動）との相互接続と、不正な鍵・ホスト鍵の変更の拒否。

**簡易ブラウザ**（`browse.sp`）: HTTP/1.1・HTTP/2・TLS（上記）の上に、**HTML・CSS・JS をすべて Sprint で書く**。**今は作らない**（設計だけを置く）。方針: 段階を分け、各段をテキスト表示 → 画像（PNG／JPEG／WebP）→ レイアウト（ブロックとインライン、フレックス）→ JS（Sprint 製の ECMAScript 部分集合）の順にする。巨大化を避けるため、**対応する仕様の範囲を先に文書で固定**し、範囲外はエラー表示で済ませる。C-OS Browser（WebKitGTK）は Linux 互換層で別に動かす。

## 優先順位（確定）

1. 拡張の仕組みと `"blk"` の統一 → 2. AHCI、FAT32／ext2 → 3. xHCI＋HID＋大容量記憶 → 4. IPv6、HTTP/1.1、HTTP/2 → 5. HDA／USB Audio → 6. ext4、NVMe → 7. EHCI／UHCI／OHCI、Wi-Fi の管理層 → 8. ACPI の電源（S5）と SSH クライアント → 9. ACPI の AML、簡易ブラウザ（最後）。GPU（2D の完全化、WebP、VirGL）は並行。

## セキュリティの方針: SprintOS の暗号と TLS は SprintSSL だけに任せる

**SprintOS の中で動く暗号・TLS・証明書・署名の処理は、SprintSSL だけを使う。BearSSL と OpenSSL は SprintOS に入れない**（実行時にも、同梱の部品としても）。SprintSSL を実用品にする責任は SprintOS 自身が持ち、次の約束で進める。

1. **利用者は SprintSSL に一本化する**: HTTPS（`cosapps`、ブラウザ、`ssh.sp`、`wifid` の WPA3-SAE、拡張の署名検証、Secure Boot の署名）は、すべて `sprintssl/` の同じ部品を呼ぶ。暗号の複製（アプリごとの自前実装）は作らない。
2. **ホストの OpenSSL・BearSSL・Python `cryptography` は「答え合わせの基準」としてだけ使う**: 試験（`sprintssl/tests/`、`os-secureboot-test` の `sbverify`、`sprintssl/tests/accel_test.sh`）がホストで基準の値を作り、SprintSSL の結果と照合する。OS のイメージには入らない。
3. **「実用的」と言える条件を先に決める**（満たすまでは「実用」と書かない。今の限界は上の「SprintSSL（TLS）」の「限界」に正直に残す）:
   - **正しさ**: RFC／NIST／Wycheproof のテストベクトルを全件通す。壊れた証明書・不正なレコード・異常なハンドシェイクを大量に投入しても落ちず、必ず拒否する（ファジング）。
   - **互換性**: OpenSSL・BearSSL・Mbed TLS・wolfSSL・rustls との双方向接続を自動試験にする。TLS 1.3 の HelloRetryRequest、再開（NewSessionTicket）、クライアント証明書、ALPN の厳密な検証、IPv6 SAN。TLS 1.2 は、実在のサーバに必要な範囲だけを後で決める。
   - **側路の安全性**: 秘密のスカラーを使う処理（ECDH、ECDSA 署名、RSA 秘密演算）を定数時間にする。分岐とメモリ参照が秘密に依存しないことを、命令列の検査と時間測定の試験で示す。
   - **乱数**: 起動時のエントロピー源（RDRAND／RDSEED、タイマーのゆらぎ、デバイスの雑音）を混ぜた CSPRNG を OS が持ち、種を呼び出し側に任せない。
   - **信頼の根**: ルート証明書の一式と失効の扱い（期限切れ・撤回）を、署名つきの更新手段とともに OS に同梱する。
   - **規模と速度**: TLS のバッファ縮小、X.509 の逐次解析、SHA-512／Poly1305／AES-GCM の高速化は、`sprintssl/README.md` の表に数値を出して進める。
   - **安定版**: バージョン固定、API 安定化、第三者によるセキュリティ監査、脆弱性の報告窓口、リリース手順。
4. **例外を作らない**: 外部の暗号ライブラリが必要に見えたら、SprintSSL に足りない機能として設計図に追加する。外部ライブラリで穴埋めしない。

## 処理の微細化（Haiku／BeOS 流: 小さく分け、並行に動かす）

「微細化」は、**仕事を小さな単位に分け、それぞれを独立のスレッド／サーバとして並行に動かす**ことと読む（Haiku の「どこでもマルチスレッド」）。目的は、(1) 1 つの遅い処理が全体を止めない（応答性）、(2) 故障を小さな範囲に閉じる、(3) 8 CPU まで仕事を広げる、の 3 つ。

1. **単位**: 1 ウィンドウ = 1 描画スレッド＋1 メッセージ受付、1 接続 = 1 スレッド（または非同期の状態機械）、1 デバイスのキュー = 1 完了処理、1 サービス = 小さな窓口 1 つ。画面の再描画（`guid`）、入力（`inputd`）、音（`sndd`）、ディスク（`fsd`）が互いを待たない。
2. **優先度の階級**: 音とポインタ（リアルタイム）> UI の描画・入力 > 前面アプリ > バックグラウンド。優先度は階級ごとに保証する遅延の上限で決める（音のアンダーラン、ポインタの遅れ）。低い階級が高い階級の資源を握り続ける（優先度逆転）は、継承で避ける。
3. **ロックを細かく**: 全体ロック（大きなロック）をやめ、**物体ごとのロック**（ページ参照カウント、ウィンドウ、ソケット、ファイル）に分ける。ロックの順序を文書で固定し、順序違反を検出する試験を持つ。待つ処理は、ロックを持ったまま待たない。
4. **メッセージを安く**: 微細化はメッセージ 1 回の費用に左右される。分ける前に、**メッセージ往復の費用（µs）を測り**、`ipc` の速い経路（C、バッチ送信、共有メモリのリング）で下げる。Sprint の解釈実行でのシステムコール 1 回は C-OS より桁違いに重い（数 ms の例がある）ので、**測定値を設計図に載せてから分割の細かさを決める**。
5. **遅くなる部分だけは大きくてよい**: 分割で遅くなる部分（メッセージ往復が処理より高くつく内側のループ、ブロックの読み出し、パケット処理、描画の画素処理など）は、**あえて大きな単位のまま**同じプロセス内（C を含む）に置いてよい。微細化は応答性・故障の範囲・並列性のための道具で、速度を犠牲にしてまで守る規則ではない。
6. **分けすぎない**: 分割は「応答性・故障の範囲・並列性」のどれかを**測定で改善できる場合だけ**行う。メッセージ往復が処理より高くつく単位（ブロック 1 つの読み出しなど）は、同じプロセス内の関数呼び出しのままにする（`blk.sp` と同じ理由）。
7. **カーネルは小さく**: カーネルに残すのは、スケジューラ、メモリ（ページとアドレス空間）、メッセージ、割り込みの配送、権利の検査。ほかはユーザ空間のサーバ（今の方向を維持）。
8. **CPU への配置**: スレッドは CPU ごとの実行キューに置き、仕事の移動（プロセス移動）と親和性を決める。ゲスト（Linux 互換層）が 1 CPU に載る問題は、この配置の仕組みで解く。

検証: 各分割に、分割前後の**遅延と処理量の測定**（マイクロベンチ）を付ける。例: 重い処理中でもポインタの遅れが一定以下、音の欠落が 0、同時に 8 つの仕事が 8 CPU に広がる。測定が悪化する分割は戻す。

## 部品の独立（他の OS にそのまま持ち出せる形）

目的: ドライバと Linux 互換層の中身を、**SprintOS から切り離して単体でコピーできる部品**にする。他の OS（Sprint の実行系が動く環境）に、そのまま入れて使えるようにする。`sprintssl/`（独立したフォルダ、SprintOS はその利用者）と同じ形を、次の 2 つに広げる。

**1. `drivers/`（デバイスドライバ。窓口は `uio` だけ）**
- 各ドライバは `uio`（HAL: `inb/outb/inw/outw/inl/outl`、`peek8…64/poke8…64`、`mem_get/mem_put`、`mmio_map`、`dma_alloc`、将来は `irq`）と標準ライブラリ（`typed` `str`）**以外を import しない**。SprintOS の `ipc`・`psys`・`fsclient` に触れない。
- 実行系との窓口 `uio` の約束は `drivers/README.md` に 1 か所で書く（どの関数が何を保証するか）。他の OS は `uio` を自分の機構で実装すれば、ドライバは無改造で動く。
- 共通部品を 1 か所にまとめる: PCI 走査と設定空間（`pci`）、virtio の転送層（`virtio`: modern と legacy、キュー）。今は `gpud` と `uvblk` が別々に持っている重複をなくす。
- 対象（今あるもの）: `ahci` `uata` `uvblk`（ブロック）、`gpud` の VirtIO-GPU 部分（サーバの殻と分ける）、`netd` の E1000 部分、`inputd` の PS/2 部分、`urtc`。サーバ（`fsd` `gpud` `netd` `inputd`）は「ドライバ＋ SprintOS のメッセージ受付」の薄い殻にする。

**2. `lxcompat/`（Linux 互換層。窓口は `Host` ポートだけ）**
- `linuxd.sp`（約 4700 行）のうち、SprintOS に依存するのは次の 3 組だけ: カーネルの `lx.*`（ゲストのメモリ・実行状態の操作、約 20 種類）、`ipc`（メッセージ）、`fsclient`／`netstack`／`psys.ms`（ファイル・ネットワーク・時刻）。残りは純粋な論理で、独立させられる。
- **`Host` ポート**（`lxcompat/host.sp` に約束を書く）: ゲストのメモリ読み書き／マップ／保護、実行状態の保存・復帰・開始（スレッド、`fork`）、時刻、ファイル操作（`open/read/write/stat/...`）、ソケット、ブロックと起床、乱数。`linuxd.sp` は SprintOS 用のこの実装（アダプタ）になる。
- 論理の部品（いずれも `Host` だけに依存）: `abi`（システムコール番号・errno・構造体の並び: `stat`、`sigaction`、`epoll_event` など。純粋なデータ）、`elf`（ELF64 の解析と読み込み計画: 入力はバイト列、出力はセグメントの表）、`fdtable`（ディスクリプタ表、参照カウント、`dup`、`fcntl`）、`pipe`、`futex`（待ち行列と `REQUEUE`／`BITSET`）、`signal`（マスク、待機、配送の規則）、`poll`（`poll`／`select`／`epoll`／`eventfd` の準備完了判定）、`timerfd`、`procfs`（`/proc` の文章の生成）、`sysv`（共有メモリ）。
- **ほかの依存をなくす**: `linuxd.sp` は `sslcore.concat`（バイト列の連結。暗号ではなく文字列の組み立て）を 89 回使っている。暗号ライブラリに依存させないため、標準ライブラリの連結に置き換える。

**独立の条件（機械で検査する）**
1. 検査: 各部品フォルダの `import` を走査し、許可リスト（`uio` `typed` `str` と同じフォルダの部品）以外が出たらビルドを止める（`make check-deps`）。
2. 単体試験: `drivers/` はホスト上の模擬 `uio`（レジスタとメモリをシミュレートする Sprint のテスト用モジュール）で、`lxcompat/` は模擬 `Host`（メモリと時刻を持つ）で、**SprintOS も QEMU も無しに**動く試験を持つ。
3. 動作は変えない: 切り出しの各段階で、`make os-linux-test`（89 ok）、`os-disk-test`、`os-gpu-test`、`os-img-test` が同じ結果で通る。
4. 切り出しは小さく順に: 先にドライバ（依存が少ない）、次に `lxcompat` の純粋な部品（`abi` → `elf` → `fdtable`／`pipe` → `futex` → `signal` → `poll` → `procfs`）、最後に `Host` アダプタ。1 段ごとにコミットする。

## ビルドの厳しさ（限界まで厳しくして、なるべくエラーを出さない）

目標は「絶対にエラーが出ない」ではなく**「なるべくエラーを出さない」**。そのために、**起こりうる誤りを、作る時点・解析・実行の 3 段で、できるだけ早く見つけて止める**。
- **コンパイル**: ホストの `Makefile` と OS のビルド（カーネル・ユーザ）は**同じ警告の集合**（`WARN`）を使い、全部をエラーにする（`-Werror`、`-pedantic-errors`、`-Wconversion`、`-Wcast-align=strict`、`-Wstrict-flex-arrays`、`-Wnull-dereference` など）。OS 側だけ緩くしない。
- **静的解析**: `make analyze`（GCC の `-fanalyzer`）をエラー扱いで通す。
- **実行時**: `make test-san`（ASan + UBSan）で全試験を通す。ホスト上で動く部品（SprintSSL、`drivers/`、`lxcompat/` の単体試験）は必ずサニタイザ付きでも流す。
- **入力の検査**: 外から来るバイト列（ELF、証明書、パケット、ディスク上のデータ、USB のデスクリプタ）は、ファジングで落ちないことを確かめる。
- 残る限界は隠さない: 未検証の機能（実機だけで確かめられるもの）と、試験が覆っていない範囲は、設計図に「未検証」と書く。

### Linux 互換層: 既知の問題（2026-11-29）
- **遅延ファイルマップへの先書き**: ファイルのマップを「触ったときに読む（遅延）」にすると、プログラムが触る前に `linuxd` がそのページへ書く（`read()` の宛先、`clock_gettime` の結果など）と、カーネル（`sched.sp` の `copy_between`）がゼロのページを作ってしまい、そのページのファイルの内容が失われる。フォルトを処理するのが `linuxd` 自身なので、カーネルは `linuxd` に充填を頼めない。今は遅延にする境界を 1 MiB 以上にして避けているが、1 MiB 以上でも起こりうる。直し方: `wr()`／`rd()` が、書く（読む）範囲に重なる遅延ページを先に充填する（遅延マップの一覧を、開始アドレスで並べて二分探索する）。境界を 64 KiB にすると、WebKitGTK の `cosweb` がこの原因で止まる（2回再現、1 MiB に戻すと進む）。
- **WebKitGTK の起動が遅い原因の測定（QEMU TCG、2 CPU）**: `read` は 64 KiB の窓キャッシュに直して 180 秒 → 7 秒。`Xvfb` の画面ファイル（1920x1080、8.3 MB）は共有セグメントの上限 4 MiB で `mmap` が `EIO` になり `Xvfb` が落ちていた（上限を 64 MiB に）。残りの時間の約 8 割はゲストのコードの実行で、ゲストが使える CPU は実質 1 つ（`linuxd` と同じ CPU）。

## Linux display bridge: feasibility (measured)

Xvfb with `-fbdir /dev/shm` runs under linuxd (xkbcomp included) and a normal X client (xclock, libXft from the host) draws into the shared screen file `/dev/shm/Xvfb_screen0`:
the snapshot after the run shows the finished clock face. So the first half of the bridge (X server in the guest, pixels in a shared mapping) works as is.
Open: a linuxd request that hands guid the shm segment of that file, a guid window that copies it (XWD header offset), and input (an XTEST helper). The blank WebKit page is therefore an engine-side problem (CPU time under TCG, netd spinning), not the display path.

Done: the "Linux display" window in guid (Start menu; `"autostart": "Linux display"` in /etc/sprintos.json opens it at boot). It runs `/etc/xstart.sh` (example: docs/xstart.sh.example) through linuxd, asks linuxd (`shmfile`) for the kernel segment behind `/dev/shm/Xvfb_screen0`, reads the XWD header and copies the pixels every 3rd frame (`ipc.shm_to_canvas(va, canvas, offset)`). Measured: xclock's moving hands show on the desktop. Still open: mouse and keyboard into X (XTEST helper).

## Archives (gzip, zlib, tar, zip, xz)

C module `compress` (src/lib/lib_zip.c): crc32 / adler32 / crc64, inflate, deflate (hash chains, lazy matching, dynamic Huffman blocks, stored fallback; level 0..9, sizes close to zlib), an LZMA2 / .xz decoder (CRC32 / CRC64 / no check; BCJ and other filters refused).
Measured on 10 MB: deflate -6 0.3 s, inflate 0.06 s, xz decode 0.6 s. Sprint module `archive` (stdlib/archive.sp): gzip (multi-member), zlib, tar (ustar, GNU long names, pax), zip (stored / deflate, no ZIP64), `unpack()` for a general read; tools/archive.sp is the host command line.
Checked against Python's zlib / gzip / tarfile / zipfile / lzma and the host unzip, gzip, tar (both directions). Open: xz *encoder*, bzip2, zstd, ZIP64, BCJ filters, extraction in the Files window.

### Input into the Linux display (measured)
`tools/linux/sp-xinput.c` (build: `musl-gcc -static-pie -fPIE`; a plain `-static` binary is refused by linuxd) feeds XTEST: guid starts it on a pty and sends `m X Y`, `b N 1|0`, `k KEYSYM 1|0` lines.
In the guest the X server's pointer follows (`q` reports it) and motion events reach another client (`-w` watcher). Not understood yet: xeyes did not redraw its pupils in the guest although it works on the host (it waits in poll() without a timeout and its redraw never shows in the screen file).

Verified end to end (docs/linux-display-input.png): in QEMU the desktop's Linux display window runs Xvfb and `sp-xdemo` (tools/linux/sp-xdemo.c); the QEMU mouse leaves a red trail, a click a blue square, three key presses three green squares. Pointer, buttons and keys reach X clients through guid -> pty -> sp-xinput -> XTEST.

## VirtIO-GPU 3D (VirGL) — first step done

`drivers/vgpu.sp` now negotiates VIRGL (feature bit 0), reads the capsets (QEMU: 1 = VIRGL v1, 2 = VIRGL2 v2), and has the 3D control commands: `ctx_create`, `res3d`, `ctx_attach` (0x202), `backing`, `submit3d` (0x207), `read3d` (TRANSFER_FROM_HOST_3D 0x206), `scanout_res`. `drivers/vgl.sp` encodes VirGL command words (surface, framebuffer state, clear).
Measured (QEMU `-device virtio-vga-gl -display gtk,gl=on` on Xvfb with llvmpipe; `egl-headless` needs a DRM render node, which this container lacks): gpud's `clear3d` creates a context and a render-target resource, clears it to magenta through the host's OpenGL and shows it on the scanout; reading the resource back gives 0xFF00FF.
Next: shaders (TGSI), vertex buffers and textured quads to composite the desktop windows on the GPU; then a virtgpu DRM render node in linuxd (ioctls EXECBUFFER, RESOURCE_CREATE, MAP, TRANSFER, GETPARAM) so Mesa's virgl driver in Linux programs (Firefox, WebKitGTK) renders through the same 3D path.

## Firefox on SprintOS: state (measured)
The packs: cosbrowser first, Firefox second (Firefox's Ubuntu 20.04 libraries must win; the other order stops at `libatspi ... g_once_init_leave_pointer`). Xvfb comes from cosbrowser, its screen is the shared file `/dev/shm/Xvfb_screen0` that guid shows.
What was wrong and is fixed (each found by decoding the MOZ_CRASH / abort site in libxul with objdump, see `fault pid ... rip file+offset` lines of linuxd's verbose log):
1. kernel `mremap` bumped the mmap pointer without looking at the stack, so a growing realloc in linuxd ran into the stack region (page fault inside `__libc_realloc`) — it is not a JIT bug, an earlier note saying so was wrong (the JIT-off diagnostic had not been reverted in the runs that still crashed).
2. a file unlinked while open (Firefox's shared-memory files) was unreadable: now renamed to `/tmp/.unlinked-N`, deleted at the last close.
3. a read-only `MAP_SHARED` mapping of a file another program has mapped shared now uses the same segment (`mMapping`/`SharedStringMap` magic assertions).
4. `arch_prctl(ARCH_SET_GS)`: the GS base is part of the kernel context (CTX_GSB, loaded through IA32_KERNEL_GS_BASE); wasm2c's "segue" sandboxes in libxul need it.
Now: the Firefox parent process runs (it prints its warnings, no DBus) and starts child processes, but a child dies at `Invalid broadcast message from peer ... abort()ing` (libxul IPC): the IPC channel between parent and child (a unix socketpair with SCM_RIGHTS) delivers something it does not expect. Next: trace the child's `recvmsg` / `sendmsg` and the socketpair kind used.

### Firefox draws its window on SprintOS (docs/firefox-on-sprintos.png)
Firefox 159 (C-OS-APPS firefox pack, installed after cosbrowser so its Ubuntu 20.04 libraries win; Xvfb from the cosbrowser pack) with the pack's own pre-warmed profile `/root/guiprof` (software WebRender; no GPU / RDD / network / utility processes; one content process; no process prelaunch) draws its first window — tab bar, address bar, the New Tab page — into the Xvfb shared screen after about 25 minutes of guest time on QEMU TCG (4 vCPUs, but the Linux layer effectively has one: see below). The start script is docs/firefox-start.sh.example.
Fixed on the way (each by decoding the abort site in libxul): `mremap` into the stack, unlink-while-open, shared read-only mappings, ARCH_SET_GS, SCM_RIGHTS on SOCK_STREAM, F_ADD_SEALS / F_GET_SEALS, fallocate, waitid, memfd names removed at once (st_nlink 0).
Measured speed limits (beat profile of linuxd): lazy file page fills (about 20 MB/s of libxul and omni.ja) and page-table work were the biggest items; the kernel gives every Linux thread to linuxd's CPU (processes never move between CPUs), so the whole Linux load shares one vCPU while guid, fsd and netd (which spins) hold the others. Next: place Linux processes on other CPUs (cross-CPU lx_* calls), an interrupt-driven netd, and C for what is still hot.

### Linux programs on other CPUs; what was measured (2026-12-01)
Linux programs are created on the least loaded CPU other than linuxd's (`place_guest`, sched.sp); the server's `lx_*` calls for a program that lives elsewhere travel by mailbox to its CPU (`KIND_LX`; the calls that return something wait for `KIND_LXRET`; reply / resume / start / kill and the like do not wait). A process and all that it forks or clones stay on one CPU (a Process object cannot cross the VMs of the CPUs); real SMP for the threads of one program would need the kernel to run one process on several CPUs (executors + TLB shootdown) — not done.
Also in this round: the page-table walk and allocation of page faults is C (`hw.map_user`, `hw.any_cow`); a ready linuxd runs before the Linux threads it serves; epoll honours EPOLLET / EPOLLONESHOT (Firefox spun 25 000 `epoll_wait` calls on an edge-triggered descriptor that stayed "ready"); lazy file fills write whole runs (256 KiB windows).
Firefox with a fresh copy of the pack's profile paints its window in under 33 minutes of guest time (docs/firefox-on-sprintos.png); a profile that earlier runs had killed in the middle did not paint in 29 minutes (a damaged profile, not the kernel). Open: the exact time of the first paint (the in-guest `cksum` of the screen file reads a stale cache), an interrupt-driven netd (it spins one CPU), and the 5 MB/s of file reads (linuxd -> fsd -> SprintFS in Sprint) that the lazy fills depend on.

### Firefox's first paint: 14 minutes (2026-12-01)
Measured with the start script's `cksum` of the shared screen file (beat runs write it back every 60 s): the first change at 840 s, a second at 908 s, the New Tab page in the end (docs/firefox-on-sprintos.png) — 14 minutes of guest time, down from 25 to 33. What made the difference after the CPU split: the shared interrupt line (virtio-blk raised an interrupt nobody served, netd handled it over and over: polling drivers now set VRING_AVAIL_F_NO_INTERRUPT and uvblk reads the ISR), edge-triggered epoll that sees new data after a drain, and starting every run from a fresh copy of the pack's profile (`cp -a /root/guiprof /tmp/ffprof`: a profile that was killed in the middle starts slowly or hangs).

### Where the time goes (measured 2026-12-01, QEMU TCG, idle system)
A round trip to fsd costs 2.5 to 4 ms; the raw disk reads 256 KiB in 5 to 12 ms; a fresh 256 KiB buffer cost 15 ms of page faults (about 60 us a fault). With fault-around (a fault in a zero-page region backs the 64 KiB around it, `FAULT_AROUND` in kproc.sp) the buffer costs 5 ms, `slice` 1.7 ms instead of 13, SprintFS reads 256 KiB in 10 ms instead of 25, and `cat` of the 190 MB libxul takes 26 s (37 s before the CPU split, 86 s with the split but without fault-around: each forwarded `lx.write` is a mailbox round trip).
Firefox's start is noisy: the same image and kernel gave 55 000, 33 000 and 19 000 system calls after 800 s in three runs, and the first paint came after 14 minutes in one and not within 20 minutes in the others. Judge changes with the micro measurements above (`measure_fs` / `benchblk` in the beat logs) or several runs, not one.
Biggest costs left in linuxd (beat profile): the re-check of blocked calls after every message (about 12% of its time), lazy file fills (about 9%), the sleeper / alarm scan (about 7%).

### The re-check of blocked calls (2026-12-01)
Before: after every message linuxd called the check function of every blocked call (poll, epoll_wait, select, recv, accept, eventfd read ...): 1.4 to 4 ms for each message, 449 s in a 30 minute Firefox run (a poll check read its descriptor list from the program each time: a round trip for a program on another CPU), plus 130 s for the sleeper / alarm pass (a clock read was a system call of about 100 us).
Now: `poll` / `select` read the list once; `ms()` is the time stamp counter between two kernel readings (umain.c); blocked calls carry a watch list (pipes, sockets, eventfds, epoll sets, the network: each has a counter `ev` that `touch()` raises) and are looked at again only when a counter moved, their time is up, or every 50 ms as a safety net (a missed `touch()` costs 50 ms, not a hang); with no counter moved and nothing due the whole pass is skipped; the timer pass is skipped when no timer can be due. In a 14 minute run: re-checks 85 000 calls / 27 s (before 81 000 / 74 s with the earlier fixes, 108 000 / 449 s at the start), timer pass out of the top list (130 s before).
What is still large in the beat profile of linuxd: lazy file fills (about 19%: fsd reads at about 10 MB/s and every window is a message round trip), recvmsg of the X traffic, mmap, clone (a fork copies the page tables in Sprint).

### File reads without typed arrays, and the crash that came from F_GETLK (2026-12-01)
`fs.read_into` (fsd op `readinto`): the file server copies from the DMA buffer straight into the client's shared buffer (`uio.memcpy`, `uvblk.read_run_into`, SprintFS `read_data_into`; a path -> inode cache that any write forgets), and `lx.write_va` copies from there into the program: a 256 KiB lazy fill went from 24 ms to 3.9 ms (idle) and from about 57 ms to 16 ms per fill in a Firefox run (163 s -> 45 s of linuxd's time in a 14 minute run). Checked with `mapsum` (an in-guest hash of a lazily mapped 9.4 MB file equals the host's) and `memstress` (now in os-linux-test).
Firefox died about 7 minutes after its first paint, twice at the same address 0xE5E5E5E5E5E5E5F5 (mozjemalloc's poison of freed memory) inside SQLite. `fcntl(F_GETLK)` answered 0 and left the struct as it was, which SQLite reads as "another process holds a lock": it now gets F_UNLCK. After that Firefox ran for 25 minutes without a fault: first window change at 317 s, the New Tab page from about 911 s on (the earlier runs: first change 423 to 840 s).

### Firefox in the desktop window, with the mouse and the keyboard (docs/firefox-in-linux-display.png)
The "Linux display" window (guid) runs `/etc/xstart.sh` (docs/xstart-firefox.sh.example: Xvfb 620x360 with a shared screen file, a fresh copy of the pack's profile, Firefox) and shows the X screen; sp-xinput on a pty feeds XTEST. os/tests/firefox_gui.py drives it through QEMU's monitor: the first paint came after about 6.5 minutes of guest time, the pointer was moved to the address bar with the QEMU mouse (closed loop on the X pointer the log reports), a click and the keys s p r i n t put "sprint" into the address bar. (The sandbox notice is Firefox's own: the sandbox is switched off here.)
Open: text with other keys than ASCII (the Japanese input), the clipboard, resizing the X screen with the window, a window manager for the X programs, pages from the network (DNS / TLS roots), and the time to the first paint.

## Network for Firefox (measured)

- `/etc/resolv.conf` is virtual (DHCP name server 10.0.2.3) when the disk file is missing or is the C-OS placeholder; Firefox now sends its DNS queries to 10.0.2.3 and gets answers (NXDOMAIN here, the sandbox has no upstream DNS).
- With the stock profile Firefox stopped before opening any TCP socket: the URL classifier (tracking protection / safe browsing) held the channel. `docs/xstart-firefox-net.sh.example` writes a `user.js` (classifier tables empty, HTTPS-first, HTTPS-RR, HTTP/2/3, captive portal, TRR, telemetry off; the socket process off). With it Firefox connects to 10.0.2.2:18090, the host server sees `GET /`, the guest receives `HTTP/1.1 200` and all 132 body bytes (`nsHttpTransaction::Close reason=0`).
- Found on the way: after about 12 minutes the kernel VM of linuxd's CPU stopped with `SP_E_MEMORY` while its Sprint heap was only ~30 MiB: the C heap the VMs share was 96 MiB. It is now min(RAM/4, 320 MiB); the heartbeat shows the heap of each VM, and a failing scheduler hook prints its status.
- Still open: the page body is not painted (blank after 1500 s although the data reached the parent process); next is the content-process side (document channel, layout, paint). HTTPS was not tried yet.

## Firefox start-up speed: measured (guest time, QEMU TCG without KVM)

- `"debug": "beat"` (or `"prof"`) in /etc/sprintos.json makes linuxd print a profile every minute: time inside system calls, top calls by time and by count, and `xing:` (calls / memory reads / memory writes per system call number). tests/linux/sysbench.c measures one round trip.
- A system call that goes to linuxd costs about 0.4 ms (getpid, answered in the kernel: 0.04 ms). Firefox needs about 340,000 of them before its first window; linuxd spent 165 s of 363 s inside them.
- Done: memory copies between linuxd and a guest are made in C (hw_copy_user from the scheduler loop, no Sprint code, no mailbox); reads of buffered sockets/pipes take only the chunks they need (recvmsg: 60 s -> about 40 s); FUTEX_WAKE with nobody waiting is answered in C (0.40 ms -> 0.008 ms per call; linuxd counts waiters per address slot, in before it reads the word, out when the thread leaves).
- Result: the first Firefox window appears within 200 s of boot instead of about 385 s (checked on two runs; a run shows a picture every 93 s).
- Tried and dropped: spinning an idle CPU before halting (a futex round trip got slower, 0.4 -> 1.1 ms: the emulated CPUs share the host's cores).
- Left: mmap/munmap/mprotect (about 6 ms per mmap, a round trip to the CPU that owns the guest), clone (140 ms), X11 recvmsg/writev (1-2 ms each in linuxd's Sprint code).

### Tried after the futex step, not kept

- The Linux server's region list (`g.vm`) as a sorted list with binary search (docs/linuxd-sorted-regions.patch; checked against a brute-force model on 4000 random operations): mmap did not get faster (about 7 ms per call, so the list was not its cost), and with it the kernel VM of linuxd's CPU stops about 100-200 s into the Firefox start-up (`scheduler hook failed`, then a general protection fault inside the error printing: the VM's error value is garbage). Without the patch the same run is stable. The cause is not found; it is a latent kernel bug that the patch's timing exposes, and the patch is the repro. The exception report now lists return addresses found on the stack.
- lx_map as an asynchronous call to the CPU that owns the program: no gain either (sysbench mmap+munmap 1.9 ms with and without), so it stays synchronous.
- The page-table root of a program is now unpublished before its address space is freed, so the C memory copy of linuxd never writes into frames that are being freed.

### The kernel failure that the sorted-regions patch exposes: what is known

- It is not caused by the C fast paths of this session: with the C memory copy, the Sprint-side copy and the futex answer all switched off the failure still comes (about 100-200 s into the Firefox start-up, on the CPU of linuxd).
- When the hook fails, the VM looks idle (no error value, no pending error, not inside a native function), and a string in the kernel image's read-only data (the format text of a diagnostic printed at that moment) reads back as garbage: something writes into the kernel image (or the C heap next to it). The failure is therefore memory corruption, not a Sprint error that could be caught.
- Suspects not checked yet: DMA into a buffer whose frames were given back (fsd's shared read buffer, the virtio rings), a write through a stale page-table entry of a program on another CPU (no TLB shoot-down between CPUs), or a native function with an unchecked index.
- To chase it: `git apply docs/linuxd-sorted-regions.patch`, build the image, boot it with a disk that has Firefox (os/tests/firefox_gui.py) and wait for `scheduler hook failed`.

## The second pointer (multi-cursor mode)

F9 (or Settings > Pointer) turns it on. The arrow keys then move a second pointer, drawn on the desktop (an arrow with an orange square; yellow while a click key is held); Shift makes a step eight times longer, the step is a setting (1-64 pixels). A click key presses a mouse button at the second pointer for as long as it is held, so holding it and pressing arrows drags; two quick presses at one place are a double click. Which key clicks is set in Settings > Pointer: left button Alt, right button Fn by default (choices: Alt, AltGr, left or right Ctrl, Menu, Fn, none). A PC keyboard usually does not send Fn, so AltGr answers to "Fn" as well. The real mouse goes on working with its own buttons. The keyboard driver reports modifier keys as `mod` events (`ps2.encode`: `mod<TAB>name<TAB>1|0`), which guid handles before the desktop sees any key. Test: os/tests/pointer2_test.py.

## Media: pictures, sound, video

- **Decoders written in Sprint** (stdlib): `image` (BMP, PNG, JPEG, and now GIF: LZW, interlacing, transparency, animation with the disposal methods; checked against PIL pixel for pixel), `sprintmp3` (MP3), `wav` (PCM 8 / 16 / 24 / 32 bit, float, A-law, mu-law; `wav.encode` too). Not yet in Sprint: Ogg Vorbis and WebP (both play through FFmpeg).
- **FFmpeg** (LGPL, tools/build_ffmpeg.sh builds libavformat / libavcodec / libswscale / libswresample / libavutil static against musl, position independent, no threads, x86 assembly on) is linked into the user processes when `../ff/ffmpeg-7.1` has the libraries (`FFDIR` changes the place): the module `media` (os/user/umedia.c) opens a file held in memory and hands out decoded pictures (scaled to fit, as canvas words) and sound (48 kHz stereo s16): MPEG-4 / H.264 / HEVC / VP8 / VP9 / MPEG-1/2 / Theora / WMV / MJPEG video, AAC / MP3 / Vorbis / Opus / FLAC / AC-3 / WMA / PCM sound, MP4 / MKV / WebM / AVI / MOV / FLV / TS / Ogg / ASF containers, JPEG / WebP / GIF / BMP / TIFF stills. The userland image grows from 5.6 to 12 MB. Without the libraries `media` exists and every call says so. Test: `make os-media-test` (a clip decoded in SprintOS against the host's ffmpeg: frame count, colours of the first picture, audio length).
- **Sound**: `drivers/ac97.sp` and the `audiod` server (os/user/server/audiod.sp) play 48 kHz 16-bit stereo through an Intel AC'97 card (`-device AC97`): a buffer descriptor list of 32 x 4 KiB buffers in DMA memory, refilled from the card's interrupt, PCM taken from clients through shared memory, "pcm" answered when the block is queued, "pos" tells how much has been played, "volume" sets the codec's attenuators. Test: `make os-audio-test` (two tones, QEMU's wav backend, the pitch is measured).
- **Desktop**: Image viewer, Audio player, Video player (desktop icons, Start menu) over the files of the disk; they decode in guid's own loop in small slices (the decoding in a separate process is the next step: a long frame stalls the desktop). Test: os/tests/media_gui_test.py (JPEG, WebP, PNG pictures; a clip with sound through the card, 432 Hz measured for a 440 Hz tone).
- **Settings** gained Sound (volume, mute), Mouse (pointer speed, double click time, kept by inputd), Pointer (the second pointer), Startup (a program that opens by itself).

## The desktop through the GPU (VirGL), measured

- `drivers/vgl.sp` now encodes what a textured draw needs: blend, depth/stencil and rasterizer state, TGSI text shaders (a vertex and a fragment shader), vertex elements and buffers, viewport, sampler view and state, `draw_vbo`. `drivers/vgpu.sp` has `write3d` (TRANSFER_TO_HOST_3D with a box and an offset), `backing_of` (existing guest memory as the memory behind a second resource) and `setup3d` / `flush3d` / `verify3d`.
- With VirGL (QEMU `virtio-vga-gl`) gpud makes the screen memory the desktop draws into a texture and, on every `flush`, uploads the changed rectangle, draws a full-screen quad with the shaders into a scanout surface and flushes it: **the desktop is shown by the GPU, not by a 2D copy**. Without VirGL (plain `virtio-vga`) the old 2D path is used. The viewport's y scale is negative and the surfaces are created with the "row 0 is the top" flag; then the picture stands upright.
- Checked: `make os-gpu3d-test` (QEMU with `-device virtio-vga-gl -display gtk,gl=on` on Xvfb, the host's OpenGL is llvmpipe): a checkerboard quad (`quad3d`: corner = clear colour, then red and green blocks in the right places), and the desktop with `verify3d` (208 of 208 sampled pixels of the surface read back equal the desktop's memory, three times).
- Not done yet: one texture per window (compositing windows, shadows and the dock on the GPU instead of one big texture), and the virtgpu DRM render node for Linux programs. mc-classic-c (C99 + OpenGL 1.x, GLFW, GLEW, zlib) is cloned for that test; it needs the guest's Mesa to talk to the GPU, which is the DRM node's job.

## The DRM render node for Linux programs (virtio_gpu)

With a VirGL card, linuxd shows `/dev/dri/renderD128` and `card0` (plus the sysfs files libdrm reads: `/sys/dev/char/226:N/device/{vendor,device,...}`). The ioctls
are served by linuxd (`dri_ioctl`, `virtgpu_ioctl`) and forwarded to gpud, which owns the card: `gctx` (context), `gres` (3D resource), `gimport`, `gfree`, `gexec`
(a command buffer in shared memory, `submit3d_mem`), `gxfer` (transfers) and `gcaps` (capsets 1 and 2). Buffer objects are DMA memory mapped into the program
(DRM MAP offset = handle << 32). DRM_CAP_PRIME is 3 and EXECBUFFER with FENCE_FD_OUT returns an always-readable fd, as Mesa's virgl driver expects (found by reading C-OS).
`make os-drm-test` (tests/linux/drmtest.c, a glibc program using the raw virtgpu ioctls) checks version, caps, create + mmap, the host round trip and a GPU clear.
Next: Mesa EGL/GBM on top, then mc-classic-c on the GPU.

Mesa on the node (`make os-egl-test`, tests/linux/eglgl.c): the host distribution's Mesa 25.2.8 (libEGL, libgbm, libgallium with the virtio_gpu/virgl driver, libGLESv2, 263 MB with LLVM, copied
to a SprintFS disk once and kept in build/os/shots/egl_disk.img) opens the render node through GBM, `eglInitialize` gives EGL 1.5, a surfaceless GLES 3.2 context is made current ("virgl (LLVMPIPE...)": the
renderer string of the host side) and a framebuffer object cleared on the GPU reads back all green. What libdrm/Mesa needed from linuxd: the sysfs PCI files of /sys/dev/char/226:N/device (uevent, vendor, device,
subsystem_*), /dev/dri directory listing, PRIME = 3.

mc-classic-c on the GPU (`make os-mc-gpu-test`; clone github.com/degradka/mc-classic-c to /tmp/mcsrc or set MC_SRC): the game's C source (c0.30, GLFW + GLEW + GLU, fixed-function OpenGL) is built with
tests/linux/mcgl/build.sh against small replacement headers and `glfw_egl.c` (a GLFW over Mesa's EGL on /dev/dri/renderD128: GBM device, desktop-GL compatibility context, a framebuffer object; glfwSwapBuffers reads the
picture back) and `glgen.c` (the GL entry points through eglGetProcAddress). The pack in C-OS-APPS cannot run: its `.c-os` files are native C-OS programs. On SprintOS (virgl, host llvmpipe) the
game generates a world and draws it: docs/mc-gpu.png is frame 400 (14.7 fps including the world generation and the read-back; the host renderer is software). No sound yet (audio_null.c), no input yet
(the shim has no keyboard/mouse), and the picture is not shown in a window yet: next steps.

## Game windows for Linux programs

A Linux program that wants a window on the desktop shares one with guid (the shim of tests/linux/mcgl does it for mc-classic-c). It maps the file `/dev/shm/glwin0` (MAP_SHARED, one kernel segment, like the
X screen); linuxd tells guid ("glwin") when such a file is made. Layout (64-bit fields): 0 magic, 8 width, 16 height, 24 flags (1 mouse captured, 2 closed by the program, 4 closed by the user), 32 frame counter,
40 events written (guid), 48 events read (the program); 64.. a ring of 256 events (type, a, b, spare): 1 key (scan code | extended << 8, down), 2 relative mouse, 3 button, 4 wheel, 5 character, 6 pointer position; pixels
(0x00RRGGBB, top row first) from byte 16384. guid copies a new picture into the window every tick; the window is the focus for the keys. The PS/2 driver now reports every key transition ("scan") and the raw
mouse movement ("rel") besides the gui events, and inputd's `lock x0 y0 x1 y1` keeps the pointer inside a rectangle while a program has captured the mouse. The dock has a Minecraft icon
(`/mc` and `/resources` on the disk; `GLSHIM_WIN=/dev/shm/glwin0` in its environment). `make os-mc-gui-test`: the game starts from the desktop's autostart, shows 250+ colours, and receives W down/up, the left button
and mouse movement from QEMU's monitor.
Known: four checks of `make os-gui-test` (the menu-bar logo click after the Shell test, then Settings' radio group and the settings file) fail the same way at the commit before this work: they are not caused by it.

## GPU compositing of a program's own picture (no read-back)

mc-classic-c (through tests/linux/mcgl) draws into a **GBM window surface** of Mesa's EGL on the DRM node: the front buffer of the swap chain is a virtio-gpu resource (`DRM_IOCTL_VIRTGPU_RESOURCE_INFO` gives its
number; header field 56 of /dev/shm/glwin0). guid does not copy any pixels: the game window's body is painted in the **colour key** (magenta 0xFF00FF) in the desktop's own picture, and `surface res x y w h flip`
tells gpud where the picture belongs. gpud (drivers/vgpu.sp `set_surface`/`draw3d`) draws two textured quads into the scanout surface: first the program's buffer (a sampler view of its resource, attached to the
desktop's rendering context), then the desktop texture with the shader `FS_KEYED`, which discards the key colour: windows above the game window, menus and the dock cover it as before, and everything the desktop
draws stays the desktop's work. The rows of Mesa's window-surface buffers are bottom row first (`flip`). `verify3d` also checks the holes ("holes 160 of 160 show a program's picture"), `probe x y ...` reads
scanout pixels back (a test aid), and `make os-mc-gui-test` checks the picture is upright. Speed: about 16 fps, the same as with the read-back, because the host's software renderer (llvmpipe) is the limit here: 30 ms of every
60 ms frame; what is gone is the read-back (13 ms), the conversion and the desktop's copy. Command buffers of the DRM node are posted to the host without waiting (4 in flight; `WAIT` and transfers wait for them).
The hardware cursor (virtio-gpu cursor queue, `cursor_image` / `cursor_move`) is in use for the first pointer; the virtio-gpu card has one cursor, so the second pointer stays software.

## The layered desktop (GPU compositing of the whole screen)

With VirGL (gpud's `info` reports 3D) guid no longer draws one picture: `lay_frame()` (guid.sp) draws into **layers**, textures of gpud with an alpha channel (B8G8R8A8; the colour key magenta is transparent):
layer 1 the wallpaper and the icons (opaque), one layer per window (a `Frame` drawn at (0, 0) of its own canvas with `App.draw_widget_at`; the shadow is not drawn by the CPU: `wm.set_layered`), layer 2 the menu bar, the dock and everything that goes over
the widgets (menus, tip, toasts, drag). Only the layers whose area the damage rectangle touches are drawn again and uploaded (`ipc.canvas_to_shm_rect` makes the alpha channel in C, `layer_up` sends the rectangle to the host), and gpud is told the stack
(`compose kind,id,x,y,w,h,alpha,flip ...`, bottom first; kind R is a program's own buffer object such as the game's picture, placed under the window layer whose hole shows it). The desktop is drawn the old way (one picture) while a modal dialog
dims everything or the second pointer is on, and the first layered frame afterwards draws everything again. Verification (`make os-gpu3d-test`): guid draws the desktop the old way into the screen memory without showing it, gpud reads the scanout surface back and
compares: all sampled pixels equal (208 of 208). The layer stack itself is tested in gputest (blue, alpha 128 red, a layer with a transparent half: probed colours and the shape of each layer).
Notes from getting it to work: the scanout surface is read back top row first; the vertex y of a quad is `-1 + 2 y / H` and a texture made from a canvas needs flip (v 1 at the top), Mesa's window-surface buffers do not.

### The video player's picture on the GPU

With the layered desktop a video window does not copy its frames through the desktop any more: the player's view (`VideoLayerView` in guid.sp) paints the colour key where the picture goes, `layer_new id w h x` makes an opaque
(B8G8R8X8) layer of the clip's size, and for every frame mediad announces guid sends `layer_blit id segment offset`: gpud copies the decoded frame (mediad's shared ring) straight into the layer's memory and the texture. guid only tells the
stack where the layer goes (placed under the window layer, whose hole shows it). `make os-video-gpu-test` checks that frames arrive as a layer and that the scanout, read back at the video's place, shows the colourful test pattern.
Without VirGL (2D card) the old path (a canvas per frame through the image view) is used.

### Shadows and moving windows on the layered desktop

The shadow of a window is the GPU's work: six translucent black rectangles (layer 3, a 4x4 black texture, alpha 14/255 for the active window and 9 for the others), each 2 pixels bigger than the one before and 4 pixels down, are drawn before the
window's own pictures (so the game's or the video's picture is not darkened). Moving a window (`Frame.on_drag`) draws nothing: only `desk.stack_changed` is set and guid sends gpud the new stack, so the CPU cost of a drag is a message, however
big the window (`make os-gpu3d-test` has the desktop move its top window once a second with `"dragtest": true` and checks that no layer is drawn again, then that the picture still equals the old way of drawing). Layers are not freed in gpud when a window
is resized (a new texture is made for the new size): a known leak while resizing.

### Animations and translucent windows (on the GPU)

`lay_frame` (guid.sp) plays the animations of the desktop in the stack it sends to gpud, without drawing the windows again: a window that is **opened** grows from 90 % of its size while it fades in, a **closed** window keeps its layer for the length of
the animation (a ghost) and fades out, **minimising** shrinks the window layer towards the middle of the dock while it fades, **restoring** does the opposite, **maximising or restoring a maximised window** moves the layer's rectangle from the old to the new one.
An animation is `ANIM_STEPS` (8) pictures eased out, one per layered picture, not a fixed time (the host renderer of the tests can be slow and starves the guest for seconds at times, so a time based animation would show a picture or none). Windows that are not active are
drawn with alpha 226/255 (a little translucent); the colour key holes stay transparent. While an animation runs the frame tick stays at 20 ms; guid's picture check (`verify3d`) switches the effects off for a moment (no shadows, no translucency, no
animations) so that it can compare with the old way of drawing. `make os-gpu3d-test` has a run with `"animtest": true`: the desktop minimises, restores, maximises, restores, closes and opens a window by itself, each step after the animation before it
is over, and the test counts the pictures of each animation (16, 8, 8, 16, 8 in the last run).

### Sound for Linux programs (and mc-classic-c)

`/dev/sprintaudio` takes 48 kHz stereo 16 bit PCM. linuxd (`audio_write`) puts it into a shared ring and sends audiod `pcm seg off n`, only in multiples of 4096 bytes (audiod plays whole DMA buffers and would pad a short block with silence; the remainder waits
for the next write); audiod answers "ok" when a block is queued and linuxd counts the bytes in flight: above 96 KiB a write answers EAGAIN, so the program's sound thread sleeps and keeps the pace of the card without linuxd ever waiting. mc-classic-c's audio backend
(tests/linux/mcgl/audio_sprint.c) asks the game's mixer for 44.1 kHz blocks and converts them to 48 kHz with linear interpolation; `GLSHIM_BEEP=1` (set by the desktop's debug mode) makes it play half a second of 440 Hz first, which `make os-mc-gui-test` records
from QEMU's AC'97 card into a wav file and checks (438 Hz measured, no holes). fsd may use the I/O ports 0xC000..0xCFFF: with the sound card present, QEMU gives the virtio-blk disk ports above 0xC0FF, which fsd could not touch before (a general protection fault at boot).
The window shadow is twelve translucent rectangles now (alpha 6/255 for the active window, 4 for the others), a pixel bigger each.


## USB (xHCI, EHCI, UHCI, OHCI)

- `usbd` (ring 3) owns the USB host controllers it finds on PCI bus 0. Four drivers in `drivers/` (Sprint on top of `uio`, polled, no interrupts yet) with one contract: `xhci.sp` (USB 3.0 5 Gbit/s, 3.1 Gen 2 10 Gbit/s, the 3.2 Gen 2x2 speed id, and low / full / high speed through the same controller), `ehci.sp` (USB 2.0 high speed; queue heads in the asynchronous and periodic schedule; full / low speed devices behind a hub use its transaction translator, directly attached ones belong to the companion controller), `uhci.sp` and `ohci.sp` (USB 1.0 / 1.1 low and full speed). The speed classes are the same in all: 1 low, 2 full, 3 high, 4 super, 5 super+, 6 super+ x2.
- `usb.sp`: reset and address a port, read the device and configuration descriptors, SET_CONFIGURATION, then the class drivers: HID boot protocol keyboard and mouse (interrupt IN endpoints, polled), mass storage (bulk-only transport, SCSI INQUIRY / TEST UNIT READY / READ CAPACITY(10) / READ(10) / WRITE(10)) and hubs (power the ports, reset, enumerate what answers behind them, with the route string and the transaction translator for xHCI / EHCI).
- `usbd` sends the HID events to `inputd` (`usb<TAB>scan...` / `mouse...` lines; usage to PC scancode in `usb.sp`; `ps2.Input.feed_scan` / `feed_mouse` take them through the same path as 8042 events), so the desktop works with a USB keyboard and mouse. A disk is read through the server's `read` message (shared segment).
- Tests: `make os-usb-test` boots an init program (`usbtest`) with each controller (`qemu-xhci`, `usb-ehci`, `piix3-usb-uhci`, `pci-ohci`), a USB keyboard, mouse and disk: the descriptors, READ CAPACITY, a read compared by checksum, keys and mouse moves through the QEMU monitor; and `os/tests/usb_input_test.py` drives the desktop with a USB mouse until the click opens the Terminal. QEMU's UHCI and OHCI put the mouse and disk behind an emulated hub (the hub path is tested there).
- Not yet: interrupts (everything is polled; a 4 ms loop in `usbd`), hot plug, the USB disk as a file system for `fsd`, USB audio / network / tablets (absolute pointer), split-transaction interrupt endpoints on EHCI hubs, isochronous transfers, UASP, USB 3 hubs (SET_HUB_DEPTH is sent, not tested), power management, a bus other than PCI bus 0.

## A Java virtual machine on the Linux layer (os-jvm-test, os-guard-test)

- `make os-jvm-test` puts a jlink'ed OpenJDK 21 runtime (java.base only, 39 MB, the host's libstdc++ / libc beside it) and two classes on a SprintFS disk and runs them from `init=jvmtest`: `Hello` in interpreter mode (main, a loop, a Java thread) and `Stress` with the C1 JIT (garbage collection under a 96 MB heap, 8 threads fighting for a monitor and a ConcurrentHashMap, wait / notify, 3000 NullPointerExceptions (the JIT makes null checks SIGSEGVs), a StackOverflowError (the stack banging reaches a guard page), a file, nanoTime). All 16 checks pass; the interpreter run takes about 17 s of guest time, the JIT run about 70 s.
- What the JVM found: (1) `clone3` (glibc 2.34+ tries it before `clone` for every thread) was missing: now `sys_clone3` in linuxd; (2) **PROT_NONE did not exist**: `mmap(PROT_NONE)` and `mprotect(PROT_NONE)` left the pages readable, and a write to a read-only page was answered with the same page fault again and again (10 million faults, no SIGSEGV), so a stack overflow looped for ever. Now: a PROT_NONE page keeps its frame with the present bit cleared and a software bit (`vmm.NONE`), a region without the user flag is not backed on a fault, a fault on a present page is a protection violation (a real fault, delivered as SIGSEGV), `mprotect` back to read / write brings the page back. `os-guard-test` (tests/linux/guard.c) checks it without a JVM: write / read of a PROT_NONE page (si_addr right), mprotect back, a MAP_NORESERVE reservation, a thread stack's guard with an alternate signal stack.
- Not done yet: a JVM with the C2 compiler and G1 (more threads, much more address space), `java.net` sockets, a bigger heap, `-Xshare` (the class-data archive maps a file at a fixed address).

## Baseline for the Firefox syscall work (os/tests/lxrun.py + tests/linux/sysbench.c)

Per call, QEMU TCG, guest clock (`SMP=2` / `SMP=1`): getpid 0.045 ms (kernel); futex_wake without waiters 0.007 ms (C); a call answered by linuxd (umask) 0.48 / 0.35 ms;
mprotect with length 0 1.39 / 0.57 ms; mmap+munmap pair 3.4 / 2.7 ms; mmap(PROT_NONE)+mprotect+munmap 5.1 / 3.9 ms; page fault 0.012 ms; thread create+join 13.5 / 8.1 ms; pipe ping-pong 4.1 / 1.7 ms.
Reading: a linuxd round trip is ~0.35 ms, the second CPU adds ~0.15 ms per hop (the lx_* calls go to the CPU that owns the program: ~0.8 ms extra on mprotect), and an mmap/munmap costs
~1.3 ms of work beyond the round trips, so the next step is a kernel-side fast path (anonymous private mmap/munmap/mprotect in C, region bookkeeping shared with linuxd), not a faster linuxd.

Profile of one mmap / munmap pair inside linuxd (`SMP=1`, 6 regions, µs averaged over 1300 calls; temporary timing code, reverted): mmap = lx.map 217 + lazy_remove 90 + vm_add 92;
munmap = lx.unmap 180–390 + vm_remove/lazy_remove 134. The kernel-side `nojit` run changed nothing (2.66 vs 2.69 ms per pair), so the kernel's JIT is not the limit. About 0.4 ms of the pair is Sprint code in linuxd walking a six-entry
list (rebuilding lists and arrays: allocation-bound, not loop-bound), ~0.4 ms are the two lx_* calls, the rest is the round trips and the guest side.
