# Alt-Trans

Alt-Trans 是 GNOME/Wayland 上的离线中英翻译工具。它可以框选屏幕区域，在原位显示译文；也可以直接翻译剪贴板中的文字。默认的框选快捷键是 `Ctrl+Alt+Q`（可在系统快捷键设置中更改），剪贴板翻译建议 `Ctrl+Alt+Y`。

## 安装与升级：Fedora 44 x86_64

从 [GitHub Releases](https://github.com/kamjin3086/alt-trans/releases/latest) 下载 Fedora 44 x86_64 的 `.rpm` 安装包，在它所在的目录运行（以 0.2.0 为例）：

```bash
sudo dnf install ./alt-trans-0.2.0-1.fc44.x86_64.rpm
```

首次启动后，在 **设置 → 离线资源** 中下载中英模型（约 303 MiB）。安装包与模型下载是两件事：RPM 不含模型，也不依赖 Python、pip、虚拟环境或源码。下载完成后，OCR 与本地翻译可断网运行。已有 Alt-Trans 的模型可以直接复用。

升级时，从 [Releases](https://github.com/kamjin3086/alt-trans/releases/latest) 下载新版 RPM，运行 `sudo dnf install ./<新版 RPM>`，然后退出并重开应用。用户设置和模型不由 RPM 覆盖。如果此前手动安装到 `/usr/local/bin/alt-trans`，请先移走旧的可执行文件，避免 PATH 优先启动旧版。当前提供 Fedora 构建，不提供 Linux 通用裸二进制、DEB、macOS 或 Windows 安装包。

## 使用

- **框选翻译**：使用框选快捷键拖出选区。默认把译文按文字块放回原位。点「译文」读全文，点「原文」查看截图或修改 OCR 文本后重译。
- **剪贴板翻译**：先复制文字，再按 `Ctrl+Alt+Y` 或点设置中的「翻译剪贴板」。程序不会监听剪贴板变化。
- **切换范围和语言**：默认仅正文，漏掉标题或短回复时可切换到「全部文字」。切换中英目标只影响当前结果，不会重新采集画面。
- **模型缓存**：离线资源中的「保留最近使用的模型」默认开启，首次使用时加载，空闲两分钟后释放。

屏幕采集依赖本机 GNOME Portal。离线模式不上传截图或文本；只有主动选择兼容 API 才使用配置的外部服务。

## 构建与打包（开发者）

需要 C++20、CMake 3.25+、Qt 6.5+、Tesseract、Leptonica、SentencePiece 和固定版本的 CTranslate2。Fedora 示例：

```bash
sudo dnf install gcc-c++ cmake git rpm-build redhat-rpm-config qt6-qtbase-devel \
    qt6-qtdeclarative-devel qt6-qtwayland tesseract-devel leptonica-devel sentencepiece-devel \
    tesseract-langpack-eng tesseract-langpack-chi_sim
./packaging/build-rpm.sh
```

脚本产出 RPM、SRPM 和 `SHA256SUMS` 到 `dist/`；SRPM 包含固定版本的推理依赖源码，`rpmbuild` 阶段不需要联网下载依赖。若只想构建本地二进制：

```bash
git clone --depth 1 --branch v4.8.1 https://github.com/OpenNMT/CTranslate2.git ../CTranslate2
git -C ../CTranslate2 submodule update --init --depth 1 -- third_party/cpu_features third_party/spdlog third_party/ruy
git -C ../CTranslate2/third_party/ruy submodule update --init --depth 1 -- third_party/cpuinfo
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DALTRANS_CT2_SOURCE_DIR="$(realpath ../CTranslate2)"
cmake --build build -j 6
ctest --test-dir build --output-on-failure
```

`build/alt-trans --demo` 可直接打开框选；`--background` 隐藏设置窗口。构建目录中 `alt-trans` 与 `alt-trans-engine` 应放在同一目录。已有模型时，也可运行 `tests/offline_screen_text.py` 做原生推理集成测试；Python 和 Pillow 只用于生成测试图片。

## 许可证

Alt-Trans 源码使用 [MIT 许可证](LICENSE)。RPM 中集成的第三方库保留各自许可证，随包提供；下载的翻译模型适用各自的上游条款。
