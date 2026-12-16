@echo off
setlocal
cl /nologo /O2 /std:c17 /W4 /WX /fp:precise /DBUILD_MODE_STR=\"msvc-O2-fp-precise\" fp_fma_drift.c /Fe:fp_fma_precise.exe || exit /b 1
cl /nologo /O2 /std:c17 /W4 /WX /arch:AVX2 /fp:precise /DBUILD_MODE_STR=\"msvc-O2-avx2-precise\" fp_fma_drift.c /Fe:fp_fma_avx2.exe || exit /b 1
cl /nologo /O2 /std:c17 /W4 /WX /arch:AVX2 /fp:fast /DBUILD_MODE_STR=\"msvc-O2-avx2-fast\" fp_fma_drift.c /Fe:fp_fma_fast.exe || exit /b 1
fp_fma_precise.exe || exit /b 1
fp_fma_avx2.exe || exit /b 1
fp_fma_fast.exe || exit /b 1
