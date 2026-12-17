# BobTail Firmware

BobTail / BobTailESC / cool642tb-mini のファームウェアと、設定アプリ「TailTune」。

3機種とも同じファームです。書き込むファイルは `keyboard_R.uf2`（右手）・`keyboard_L.uf2`（左手）・
`settings_reset.uf2`（設定の初期化）です。USB の名前と Bluetooth の名前の初期値は「keyboard」で、
Bluetooth の名前は TailTune で機種ごとに変えます（キーボードに保存される）。
本家 ZMK（`config/west.yml` で固定したコミット）に、このリポジトリの設定モジュールを足して作っています。
ZMK 本体は書き換えていません。

## 構成

| 場所 | 内容 |
|---|---|
| `config/` | キーマップ、シールド（配線・センサー）の定義、`west.yml` |
| `src/` | 設定モジュール（TailTune から変えられる設定、コンボ、長押し、マクロ、JIS 変換など） |
| `drivers/battery/` | 電池残量の計算のしかたを変えられる電池ドライバ（左右で使用） |
| `dts/bindings/` | 設定モジュールで使う devicetree の定義 |
| `tests/` | 設定モジュールの試験（ZMK のシミュレーターで実行。`tests/README.md`） |
| `app/` | 設定アプリ TailTune（`TailTune.html`、1ファイルで動く）と、その作り方 |

トラックボールのドライバは別リポジトリ（`na-ka-no/zmk-pmw3610-driver` の `zephyr-4.1` ブランチ）。

## TailTune（設定アプリ）

公開しているページ（https://na-ka-no.github.io/BobTail-Firmware/ ）を Chrome か Edge で開き、
USB でも Bluetooth でも接続できます（WebHID）。変更はその場でキーボード（右手）に保存されます。
つないでいないときも、各タブの内容（ファームの既定値）を見られます。

| タブ | 変えられること |
|---|---|
| キーマップ | キーの割り当て（文字、日本語入力の切り替え、マウスのクリック・スクロール、ショートカット、音量、F13〜F24、レイヤー、Bluetooth など約 520 種類の一覧から。名前で探せる）、レイヤーの追加・削除・名前・順番、エンコーダー（ホイール）を上下に回したときの動作（レイヤーごと）、上下を逆に、1目盛りでくり返す回数、印刷（すべてのレイヤー・コンボ・マクロ）、ライブ表示（押しているキー・いまのレイヤー、キーテスト、ほかのアプリの上に出す小窓）、よく使うキー（押した回数の色分け。電源を切ると 0 に戻る）、キーごとの長押しの時間 |
| 長押し | タップと長押しで動作が変わるキー（&mt / &lt）の、長押しとみなす時間・判定の方式など（既定は &mt 400 ms、&lt 200 ms）。キーごとの時間の一覧 |
| トラックボール | センサーの向き（90° ごと）、解像度（CPI）、PC に送る回数（毎秒 125／250 回）、速さ、加速、センサーの見え方（数値と画像）、賢い補正、休止させない、見え方が悪いときの動きを捨てる、小さな動きを無視、オートマウスレイヤー（使う・切り替えるレイヤー・戻るまでの時間・切り替わる動きの大きさ）、スクロールにするレイヤーと向き（縦と横／縦だけ／横だけ）、スクロールの細かさ・上下と左右の向き、精密モード（選んだレイヤーの間だけゆっくり動かす） |
| コンボ | 同時押しの追加・変更・削除。出すものはキーマップと同じ一覧から選ぶ（既定はキーマップの `nakano,combos` ノード） |
| マクロ | 8 個まで、1 個 32 手順まで（タップ・押したまま・離す・待つ）。キーのほか、マウスのクリック・スクロール・ポインタの移動、レイヤーの切り替え、Bluetooth の接続先なども使える。キーマップで「マクロ」を割り当てて使う |
| 特別なキー | タップダンス（1 回押し・2 回押し・3 回押し・長押しで動作が変わるキー。8 個まで。キーマップで「タップダンス」を割り当てる）、キーの置き換え（例：Shift + BackSpace → Delete。8 個まで） |
| 入力 | PC が JIS 配列のとき、キーマップどおりの記号が出るように変換。「日本語 ⇔ 英語」（半角/全角）のキーも PC の配列に合わせる |
| Bluetooth | 接続先（0〜4）の状態の表示・切り替え・登録の削除・メモ、PC への送信出力、Bluetooth の名前（USB の名前は keyboard のまま） |
| 電池 | 左右の残量の表示、PC に知らせる残量（右手だけ／左右の少ないほう／左右の平均）、残量の計算のしかた、平均の回数、電源を入れたときの LED（左右とも） |
| 節電 | 操作しないときのディープスリープ（既定は眠らない） |
| 保存・共有 | キーマップを含むすべての設定を 1 つのファイルに保存・復元、共有コード・リンクで渡す、最初の設定ガイド（PC の配列、Windows / Mac で Ctrl と ⌘ の入れ替え、ポインタの速さ）、すべて既定に戻す |
| AI に頼む（試作） | やりたいことを言葉で書くと、Claude（Anthropic の API。自分の API キーが必要）が設定の変え方を提案し、確かめてから適用 |
| （画面の上） | 元に戻す・やり直す（Ctrl + Z / Ctrl + Shift + Z。設定・キーマップ・キーごとの長押し・タップダンス・キーの置き換え。コンボとマクロはまだ） |
| ファーム | このページに入っている BobTail Firmware のダウンロードと書き込み方 |
| バックアップ | 設定・コンボ・長押し・マクロのファイルへの保存と復元、設定を既定に戻す |

