# pico-hid-remote

Raspberry Pi Pico W を **BLE で受けて、USB キーボード＋マウスとして PC に差す** リモート入力デバイスです。
iPhone（Bluefy）や PC（Chrome / Edge）のブラウザから Web Bluetooth で操作できます。
PC 側にドライバは不要で、BIOS / UEFI 画面でも動作します。

- Web UI（GitHub Pages）: https://shumaimai.github.io/pico-hid-remote/
- ファームウェア: [`firmware/pico_ble_hid/pico_ble_hid.ino`](firmware/pico_ble_hid/pico_ble_hid.ino)

## 構成

```
[iPhone (Bluefy) / PC (Chrome・Edge)]
        │  index.html（GitHub Pages / HTTPS）
        │  Web Bluetooth（BLE GATT Write Without Response）
        ▼
[Raspberry Pi Pico W]  pico_ble_hid.ino
        │  BLE GATT サーバー（BLE ライブラリ / BTstack）
        │  USB コンポジット HID（キーボード＋マウス, Adafruit TinyUSB）
        ▼
[操作対象 PC]
```

## 機能

- オンスクリーンキーボード
  - US / JIS 配列の切替（記号の送り方が変わります）
  - Ctrl / Shift / Alt / Win は 1 回押すと次のキーだけに適用（ワンショット）
  - Esc, Tab, 矢印, Home/End, PgUp/PgDn, F1〜F12, Ctrl+C / D / Z / L / R / A, Ctrl+Alt+Del など
- タッチパッド
  - ドラッグで移動、タップで左クリック、2 本指タップで右クリック、2 本指ドラッグでスクロール
  - 右端のバーを上下にドラッグでスクロール
