# Kani Watchface 🦀

taea デザインの Pebble 2 Duo 用ウォッチフェイス。Pebble Time 2 ではカラー版（赤いカニ🦀）になる。
水辺のカニが毎分チョキチョキ横歩きしながら、子ガニ（[カニ省 @kani.show](https://bsky.app/profile/kani.show)）の最新のつぶやきと Claude Code の使用量を教えてくれる。

| Pebble 2 Duo（flint, 白黒） | Pebble Time 2（emery, カラー） |
|---|---|
| ![screenshot](screenshot_v20.png) | ![screenshot emery](screenshot_emery.png) |


https://github.com/user-attachments/assets/1885a030-bb3f-4e84-aa19-3d3f40355991


デザインの原本と経緯は [Issue #1](https://github.com/taea/kani-watchface/issues/1)（Illustrator 2x 設計図 + SVG）。

## 表示しているもの

| 場所 | 内容 | 更新 |
|---|---|---|
| 上バー（黒） | 曜日・日付 / 残量% + 電池アイコン（右端） | 毎分 / 電池イベント |
| 時刻 | DSEG7 Classic Bold 風の大型 7 セグ | 毎分 |
| ふきだし | 子ガニ（カニ省）の最新投稿タイトル（日本語） | 30 分ごと |
| カニ | ドット絵のタカアシガニ。毎分 4 歩の横歩き + ハサミチョキチョキ | 毎分 |
| 水辺 | ディザ 4 段グラデーション（75/50/25/12.5%） | — |
| 下バー（黒） | Clawd アイコン + Claude 使用量 `5h · week · fable`（%） | 30 分ごと |

## 画面レイアウト（144×168 / 1x 座標）

```
┌──────────────────────────┐ y=0
│ 上バー 18px  日付 / % 🔋      │
├──────────────────────────┤ y=18
│                            │
│  時刻 24×38 ×4桁 + コロン     │ y=26..63
│                            │
├──────────────────────────┤
│ ふきだし y=72..101（枠+しっぽ）  │
│   テキスト: GOTHIC_14 中央    │
│                            │
│  カニ 17×13dot ×3px         │ y=108..146
│  水辺ディザ y=129..149        │
├──────────────────────────┤ y=150
│ 下バー 18px  Clawd + 使用量    │
└──────────────────────────┘ y=168
```

- 電池アイコン: 白枠 15×9 @ (122,4) + 爪 1×3 @ x137。枠の内側に 1px の黒い隙間を挟んでからレベルバー 11×5（100% でも輪郭が潰れない）
- 時刻の桁位置: x = 7, 39, 79, 111（W24 GAP8）、コロンは 5×5 の四角 2 つ（x70）で毎秒点滅
- 一桁台の時刻（0〜9 時）は左のゼロを描かず、残り 3 桁とコロンを 15px 左へ寄せて再センタリング（x = 24 / 55（コロン）/ 64 / 96）
- ふきだし: 枠 2px、角 2px 段差、しっぽは下辺 x81 の切れ目から左下へ 3 段
- カニ: x=26〜64 をパトロール（毎分 4 歩 × 2px、端で折り返し）
- 下バー: Clawd 20×14 @ (7,152)、使用量 3 値は中心 x=52/88/124、間に 2×2 ドット

## Pebble Time 2 カラー版（emery, 200×228 / 64 色, issue #12）

同じ `main.c` で両対応。レイアウト定数は `PBL_DISPLAY_WIDTH` で、色は `PBL_IF_COLOR_ELSE()` / `#ifdef PBL_COLOR` で分岐している（flint は旧版とピクセル単位で同一）。

| 場所 | flint（白黒） | emery（カラー） |
|---|---|---|
| 背景 | 白 | 海（`GColorPictonBlue`） |
| 上下バー | 黒 18px | ネイビー（`GColorOxfordBlue`）24px |
| 時刻 | DSEG7 24×38 黒 | DSEG7 32×53 ネイビー + 消灯セグメント「8」をうっすら（`GColorVividCerulean`） |
| コロン | 黒 5×5 | ネイビー 7×7（数字と同じ色） |
| ふきだし | 枠のみ / GOTHIC_14 | 白塗り + ネイビー枠 / GOTHIC_18 |
| カニ | 黒 3px/dot | 赤 4px/dot。脚は一段暗い赤、目は黒（Ↄ の切れ込みに白いハイライト）、甲羅にハイライト |
| 水辺 | 黒ディザ | 手前の砂浜: 海の上に砂色（`GColorPastelYellow`）のディザ → y=188 からベタ塗り |
| 電池 | 白 | 緑 / 40% 以下で黄 / 20% 以下で赤 |
| Clawd | 白 | オレンジ（`GColorRajah`） |
| 使用量 | 白 | 50% 以上で黄、80% 以上で赤みピンク |

emery のレイアウト（200×228）: 上バー y=0..23 / 時刻 y=33..85（桁 x = 15, 57, 110, 152、コロン x=96）/ ふきだし y=96..131 / カニ y=148..199（x=36〜96 をパトロール、1 歩 3px）/ 水辺 y=170..203（ベタ塗りの砂浜は y=188 から）/ 下バー y=204..227

## フォント

すべてビルド時に `design/gen_assets.py` が TTF からビットマップ化して `src/c/assets.h` に焼き込む（実行時のフォントリソース無し）。

| 用途 | フォント | 実装 |
|---|---|---|
| 日付・電池%・使用量 | [Micro 5](https://fonts.google.com/specimen/Micro+5)（OFL） | ネイティブ 5px グリッドで焼き、1x（豆）/ 2x（バー）で描画 |
| 時刻 | DSEG7 Classic Bold | サイズ 38 → 24×38px（flint）/ サイズ 52 → 32×53px（emery）のビットマップ 10 桁 |
| ふきだし（日本語） | システム GOTHIC_14 | 実機の日本語パックでかな漢字表示。省略は TrailingEllipsis |

- 生成コマンド: `uv run --with pillow python design/gen_assets.py`
- カニ・ふきだし枠・Clawd アイコンの座標も同スクリプトが taea の Illustrator SVG（`design/design_raw.svg`）から抽出している

## データ配管

```
[Mac]  launchd com.kani.usage-push (30分ごと)
   └─ scripts/usage-push.sh
        ├─ トークン: macOS Keychain "Claude Code-credentials"（実行時に読む）
        ├─ GET api.anthropic.com/api/oauth/usage
        │    5h    = five_hour.utilization
        │    week  = seven_day.utilization
        │    fable = limits[] の weekly_scoped（scope.model.display_name="Fable"）
        └─ Gist usage.json を更新 (gh api PATCH)

[スマホ] src/pkjs/index.js (起動時 + 30分ごと)
   ├─ Bluesky 公開 API: カニ省 @kani.show の最新投稿 → 先頭行(絵文字を剥ぐ, 40字まで)
   ├─ Gist raw: usage.json → 5h / week / fable
   └─ AppMessage: BUBBLE_TEXT / U5H / UWEEK / UFABLE

[時計] src/c/main.c
   ├─ 受信値を persist（再起動しても最後の値が残る）
   └─ 未取得の使用量は "--%" 表示
```

- Gist: `gist.githubusercontent.com/taea/a327dbf92943a64fa4efb6e46db98e1f/raw`
- 飛脚のログ: `/tmp/kani-usage-push.log`
- ふきだしは絵文字を落としてから送る（時計のフォントに絵文字グリフが無く豆腐になるため）。子ガニの投稿は必ず `🦀 ` で始まるが、エミュレータの pkjs は astral 面を下位 16bit に切り詰める（U+1F980 → U+F980「呂」）ので、サロゲートペアと切り詰め後の私用領域・互換漢字ブロックの両方を剥ぐ
- トークン期限切れ時は黙って見送る（Claude Code を使えばトークンが更新され、次の便で復活）

## カニのアニメーション仕様

- 毎分の時報と同時に **6 歩の横歩き**（300ms 間隔、1 歩 2px、1.8 秒）→ 300ms 後に「気をつけ」姿勢へ戻る
- 歩行中は 1 歩ごとに **足の最終段が横に 1 ドットずれ**、**ハサミが開閉**（`#.#` ⇄ `.#.`）
- 静止時は常に足まっすぐ・ハサミ開き。時報時にタイマーが残っていたら仕切り直す（自己回復）
- コロンは `SECOND_UNIT` で毎秒点滅。ただし専用の 5×20px レイヤーだけを再描画して電池負荷を最小化
- 全画面の再描画は毎分 +7 回（散歩 6 歩 + 気をつけ）のみ

## ビルドと導入

```bash
# アセット再生成（デザイン変更時のみ）
uv run --with pillow python design/gen_assets.py

# ビルド & エミュレータ
pebble build
pebble install --emulator flint
pebble screenshot --emulator flint
pebble install --emulator emery    # Pebble Time 2 カラー版

# 実機（Pebble アプリの Developer Connection を ON にして）
pebble install --phone <スマホのIP>
```

launchd 飛脚の導入（初回のみ）:

```bash
cp scripts/com.kani.usage-push.plist ~/Library/LaunchAgents/
launchctl load ~/Library/LaunchAgents/com.kani.usage-push.plist
```

## リポジトリ構成

```
src/c/main.c            本体（描画・アニメ・AppMessage・persist）
src/c/assets.h          自動生成アセット（編集禁止）
src/pkjs/index.js       スマホ側データ取得
design/gen_assets.py    アセット生成器（TTF/SVG → assets.h）
design/design_2x.png    taea の設計図（2x）
design/design_raw.svg   同 SVG（座標抽出の正本）
scripts/usage-push.sh   使用量の飛脚（launchd から 30 分ごと）
scripts/usage-fetch.sh  デバッグ用（--shape / --limits）
scripts/com.kani.usage-push.plist  launchd 定義
```

## 今後の拡張候補

- [ ] 天気アイコン（上バー）
- [ ] KoR 当日版（スケジュール連動）
- [ ] おもち版 Watch Face
- [ ] ちくわ版 Watch Face
- [x] Pebble Time 2（emery, 200×228, 64-color）カラー対応（issue #12）

---

Designed by [taea](https://kani.show) / Built with Claude Code 🦀
