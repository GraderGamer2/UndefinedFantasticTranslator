#!/usr/bin/env bash
set -euo pipefail
: "${RUNNER_TEMP:?}" "${CT2_REV:?}" "${CT2_PREFIX:?}"
git init "$RUNNER_TEMP/ct2"
git -C "$RUNNER_TEMP/ct2" remote add origin https://github.com/OpenNMT/CTranslate2.git
git -C "$RUNNER_TEMP/ct2" fetch --depth=1 origin "$CT2_REV"
git -C "$RUNNER_TEMP/ct2" checkout --detach FETCH_HEAD
git -C "$RUNNER_TEMP/ct2" submodule update --init --recursive --depth=1
# Do not set -march globally: CT2 compiles separate baseline/AVX/AVX2/AVX512 kernel objects.
cmake -S "$RUNNER_TEMP/ct2" -B "$RUNNER_TEMP/ct2-build" -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$CT2_PREFIX" -DCMAKE_INSTALL_LIBDIR=lib \
  -DWITH_MKL=OFF -DWITH_DNNL=ON -DWITH_CUDA=OFF -DWITH_CUDNN=OFF \
  -DOPENMP_RUNTIME=COMP -DBUILD_CLI=OFF -DBUILD_TESTS=OFF -DBUILD_SHARED_LIBS=ON \
  -DENABLE_PROFILING=OFF -DENABLE_CPU_DISPATCH=ON -DCMAKE_CXX_FLAGS="-mtune=znver3"
cmake --build "$RUNNER_TEMP/ct2-build" --parallel 2
cmake --install "$RUNNER_TEMP/ct2-build"
install -Dm644 "$RUNNER_TEMP/ct2/LICENSE" "$CT2_PREFIX/share/uft-licenses/ctranslate2-LICENSE"
install -Dm644 "$RUNNER_TEMP/ct2/third_party/spdlog/LICENSE" "$CT2_PREFIX/share/uft-licenses/spdlog-LICENSE"
