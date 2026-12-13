# 設定モジュールの試験

`tests/run.sh` で、ZMK のシミュレーター上で動かして確かめます（実機は不要）。

| フォルダ | 内容 |
|---|---|
| `combo/` | ZMK 本体のコンボの試験 26 件（`zmk/app/tests/combo`、MIT License, Copyright The ZMK Contributors）を、`compatible` を `nakano,combos` に変えたもの。自作のコンボ処理が ZMK 本体と同じ結果を出すことを確かめる |
| `jis/` | JIS 変換の試験 4 件（記号キー、Shift を押しながら、Shift を先に離す、US 設定のときは何もしない） |
| `enc/` | エンコーダーの試験 1 件 |

ZMK を更新したときは、必ずこれを流してから書き込んでください。
