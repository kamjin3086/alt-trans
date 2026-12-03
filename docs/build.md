# Build, package, and test / 构建、打包与验证

[简体中文](../README.md) · [English](../README.en.md)

## Fedora

The app needs a C++20 compiler, CMake 3.25+, Qt 6.5+, Tesseract, Leptonica, SentencePiece, and the pinned CTranslate2 source. Inference does not use Python.

应用使用原生 C++ 引擎。发行包构建脚本会准备固定版本的 CTranslate2 源码；也可以自行配置开发构建。

```bash
sudo dnf install gcc-c++ cmake git rpm-build redhat-rpm-config qt6-qtbase-devel \
    qt6-qtdeclarative-devel qt6-qtwayland tesseract-devel leptonica-devel sentencepiece-devel \
    tesseract-langpack-eng tesseract-langpack-chi_sim
./packaging/build-rpm.sh
```

The script writes RPMs, the source RPM, and `SHA256SUMS` to `dist/`. It can fetch the dependency source before invoking `rpmbuild`; the source RPM includes the pinned dependency and does not fetch it during its build.

### Local build / 本地开发构建

```bash
git clone --depth 1 --branch v4.8.1 https://github.com/OpenNMT/CTranslate2.git ../CTranslate2
git -C ../CTranslate2 submodule update --init --depth 1 -- third_party/cpu_features third_party/spdlog third_party/ruy
git -C ../CTranslate2/third_party/ruy submodule update --init --depth 1 -- third_party/cpuinfo
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DALTRANS_CT2_SOURCE_DIR="$(realpath ../CTranslate2)"
cmake --build build -j 6
ctest --test-dir build --output-on-failure
```

Keep `build/alt-trans` and `build/alt-trans-engine` together. `build/alt-trans --demo` opens the capture overlay; `--background` starts without showing Settings. With both model packs and a development environment that has Python and Pillow, run the OCR and inference integration test:

```bash
python3 tests/offline_screen_text.py --engine build/alt-trans-engine \
    --models "${XDG_DATA_HOME:-$HOME/.local/share}/Alt-Trans/models"
```

## Windows x64

See the [Windows installer workflow](../.github/workflows/windows.yml) for the build and packaging recipe. It uses MSVC, Qt, vcpkg, and Inno Setup. A successful run includes an installed-app smoke test and publishes an Actions artifact; that artifact is not automatically evidence of a published GitHub Release. End-user model installation does not require this build toolchain.
