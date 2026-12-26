# TinyBASIC H10 — HITAC 10 用整数 BASIC インタプリタ

HITAC 10 上で動作する小型の整数 BASIC インタプリタ（REPL）と、そのサンプルプログラムです。`h10sim` のシリアルコンソール、または `h10run` の標準入出力パイプで対話的に利用できます。

- プログラム記憶: 最大 96 行、1 行 64 文字、配列 `@(0)`〜`@(1023)`
- 変数: `A`〜`Z`（16 ビット符号付き整数）、配列 `@(式)`
- 文: `LET`（省略可）、`PRINT`、`INPUT`、`IF ... THEN`、`GOTO`、`GOSUB` / `RETURN`、`REM` / `'`、`END`、`NEW`、`LIST`、`RUN`、`BYE`、`:` による複文
- 式: `+ - * / %`、単項 `-`、`()`、`@(式)`、10 進数
- 文字列: `PRINT "文字列"`、`CHR(式)`

## 収録ファイル

| パス | 内容 |
|---|---|
| `tinybasic.c` | TinyBASIC 本体の C ソース（HITAC 10 とホスト C99 の両対応） |
| `tinybasic.bin` | HITAC 10 拡張命令モード（`--cpu=ext`、既定）向けビルド済み H10X バイナリ（6,560 語） |
| `tinybasic_basic.bin` | HITAC 10 基本命令モード（`--cpu=basic`）向けビルド済み H10X バイナリ（6,609 語） |
| `bas/*.bas` | TinyBASIC 用サンプルプログラム 6 本 |
| `c/*.c` | 同じアルゴリズム・同じ出力の C99 版サンプル 6 本 |

## サンプルプログラム

| ファイル | 内容 |
|---|---|
| `bas/shell.bas` | シェルソート（16 要素） |
| `bas/merge.bas` | マージソート（再帰 GOSUB、16 要素） |
| `bas/heap.bas` | ヒープソート（16 要素） |
| `bas/quick.bas` | クイックソート（再帰 GOSUB、16 要素） |
| `bas/hanoi.bas` | ハノイの塔（N=4、再帰 GOSUB） |
| `bas/mandel.bas` | 80×24・16 階調のマンデルブロ集合（固定小数点 S=90、対称高速化） |

`bas/mandel.bas` は `samples/mandel16.bin`（HITAC 10 ネイティブアセンブリ）および `c/mandel.c` と同じアルゴリズム・同じ 80×24 の出力を生成します。エミュレータ上では実行に数分かかります。

## h10sim（SDL2 シミュレータ）で実行

```sh
./build-make/h10sim --speed max --run --tty-echo examples/hitac10_tinybasic/tinybasic.bin
```

シリアルコンソールウィンドウをクリックしてフォーカスし、行番号付きでプログラムを入力して `RUN` を実行します。TinyBASIC 自体は入力文字をエコーしないため、`--tty-echo`（または Console メニューの Echo）を有効にすると入力が画面に表示されます（動作上は必須ではありません）。

```basic
10 FOR I=1 TO 5
20 PRINT I*I
30 NEXT I
40 END
RUN
```

`LIST` でプログラム表示、`NEW` で消去、`BYE` で終了します。基本命令モードで動かす場合は `--basic` と `tinybasic_basic.bin` を組み合わせてください。

```sh
./build-make/h10sim --basic --speed max --run --tty-echo examples/hitac10_tinybasic/tinybasic_basic.bin
```

## h10run（CLI）でサンプルを実行

BASIC プログラムを標準入力から流し込んで実行できます。

```sh
# マンデルブロ集合（80x24）
(cat examples/hitac10_tinybasic/bas/mandel.bas; printf "RUN\nBYE\n") | \
  ./build-make/h10run --tty-eof 04 examples/hitac10_tinybasic/tinybasic.bin

# クイックソート
(cat examples/hitac10_tinybasic/bas/quick.bas; printf "RUN\nBYE\n") | \
  ./build-make/h10run --tty-eof 04 examples/hitac10_tinybasic/tinybasic.bin
```

`quick.bas` の実行結果:

```text
TINYBASIC H10
OK
QUICK: 2 3 5 7 11 13 18 21 36 42 50 64 77 88 91 99
OK
BYE
```

## 再ビルド（sgcc HITAC 10 バックエンドを使用）

`tinybasic.c` は `sgcc` の HITAC 10 バックエンドでコンパイルできます（8K 語以内に収まるよう `-Os` を指定）。

```sh
# 拡張命令モード（既定）
sgcc --target=hitac10 -Os examples/hitac10_tinybasic/tinybasic.c -o tinybasic.bin

# 基本命令モード
sgcc --target=hitac10 --cpu=basic -Os examples/hitac10_tinybasic/tinybasic.c -o tinybasic_basic.bin
```

C 版サンプルも同様にビルドできます。

```sh
sgcc --target=hitac10 -Os examples/hitac10_tinybasic/c/mandel.c -o mandel_c_ext.bin
```
