# fcitx5 による日本語入力

CardputerZero のランチャー（APPLaunch）と ZClaw で、fcitx5 を使った日本語入力（かな漢字変換）を可能にします。
ディスプレイサーバー（X11/Wayland）は使いません。fcitx5 は D-Bus のセッションバスだけで動かし、未確定文字と変換候補の表示は `cp0_lvgl` が LVGL で描画します。

- 日本語入力は `cp0_lvgl` の機能として組み込まれているので、`cp0_lvgl` で作るアプリは同じ仕組みを使えます（「[アプリ開発者向け](#アプリ開発者向け日本語入力フレームワーク)」）。
- 設定 → **Keyboard → Japanese Input** で ON/OFF できます。
- fcitx5 は、同じマシンのデスクトップ（Raspberry Pi OS のデスクトップなど）と1つを共有して動きます（「[デスクトップとの共存](#デスクトップとの共存)」）。

## 仕組み

```
TCA8418 キーボード ─▶ cp0_lvgl キーキュー ─▶ keypad_read()
                                              │ ① スクリーンセーバー
                                              │ ② key_filter（低バッテリー画面など）
                                              │ ③ cp0_ime_filter_key()  ← 追加
                                              │      │ 文字入力モード（KBD_INPUT_CONTEXT_TEXT）のときだけ
                                              │      ▼
                                              │   fcitx5（D-Bus: org.fcitx.Fcitx.InputContext1.ProcessKeyEvent）
                                              │      │ true  → キーは IME が使用（ページには届かない）
                                              │      │ false → そのままページへ
                                              ▼      ▼
                                   ページ（LV_EVENT_KEYBOARD）◀─ CommitString（確定文字）
                                   lv_layer_top() に候補を描画 ◀─ UpdateClientSideUI
                                   未確定文字は入力欄にインライン表示（cp0::TextInput、ターミナル）
```

- fcitx5 の DBus Frontend（`org.fcitx.Fcitx.InputMethod1` / `InputContext1`）に対して入力コンテキストを1つ作ります。`ClientSideInputPanel`（bit 39）を指定し、候補ウィンドウの描画をクライアント側で引き受けます。
- 未確定文字（変換中の文字）は、`cp0::TextInput` の入力欄（Memo）とターミナル（CLI・Python・`Terminal=true` のアプリ）ではカーソル位置にインライン表示します（下線付き、変換中の文節は青背景）。候補一覧は画面下部のパネルに出します。それ以外の入力欄では、従来どおり未確定文字も画面下部のパネルに出します。
- ターミナルは文字を格子状に並べて描くため、Memo のように後ろの文字を押し出すことはできません。未確定文字はカーソル位置から後ろのマスに重ねて描き、確定した文字だけをシェルに送ります。右端からはみ出す場合は、左にずらして画面内に収めます。
- 確定文字は、1文字ずつ `LV_EVENT_KEYBOARD` の `key_item` としてページに渡します（`key_code=0`, `key_state=PRESSED`, `utf8`=1文字, `sym_name="IME_COMMIT"`）。既存のページは `item->utf8` を追記するだけなので、改修は不要です。
- fcitx5 は `CommitString` を ProcessKeyEvent の応答より先に送ります。クライアントは応答を受け取った直後にシグナルを処理するので、確定文字が後続のキーより後ろにずれることはありません。
- fcitx5 が起動していない場合は、キーをそのまま通します。fcitx5 が後から起動・再起動した場合も自動で再接続します。
- fcitx5 が応答しない場合（既定のタイムアウト 800ms、`CP0_IME_KEY_TIMEOUT_MS` で変更可）は、そのキーをページに渡し、**再同期**に入ります。再同期では `Reset` を送り、その応答が返るまでの間は次のように動きます。
  - キーは fcitx5 に問い合わせず、待たずにページへ渡す（1打鍵ごとに待たされない）
  - 遅れて届く `CommitString`・`ForwardKey`・パネル更新は捨てる（タイムアウトしたキーを fcitx5 が後から処理しても、同じ文字が二重に入らない）

  D-Bus は同じ相手からのメッセージの順序を保つため、`Reset` の応答は、それより前のキーに対するシグナルがすべて届いた後に返ります。応答が返った時点で通常の動作に戻ります。

## 変更ファイル

| ファイル | 内容 |
|---|---|
| `ext_components/cp0_lvgl/include/cp0_ime.h` | 公開 API（抑止、状態取得、ON/OFF 設定、未確定文字のインライン表示） |
| `ext_components/cp0_lvgl/include/cp0_text_input.hpp`, `src/cp0_text_input.cpp` | アプリ向けの文字入力部品 `cp0::TextInput`（textarea と日本語入力を結び付ける） |
| `ext_components/cp0_lvgl/include/cp0_text_input_keys.hpp`, `src/cp0_text_input_keys.cpp` | キー → 編集操作の対応（純粋関数） |
| `ext_components/cp0_lvgl/include/cp0_text_input_preedit.hpp`, `src/cp0_text_input_preedit.cpp` | インライン表示する未確定文字の位置計算（純粋関数） |
| `ext_components/cp0_lvgl/src/cp0_ime_setting.cpp`, `src/cp0_ime_internal.h` | 「Japanese Input」設定の読み書き（全ビルド共通） |
| `ext_components/cp0_lvgl/src/ime/cp0_fcitx5_client.{hpp,cpp}` | fcitx5 D-Bus クライアント（GIO）。タイムアウト時の再同期もここで行う |
| `ext_components/cp0_lvgl/src/ime/cp0_ime_fcitx5.cpp` | LVGL 側ブリッジ（フォーカス管理、キー変換、確定文字の配送、未確定文字の受け渡し、候補パネル描画） |
| `ext_components/cp0_lvgl/src/cp0_ime_util.{h,c}` | キーシンボル・修飾キーの変換、候補の表示範囲計算（純粋関数） |
| `ext_components/cp0_lvgl/src/cp0_ime_stub.c` | 機能無効時の空実装 |
| `ext_components/cp0_lvgl/src/cp0_keyboard_deliver.h` | 合成キーをページへ渡す内部 API |
| `ext_components/cp0_lvgl/src/cp0/cp0_keyboard_lvgl_input.c`, `…/src/sdl/sdl_lvgl_keyboard.c` | キー処理への IME 段の追加、初期化・終了処理 |
| `ext_components/cp0_lvgl/Kconfig`, `SConstruct` | `CONFIG_CP0_LVGL_IME_FCITX5` オプション |
| `projects/APPLaunch/*config_defaults.mk`, `projects/ZClaw/*config_defaults.mk` | 上記オプションを有効化（実機・クロス・Linux SDL の各プロファイル） |
| `projects/APPLaunch/main/ui/settings/settings_wifi_page.cpp` | SSID・パスワード入力中は IME を抑止 |
| `projects/APPLaunch/main/ui/settings/settings_bluetooth_page.cpp` | ペアリングの PIN・パスキー入力中は IME を抑止（名前変更では IME を使える） |
| `projects/APPLaunch/main/ui/page_app/ui_app_ssh.cpp` | 接続先フォーム（Host/Port/User）では IME を抑止。ターミナル起動前に入力コンテキストを戻すよう順序を修正（下記） |
| `projects/APPLaunch/main/ui/page_app/ui_app_st*.{hpp,cpp}` | CLI（ターミナル）はシェル実行中だけ文字入力モードにする。未確定文字のインライン表示は `ui_app_st_preedit.cpp` |
| `projects/APPLaunch/main/ui/model/st_preedit_layout.{hpp,cpp}` | ターミナルのインライン表示の分割・配置計算（純粋関数） |
| `projects/ZClaw/main/ui/zclaw_input_dialog.{h,cpp}` | チャット以外（API キー、URI、ペアリングコード）の入力中は IME を抑止 |
| `projects/CardputerZero-Emulator/CMakeLists.txt` | Web/Windows 版エミュレータに空実装を追加 |
| `projects/APPLaunch/main/ui/settings/settings_page.cpp` | 設定 → Keyboard → Japanese Input |
| `projects/APPLaunch/main/ui/page_app/ui_app_memo*.{hpp,cpp}` | Memo アプリ（`cp0::TextInput` の利用例） |
| `scripts/ime/fcitx5-cardputer.service` | fcitx5 用 systemd ユーザーユニット（デスクトップと共有） |
| `scripts/ime/fcitx5-cardputer-run` | サービスの起動処理（別の fcitx5 が動いていれば待機） |
| `scripts/ime/fcitx5-cardputer-attach`, `fcitx5-cardputer-attach.desktop` | デスクトップへのログイン時に、共有の fcitx5 をそのデスクトップへ接続 |
| `scripts/ime/install_fcitx5_ime.sh` | 実機用セットアップスクリプト |
| `ext_components/cp0_lvgl/tests/test_ime_util.c`, `test_text_input_keys.cpp`, `test_text_input_preedit.cpp`, `tests/ime/*` | 単体テスト、モック fcitx5、LVGL 結合テスト |
| `projects/APPLaunch/tests/memo_ui/test_memo_ui.cpp` | Memo（`cp0::TextInput`）を実際の LVGL 上で動かすテスト |
| `projects/APPLaunch/tests/st_preedit_ui/test_st_preedit_ui.cpp`, `tests/test_st_preedit_layout.cpp` | ターミナルのインライン表示を、実際の LVGL と模擬 PTY で動かすテストと単体テスト |
| `projects/APPLaunch/tests/bluetooth_ui/test_bluetooth_ui.cpp` | ペアリング入力での IME 抑止の確認 |

## 実機への組み込み手順

前提：OS は CardputerZero 公式イメージ（Raspberry Pi OS trixie ベース）で、ネットワークに接続済み、SSH または ADB でシェルが使えること。

**ユーザー名について**：APPLaunch は UID 1000 のアカウントの systemd ユーザーサービスとして動いています。このアカウントはイメージ作成時に `pi` として作られ、初回セットアップ（LaunchWizard）や Raspberry Pi Imager で付けた名前に変更されます。そのため、ユーザー名は機種ごとに異なります。以下の `<user>` は、次のコマンドで確認した名前に置き換えてください。

```bash
getent passwd 1000 | cut -d: -f1
```

### 1. fcitx5 と変換エンジンを入れる（実機で実行）

**deb パッケージで入れる場合**：GitHub の rolling リリースに、変換エンジンごとのパッケージがあります。使うエンジンのパッケージを1つ選んで実機に置き、次のように入れます。

| パッケージ | エンジン | 依存関係で入るもの |
|---|---|---|
| `applaunch-fcitx5-mozc_<version>_all.deb` | mozc | `fcitx5`、`fcitx5-mozc`、`dbus-user-session` |
| `applaunch-fcitx5-anthy_<version>_all.deb` | anthy | `fcitx5`、`fcitx5-anthy`、`dbus-user-session` |
| `applaunch-fcitx5-skk_<version>_all.deb` | skk | `fcitx5`、`fcitx5-skk`、`skkdic`、`dbus-user-session` |

エンジンの違いは、下の「エンジンの選び方」の表を参照してください。`--no-install-recommends` を付けないと、fcitx5 の推奨パッケージ（Qt の設定 GUI など）まで入るので付けてください。

```bash
sudo apt install --no-install-recommends ./applaunch-fcitx5-mozc_<version>_all.deb
```

deb をホームディレクトリに置いて実行すると、`Notice: Download is performed unsandboxed as root as file '...' couldn't be accessed by user '_apt'.` と表示されることがあります。apt がファイルを読むのに使う `_apt` ユーザーが、ホームディレクトリを読めないためです。この場合 apt は root で読み込んで処理を続けるので、インストールには影響しません。表示を避けたい場合は、deb を `/tmp` などに置いてから実行してください（`applaunch` 本体の deb も同様です）。

3つのパッケージは同じファイルと同じサービスを持つため、同時には1つしか入れられません（どれも仮想パッケージ `applaunch-fcitx5-ime` を Provides・Conflicts・Replaces しています）。別のエンジンのパッケージを `apt install` すると、apt が今のパッケージを自動で削除して入れ替えます。`dpkg -i` では競合エラーになるので、`apt install` を使ってください。

- 入れ替えたとき、profile がパッケージで作った形のまま（keyboard-us とエンジン1つ）であれば、エンジンも新しいものに差し替わります。Ctrl+Space で新しいエンジンに切り替わります。
- profile を自分で編集していた場合（デスクトップで使っている設定など）は、新しいエンジンを末尾に追加するだけです。fcitx5 の設定ツールで並べ替えてください。
- 前のエンジン本体（`fcitx5-mozc` など）は残ります。不要なら `sudo apt autoremove` で削除できます。

パッケージの postinst が、下のスクリプトと同じ設定を UID 1000 のアカウントに行います（profile の用意、`fcitx5-cardputer.service` の有効化と起動、APPLaunch の再起動）。違いはファイルの置き場所だけで、ヘルパーは `/usr/lib/cardputer-ime/`、ユニットは `/usr/lib/systemd/user/fcitx5-cardputer.service`、デスクトップの自動起動は `/etc/xdg/autostart/fcitx5-cardputer-attach.desktop` に入ります。以前スクリプトで入れていた場合、ホームにあるスクリプト版のユニット・自動起動・ヘルパーは postinst が削除して置き換えます（`~/.config/fcitx5/` はそのまま）。デスクトップの fcitx5 が動いていて profile を編集できなかったときは、デスクトップからログアウトして `sudo dpkg-reconfigure applaunch-fcitx5-<エンジン>` を実行してください。

パッケージは `sh scripts/ime/build_fcitx5_ime_deb.sh <mozc|anthy|skk> <version> [出力先]` で作れます（アーキテクチャ非依存なので PC で作れます）。

**スクリプトで入れる場合**：リポジトリの `scripts/ime/` を実機にコピーして実行します。

```bash
# PC から（SSH の場合）
scp -r scripts/ime <user>@<デバイスのIP>:~/ime
# 実機で（<user> としてログインして実行）
sh ~/ime/install_fcitx5_ime.sh mozc      # anthy / skk も選べます
```

ADB などで root のシェルから実行しても構いません。その場合、スクリプトは UID 1000 のアカウントを自動で探し、パッケージの導入は root で、設定とサービス登録はそのアカウントで行います（`runuser` を使用）。それ以外のユーザーで実行すると、エラーで止まります。

スクリプトが行うこと：

1. `apt-get install --no-install-recommends fcitx5 fcitx5-mozc dbus-user-session`（GTK/Qt 用フロントエンドや設定 GUI は入れません）
2. `<user>` のホームの `~/.config/fcitx5/profile` を用意する
   - ファイルがなければ「keyboard-us + mozc」の入力メソッドグループを書き込む
   - スクリプトやパッケージが作った形（keyboard-us と mozc・anthy・skk のどれか1つ）のままなら、そのエンジンを指定したエンジンに差し替える（別のエンジンで再実行したとき）
   - それ以外の profile（デスクトップで使っている設定など）は上書きせず、指定したエンジンが入っていなければ項目を追加する
   - 編集するときは元のファイルを `profile.bak` に退避する
   - デスクトップの fcitx5 が動作中のときは編集しない（fcitx5 は終了時に profile を書き戻すため）。その場合は fcitx5 の設定ツールで mozc を追加する
3. 次のファイルを配置して、`fcitx5-cardputer.service` を `<user>` のユーザーサービスとして有効化・起動
   - `~/.config/systemd/user/fcitx5-cardputer.service`
   - `~/.local/lib/cardputer-ime/fcitx5-cardputer-run`、`fcitx5-cardputer-attach`
   - `~/.config/autostart/fcitx5-cardputer-attach.desktop`（デスクトップがない機種では使われないだけで、害はありません）
4. セッションバス上に `org.fcitx.Fcitx5` が現れたことを確認し、APPLaunch を再起動

`/run/user/1000/bus`（`<user>` のセッションバス）がまだない場合は、スクリプトが再起動を求めて止まります。再起動してからもう一度実行してください。

手動で行う場合は、上の1〜3を同じ内容で実施します。エンジンの選び方は次のとおりです。

| エンジン | パッケージ | 特徴 |
|---|---|---|
| mozc | `fcitx5-mozc` | 変換精度が高い。mozc_server が常駐するのでメモリ消費が最も大きい |
| anthy | `fcitx5-anthy` | 軽め。文節単位で変換できる |
| skk | `fcitx5-skk skkdic` | 最も軽い。SKK 方式なので操作体系が異なる |

512MB の機種なので、mozc を使う場合は `free -m` で空きメモリを確認してください。

### 2. 日本語入力対応の APPLaunch を入れる（deb パッケージ）

このリポジトリの GitHub の Releases にある `rolling`（`feature/jpinput` に push するたびに作り直されるプレリリース）から、`applaunch_<version>_arm64.deb` を実機にダウンロードして入れます。公式リリースの `applaunch` パッケージと同じ構成（APPLaunch、AppStore、Calculator、LaunchWizard、ZClaw）で、日本語入力と Memo が入っています。

```bash
# 実機で（<user> として）
sudo apt install ./applaunch_<version>_arm64.deb
```

インストールすると、公式版の `applaunch` パッケージが置き換わり、APPLaunch が再起動します。設定ファイルや保存データはそのまま残ります。1. の `applaunch-fcitx5-*` パッケージと同時に入れても構いません。

```bash
sudo apt install --no-install-recommends ./applaunch_<version>_arm64.deb ./applaunch-fcitx5-mozc_<version>_all.deb
```

バージョンは `<公式の最新版>+jpinput.<番号>`（例：`0.6.111+jpinput.12`）です。公式の 0.6.111 よりは新しく、次の公式版 0.6.112 よりは古い扱いになります。そのため、公式の新しい版が出ると、ランチャーの更新機能（設定 → System → Software）はそれを更新として表示します。更新すると日本語入力のない公式版に置き換わるので、日本語入力を使い続けるときは更新せず、新しい rolling の deb を入れてください。

deb を使う場合は、次の 3. と 4. は不要です。5. の動作確認に進んでください。

### 3. 自分でビルドする場合：APPLaunch をビルドする（PC でクロスコンパイル）

```bash
# この変更を含むブランチ（feature/jpinput）をチェックアウトした状態で
git submodule update --init --recursive
cd projects/APPLaunch
export CONFIG_DEFAULT_FILE=linux_x86_cross_cp0_config_defaults.mk   # macOS は mac_cross_cp0_config_defaults.mk
scons distclean
scons -j8
```

`CONFIG_CP0_LVGL_IME_FCITX5=y` は各 `*config_defaults.mk` に追加済みです。既存のビルドディレクトリを使い回す場合は、`scons menuconfig` で「Enable fcitx5 input method (IME) bridge」がオンになっていることを確認してください（設定キャッシュが残っていると反映されないため、`scons distclean` を推奨します）。

実機上でビルドする場合は、`projects/APPLaunch` で `scons distclean && scons -j4` を実行します（`config_defaults.mk` が使われます）。

### 4. 自分でビルドする場合：実機に入れ替える

**`scons push` を使う場合**：`projects/APPLaunch/setup.ini` を実機に合わせてから `scons push` を実行します。`dist/` が転送され、`/usr/share/APPLaunch` への配置と APPLaunch の再起動まで自動で行われます。upstream の `setup.ini` は `pi` / パスワード `pi` 前提なので、次の箇所を書き換えてください。

- `remote_host`：実機の IP
- `username`、`password`：`<user>` とそのパスワード
- `remote_file_path`：`/home/<user>/dist`
- `after_cmd`：中の `echo pi | sudo -S` を `echo <パスワード> | sudo -S` に、`/home/pi/dist` を `/home/<user>/dist` に

**手動の場合**：

```bash
# PC から
scp projects/APPLaunch/dist/M5CardputerZero-APPLaunch <user>@<デバイスのIP>:/tmp/
# 実機で（<user> として）
sudo cp -a /usr/share/APPLaunch/bin/M5CardputerZero-APPLaunch /usr/share/APPLaunch/bin/M5CardputerZero-APPLaunch.orig
sudo install -m 755 /tmp/M5CardputerZero-APPLaunch /usr/share/APPLaunch/bin/M5CardputerZero-APPLaunch
systemctl --user restart APPLaunch.service
```

手動の場合は、バイナリとは別にリソースファイルもコピーしてください。Memo のアイコン `memo_100.png` は今回新しく追加したファイルなので、実機にはまだありません（`scons push` なら `dist/` ごと転送されるので不要です）。

```bash
# PC から
scp projects/APPLaunch/dist/APPLaunch/share/images/memo_100.png <user>@<デバイスのIP>:/tmp/
# 実機で（<user> として）
sudo install -m 644 /tmp/memo_100.png /usr/share/APPLaunch/share/images/memo_100.png
systemctl --user restart APPLaunch.service
```

ホーム画面の Memo のアイコンが M5Stack のロゴになっている場合は、このファイルが実機にありません。ロゴは、アイコン画像を読み込めなかったときに表示される代替アイコンです。

ZClaw も日本語入力を使う場合は、`projects/ZClaw` で同じようにビルドし、`/usr/share/APPLaunch/bin/ZClaw` を差し替えてください。

> 公式リリースによる APPLaunch の自動更新が走ると、差し替えたバイナリは上書きされます。

### 5. 動作確認

`systemctl --user` と `journalctl --user` は `<user>` として実行します（root のシェルからは `runuser -u <user> -- env XDG_RUNTIME_DIR=/run/user/1000 journalctl --user -u APPLaunch -b` のようにします）。

```bash
journalctl --user -u APPLaunch -b | grep IME
#   [IME] input context ready at /org/freedesktop/portal/inputcontext/N   ← 接続成功
busctl --user call org.fcitx.Fcitx5 /controller org.fcitx.Fcitx.Controller1 DebugInfo
#   "program:M5CardputerZero-APPLaunch frontend:dbus" の IC が見えれば接続済み
#   （program には実行ファイル名が入る。ZClaw なら "program:ZClaw"）
```

ホーム画面の「Memo」（日本語で書けるメモ帳）、設定 → Bluetooth の名前変更、CLI（ターミナル）などの文字入力欄で操作します。Memo のメモは `~/Documents/Memo/memo-YYYYMMDD-HHMMSS.txt`（UTF-8）に保存されます。CLI はシェルの実行中だけ文字入力モードになり、ヘルプ表示中や「Press any key to exit」の待ち状態では IME は働きません。

CLI で確定した日本語が `\346\227\245` のような表示になる場合は、シェルのロケールが UTF-8 になっていません。CLI で `locale` を確認し、`LANG=C` などになっていれば `~/.bashrc` に `export LANG=C.UTF-8` を追加してください。

- 入力欄にフォーカスすると右下に入力モードの表示が出ます（`A` = 直接入力、`あ` = 日本語）
- **Ctrl+Space** で日本語入力と直接入力を切り替え（fcitx5 標準のトリガーキー）
- ローマ字で入力 → 画面下部に下線付きの未確定文字
- **Space** で変換／次の候補、**Enter** で確定、**Esc** で取り消し、**Backspace** で1文字削除（ここまでは mozc の標準操作です。候補を数字キーで選ぶ、矢印で文節や候補を移動する、といった操作もエンジン側の機能としてそのまま使えます）
- 未確定文字がないときの Esc や Backspace は、従来どおりページに届きます（画面を閉じる、文字を消す）

## デスクトップとの共存

**1つの fcitx5 をランチャーとデスクトップで共有**します。どちらが先に起動しても動くようにしてあります。

| 起動の順番 | 動作 |
|---|---|
| サービスが先（実機の起動時、デスクトップなし） | サービスが `fcitx5 --keep` を起動し、APPLaunch が使う。表示用のアドオンは画面がないので待機しているだけ |
| その後デスクトップにログイン | デスクトップ側の `fcitx5 -d` は名前が取れずに終了する。代わりに自動起動の `fcitx5-cardputer-attach` が、共有の fcitx5 にそのデスクトップの Wayland と X11（Xwayland）をつなぐ（`Controller1.OpenWaylandConnection` / `OpenX11Connection`）。デスクトップのアプリでも候補ウィンドウ付きで日本語入力できる |
| デスクトップからログアウト | `--keep` により共有の fcitx5 は動き続け、APPLaunch はそのまま使える |
| デスクトップの fcitx5 が先 | サービスは待機し、APPLaunch はデスクトップの fcitx5 を使う（APPLaunch は名前で接続するので、どちらの fcitx5 でも動く）。デスクトップの fcitx5 が終了したら、サービスが起動して引き継ぐ |

- APPLaunch は fcitx5 が入れ替わっても自動で再接続します。
- 入力メソッドの設定（`~/.config/fcitx5/`）は1つなので、デスクトップで追加したエンジンや切り替えキーはランチャーにも反映されます。
- 状態の確認：`systemctl --user status fcitx5-cardputer`（待機中は「standing by」と出ます）、`busctl --user status org.fcitx.Fcitx5`（今どのプロセスが fcitx5 か）。

## 設定

### 日本語入力の ON/OFF

設定 → **Keyboard → Japanese Input** で切り替えます。

- OFF にすると、文字入力欄のキーを fcitx5 に渡さなくなります（入力モード表示も消えます）。ランチャーでは即座に反映されます。
- 設定は `~/.config/cardputerzero/config.json` の `ime_enabled`（1/0）に保存され、ZClaw など `cp0_lvgl` で作られた他のアプリも起動時に読み込みます。
- fcitx5 のサービス自体は止めません（デスクトップと共有しているため）。メモリを空けたい場合は `systemctl --user disable --now fcitx5-cardputer` で止めてください。

### APPLaunch 側（環境変数）

`systemctl --user edit APPLaunch.service` で `[Service]` に `Environment=...` を追加します。

| 変数 | 既定値 | 内容 |
|---|---|---|
| `CP0_IME` | 有効 | `0` で IME ブリッジを無効化（設定画面の ON/OFF より優先） |
| `CP0_IME_DEBUG` | 無効 | `1` でキーごとのログを出力 |
| `CP0_IME_KEY_TIMEOUT_MS` | `800` | fcitx5 の応答を待つ時間（ms、50〜10000）。超えると再同期に入る（「仕組み」を参照） |
| `CP0_IME_FONT` | 自動 | 候補表示のフォント（既定では `share/font/NotoSansCJK-Regular.ttc` → `/usr/share/APPLaunch/share/font/…` → `/usr/share/fonts/opentype/noto/…` の順に探す） |
| `CP0_IME_FONT_SIZE` | `14` | 候補表示の文字サイズ（px） |
| `CP0_IME_BADGE` | 表示 | `0` で右下のモード表示を隠す |

### fcitx5 側

- 切り替えキーを変える：`~/.config/fcitx5/config` に以下のように書き、`systemctl --user restart fcitx5-cardputer` で反映します。
  ```ini
  [Hotkey/TriggerKeys]
  0=Control+space
  1=Shift+space
  ```
- エンジンを変える：`sh install_fcitx5_ime.sh anthy` を再実行するか、`profile` の `DefaultIM` と `Items/1` の `Name` を書き換えます。
- fcitx5 は入力コンテキスト単位で状態を持ち、APPLaunch 全体で1つのコンテキストを使います。そのため、日本語モードは入力欄をまたいで引き継がれます。

## アプリ開発者向け：日本語入力フレームワーク

`cp0_lvgl` で作るアプリ（ランチャー内蔵ページ、`.desktop` から起動する外部アプリのどちらでも）は、次の2つの方法で日本語入力に対応できます。

### 1. ビルド設定で有効にする

アプリの `*config_defaults.mk` に次の1行を追加します（APPLaunch・ZClaw は追加済み）。

```make
CONFIG_CP0_LVGL_IME_FCITX5=y
```

無効のままでもビルドは通り、API はすべて空実装として動きます（日本語入力ができないだけです）。

### 2. 入力欄を `cp0::TextInput` で作る（推奨）

`lv_textarea` を1つ作って `cp0::TextInput`（`#include "cp0_text_input.hpp"`）に渡すと、次のことを引き受けます。

- 文字入力モード（`KBD_INPUT_CONTEXT_TEXT`）への切り替えと、元のモードへの復元（入れ子にしても正しく戻る）
- 文字の挿入、Enter（改行／確定）、Backspace、Delete、矢印キー（Fn+F/X/Z/C も）、Home/End
- 日本語入力の確定文字の受け取り（押下だけで届き、離すイベントがない点に対応済み）
- 未確定文字のインライン表示（カーソル位置に差し込み、下線と変換中の文節の背景色を描く）
- パスワード欄などでの IME の抑止

```cpp
#include "cp0_text_input.hpp"

class MyPage : public AppPage
{
    cp0::TextInput input_;
    lv_obj_t *textarea_ = nullptr;

public:
    MyPage()
    {
        textarea_ = lv_textarea_create(ui_APP_Container);
        // 日本語フォント（外部アプリでは cp0_fonts().get(...)）
        lv_obj_set_style_text_font(textarea_, launcher_fonts().get("NotoSansCJK-Regular.ttf", 14), 0);
        cp0::TextInput::style_cursor(textarea_, lv_color_hex(0x58A6FF));

        cp0::TextInputOptions options;
        options.multiline = false;                       // Enter で確定
        options.on_submit = [this] { send(input_.text()); };
        options.on_cancel = [this] { if (navigate_home) navigate_home(); };
        options.on_key = [this](const key_item &item) {  // ページ独自のショートカット
            if (item.key_code != KEY_TAB || item.key_state != KBD_KEY_PRESSED) return false;
            complete();
            return true;                                 // 使ったキーは true
        };
        // ページ自身の LV_EVENT_KEYBOARD ハンドラより「先に」attach する
        input_.attach(root_screen_, textarea_, std::move(options));
        lv_obj_add_event_cb(root_screen_, my_key_cb, LV_EVENT_ALL, this);
        input_.activate();
    }
};
```

| オプション | 既定値 | 内容 |
|---|---|---|
| `multiline` | `true` | `true`：Enter で改行、`false`：Enter で `on_submit`（1行入力） |
| `ime` | `true` | `false` にすると、この欄では日本語入力を使わない（パスワード、ホスト名、PIN など） |
| `on_key` | なし | 標準の処理より先に呼ばれる。ページのショートカット用。使ったら `true` を返す |
| `on_submit` | なし | 1行入力で Enter |
| `on_cancel` | なし | Esc（未設定なら Esc は使わず、ページへ流れる） |
| `on_change` | なし | キー操作で文字列が変わったとき（未確定文字の変化では呼ばれない） |
| `preedit_highlight` | `0x3d7eff` | インライン表示で、変換中の文節に敷く背景色 |

守ってほしい決まり：

- **`attach()` はページ自身のキーボード処理（`LV_EVENT_KEYBOARD`）を登録する前に呼ぶ。** 入力欄が使ったキーは、そこでイベントの処理を止めます（`lv_event_stop_processing`）。この順番にしておけば、入力欄を閉じた Esc でページまで閉じたり、入力欄を開いた Enter が改行として入ったりしません。
- 入力欄が有効な間（`active()` が `true`）は、ページ自身のキーボード処理でキーを扱わない。ページのキー操作は `on_key` に書く。
- 入力欄を閉じるときは `deactivate()`。ページを破棄するときは `TextInput` のデストラクタ（`detach()`）が後始末をします。
- 文字の表示には日本語フォント（`NotoSansCJK-Regular.ttf` など）を使う。英字専用のフォントでは、確定した文字が化けます。
- 入力欄の文字列は `text()` で読む。変換中は未確定文字も textarea に入っているため、`lv_textarea_get_text()` で読むと未確定文字まで含まれます（Memo の保存も `text()` を使います）。
- `cp0_ime_*` も含め、LVGL スレッドからだけ呼ぶ。

`cp0::TextInput` の実際の使い方は、Memo（`projects/APPLaunch/main/ui/page_app/ui_app_memo*.cpp`）を参考にしてください。

### 3. 自前で入力欄を作る場合（`cp0_ime.h`）

`cp0::TextInput` を使わない入力欄でも、文字入力モードにしていれば日本語入力は働きます。確定文字は `LV_EVENT_KEYBOARD` の `key_item`（`key_code=0`、`key_state=PRESSED`、`utf8` に1文字、`sym_name="IME_COMMIT"`）として届くので、**キーの押下（PRESSED/REPEATED）で処理し、離す（RELEASED）を待たない**でください。キーの判定だけを使いたい場合は `cp0_text_input_keys.hpp` の `cp0::text_input_action()` / `text_input_key_text()` が使えます。

```c
cp0_ime_push_suppress();     // パスワード欄などに入るとき
cp0_ime_pop_suppress();      // 出るとき（入れ子にできます）
cp0_ime_get_state();         // UNAVAILABLE / DIRECT / COMPOSING
cp0_ime_get_enabled();       // 設定の Japanese Input（1/0）
cp0_ime_set_enabled(1);      // 設定を変えて保存（設定サービスがないアプリではそのプロセスだけ）
cp0_ime_supported();         // このビルドに日本語入力が入っているか
```

自前の入力欄で未確定文字をインライン表示したい場合は、文字入力の間だけハンドラを登録します。登録している間、IME は未確定文字をパネルに描かず、ハンドラに渡します（候補一覧はパネルに残ります）。

```c
static void on_preedit(const cp0_ime_preedit_segment_t *segments, int count,
                       int cursor, void *user_data)
{
    /* count == 0: 未確定文字がなくなった（確定の直前、取り消し、フォーカス喪失）。
     * segments[i].text をつないだものが未確定文字、segments[i].highlight は
     * 変換中の文節、cursor はその中のキャレット位置（バイト単位、-1 は末尾）。 */
}

cp0_ime_set_preedit_handler(on_preedit, my_field);  /* 入力欄に入るとき */
cp0_ime_clear_preedit_handler(my_field);            /* 出るとき */
```

確定文字は、ハンドラが `count == 0` で呼ばれた後に `IME_COMMIT` キーとして届きます。ハンドラは LVGL スレッドで呼ばれます。ハンドラの中から `cp0_ime_*` を呼ばないでください。

次の入力欄は、この API で IME を抑止しています。

- Wi-Fi 設定の SSID・パスワード
- Bluetooth のペアリング（PIN・パスキー）
- SSH の接続先フォーム（Host・Port・User）
- ZClaw のチャット以外の入力（API キー、URI、ペアリングコード）

入力コンテキストを保存・復元するページの中から、同じように保存・復元する別のページ（CLI など）を開く場合は、**子ページを開く前に親ページ側の保存を戻してください**。保存と復元が入れ子になっていないと、子ページが閉じるときに親の文字入力モードを復元してしまいます。その結果、ホーム画面（文字入力モードではキーを無視する）が操作できなくなります。SSH ページはこの順序に修正済みです。`cp0::TextInput` はこの入れ子を自動で守ります。

## テスト

```bash
# 単体テスト + fcitx5 プロトコルテスト（モック fcitx5 を専用のセッションバスで起動）
sh ext_components/cp0_lvgl/tests/run_tests.sh

# LVGL を含む結合テスト（ヘッドレス 320x170、PNG スクリーンショットを出力）
sh ext_components/cp0_lvgl/tests/ime/run_lvgl_sim.sh <LVGL 9.5 のディレクトリ> <lv_conf.h のディレクトリ> /tmp/ime_shots
```

プロトコルテストでは、fcitx5 が応答に間に合わなかった場合の再同期（遅れて届いた確定文字を捨てる、再同期中はキーを待たずに通す）も確認します。モックは、テスト専用の state ビット（bit 24）が付いたキーを受け取ると、処理の前に 400ms 停止します。

`tests/ime/mock_fcitx5_server.c` は、fcitx5 の `src/frontend/dbusfrontend/dbusfrontend.cpp` と同じシグネチャで最小限のメソッドとシグナルを実装した模擬サーバーです。ローマ字かな変換と3語の辞書を持ち、`CommitString` を応答の前に、パネル更新を idle で後から送る点も fcitx5 と同じにしてあります。

## 既知の制限

- 未確定文字のインライン表示は、`cp0::TextInput`（または `cp0_ime_set_preedit_handler`）を使う入力欄（Memo）とターミナルだけです。ZClaw のチャットなど、それ以外の入力欄では、未確定文字は画面下部のパネルに表示されます。
- ターミナルのインライン表示は、カーソルより後ろの文字の上に重ねて描きます（確定するまで、その部分の既存の文字は隠れます）。また、全角文字の幅はターミナルのマス目（2 マス）ではなく、フォントの字幅で描きます。
- インライン表示の下線は、文節の区切りを描き分けません。変換中の文節は背景色で区別します。
- `.desktop` から起動される外部アプリは別プロセスです。日本語入力を使うには、そのアプリも `CONFIG_CP0_LVGL_IME_FCITX5=y` でビルドする必要があります（ZClaw は有効化済み）。LaunchWizard は対象外です。
- 文字入力モード（`KBD_INPUT_CONTEXT_TEXT`）を使わない独自の入力欄では、IME は動きません。
- fcitx5 は文字入力モード中のキーをすべて受け取るため、キーごとに D-Bus の往復が1回発生します。
- mozc は最初の入力で mozc_server を起動するため、最初のキーの応答が遅くなることがあります。タイムアウトすると、そのキーは日本語入力されずにそのまま入力され、再同期の後に通常の動作に戻ります。実機で頻繁に起きる場合は、`CP0_IME_KEY_TIMEOUT_MS` を大きくしてください。
- 未確定文字があるときの Esc は変換の取り消しに使われるため、その押下ではランチャーの「Esc 長押しでホームへ戻る」の表示が始まりません。未確定文字がないときは従来どおりです（CLI の Esc 長押しと、固まったときの強制復帰は、キーキューの段階で判定するため影響を受けません）。

## 元に戻す

APPLaunch を deb パッケージで入れた場合は、公式リリースの `applaunch_<version>_arm64.deb`（CardputerZero/launcher の Releases）を入れ直します。rolling 版より古いバージョンを入れることになるので、`--allow-downgrades` が必要です。

```bash
sudo apt install --allow-downgrades ./applaunch_0.6.111_arm64.deb
```

fcitx5 を deb パッケージで入れた場合は `sudo apt remove applaunch-fcitx5-mozc`（anthy・skk の場合はそのパッケージ名）でサービスが止まり、無効化されます（`~/.config/fcitx5/` は残ります）。fcitx5 本体も不要なら `sudo apt autoremove` を続けて実行します。

スクリプトで入れた場合は、`<user>` として次を実行します。

```bash
systemctl --user disable --now fcitx5-cardputer.service
rm -f ~/.config/systemd/user/fcitx5-cardputer.service ~/.config/autostart/fcitx5-cardputer-attach.desktop
rm -rf ~/.local/lib/cardputer-ime
systemctl --user daemon-reload
sudo install -m 755 /usr/share/APPLaunch/bin/M5CardputerZero-APPLaunch.orig /usr/share/APPLaunch/bin/M5CardputerZero-APPLaunch
systemctl --user restart APPLaunch.service
# 不要なら: sudo apt-get remove fcitx5 fcitx5-mozc
```
