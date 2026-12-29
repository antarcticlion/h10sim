# HITAC 10 Emulator & SDL2 Front Panel Simulator

日立製作所の国産 16 ビットミニコンピュータ **HITAC 10**（1969 年）を再現した CPU エミュレータ、アセンブラ、ディスアセンブラ、および **640×480 の実機風フロントパネル＋別ウィンドウ 80×25 シリアルコンソール**を備えた SDL2 ホストシミュレータです。

**v1.2.0** では **Windows x86_64 用リリースアーカイブ**（`h10sim.exe` + 同梱 `SDL2.dll` + サンプル）を用意しました。アーカイブを展開して `h10sim.exe` をダブルクリックするだけでシミュレータを起動できます（CLI ツール `sgcc.exe` / `h10run.exe` / `h10asm.exe` / `h10dis.exe` も同梱）。

**v1.1.0** では C99 コンパイラ **sgcc（HITAC 10 バックエンド付き）** を統合しました。C 言語で HITAC 10 用プログラムを書いてシミュレータで実行できるほか、TinyBASIC 上で BASIC プログラムもそのまま実行できます。

![HITAC 10 シミュレータ（フロントパネル＋シリアルコンソール）](screenshots/h10sim_mandel.png)

*左: 640×480 フロントパネル、右: 80×25 シリアルコンソール（16 段階 80×24 マンデルブロ集合の実行例）*

## 特徴

- **HITAC 10 CPU エミュレーション**
  - 基本 16 命令 + 付加命令機構（Extended）12 命令（EC 拡張アキュムレータ）
  - 16 ビット語長、15 ビット語アドレス（最大 32K ワード = 64 KB、64 ページ構成）
  - キャリーフラグ、割り込み許可、エラーフラグ（OE / AE / ME / PE）
  - 実装メモリ容量を販売構成と同じ 8 段階（4 / 8 / 12 / 16 / 20 / 24 / 28 / 32 KW）で切替可能
- **SDL2 フロントパネルシミュレータ `h10sim`**
  - 1969 年当時の実機を模した 640×480 フロントパネル（レジスタ電球、DATA SW パドルスイッチ、操作スイッチ）
  - 別ウィンドウの ASR-33 テレタイプ風シリアルコンソール（80×25、Amber / Green / Paper の 3 テーマ）
  - 実行速度切替（Slow 20 Hz / Med 2 kHz / Real 1.4 µs / Max）
  - マウスメニュー、キーボードショートカット、`.bin` のドラッグ＆ドロップ読込
  - 紙テープリーダ（PTR）／紙テープパンチ（PTP）、TTY 出力のファイルミラー
- **CLI ツールチェイン**
  - `h10run`: CPU エミュレータ（対話モニタ、命令トレース、TTY パイプ実行）
  - `h10asm`: 2 パスアセンブラ（H10X / 生バイナリ / リトルエンディアン出力）
  - `h10dis`: ディスアセンブラ（H10X / 生バイナリ自動判別）
- **TinyBASIC H10（BASIC インタプリタ）**
  - HITAC 10 上で動作する整数 BASIC（REPL）の C ソースとビルド済み H10X バイナリを同梱
  - 拡張命令モード用 `tinybasic.bin` と基本命令モード用 `tinybasic_basic.bin`
  - サンプル BASIC 6 本（シェル／マージ／ヒープ／クイックソート、ハノイの塔、80×24 マンデルブロ集合）と同アルゴリズムの C 版 6 本
- **C コンパイラ `sgcc`（HITAC 10 対応）**
  - C99 ソースを HITAC 10 用 H10X バイナリへコンパイル（`--target=hitac10`、`--cpu=ext` / `--cpu=basic`）
  - TinyBASIC 本体や C サンプル 6 本を 8K 語以内でビルド可能
- **充実したサンプルとテスト**
  - アセンブリソース付きのサンプル 6 本（Hello World、Echo、大文字変換、エラトステネスの篩、拡張命令テスト、80×24 マンデルブロ集合）
  - 32KW・8 段階メモリ容量・フロントパネル・コンソールを検証する単体テスト

## スクリーンショット

| フロントパネル単体 | シリアルコンソール単体 |
|---|---|
| ![Front panel](screenshots/hitac10_panel_1969.png) | ![Serial console](screenshots/hitac10_mandel_console.png) |

## 必要環境

- Linux / WSL2 / macOS、または Windows x86_64（リリースアーカイブの実行のみの場合）
- C11 コンパイラ（GCC / Clang）、`make` または CMake 3.20 以上（Windows へのクロスコンパイル時は MinGW-w64）
- SDL2 開発パッケージ、`pkg-config`

