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
        │  Web Bluetooth（BLE GATT）
        ▼
[Raspberry Pi Pico W]  pico_ble_hid.ino
        │  BLE GATT サーバー（BLE ライブラリ / BTstack）
        │  認証（HMAC-SHA256 のチャレンジレスポンス）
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
- ひらがなの入力（[後述](#ひらがなの入力)）
- PC のブラウザで開いた場合は物理キーボード入力も送信
- 切断時・タブを隠した時に、押しっぱなしのキーとボタンを自動で解放
- 認証（[後述](#認証)）に成功した接続だけを受け付けます

## 必要なもの

- Raspberry Pi Pico W（**Pico 無印は BLE 非対応**）
- データ通信対応の Micro-USB ケーブル（充電専用は不可）
- 書き込みに使う PC（Windows / macOS / Linux）
- 操作端末
  - iPhone: App Store の **Bluefy - Web BLE Browser**（無料）
  - PC: Chrome または Edge。Bluetooth アダプタが必要です

## 1. 認証キーを作る（最初に 1 回だけ）

`firmware/pico_ble_hid/` で、サンプルをコピーして認証キーを書き込みます。

```sh
cd firmware/pico_ble_hid
cp secrets.h.example secrets.h
```

`secrets.h` の `AUTH_KEY_HEX` に、**32 桁の 16 進数**（16 バイト）を書きます。生成例:

```sh
openssl rand -hex 16
node -e "console.log(require('crypto').randomBytes(16).toString('hex'))"
```

- この値が「合言葉」になります。同じ値をスマホのブラウザに入力します（[後述](#2-使い方)）。
- `secrets.h` は `.gitignore` で除外されています。**リポジトリにコミットしないでください。**
- `secrets.h` が無いとビルドできません。サンプルのままでも、キーの形式が不正なら入力を全て拒否します。

## 2. ファームウェアの書き込み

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
4. `firmware/pico_ble_hid/pico_ble_hid.ino` を開き（`secrets.h` は同じフォルダに置きます）、書き込み（→）を押します。

上の設定は [`firmware/pico_ble_hid/sketch.yaml`](firmware/pico_ble_hid/sketch.yaml) にも記載しています。

### arduino-cli を使う場合

```sh
arduino-cli config set board_manager.additional_urls https://github.com/earlephilhower/arduino-pico/releases/download/global/package_rp2040_index.json
arduino-cli core update-index
arduino-cli core install rp2040:rp2040@6.5.0
cd firmware/pico_ble_hid
arduino-cli compile --profile pico_w
arduino-cli upload -p <COMポート> --profile pico_w
```

書き込みができない時は、Pico W の **BOOTSEL ボタン**を押しながら USB を挿すと `RPI-RP2` ドライブが現れるので、ビルドした `.uf2` をコピーします。

> Pico W に CircuitPython などが入っている場合、書き込みで上書きされます。

## 2. 使い方

1. Pico W を USB で PC に接続します（電源も USB から取ります）。
2. 操作端末でページを開き、**BLE接続** を押して `PicoHID` を選びます。
   - iPhone: **Bluefy** で `https://shumaimai.github.io/pico-hid-remote/` を開きます。
   - PC: Chrome / Edge で同じ URL を開きます（Bluetooth アダプタが必要）。
3. 初回は **認証キー** の入力を求められます。[1.](#1-認証キーを作るさいしょに-1-回だけ)で書いた 32 桁の値を入力します。入力値は端末のブラウザに保存され、次回からは不要です。
4. 認証に成功すると「接続済み」になり、キーボード・タッチパッド・テキスト送信などが使えます。

> キーを変えたい時は画面の **キー** ボタンを押します。
> iOS の Safari は Web Bluetooth に対応していません。iPhone では必ず Bluefy を使ってください。
> Web Bluetooth は HTTPS のページでのみ動きます。`http://` の LAN アドレスでは接続できません。

## 認証

Pico は接続のたびに、ランダムな 16 バイトの **nonce** を作ります。スマホは次の値を Pico に返します。

```
response = HMAC-SHA256(認証キー, nonce) の先頭 16 バイト
```

Pico が同じ値を計算して一致した接続だけを受け付けます。
キーそのものは通信に流れず、同じ応答を再送しても使えません（nonce は接続ごとに変わります）。
認証に失敗した接続のキー入力は無視されます。

## ひらがなの入力

Windows の Microsoft IME を前提にしています（JIS 配列の PC で確認）。ひらがな入力のみに対応しています。

- 左上の **英 / あ** ボタンで入力モードを切り替えます。
  - 「あ」にすると PC の IME を ON にします（かなキー）。
  - 「英」にすると IME を OFF にします（無変換キー）。
- 「あ」モードでは、入力欄にひらがなを入力して **送信** を押すと、ローマ字のキー入力として PC に送られ、IME がかなに変換します。
- 確定は **Enter** ボタンです。
- 拗音・促音（きゃ、っ など）にも対応しています。カタカナは F7 キーで変換できます。
- 漢字変換の専用機能はありません。

## BLE プロトコル

| 項目 | 値 |
|---|---|
| アドバタイズ名 | `PicoHID` |
| Service UUID | `6e400001-b5a3-f393-e0a9-e50e24dcca9e` |

| Characteristic | UUID（末尾は共通） | プロパティ | 内容 |
|---|---|---|---|
| RX | `6e400002-…` | Write / Write Without Response | コマンド（認証後のみ受け付け） |
| Nonce | `6e400003-…` | Read | 接続ごとのランダムな 16 バイト |
| Auth response | `6e400004-…` | Write（応答あり） | HMAC-SHA256 の先頭 16 バイト |
| Auth status | `6e400005-…` | Read | 1 バイト。`0` = 未認証、`1` = 認証済み |

認証の流れ: nonce を読む → HMAC を計算して Auth response に書く → Auth status を読み、`1` なら接続完了です。

RX のパケットは先頭 1 バイトがコマンド ID です。

| コマンド ID | 用途 | 形式 |
|---|---|---|
| `0x00` | 全リリース（キー・ボタンを解放） | `[0x00]` |
| `0x01` | マウス移動・スクロール | `[0x01, dx, dy, wheel]`（各 int8、-127〜127） |
| `0x02` | マウスボタン | `[0x02, buttons]`（bit0: 左, bit1: 右, bit2: 中） |
| `0x03` | キーボードの状態を送る | `[0x03, modifiers, k1..k6]`（HID の生のキーコード） |
| `0x04` | 1 キータップ | `[0x04, modifiers, keycode]` |

Pico は受け取ったコードを USB HID のレポートにそのまま載せます。US/JIS の変換や修飾キーの扱いは Web UI 側で行っています。

### デバッグ用の USB シリアル入力

ファームウェアは USB シリアル（115200 bps）からも操作できます。BLE なしで試すための機能です。

```
n                  ← 現在の nonce を表示
a <32桁の16進数>    ← 認証応答を検証（auth ok / auth fail）
h 01 0a 00 00      ← マウスを x 方向に +10（認証を通さない）
h 04 00 04         ← 'a' を押す
```

`h` は認証を通さずに HID へ送ります。Pico をつないでいる PC からの入力に限られるため、
USB を接続している PC は元々キー入力できる状態です。不要なら `pico_ble_hid.ino` の `h` の処理を削除してください。

## トラブルシューティング

| 症状 | 対処 |
|---|---|
| `PicoHID` が見つからない | Pico を挿し直す。他の PC / スマホがこの Pico に接続していないか確認する |
| Bluefy で接続できない | Bluetooth をオフオンする。Bluefy を再起動する |
| 「認証に失敗しました」と出る | キーが `secrets.h` の値と同じか確認する（32 桁、16 進数）。違えば **キー** ボタンで入れ直す |
| 記号が違うキーになる | 画面の「配列」（US / JIS）を、操作対象 PC の設定に合わせる |
| 日本語が変換されない | 「あ」モードになっているか、PC の IME が ON か確認する |
| 書き込みできない | BOOTSEL を押しながら USB を挿し直す |

## セキュリティに関する注意

- **認証キーは合言葉です。** `secrets.h` と、スマホに入力した値を外部に漏らさないでください。
  キーを漏らしたかもしれない時は、`secrets.h` の値を新しいものに変えて書き直し、各端末でも入れ直してください。
- **BLE の通信は暗号化していません**（ペアリングを設定していません）。
  認証後のキー入力は電波上で流れるため、近くで盗聴されると入力内容（パスワードを含む）が見えてしまう可能性があります。
  信頼できる場所で使い、不要な時は Pico の USB を抜いてください。
  通信の暗号化（BLE のペアリング）は今後の課題です。
- 失敗の回数を制限する仕組みはありません。キーは 16 バイト（128 bit）の乱数を想定しています。
- 秘密情報（`secrets.h`、キー、Wi-Fi パスワードなど）はリポジトリにコミットしないでください。

## 開発メモ

| パス | 内容 |
|---|---|
| `index.html` | Web UI（単一ファイル、GitHub Pages で配信） |
| `firmware/pico_ble_hid/pico_ble_hid.ino` | Pico W のファームウェア |
| `firmware/pico_ble_hid/sketch.yaml` | ボード設定（FQBN、Arduino-Pico のバージョン） |
| `firmware/pico_ble_hid/secrets.h.example` | 認証キーの書式サンプル。`secrets.h` にコピーして使う（コミットしない） |
| `LICENSE` | MIT License |

依存ライブラリ（Arduino-Pico 6.5.0 に同梱の BLE、Adafruit TinyUSB）は本リポジトリには含めていません。
`Keyboard.h` / `Mouse.h` は Adafruit TinyUSB と併用できないため、HID は `Adafruit_USBD_HID` で生のレポートを送っています。
HMAC-SHA256 はファームウェアに実装しています（Python の `hmac` と一致することを確認済み）。

## ライセンス

[MIT License](LICENSE)
