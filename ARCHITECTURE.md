# Architecture notes

The repository is intentionally split into a small, testable C++ core and a
Qt desktop shell.

```text
QML (settings / selection / action bar)
             │ invokable controller API
AppController ── ConfigStore / HotkeyService / ScreenCapture
             ├─ alt-trans-engine (C++: Tesseract / SentencePiece / CTranslate2)
             └─ TranslationService (optional OpenAI-compatible HTTP)

alttrans-core: geometry and provider interfaces, independent of Qt UI
```

On selection, the controller sends the PNG in a JSON request over private
stdin/stdout pipes to an asynchronous local worker. The worker returns the
recognized text and optional translation. With the default warm-cache setting,
the worker retains only the most recently used language direction; the app
terminates it after two idle minutes. No local network listener is used. Extract and offline translate never call the HTTP adapter;
remote translate sends only the recognized text after local OCR. The model installer is a separate command of the native engine, with a pinned SHA-256 catalog.
It writes each file to a `.part` sibling, resumes an interrupted transfer from the bytes already on
disk, and only renames a file once its size and SHA-256 match, so a half download is never treated as
installed. Progress is reported as JSON lines for the app to display. No Python runtime is involved in inference or model downloads. Edited OCR text and explicitly
requested clipboard text enter the worker as UTF-8 without an image, always
bypassing OCR and the HTTP adapter. See `models/README.md` for the model layout.

The GNOME Portal adapters are asynchronous and permission-aware. Screen
capture falls back from `QScreen::grabWindow()` to the Screenshot portal;
global shortcuts use one GlobalShortcuts session to bind the configured
screen-selection action and the clipboard translation action. Other desktops can provide their own adapter without changing QML.