- テキスト一括送信（入力欄 → 送信）と Enter ボタン（送信と Enter は別ボタン）
- 日本語入力（[後述](#日本語入力)）
- PC のブラウザで開いた場合は物理キーボード入力も送信
- 切断時・タブを隠した時に、押しっぱなしのキーとボタンを自動で解放

## 必要なもの

- Raspberry Pi Pico W（**Pico 無印は BLE 非対応**）
- データ通信対応の Micro-USB ケーブル（充電専用は不可）
- 書き込みに使う PC（Windows / macOS / Linux）
- 操作端末
  - iPhone: App Store の **Bluefy - Web BLE Browser**（無料）
  - PC: Chrome または Edge。Bluetooth アダプタが必要です

## 1. ファームウェアの書き込み

### Arduino IDE 2.x を使う場合

1. `ファイル` → `基本設定` の「追加のボードマネージャの URL」に次を追加します。
   ```
   https://github.com/earlephilhower/arduino-pico/releases/download/global/package_rp2040_index.json
   ```
2. ボードマネージャで **Raspberry Pi Pico/RP2040 by Earle F. Philhower, III** を **6.5.0** でインストールします。
3. `ツール` メニューで次のとおり設定します。
   | 項目 | 値 |
   |---|---|
   | ボード | Raspberry Pi Pico W |
   | USB Stack | Adafruit TinyUSB |
   | IP/Bluetooth Stack | IPv4 + Bluetooth |
4. `firmware/pico_ble_hid/pico_ble_hid.ino` を開き、書き込み（→）を押します。

上の設定は [`firmware/pico_ble_hid/sketch.yaml`](firmware/pico_ble_hid/sketch.yaml) にも記載しています。

### arduino-cli を使う場合

```sh
arduino-cli config set board_manager.additional_urls https://github.com/earlephilhower/arduino-pico/releases/download/global/package_rp2040_index.json
arduino-cli core update-index
arduino-cli core install rp2040:rp2040@6.5.0
cd firmware/pico_ble_hid
arduino-cli compile --profile pico_w
```

書き込みは BOOTSEL 方式が確実です。
Pico W の **BOOTSEL ボタン**を押しながら USB を挿すと `RPI-RP2` ドライブが現れるので、ビルドした `.uf2` をコピーします。
（`arduino-cli upload` や Arduino IDE の書き込みでも可能です。）

> Pico W に CircuitPython などが入っている場合、書き込みで上書きされます。

## 2. 使い方

1. Pico W を USB で PC に接続します（電源も USB から取ります）。
2. 操作端末でページを開き、**BLE接続** を押して `PicoHID` を選びます。
   - iPhone: **Bluefy** で `https://shumaimai.github.io/pico-hid-remote/` を開きます。
   - PC: Chrome / Edge で同じ URL を開きます（Bluetooth アダプタが必要）。
3. 接続後、キーボード・タッチパッド・テキスト送信などが使えます。

> iOS の Safari は Web Bluetooth に対応していません。iPhone では必ず Bluefy を使ってください。
> Web Bluetooth は HTTPS のページでのみ動きます。`http://` の LAN アドレスでは接続できません。

## 日本語入力

Windows の Microsoft IME を前提にしています（JIS 配列の PC で確認）。

- 左上の **英 / あ** ボタンで入力モードを切り替えます。
  - 「あ」にすると PC の IME を ON にします（かなキー）。
  - 「英」にすると IME を OFF にします（無変換キー）。
- 「あ」モードでは、入力欄にひらがなを入力して **送信** を押すと、ローマ字のキー入力として PC に送られ、IME がかなに変換します。
- 漢字にするには、画面の **変換** ボタンを押します。確定は **Enter** ボタンです。
- 漢字は送れません（ひらがなで入力してください）。カタカナは **F7** キーでカタカナに変換できます。
- 拗音・促音（きゃ、っ など）にも対応しています。

## BLE プロトコル

| 項目 | 値 |
|---|---|
| アドバタイズ名 | `PicoHID` |
| Service UUID | `6e400001-b5a3-f393-e0a9-e50e24dcca9e` |
| RX Characteristic UUID | `6e400002-b5a3-f393-e0a9-e50e24dcca9e`（Write / Write Without Response） |

パケットは先頭 1 バイトがコマンド ID です。

| コマンド ID | 用途 | 形式 |
|---|---|---|
| `0x00` | 全リリース（キー・ボタンを解放） | `[0x00]` |
| `0x01` | マウス移動・スクロール | `[0x01, dx, dy, wheel]`（各 int8、-127〜127） |
| `0x02` | マウスボタン | `[0x02, buttons]`（bit0: 左, bit1: 右, bit2: 中） |
| `0x03` | キーボードの状態を送る | `[0x03, modifiers, k1..k6]`（HID の生のキーコード） |
| `0x04` | 1 キータップ | `[0x04, modifiers, keycode]` |

Pico は受け取ったコードを USB HID のレポートにそのまま載せます。US/JIS の変換や修飾キーの扱いは Web UI 側で行っています。

### デバッグ用の USB シリアル入力

ファームウェアは USB シリアル（115200 bps）からも受け付けます。BLE なしで試すための機能です。
`h` で始まる行に、上のパケットを 16 進数で書いて送ります。

```
h 01 0a 00 00      ← マウスを x 方向に +10
h 04 00 04         ← 'a' を押す
```

## トラブルシューティング

| 症状 | 対処 |
|---|---|
| `PicoHID` が見つからない | Pico を挿し直す。他の PC / スマホがこの Pico に接続していないか確認する |
| Bluefy で接続できない | Bluetooth をオフオンする。Bluefy を再起動する |
| 記号が違うキーになる | 画面の「配列」（US / JIS）を、操作対象 PC の設定に合わせる |
| 日本語が変換されない | 「あ」モードになっているか、PC の IME が ON か確認する |
| 書き込みできない | BOOTSEL を押しながら USB を挿し直す |

## セキュリティに関する注意

- **BLE 通信には認証（ペアリングや PIN）がありません。** Pico の電波が届く範囲の誰でも接続して、PC にキー入力できてしまいます。
  信頼できる環境でのみ使ってください。使わない時は Pico の USB を抜いてください。
  認証の追加は今後の課題です。
- Web UI（`index.html`）と本リポジトリには、Wi-Fi パスワードなどの秘密情報は含めていません。
  個人用の設定を追加する場合も、リポジトリにはコミットしないでください。

## 開発メモ

| パス | 内容 |
|---|---|
| `index.html` | Web UI（単一ファイル、GitHub Pages で配信） |
| `firmware/pico_ble_hid/` | Pico W のファームウェア（スケッチと `sketch.yaml`） |
| `LICENSE` | MIT License |

依存ライブラリ（Arduino-Pico 6.5.0 に同梱の BLE、Adafruit TinyUSB）は本リポジトリには含めていません。
`Keyboard.h` / `Mouse.h` は Adafruit TinyUSB と併用できないため、HID は `Adafruit_USBD_HID` で生のレポートを送っています。

## ライセンス

[MIT License](LICENSE)
