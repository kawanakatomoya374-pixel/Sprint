# Android アプリ(Sprint Player)

LÖVE のゲーム 1 本を入れた APK を作り、`sprint love` で実行する(NativeActivity、Java のコードなし、arm64 のみ、Android 9 以降)。

## ビルド

    make -j4
    ANDROID_NDK=…/android-ndk-r28c ANDROID_BUILD_TOOLS=…/build-tools/36 ANDROID_JAR=…/platforms/android-36/android.jar \
        sh android/build.sh [ゲームのディレクトリ]

できるのは `build/android/sprint-player.apk`(既定のゲームは `examples/love/breakout`)。署名は初回に作るデバッグ鍵
(`build/android/debug.keystore`)。鍵が変わると上書きインストールできないので、先にアンインストールする。

## 端末へのインストール

APK を端末に送ってタップする(「提供元不明のアプリ」の許可が必要)。PC があれば `adb install -r sprint-player.apk`。

## 今できること(第 1 段階)

- 画面: キャンバスを縦横比を保って中央に拡大表示(CPU で描いた絵を端末が拡大する)。横向き固定。
- タッチ: `love.touchpressed` など。1 本目の指はマウスの左ボタンにもなる。
- 戻るボタン: `escape` キー。
- 出力: `adb logcat -s sprint`、またはアプリの `files/log.txt`。

## まだできないこと

GPU 描画(OpenGL ES、シェーダー)、ソフトウェアキーボードと文字入力、ゲームパッド、クリップボード。
端末の戻る操作は `escape` キーとして届くので、それを処理しないゲームは戻るでは終わらない。

音は AAudio で出る(`love.audio`)。アプリが前面にない間は出力を閉じ、戻ると続きから鳴る。実機では未確認。

## 確認の状態

実機では未確認。画面とタッチの経路は、模擬の Android API を使った PC 上のビルドで確かめた。

arm64 版のインタプリタは、NDK の静的ビルドを `qemu-aarch64` で動かし、JIT・言語・Lua・LÖVE のテスト 571 件中 570 件が一致した。
残る 1 件(`lua_number_text`)は、大きな数を `%.17g` などで丸めるちょうど中間の値の最後の桁だけが違う(x86 と LuaJIT は切り上げ、
Android の C ライブラリは偶数へ丸め、丸めモードを変えても従わない)。浮動小数点の結果を x86 と同じにするため、`-ffp-contract=off` でビルドする。


## `.love` を開く

アプリ一覧の「ゲームを開く」からファイルを選ぶか、ファイルアプリで `.love`(`.zip`)を「開く」「共有」して渡す。
動いているゲームは終了して、選んだゲームが始まる。Sprint Player のアイコンから起動すると、同梱のゲームになる。
セーブはファイル名(`t.identity` があればそれ)ごと。

画面から外れると `love.focus(false)` と `love.visible(false)` が呼ばれてから止まり、戻ると `true` で呼ばれる。