- キーマップの読み書きは ZMK 本体の Studio の機能をそのまま使い、通信だけを設定用 HID に通しています（`src/studio_tunnel.c`）。
  公式の ZMK Studio（https://zmk.studio/）もこれまでどおり使えます。
  ただし ZMK 本体は、番号が 0x68〜0xDF のキー（F13〜F24、かな・英数・変換・無変換など）とマウスの移動・スクロールの割り当てを Studio から受け付けません。
  TailTune はその分だけ設定用の命令（`kmset`）で直接書きます。公式の ZMK Studio からは割り当てられません。
- 選べるキーを足すときは、`app/TailTune.html` の `id="keyList"` に 1 行足します（書き方はその上の説明）。キーマップ・コンボ・マクロで共通です。
- マクロで使える動作を足すときは、`config/boards/shields/Test/cool642tb-mini.dtsi` の `nkmacro` の `behaviors` の**最後**に足し
  （並び順がマクロの中身と一緒に保存されるため）、`app/TailTune.html` の `MACRO_DEVS` にも足します。
- 電池と LED の設定は右手から左手へ送ります（`src/split_cfg.c`、内部用の behavior `nkcfg`）。
- Bluetooth でつなぐと、ブラウザの選ぶ画面に「Unknown Device (1D50:615E)」と出ます。Bluetooth の機器の名前を
  Windows がブラウザに渡さないためで、キーボード側では変えられません。

## ビルドと公開

GitHub に push すると、GitHub Actions（`.github/workflows/build.yml`）が次を行います。

1. build … ファーム（`keyboard_R` / `keyboard_L` / `settings_reset`。`build.yaml`）
2. settings-app … ファームを埋め込んだ TailTune（成果物「TailTune」）
3. pages … main への push のとき、TailTune を GitHub Pages に公開（リポジトリの Settings → Pages → Source を「GitHub Actions」にしておく）

手元でファームを埋め込むときは `python3 app/firmware/embed.py app/TailTune.html <uf2 のフォルダ> --out <出力>`。
リポジトリの `app/TailTune.html` にはファームは入っていません。
TailTune に埋め込んでいる ZMK Studio の公式クライアント（`@zmkfirmware/zmk-studio-ts-client`）は、
`app/studio-client/build.sh` で作り直せます。

## 注意

- キーマップに `zmk,combos` ノードを書かないこと（コンボが二重に動く）。既定のコンボは `nakano,combos` に書く。
- hold-tap（&mt / &lt や自分で作るもの）は compatible を `nakano,behavior-hold-tap` にする（キーマップの先頭を参照）。
  `zmk,behavior-hold-tap` が混ざるとビルドエラーで知らせる。
- ZMK を更新するときは、`config/west.yml` と `.github/workflows/build.yml` の両方を同じコミットにそろえ、`tests/run.sh` を流してから書き込むこと。
- `src/` の関数では、大きな変数（256 バイトを超えるもの）を `static` にする。起動時などのスタックは小さく、あふれるとファーム全体が止まる。
  超えるとビルドエラーで知らせる（`CMakeLists.txt`）。
- 異常終了したときは、止まったままにせず自動で起動し直す（`src/fatal_restart.c`）。起動のたびに 5 回続いたら、電池を使い切らないよう電源を切る。
- 版数（`src/nakano_cfg.h`）が 8 以下のファームは、コンボを保存すると次の起動から動かなくなる（9 で直した）。
  TailTune は 8 以下のファームにはコンボを書き込まず、ファームの更新を案内する。すでに動かなくなったものも、9 以降を右手に書き込めば設定を残したまま直る。
