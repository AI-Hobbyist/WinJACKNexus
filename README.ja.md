# WinJACKNexus

[简体中文](README.md) · [日本語](README.ja.md) · [English](README.en.md) · [한국어](README.ko.md)

WinJACKNexus は、Windows x64 で音声をリアルタイムに処理し、オーディオと MIDI をルーティングするアプリです。ライブ配信用のラックとしても使えます。パッチベイで JACK ポートをつなぎ、デバイス、ミキサー、Native Fx、VST プラグインを組み合わせて信号経路を作ります。よく使う機器はラックにまとめ、フロントパネルで調整し、リアパネルで配線できます。

[リリースをダウンロード](https://github.com/AI-Hobbyist/WinJACKNexus/releases) · [インストールと初回起動](https://github.com/AI-Hobbyist/WinJACKNexus/wiki/Getting-Started) · [使い方](https://github.com/AI-Hobbyist/WinJACKNexus/wiki/User-Guide) · [よくある質問](https://github.com/AI-Hobbyist/WinJACKNexus/wiki/FAQ)

> **[1.1 の新機能とアップグレード手順](Docs/CHANGELOG-1.1.md)**　1.1 ではラック表示、信号の分岐と合流、音声配信に対応しました。コントロールデッキにはマルチチャンネルのピークメーター、各種アナライザー、ラウドネスメーターが加わりました。[1.0.1](https://github.com/AI-Hobbyist/WinJACKNexus/releases/tag/1.0.1) から移行する場合は、先にプロジェクトをバックアップし、接続の変換内容を確認してからコピーを保存してください。リンク先の Wiki と更新履歴は中国語です。

## ダウンロードと起動

1. 統合パッケージ `WJN_Release.7z` を展開し、`1_安装JACK.exe` を実行します。仮想オーディオケーブルが必要な場合は `2_安装VAC.exe` も実行します。すでに使えるものは再インストール不要です。
2. `3_解压WinJACKNexus.7z` をフォルダー構成を保ったまま展開します。必要に応じて `prerequisites/` にある Microsoft Visual C++ 再頒布可能パッケージの x64 版と x86 版をインストールし、`WinJACKNexus.exe` を起動します。
3. JACK が起動していない場合は、設定に応じて自動起動を試みるか、「JACK サーバー設定」が開きます。ドライバー、デバイス、サンプルレートを確認し、「JACK を起動」を押します。JACK の準備ができるとアプリの起動が続きます。その前に設定画面を閉じるとアプリは終了します。
4. [パッチベイ](https://github.com/AI-Hobbyist/WinJACKNexus/wiki/Patchbay)に「WASAPI 入力」を追加し、録音デバイスを選びます。信号が来ている出力をモノラルのレベルプローブにつなぎ、「メーターブリッジ」でレベルを確認します。スピーカーは接続せずに試せます。「ファイル → プロジェクトを保存」で `.wjnproj` に保存します。

**差分更新パッケージ**を使うには、対応する完全版が必要です。プロジェクトと上書きするファイルをバックアップし、音声の使用を終えてからアプリを終了します。フォルダー構成に合わせてファイルを上書きしてください。

## 目的別ガイド

| やりたいこと | 使う機能 |
| --- | --- |
| オーディオインターフェース、仮想ケーブル、MIDI 機器を接続する | [デバイスノード](https://github.com/AI-Hobbyist/WinJACKNexus/wiki/Device-Nodes)で WASAPI とシステム MIDI の入出力を扱えます |
| 信号経路をまとめて再利用する | [ラック](https://github.com/AI-Hobbyist/WinJACKNexus/wiki/Rack-View)はサブグラフの入れ子、パラメーターの割り当て、オーディオと MIDI の分岐・合流、ラック単位の読み込みと書き出しに対応します |
| ミックスとモニタリング | [デジタルミキサー](https://github.com/AI-Hobbyist/WinJACKNexus/wiki/Mixer)で AUX、Sub Mix、モニター、FX チェーンを使えます。[Classic Mixer](https://github.com/AI-Hobbyist/WinJACKNexus/wiki/Classic-Mixer) には 8、16、24 チャンネル版があります |
| 音を加工する | [Native Fx](https://github.com/AI-Hobbyist/WinJACKNexus/wiki/Native-Fx) にはゲート、31 バンドグラフィック EQ、ディエッサー、コンプレッサー、リミッター、ディレイ、パラメトリック EQ、リバーブがあります |
| 外部プラグインを使う | 1.1 統合版の [VST ホスト](https://github.com/AI-Hobbyist/WinJACKNexus/wiki/VST-Host)は VST2 と VST3 に対応します。VST2 対応版を自分でビルドする場合は別途 SDK が必要です |
| MIDI を振り分ける、音源を鳴らす | [MIDI Tools](https://github.com/AI-Hobbyist/WinJACKNexus/wiki/MIDI-Tools) にはチャンネル分割、16×16 マトリクス、SF2/SFZ ローダーがあります |
| レベルとラウドネスを確認する | [メーターブリッジ](https://github.com/AI-Hobbyist/WinJACKNexus/wiki/Meterbridge)で複数のプローブを一覧表示し、履歴グラフの確認や CSV 記録ができます |
| 操作と分析を一か所にまとめる | [コントロールデッキ](https://github.com/AI-Hobbyist/WinJACKNexus/wiki/Control-Deck)に信号スイッチ、効果音ボタン、ゲインノブ、ピークメーター、アナライザー、ラウドネスメーターを自由に配置できます |
| 他の端末へ音声を配信する | [放送とリモートオーディオ](https://github.com/AI-Hobbyist/WinJACKNexus/wiki/Broadcast-System)は複数ストリーム、ローカルモニター、独立サーバー、WAV / Opus での受信に対応します |
| 外観と言語を変える | [テーマ](https://github.com/AI-Hobbyist/WinJACKNexus/wiki/Themes)で配色、フォント、背景を変更できます。表示言語は簡体字中国語、日本語、英語、韓国語です |

## ラックの配線

ノードライブラリの「サブグラフ」からラックを追加します。ノードをダブルクリックするとラックが開きます。右クリックして「サブグラフを編集」を選ぶと、ノードグラフで編集できます。どちらの表示でも機器と配線は共通です。パネルを並べ替えても信号経路は変わりません。

コンプレッサーを使う例では、「リア」に切り替え、チャンネルごとに次の順で接続します。矢印は信号の向きです。ラック I/O 内では、同じ番号の `EXT-IN` と `SEND`、`RETURN` と `EXT-OUT` がそれぞれ対になっています。

`メイングラフの音源 → EXT-IN → SEND → コンプレッサー → RETURN → EXT-OUT → メイングラフの送信先`

- 最上位ラックの左右にある空きジャックを右クリックし、「接続先」からメイングラフの機器の空きポートを選びます。「フロント」に戻り、「全パラメーター」で設定を確認して「コンポーネントを追加」でよく使う操作部を配置します。
- ジャック 1 個につきケーブルは 1 本です。スピーカーとレベルプローブに同時に送るには分岐ノードを、複数の信号を 1 つの入力にまとめるには合流ノードを使います。音声はユニティゲインで加算されるため、クリッピングに注意してください。
- 旧プロジェクトで「接続を自動変換しました」と表示されたら、「変換の詳細」を確認し、「コピーを保存」で元のファイルを残します。ラックは `.wjnrack` として書き出せます。読み込み後に外部ポートを接続し直してください。外部プラグインとメディアは別途用意します。

[ラック操作ガイド](WJN_RACK_VIEW_GUIDE.md)では、ラック間の配線、オフライン機器の復旧、キーボード操作、旧プロジェクトの移行を説明しています。

## コントロールデッキ

メイングラフまたはサブグラフにコントロールデッキのノードを追加し、クイックアクセスバーから「コントロールデッキ → エディターを開く」を選びます。ドラッグ、範囲選択、グループ化のほか、配置のロックや最前面表示ができます。クリック透過が有効なときは Alt キーを押しながら左クリックして操作します。

| コントロール | 使い方 |
| --- | --- |
| 信号スイッチとゲインノブ | スイッチの初期状態はオンで、排他グループを設定できます。MIDI 版もあります。ゲインノブはノードの全チャンネルを一括調整します |
| 効果音ボタン | クリックまたはグローバルホットキーでステレオ音声を先頭から再生します。プロジェクトにはパスとホットキーが保存されます。音声ファイルは別途保管します |
| ピークメーターとラウドネスメーター | ピークはチャンネル別に表示し、ラウドネスはグループ全体で測定します。ラウドネスは数値表示とメーター表示を切り替えられ、バックグラウンドで CSV に記録できます |
| アナライザー | オシロスコープ、スペクトログラム、棒グラフと曲線のスペクトル表示、極座標のエネルギー分布を使えます。右クリックで表示モードと配置を変更します |

効果音ボタンと MIDI スイッチを除き、各コントロールにはモノラル、ステレオ、5.1、7.1 版があります。測定ノードは入力専用です。再生しながら測定するには信号を分岐します。ラウドネスの CSV は既定でアプリのフォルダー内の `lufs_log` に記録されます。書き込めない場合は「全体設定」で保存先を変更してください。

## 放送とリモートオーディオ

メイングラフの `LAN & Remote Audio` から「放送送信ノード」を追加します。最初のストリームはステレオです。モノラル、5.1、7.1 に変更したり、ストリームを追加してグループに分けたりできます。対応する入力に信号をつなぎ、必要に応じて「リアルタイムモニター」を有効にします。サーバー設定を保存して「配信開始」を押し、ストリーム全体またはチャンネルごとの受信用 URL をコピーします。ウィンドウを閉じても配信は続きます。

Rust 製の独立サーバー `bc-server` は WinJACKNexus、Qt、JACK がなくても動作します。配信の制御にはトークンを使い、音声は UDP で送信します。リスナーは認証なしで HTTP / HTTPS 経由の WAV または Opus を聴けます。サーバーは再エンコードせずに音声を中継します。NGINX を使う場合は UDP の転送も設定してください。HTTPS で UDP の音声データは暗号化されません。

[サーバー設定とリバースプロキシ](bc/server/README.md) · [コマンドライン受信ツール](bc/listen/README.md) · [配信ガイド](https://github.com/AI-Hobbyist/WinJACKNexus/wiki/Broadcast-System)

## ウィンドウと設定

- クイックアクセスバーに表示される VST はメイングラフのインスタンスだけです。ラック、メイングラフの VST、システムデバイスの各ボタンは、項目がある場合に表示されます。サブグラフのプラグインはラックかノードグラフから開きます。
- システムトレイから「全体設定」を開きます。トレイが使えない場合はクイックアクセスバーから開けます。「Windows プロセスの優先度」はアプリに即時反映され、その後に起動する jackd、VST ホスト、スキャナーにも適用されます。起動済みの子プロセスの優先度は変わりません。リアルタイム優先度にするとシステムの応答が遅くなることがあります。Windows が変更を拒否した場合は元の値に戻り、エラーが表示されます。
- デジタルミキサーの「チャンネル一覧」と「チャンネル詳細」には個別のタスクバーサムネイルがあります。チャンネルを切り替えると、一覧の強調表示とメインミキサーのスクロール位置が連動します。AUX Pre / Post の信号経路は [1.0.1 の更新履歴](Docs/CHANGELOG-1.0.1.md)をご覧ください。

## ビルドとライセンス

DAW Bridge、Carla 連携、メインセッションのオーディオデバイス管理は計画中または開発中です。各バージョンの内容は[リリースノート](https://github.com/AI-Hobbyist/WinJACKNexus/releases)で確認できます。

GitHub Actions で [Build full Release package](.github/workflows/release.yml) を手動実行し、完了後に `WinJACKNexus-Release-x64-VST3` をダウンロードします。このワークフローは VST3 のみを有効にし、アプリの ZIP、SHA-256 チェックサム、`prerequisites/` 内の JACK2 と Visual C++ のインストーラーを出力します。独立サーバーは [Build standalone broadcast server](.github/workflows/broadcast-server.yml) で Windows x64、Linux x64、Linux ARM64 向けにビルドできます。

[開発ガイド](Develop/Development-Guide.md) · [ラックのフロントパネル対応](Develop/Node/Rack-Front-Panel.md) · [テーマのカスタマイズ](Docs/Theme-Customization.md)

WinJACKNexus 独自のソースコードには [AGPL-3.0](LICENSE) が適用されます。Qt、JACK、VST SDK、FluidSynth、sfizz、BASS/BASSmix などの依存ライブラリにはそれぞれのライセンスが適用されます。BASS の利用条件は同梱の `licenses/bass.txt` と `licenses/bassmix.txt` をご覧ください。