Ubuntu / Debian 系の場合:

```sh
sudo apt install build-essential cmake libsdl2-dev pkg-config
```

## ビルド

### Makefile（手軽）

```sh
git clone https://github.com/antarcticlion/h10sim.git
cd h10sim
make all
make test
```

`build-make/` に `h10sim`・`h10run`・`h10asm`・`h10dis`・`test_hitac10` が生成されます。

### CMake

```sh
cmake -S . -B build-host -DHITAC10_HOST_CLI=ON -DHITAC10_SDL2_SIM=ON
cmake --build build-host
ctest --test-dir build-host --output-on-failure
```

`build-host/` に同じ実行ファイルが生成されます。以下では `build-make/` のパスで説明します。

### sgcc と HITAC 10 用バイナリをまとめてビルド

```sh
./build_all_platforms.sh --linux --hitac10
```

`bin/linux-x86_64/` に `sgcc`・`h10run`・`h10asm`・`h10dis`（ SDL2 がある場合は `h10sim`）が、`bin/hitac10/` に TinyBASIC と C サンプル 6 本の HITAC 10 用バイナリが生成されます。生成物である `bin/linux-x86_64/` はリポジトリには含めていません。

### Windows x86_64 用アーカイブ

リリースページの `h10sim-windows-x86_64-v1.2.0.zip` には SDL2 シミュレータ `h10sim.exe`、CLI ツール一式（`sgcc.exe` / `h10run.exe` / `h10asm.exe` / `h10dis.exe`）、同梱の `SDL2.dll` とサンプル（`samples/`）が入っています。展開して `h10sim.exe` をダブルクリックすれば、フロントパネルとシリアルコンソールのウィンドウが開きます。プログラムは `File` メニューまたはドラッグ＆ドロップで `.bin`（`.bas` / `.txt`）を読み込んでください。

自分でクロスコンパイルする場合は MinGW-w64（`x86_64-w64-mingw32-gcc`）と MinGW 向け SDL2 開発パッケージを用意して次を実行します。

```sh
./build_all_platforms.sh --windows
```

`bin/windows-x86_64/` に各 `.exe` が生成されます（`h10sim.exe` の実行には `SDL2.dll` が必要です）。

## クイックスタート

### SDL2 シミュレータで実行

```sh
# 80x24 マンデルブロ集合（ネイティブ HITAC 10 コード）
./build-make/h10sim samples/mandel16.bin --run --speed max

# Hello World
./build-make/h10sim samples/hello.bin --run

# 4KW 基本機構成（付加命令なし）で起動
./build-make/h10sim -M 4 --basic samples/hello.bin --run
```

起動後、フロントパネルの **F5** で RUN/STOP、**F10**（またはパネル上で Space）でステップ実行、**F2** でリセットできます。サンプルは `File` メニューからも読み込めます。任意の `.bin` をウィンドウへドラッグ＆ドロップして読み込むこともできます。

シリアルコンソールを使うプログラムでは、**コンソールウィンドウをクリックしてフォーカス**してからキー入力します（右上に `KEY` が表示されます）。**Ctrl+D** で EOT（0x04）送信、**Ctrl+Shift+L** で画面クリア、**F9** でコンソール表示切替です。

### CLI ツールで実行・開発

```sh
# 標準入出力を TTY に接続して実行（Ctrl-D 相当の 0x04 で終了）
echo "Hello, Hitac 10!" | ./build-make/h10run --tty-eof 04 samples/upper.bin

# アセンブル（H10X 実行形式を生成）
./build-make/h10asm samples/hello.asm -o hello.bin

# 逆アセンブル
./build-make/h10dis samples/hello.bin

# 対話モニタで起動
./build-make/h10run -d samples/hello.bin
```

### C 言語でプログラムを書く（sgcc）

`sgcc/` に HITAC 10 バックエンド付きの C99 コンパイラを同梱しています。

```sh
# sgcc をビルド
mkdir -p bin/linux-x86_64
make -C sgcc OUT=$PWD/bin/linux-x86_64/sgcc

# C サンプル（マンデルブロ集合）を HITAC 10 用にコンパイルして実行
./bin/linux-x86_64/sgcc --target=hitac10 -Os examples/hitac10_tinybasic/c/mandel.c -o /tmp/mandel.bin
./build-make/h10run -m 0 /tmp/mandel.bin

# GUI シミュレータで実行
./build-make/h10sim /tmp/mandel.bin --run --speed max

# 基本命令モード用にコンパイルする場合
./bin/linux-x86_64/sgcc --target=hitac10 --cpu=basic -Os examples/hitac10_tinybasic/c/mandel.c -o /tmp/mandel_basic.bin
```

