CC ?= gcc
COMMON_FLAGS := -O2 -std=c17 -Wall -Wextra -Werror -pthread
LIBS := -lm -pthread

.PHONY: all run clean disasm

all: fp_fma_strict fp_fma_fma fp_fma_fast

fp_fma_strict: fp_fma_drift.c
	$(CC) $(COMMON_FLAGS) -ffp-contract=off -DBUILD_MODE_STR=\"gcc-O2-fp-contract-off\" fp_fma_drift.c -o $@ $(LIBS)

fp_fma_fma: fp_fma_drift.c
	$(CC) $(COMMON_FLAGS) -mfma -ffp-contract=fast -DBUILD_MODE_STR=\"gcc-O2-mfma-contract-fast\" fp_fma_drift.c -o $@ $(LIBS)

fp_fma_fast: fp_fma_drift.c
	$(CC) $(COMMON_FLAGS) -mfma -ffast-math -DBUILD_MODE_STR=\"gcc-O2-mfma-ffast-math\" fp_fma_drift.c -o $@ $(LIBS)

run: all
	./fp_fma_strict
	./fp_fma_fma
	./fp_fma_fast

disasm: all
	objdump -d -M intel fp_fma_strict > fp_fma_strict.asm
	objdump -d -M intel fp_fma_fma > fp_fma_fma.asm
	objdump -d -M intel fp_fma_fast > fp_fma_fast.asm

clean:
	rm -f fp_fma_strict fp_fma_fma fp_fma_fast *.asm *.o
