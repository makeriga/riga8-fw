:
# execute pico_shared/bld.sh and pass all the parameters
cd `dirname $0`
./pico_shared/bld.sh $* || exit 1
# RĪGA-8 (-c 16): also a copy named after the version and the build, e.g.
# releases/RIGA8-v1.0.0-ebd99c2.uf2 (docs/VERSIONING.md). The header the build wrote says which.
H=build/generated/riga8/riga8_version.h
if [ -f releases/piconesPlus_Riga8_arm.uf2 ] && [ -f "$H" ] && echo " $* " | grep -q -- " -c 16 "; then
	V=$(sed -n 's/^#define RIGA8_FW_VERSION "\(.*\)"$/\1/p' "$H")
	B=$(sed -n 's/^#define RIGA8_FW_BUILD "\(.*\)"$/\1/p' "$H")
	cp releases/piconesPlus_Riga8_arm.uf2 "releases/RIGA8-v${V}-${B}.uf2" && echo "UF2 file: releases/RIGA8-v${V}-${B}.uf2"
fi