コンパイル済みの C サンプルは `bin/hitac10/*_{ext,basic}.bin` にも同梱しています。`sgcc` の詳細は [`sgcc/README.md`](sgcc/README.md) と [`sgcc/docs/sgcc_manual.md`](sgcc/docs/sgcc_manual.md) を参照してください。

### TinyBASIC（BASIC インタプリタ）で実行

`examples/hitac10_tinybasic/` に HITAC 10 用の整数 BASIC インタプリタ **TinyBASIC H10** とサンプルプログラムを同梱しています。

```sh
# SDL2 シミュレータで TinyBASIC を起動（入力を見せるためローカルエコーを有効化）
./build-make/h10sim --speed max --run --tty-echo examples/hitac10_tinybasic/tinybasic.bin

# 基本命令モード（付加命令機構 OFF）で実行する場合
./build-make/h10sim --basic --speed max --run --tty-echo examples/hitac10_tinybasic/tinybasic_basic.bin

# CLI で BASIC サンプル（マンデルブロ集合）を実行
(cat examples/hitac10_tinybasic/bas/mandel.bas; printf "RUN\nBYE\n") | \
  ./build-make/h10run --tty-eof 04 examples/hitac10_tinybasic/tinybasic.bin

# CLI でクイックソートを実行
(cat examples/hitac10_tinybasic/bas/quick.bas; printf "RUN\nBYE\n") | \
  ./build-make/h10run --tty-eof 04 examples/hitac10_tinybasic/tinybasic.bin
```

シリアルコンソールウィンドウをクリックしてフォーカスし、行番号付きでプログラムを入力して `RUN` で実行します（`LIST` / `NEW` / `BYE` 対応）。TinyBASIC 自体は入力文字をエコーしないため、SDL2 シミュレータで対話的に使うときは `--tty-echo`（または Console メニューの Echo）を有効にすると入力が画面に表示されます。`--tty-echo` は動作上必須ではありません。

サンプルは `quick.bas`（クイックソート）、`shell.bas`、`merge.bas`、`heap.bas`、`hanoi.bas`、`mandel.bas` の 6 本です。詳細は [`examples/hitac10_tinybasic/README.md`](examples/hitac10_tinybasic/README.md) を参照してください。

## h10sim コマンドラインオプション

```text
h10sim [options] [program.bin]

  -M <kw>           実装メモリ容量（K ワード）: 4,8,12,16,20,24,28,32（既定: 32）
  --basic           基本構成モード（基本 16 命令のみ、EC 機構なし）
  -a <hex>          生バイナリのロード先ワード番地（0000..7FFF）
  -s <hex>          実行開始 PC の上書き（0000..7FFF）
  -w <hex>          起動時データスイッチ値（16 進 4 桁）
  -t <file>         紙テープリーダ（PTR）入力ファイル
  -p <file>         終了時に紙テープパンチ（PTP）出力を保存するファイル
  --raw / --le      ヘッダなし生バイナリ／リトルエンディアン読込
  --run             起動と同時に CPU を RUN 状態にする
  --speed <mode>    slow | med | real | max（既定: real）
  --theme <name>    amber | green | paper
  --tty-cr          ASR-33 改行変換
  --tty-7bit        TTY バイトを 7-bit ASCII にマスク
  --tty-echo        シリアルコンソールのローカルエコー
  --tty-out <file>  TTY OUT をファイルへミラー記録
  --scale <1|2>     起動時ウィンドウ倍率
```

### フロントパネル操作

| 操作 | キー | 内容 |
|---|---|---|
| RUN / STOP | F5 | CPU の実行／停止トグル |
| STOP | F6 | CPU 停止 |
| STEP | F10 / Space | 1 命令ステップ実行（パネルフォーカス時） |
| RESET | F2 | CPU リセット |
| Console 表示切替 | F9 | シリアルコンソールウィンドウの表示／非表示 |

パネル上の各スイッチ（RUN / STOP / STEP / RESET / SET PC / SET AD / EXAM / DEPOS / CLR ER）はマウスでクリックして操作できます。DATA SW は 16 ビットのパドルスイッチで、クリックでビットを反転、`CLR` で全ビットを 0 にします。

## 同梱ツール

| ツール | 説明 |
|---|---|
| `h10sim` | SDL2 ホストシミュレータ（フロントパネル＋シリアルコンソール） |
| `h10run` | HITAC 10 CPU エミュレータ（TTY 入出力、対話モニタ `-d`、トレース `-v`、最大実行命令数 `-m`） |
| `h10asm` | 2 パス HITAC 10 アセンブラ（全 64 ページ、最大 2,048 シンボル、H10X / `--raw` / `--raw32kw`） |
| `h10dis` | HITAC 10 ディスアセンブラ（32KW 対応、H10X / 生バイナリ自動判別） |

