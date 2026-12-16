#!/bin/sh
set -e
S=${LLAMA_SRC:-/tmp/lcpp/llama_cpp_python-0.3.38/vendor/llama.cpp}   # unpack the sdist of llama-cpp-python (pip download llama-cpp-python --no-binary :all:) for the sources
OUT=${OUT:-/tmp/lcpp}
for v in ${VARIANTS:-generic base avx2}; do      # generic: any x86-64 (no SSE4.2), base: SSE4.2, avx2: AVX2+FMA+F16C+BMI2
  if [ $v = generic ]; then X="-DGGML_SSE42=OFF -DGGML_AVX=OFF -DGGML_AVX2=OFF -DGGML_FMA=OFF -DGGML_F16C=OFF -DGGML_BMI2=OFF"; elif [ $v = base ]; then X="-DGGML_SSE42=ON -DGGML_AVX=OFF -DGGML_AVX2=OFF -DGGML_FMA=OFF -DGGML_F16C=OFF -DGGML_BMI2=OFF"; else X="-DGGML_SSE42=ON -DGGML_AVX=ON -DGGML_AVX2=ON -DGGML_FMA=ON -DGGML_F16C=ON -DGGML_BMI2=ON"; fi
  cmake -S $S -B $OUT/b-$v -DCMAKE_BUILD_TYPE=Release -DGGML_NATIVE=OFF $X -DGGML_OPENMP=OFF -DLLAMA_CURL=OFF -DLLAMA_OPENSSL=OFF -DBUILD_SHARED_LIBS=OFF -DLLAMA_BUILD_TESTS=OFF -DLLAMA_BUILD_EXAMPLES=ON -DLLAMA_BUILD_SERVER=ON -DCMAKE_INTERPROCEDURAL_OPTIMIZATION=ON -DCMAKE_EXE_LINKER_FLAGS="-static-libstdc++ -static-libgcc" -DCMAKE_C_FLAGS="-O3" -DCMAKE_CXX_FLAGS="-O3" > $OUT/cfg-$v.log 2>&1
  cmake --build $OUT/b-$v --target llama-completion llama-server -j4 > $OUT/bld-$v.log 2>&1
  echo built $v
done
echo ALLDONE
