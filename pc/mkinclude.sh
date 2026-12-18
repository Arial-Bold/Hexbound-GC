#!/bin/sh
# (PC test builds) makes pc/include from libogc2's headers: gx.h with its FIFO writes as
# prototypes (gxemu.c implements them), the CPU timer read from the PC clock, and
# addresses left as they are.   sh pc/mkinclude.sh <libogc2 source dir>
set -e
cd "$(dirname "$0")"
L="$1/include"
rm -rf include && cp -r "$L" include
python3 mkgxh.py "$L/ogc/gx.h" include/ogc/gx.h
sed -i 's/return __builtin_ppc_mftb();/return (u32)gettime();/' include/ogc/timesupp.h
sed -i 's/^static inline u32 gettick(void)/u64 gettime(void);\nstatic inline u32 gettick(void)/' include/ogc/timesupp.h
cat >> include/gccore.h <<'H'
/* (PC test builds) addresses stay as they are */
#undef MEM_K0_TO_K1
#define MEM_K0_TO_K1(x) ((void *)(x))
#undef MEM_K1_TO_K0
#define MEM_K1_TO_K0(x) ((void *)(x))
H
echo "pc/include ready"
