# スペルフォース 日本語化パッチ

「SpellForce - Platinum Edition」の Steam 版を日本語で遊べるようにする、非公式のファンメイド日本語化パッチです。
開発元・販売元とは関係ありません。

- Steam のストアページ: https://store.steampowered.com/app/39540/
- サイト（紹介・入れ方）: https://higesho.github.io/spellforce-ja/
- ダウンロード: [リリース](https://github.com/higesho/spellforce-ja/releases/latest) の `SpellForce_JP.zip`
- 日本語化プロジェクトの一覧: https://higesho.github.io/ja/

## 入れ方

1. `SpellForce_JP.zip` の中の `dinput8.dll` と `SpellForceJP` フォルダを、ゲームのフォルダ（`SpellForce.exe` があるフォルダ）に置きます。
2. いつもどおり Steam から起動します。

外すときは、`dinput8.dll` を消せば英語版に戻ります。
ゲームのファイルは書き換えません。配布物には原作のプログラムやデータは入っていません。

訳文は `SpellForceJP\text_ja.txt`（UTF-8、「番号<TAB>訳文」）に入っていて、書き換えると次の起動から反映されます。
ムービー（動画）の字幕は `SpellForceJP\movies_ja.txt`（UTF-8、「開始ミリ秒<TAB>終了ミリ秒<TAB>字幕」）です。

確認した版: Steam 版（バージョン 1.61.10180）

## ご意見・誤訳の報告

誤訳や不自然な訳に気づいたら、Issues で教えてください。

## クレジット・権利

- 日本語の表示に Noto Serif JP（Copyright 2017-2023 Adobe、SIL Open Font License 1.1）を使っています。
- SpellForce は THQ Nordic GmbH の商標です。ゲームの画像・文章の権利は原作の権利者にあります。
- このリポジトリの自作のプログラム（`src/`）は MIT License です。