実行ファイル形式は、10 バイトのヘッダ（`H10\x01` + 開始ワード番地 + ワード数）とビッグエンディアンの 16 ビット語からなる **H10X** 形式と、ヘッダなしの生バイナリに対応しています。

## サンプルプログラム

`samples/` にアセンブリソース（`.asm`）とアセンブリ済みバイナリ（`.bin`）を同梱しています。

| サンプル | 内容 |
|---|---|
| `hello.asm` / `hello.bin` | ASR-33 TTY へ `HELLO, HITAC 10 (32KW) ON SGNANO!` を出力 |
| `echo.asm` / `echo.bin` | TTY 入力のエコーバック（Ctrl-D / NUL / EOF で終了） |
| `upper.asm` / `upper.bin` | 小文字を大文字へ変換する標準入出力フィルタ |
| `sieve.asm` / `sieve.bin` | エラトステネスの篩（3〜5121） |
| `ext_math.asm` / `ext_math.bin` | 拡張命令・ページ 63 サブルーチン・32KW 上端アクセスのテスト |
| `mandel16.asm` / `mandel16.bin` | 80×24・16 階調のマンデルブロ集合（固定小数点 S=90） |

### TinyBASIC サンプル（`examples/hitac10_tinybasic/`）

| ファイル | 内容 |
|---|---|
| `bas/shell.bas` | シェルソート（16 要素） |
| `bas/merge.bas` | マージソート（再帰 GOSUB、16 要素） |
| `bas/heap.bas` | ヒープソート（16 要素） |
| `bas/quick.bas` | クイックソート（再帰 GOSUB、16 要素） |
| `bas/hanoi.bas` | ハノイの塔（N=4、再帰 GOSUB） |
| `bas/mandel.bas` | 80×24・16 階調のマンデルブロ集合（`samples/mandel16.bin` と同じアルゴリズム・出力） |
| `c/*.c` | 上記 6 本と同アルゴリズム・同出力の C99 版（`sgcc` HITAC 10 バックエンドでビルド可能） |

## ドキュメント

- [`docs/hitac10_architecture.txt`](docs/hitac10_architecture.txt) — HITAC 10 のアーキテクチャ、命令セット、アドレッシング、I/O 解説
- [`docs/h10sim_manual.txt`](docs/h10sim_manual.txt) — `h10sim` の操作マニュアル（フロントパネル、コンソール、オプション）
- [`docs/h10asm_manual.txt`](docs/h10asm_manual.txt) — `h10asm` / `h10dis` / `h10run` のコマンドラインリファレンスとアセンブリ言語仕様

## テスト

```sh
make test
# または
ctest --test-dir build-host --output-on-failure
```

`tests/test_hitac10.c` が以下を検証します。

- 基本 ALU 命令・スキップ命令・シフト命令
- 32KW メモリ、4〜32KW の全 8 段階メモリ容量、アドレスエラー（AE）、基本モードでの付加命令エラー（OE）
- フロントパネル操作（MAR / MDR / DEPOSIT / EXAMINE / 誤りフラグ）
- シリアルコンソールの画面バッファと TTY 入出力

## リポジトリ構成

```text
.
├── CMakeLists.txt / Makefile / build_all_platforms.sh
├── README.md
├── src/            CPU・パネル・コンソール・CLI ツールのソース
├── include/        ヘッダ（HITAC 10 定義、パネル、コンソール、フォント等）
├── sgcc/           HITAC 10 バックエンド付き C99 コンパイラ
├── samples/        HITAC 10 アセンブリ／BASIC サンプルと実行バイナリ
├── examples/       TinyBASIC 本体・ビルド済みバイナリ・BASIC/C サンプル
├── bin/hitac10/    TinyBASIC・C サンプルのコンパイル済みバイナリ
├── lib/hitac10/    HITAC 10 用リンカスクリプト
├── screenshots/    スクリーンショット
├── docs/           アーキテクチャ・操作・ツールチェインマニュアル
└── tests/          単体テスト
```

## sgnano（SGX ABI 5.47）向けビルド

`sgnano` の SGX SDK がある場合、CMake の toolchain を指定して `h10run.sgx` / `h10asm.sgx` / `h10dis.sgx` をビルドできます。

```sh
cmake -S . -B build-sgx -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE=cmake/toolchain-arm-none-eabi.cmake \
  -DSGX_SDK_DIR=/path/to/sgnano/sdk/sgx
cmake --build build-sgx
```
