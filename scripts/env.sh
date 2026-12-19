# Shared paths. Source this file; override any variable beforehand.
PD_ROOT=${PD_ROOT:-$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)}
WORK=${WORK:-$PD_ROOT/work}			# toolchain, Circle, build output (not in git)
XPACK_VER=14.2.1-1.1
TOOLCHAIN=${TOOLCHAIN:-$WORK/toolchain/xpack-aarch64-none-elf-gcc-$XPACK_VER}
VERSION=$(tr -d ' \r\n' < "$PD_ROOT/VERSION")
export PATH=$TOOLCHAIN/bin:$PATH
