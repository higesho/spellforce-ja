# スペルフォース シリーズ 日本語化パッチ

Steam 版「SpellForce」シリーズを日本語で遊べるようにする、非公式のファンメイド日本語化パッチです。
開発元・販売元とは関係ありません。

- サイト（紹介・入れ方）: https://higesho.github.io/spellforce-ja/
- 日本語化プロジェクトの一覧: https://higesho.github.io/ja/

| タイトル | サイト | ダウンロード |
| --- | --- | --- |
| スペルフォース（SpellForce - Platinum Edition） | https://higesho.github.io/spellforce-ja/sf1/ | [v1.2](https://github.com/higesho/spellforce-ja/releases/tag/v1.2) の `SpellForce_JP.zip` |
| スペルフォース2（SpellForce 2 - Anniversary Edition） | https://higesho.github.io/spellforce-ja/sf2/ | [sf2-v1.2](https://github.com/higesho/spellforce-ja/releases/tag/sf2-v1.2) の `SpellForce2_JP.zip` |
| スペルフォース2 フェイス・イン・デスティニー（SpellForce 2 - Faith in Destiny） | https://higesho.github.io/spellforce-ja/sf2fid/ | [sf2fid-v1.2](https://github.com/higesho/spellforce-ja/releases/tag/sf2fid-v1.2) の `SpellForce2FiD_JP.zip` |
| スペルフォース2 デーモンズ・オブ・ザ・パスト（SpellForce 2 - Demons of the Past） | https://higesho.github.io/spellforce-ja/sf2dotp/ | [sf2dotp-v1.0](https://github.com/higesho/spellforce-ja/releases/tag/sf2dotp-v1.0) の `SpellForce2DotP_JP.zip` |

## スペルフォース

- Steam のストアページ: https://store.steampowered.com/app/39540/

1. `SpellForce_JP.zip` の中の `dinput8.dll` と `SpellForceJP` フォルダを、ゲームのフォルダ（`SpellForce.exe` があるフォルダ）に置きます。
2. いつもどおり Steam から起動します。

訳文は `SpellForceJP\text_ja.txt`（UTF-8、「番号<TAB>訳文」）に入っていて、書き換えると次の起動から反映されます。
ムービー（動画）の字幕は `SpellForceJP\movies_ja.txt`（UTF-8、「開始ミリ秒<TAB>終了ミリ秒<TAB>字幕」）です。

確認した版: Steam 版（バージョン 1.61.10180）

## スペルフォース2

- Steam のストアページ: https://store.steampowered.com/app/39550/

1. `SpellForce2_JP.zip` の中の `dinput8.dll` と `SF2JP` フォルダを、ゲームのフォルダ（`SpellForce2.exe` があるフォルダ）に置きます。
2. いつもどおり Steam から起動します。

訳文は `SF2JP\text_ja.txt`（UTF-8、「キー<TAB>英語<TAB>日本語」）に入っていて、書き換えると次の起動から反映されます。
ムービーの字幕は `SF2JP\movies_ja.txt`（UTF-8、「開始ミリ秒<TAB>終了ミリ秒<TAB>字幕」）です。

確認した版: Steam 版（バージョン 2.01 Build #85906）

## スペルフォース2 フェイス・イン・デスティニー

- Steam のストアページ: https://store.steampowered.com/app/65530/

1. `SpellForce2FiD_JP.zip` の中の `dinput8.dll` と `SF2JP` フォルダを、ゲームのフォルダ（`SpellForce2FaithInDestiny.exe` があるフォルダ）に置きます。
2. いつもどおり Steam から起動します。

訳文とムービーの字幕は、スペルフォース2 と同じ形で `SF2JP\text_ja.txt` と `SF2JP\movies_ja.txt` に入っています。

確認した版: Steam 版（バージョン 2.28.2124）

## スペルフォース2 デーモンズ・オブ・ザ・パスト

- Steam のストアページ: https://store.steampowered.com/app/245050/

1. `SpellForce2DotP_JP.zip` の中の `dinput8.dll` と `SF2JP` フォルダを、ゲームのフォルダ（`SpellForce2DemonsofthePast.exe` があるフォルダ）に置きます。
2. いつもどおり Steam から起動します。

訳文とムービーの字幕は、スペルフォース2 と同じ形で `SF2JP\text_ja.txt` と `SF2JP\movies_ja.txt` に入っています。
パッチは書き換える場所を起動のたびに中身で探します（決まった番地を使いません）。

確認した版: Steam 版（バージョン 2.68.5410）

## 外し方

どれも、ゲームのフォルダから `dinput8.dll` を消せば英語版に戻ります。
ゲームのファイルは書き換えません。配布物には原作のプログラムやデータは入っていません。

## ご意見・誤訳の報告

誤訳や不自然な訳に気づいたら、Issues で教えてください。

## クレジット・権利

- 日本語の表示に Noto Serif JP（Copyright 2017-2023 Adobe、SIL Open Font License 1.1）を使っています。
- SpellForce は THQ Nordic GmbH の商標です。ゲームの画像・文章の権利は原作の権利者にあります。
- このリポジトリの自作のプログラム（`src/sf1/`、`src/sf2/`、`src/sf2fid/`、`src/sf2dotp/`）は MIT License です。
