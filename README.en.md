# Alt-Trans

[简体中文](README.md) · English

Alt-Trans translates between English and Simplified Chinese offline. Select an area of your screen to display translations in place, or translate text you've copied to the clipboard.

## Download and install

| Platform | Status |
| --- | --- |
| Fedora 44 x86_64 (GNOME / Wayland) | [Download the released RPM](https://github.com/kamjin3086/alt-trans/releases/latest) |
| Windows x64 | Port and packaging code are in the repository. Check [Releases](https://github.com/kamjin3086/alt-trans/releases) for an `.exe` installer. |
| Other platforms | No DEB, AppImage, or macOS installer has been released. |

To install the RPM from your downloads directory (version 0.2.0 shown):

```bash
sudo dnf install ./alt-trans-0.2.0-1.fc44.x86_64.rpm
```

Open Alt-Trans from your application menu, then choose **离线资源 → 下载模型** (Offline resources → Download models). The two translation packs total about **302 MiB** and are not bundled with the installer. The download shows how many bytes are done, the total size, and a percentage. An interrupted, cancelled or stalled download keeps what it fetched: press **继续下载** (Continue download) to resume where it stopped, while files already complete are verified and skipped. Once the download and verification finish, you can translate offline. You don't need Python, pip, a virtual environment, or an API key. If the target machine can't connect to the internet, [copy an existing model directory](models/README.md).

To upgrade, install the new package from Releases and restart Alt-Trans. The RPM does not overwrite user settings or models. If you previously installed Alt-Trans manually at `/usr/local/bin/alt-trans`, move that executable aside so it doesn't take precedence.

## Use Alt-Trans

1. **Translate a screen region:** Press the capture shortcut and drag over the text. In offline mode, translations appear over the recognized text blocks by default. Choose **译文** (Translation) to read or copy the full result, or **原文** (Source) to check the OCR and correct it before translating again.
2. **Translate the clipboard:** Copy the text first, then press `Super+Shift+W` or select **翻译剪贴板** (Translate clipboard) in Settings. Alt-Trans reads the clipboard only when you trigger this action; it does not watch for clipboard changes.
3. **Adjust the result:** Offline screen translation defaults to body text only. Choose **全部文字** (All text) if a heading or short reply was filtered out. You can also switch between Simplified Chinese and English for the current result without taking another screenshot or running OCR again. Press `Esc` to close the overlay.

The default capture shortcut is `Super+Shift+Q` and clipboard translation is `Super+Shift+W`, on Linux and Windows alike; both keys sit under the left hand. The actual binding can differ if the system has saved another shortcut or another app already uses it. If the shortcut doesn't work, change it in Settings or select **开始框选** (Start capture) there.

## Languages and privacy

| Feature | Current support |
| --- | --- |
| App interface | Simplified Chinese. An English interface is planned. |
| Screen text recognition (OCR) | English and Simplified Chinese |
| Offline translation | English → Simplified Chinese and Simplified Chinese → English |
| Optional online translation | OCR still runs locally. Recognized text is sent to the OpenAI-compatible API you configure. Available target languages depend on that service, not the offline engine. |

Offline mode does not upload screenshots or text. If you separately enable and use **问屏幕** (Ask about screen), the selected image is sent to your configured vision API. The model cache never releases by default (it keeps only the last used offline translation direction); choose an idle timeout, or release after every job, under **设置 → 翻译与模型** (Translation and models).

## Development and license

- [Build, package, and test](docs/build.md)
- [Interface localization and translation-language roadmap](docs/i18n-roadmap.md)
- [Architecture](ARCHITECTURE.md)

Alt-Trans source code is [MIT-licensed](LICENSE). Bundled third-party libraries retain their own licenses, and downloaded models follow their upstream terms.
