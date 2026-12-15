# BobTail Firmware

BobTail / BobTailESC / cool642tb-mini のファームウェアと、設定アプリ「TailTune」。


3機種とも同じファームです。USB の名前と Bluetooth の名前の初期値は「keyboard」で、
Bluetooth の名前は設定アプリで機種ごとに変えます（キーボードに保存される）。
本家 ZMK（`config/west.yml` で固定したコミット）に、このリポジトリの設定モジュールを足して作っています。

## 構成

| 場所 | 内容 |
|---|---|
| `config/` | キーマップ、シールド（配線・センサー）の定義、`west.yml` |
| `src/` | 設定モジュール。ブラウザの設定アプリから変更できる設定（下記） |
| `drivers/battery/` | 電池残量の計算式を変えた電池ドライバ（右手で使用） |
| `dts/bindings/` | 設定モジュールで使う devicetree の定義 |
| `tests/` | 設定モジュールの試験（ZMK のシミュレーターで実行。`tests/README.md`） |
| `app/` | 設定アプリ TailTune（`TailTune.html`、1ファイルで動く） |

トラックボールのドライバは別リポジトリ（`na-ka-no/zmk-pmw3610-driver` の `zephyr-4.1` ブランチ）。

## 設定アプリ TailTune で変えられること

GitHub Pages で公開しているページ（https://na-ka-no.github.io/BobTail-Firmware/）か、`app/TailTune.html` を Chrome / Edge で開き、USB でも Bluetooth でも接続できます（WebHID）。
変更はその場でキーボード（右手）に保存されます。

- キーマップ：キーの割り当て、レイヤーの追加・削除・名前・順番（ZMK Studio と同じ仕組み。Bluetooth 接続でも使える）
- 長押し：タップと長押しで動作が変わるキー（&mt / &lt）の、長押しとみなす時間・判定の方式など
- トラックボール：解像度（CPI）、速さ、加速、オートマウスレイヤー、スクロールの細かさ・向き、
  センサーの見え方の表示、賢い補正のオン/オフ、見え方が悪いときの動きを捨てる、小さな動きを無視
- エンコーダー：回したときの動作（スクロール・音量・矢印など 8 種）、向き、回数
- コンボ：追加・変更・削除（既定はキーマップの `nakano,combos` ノード）
- 入力：PC が JIS 配列のとき、キーマップどおりの記号が出るように変換
- Bluetooth：PC への送信出力
- 節電：操作しないときのディープスリープ（既定は眠らない）
- 電池：左右の残量の表示、PC に知らせる残量（右手だけ／左右の少ないほう／左右の平均）、
  残量の計算のしかた（これまでの式／自分で決めた電圧の間を直線で／ZMK 標準）、平均の回数、
  電源を入れたときに XIAO の LED で残量を知らせる（色／点滅の回数。左右とも）。
  電池と LED の設定は右手から左手へ送る（`src/split_cfg.c`、内部用の behavior `nkcfg`）
- Bluetooth の名前（USB の名前はファームの設定のまま）
- バックアップ／復元、トラックボールの診断

キーマップの読み書きは ZMK 本体の Studio の機能をそのまま使い、通信だけを設定用 HID に通しています（`src/studio_tunnel.c`）。
公式の ZMK Studio（https://zmk.studio/）もこれまでどおり使えます。

GitHub でビルドすると、ファームを埋め込んだ設定アプリが「TailTune」としてでき、
main への push では GitHub Pages に公開される（`.github/workflows/build.yml` の settings-app と pages）。そのページの「ファーム」タブから、同じビルドのファームを
ダウンロードできる（キーボードにつながらないときも使える）。手元で埋め込むときは
`python3 app/firmware/embed.py app/TailTune.html <uf2 のフォルダ> --out <出力>`。
リポジトリの `app/TailTune.html` にはファームは入っていない。

設定アプリに埋め込んでいる ZMK Studio の公式クライアント（`@zmkfirmware/zmk-studio-ts-client`）は、
`app/studio-client/build.sh` で作り直せます。

## 注意

- キーマップに `zmk,combos` ノードを書かないこと（コンボが二重に動く）。既定のコンボは `nakano,combos` に書く。
- hold-tap（&mt / &lt や自分で作るもの）は compatible を `nakano,behavior-hold-tap` にする（キーマップの先頭を参照）。
  `zmk,behavior-hold-tap` が混ざるとビルドエラーで知らせる。
- ZMK を更新するときは、`config/west.yml` と `.github/workflows/build.yml` の両方を同じコミットにそろえ、`tests/run.sh` を流してから書き込むこと。

## レーザーの設定の実験（トラックボール）

センサーの2つの説明のないビット（R_BIN_SEL_REG / COMPL_RBIN_SEL）を切り替える実験用の機能は、
通常のファームには入っていません（設定アプリでは値を読むだけ）。入れるときは、`build.yaml` の右手の
`cmake-args` に `-DCONFIG_PMW3610_LASER_EXPERIMENT=y` を足してビルドします。
データシートは、ソフトでレーザー出力を上げると目の安全基準（Class 1）を超えうると警告しています。
販売・配布するファームには入れないこと。
