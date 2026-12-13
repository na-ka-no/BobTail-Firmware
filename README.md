# cool642tb-mini / BobTail / BobTailESC ファームウェア

3機種とも同じファームで、Bluetooth の表示名だけが違います（`build.yaml`）。
本家 ZMK（`config/west.yml` で固定したコミット）に、このリポジトリの設定モジュールを足して作っています。

## 構成

| 場所 | 内容 |
|---|---|
| `config/` | キーマップ、シールド（配線・センサー）の定義、`west.yml` |
| `src/` | 設定モジュール。ブラウザの設定アプリから変更できる設定（下記） |
| `drivers/battery/` | 電池残量の計算式を変えた電池ドライバ（右手で使用） |
| `dts/bindings/` | 設定モジュールで使う devicetree の定義 |
| `tests/` | 設定モジュールの試験（ZMK のシミュレーターで実行。`tests/README.md`） |

トラックボールのドライバは別リポジトリ（`na-ka-no/zmk-pmw3610-driver` の `zephyr-4.1` ブランチ）。

## 設定アプリで変えられること

`app/keyboard-settings.html` を Chrome / Edge で開き、USB でも Bluetooth でも接続できます（WebHID）。
変更はその場でキーボード（右手）に保存されます。

- トラックボール：解像度（CPI）、速さ、加速、オートマウスレイヤー、スクロールの細かさ・向き
- エンコーダー：回したときの動作（スクロール・音量・矢印など 8 種）、向き、回数
- コンボ：追加・変更・削除（既定はキーマップの `nakano,combos` ノード）
- 入力：PC が JIS 配列のとき、キーマップどおりの記号が出るように変換
- Bluetooth：PC への送信出力
- 節電：操作しないときのディープスリープ（既定は眠らない）
- バックアップ／復元、トラックボールの診断

キーマップ本体の編集は ZMK Studio（https://zmk.studio/、USB 接続）で行います。

## 注意

- キーマップに `zmk,combos` ノードを書かないこと（コンボが二重に動く）。既定のコンボは `nakano,combos` に書く。
- ZMK を更新するときは、`config/west.yml` と `.github/workflows/build.yml` の両方を同じコミットにそろえ、`tests/run.sh` を流してから書き込むこと。
