# Offline translation models

Install the model packs through the app's Offline Resources tab. Alternatively, run the installed engine (on Fedora, `/usr/libexec/alt-trans/alt-trans-engine`) or `build/alt-trans-engine` with:

```bash
/usr/libexec/alt-trans/alt-trans-engine --download --models "${XDG_DATA_HOME:-$HOME/.local/share}/Alt-Trans/models"
```

For a completely offline setup, copy the verified `models` directory from a machine that already downloaded both packs.

The installer downloads revision-pinned CTranslate2 conversions of Helsinki-NLP OPUS-MT (`gaudi/opus-mt-en-zh-ctranslate2` and `gaudi/opus-mt-zh-en-ctranslate2`) from Hugging Face. It verifies each file's SHA-256 and retains the model card and manifest with the source and revision. Preserve upstream attribution and license terms when redistributing the packs.

Each of `translation/en-zh` and `translation/zh-en` contains the CTranslate2 weights, configuration, vocabulary, and matching source and target SentencePiece models. The worker reads these files locally at runtime and does not download or convert anything. OCR uses Tesseract's separate `eng` and `chi_sim` language packs supplied by the OS.
