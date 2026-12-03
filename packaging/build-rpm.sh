#!/usr/bin/env bash
# Build a Fedora RPM and SRPM. Network is only used when the pinned dependency is not supplied.
set -euo pipefail
root=$(cd -- "$(dirname -- "$0")/.." && pwd)
out=$(realpath -m "${1:-$root/dist}")
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
version=$(awk '/^Version:/ {print $2; exit}' "$root/packaging/alt-trans.spec")
revision=0d8bcd362ac75ef860ef161d6f0efad0ae439ff0
ct2=${ALTRANS_CT2_SOURCE_DIR:-$work/ct2-git}
if [[ ! -d "$ct2" ]]; then
    git clone --depth 1 --branch v4.8.1 https://github.com/OpenNMT/CTranslate2.git "$ct2"
fi
if [[ $(git -C "$ct2" rev-parse HEAD) != "$revision" ]]; then
    printf 'CTranslate2 must be at %s\n' "$revision" >&2
    exit 1
fi
git -C "$ct2" submodule update --init --depth 1 -- third_party/cpu_features third_party/spdlog third_party/ruy
git -C "$ct2/third_party/ruy" submodule update --init --depth 1 -- third_party/cpuinfo
if [[ -n $(git -C "$ct2" status --porcelain --untracked-files=no) ]]; then
    printf 'CTranslate2 has local changes; refusing to package them\n' >&2
    exit 1
fi
mkdir -p "$out" "$work/rpm"/{BUILD,BUILDROOT,RPMS,SOURCES,SPECS,SRPMS}
# Preserve the exact commit and selected CPU-only submodules, not a git checkout or CUDA dependencies.
ctsource=$work/ctranslate2-4.8.1
mkdir "$ctsource"
git -C "$ct2" archive HEAD | tar -xf - -C "$ctsource"
for dep in third_party/{cpu_features,spdlog,ruy} third_party/ruy/third_party/cpuinfo; do
    mkdir -p "$ctsource/$dep"
    git -C "$ct2/$dep" archive HEAD | tar -xf - -C "$ctsource/$dep"
done
tar -czf "$work/rpm/SOURCES/ctranslate2-4.8.1.tar.gz" -C "$work" ctranslate2-4.8.1
cd "$root"
tar --transform="s,^,alt-trans-$version/," --exclude='__pycache__' -czf "$work/rpm/SOURCES/alt-trans-$version.tar.gz" \
    CMakeLists.txt README.md README.en.md ARCHITECTURE.md LICENSE docs models packaging qml src tests
rpmbuild -ba --define "_topdir $work/rpm" --define "_smp_mflags -j${JOBS:-6}" "$root/packaging/alt-trans.spec"
find "$work/rpm/RPMS" "$work/rpm/SRPMS" -name '*.rpm' -exec cp -t "$out" -- {} +
(
    cd "$out"
    sha256sum ./*.rpm > SHA256SUMS
)
printf 'Packages: %s\n' "$out"
