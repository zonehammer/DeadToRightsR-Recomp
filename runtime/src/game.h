// Which game this runtime is built for. The runtime started as the WET recomp
// and was carried over to Conan, Fight Night Champion, Dark Sector, Fracture,
// then Stranglehold (JWSH), then Lost Planet 2 (LP2), then Dynasty Warriors: Gundam 3 (DWG3),
// then Quantum Theory (QT), then Viking: Battle for Asgard (VBFA), then Blades of Time (BLADES), then Dead to Rights Retribution (DTR); each game's hooks (guest functions overridden by address, its
// globals) are compiled only for that game: an override at another game's
// address would replace an unrelated function.
#pragma once
#define GAME_WET 0
#define GAME_CONAN 0
#define GAME_FNC 0
#define GAME_DS 0
#define GAME_FR 0
#define GAME_JWSH 0
#define GAME_LP2 0
#define GAME_DWG3 0
#define GAME_QT 0
#define GAME_VBFA 0
#define GAME_AFRO 0
#define GAME_DTR 1

// The title update build (CMake option DTR_TU1, tools/build.py --title-update) recompiles the
// disc's program with Title Update #1 applied, where nearly every function and value is somewhere
// else. The code keeps the disc's addresses: hooked functions are renamed here, everything else is
// given as DTR_ADDR(disc, title update). A new hook needs its line here, or it lands on another function.
#ifndef GAME_DTR_TU1
#define GAME_DTR_TU1 0
#endif
#if GAME_DTR_TU1
#define DTR_ADDR(disc, tu1) (tu1)
#define sub_822903D0 sub_82292DD0
#define __imp__sub_822903D0 __imp__sub_82292DD0
#define sub_82291740 sub_82294140
#define __imp__sub_82291740 __imp__sub_82294140
#define sub_82291828 sub_82294228
#define __imp__sub_82291828 __imp__sub_82294228
#define sub_822919F8 sub_822943F8
#define __imp__sub_822919F8 __imp__sub_822943F8
#define sub_82291BA0 sub_822945A0
#define __imp__sub_82291BA0 __imp__sub_822945A0
#define sub_82291DA0 sub_822947A0
#define __imp__sub_82291DA0 __imp__sub_822947A0
#define sub_822920F8 sub_82294AF8
#define __imp__sub_822920F8 __imp__sub_82294AF8
#define sub_8231CAB0 sub_8231F970
#define __imp__sub_8231CAB0 __imp__sub_8231F970
#define sub_8236E2B8 sub_82373B20
#define __imp__sub_8236E2B8 __imp__sub_82373B20
#define sub_8236E550 sub_82373DB8
#define __imp__sub_8236E550 __imp__sub_82373DB8
#define sub_82374438 sub_8237A2C0
#define __imp__sub_82374438 __imp__sub_8237A2C0
#define sub_82374FA0 sub_8237AE28
#define __imp__sub_82374FA0 __imp__sub_8237AE28
#define sub_82375AB8 sub_8237B940
#define __imp__sub_82375AB8 __imp__sub_8237B940
#define sub_82375C90 sub_8237BB18
#define __imp__sub_82375C90 __imp__sub_8237BB18
#define sub_82375F18 sub_8237BDA0
#define __imp__sub_82375F18 __imp__sub_8237BDA0
#define sub_82376110 sub_8237BF98
#define __imp__sub_82376110 __imp__sub_8237BF98
#define sub_82376618 sub_8237C4A0
#define __imp__sub_82376618 __imp__sub_8237C4A0
#define sub_8237A0E0 sub_823803B8
#define __imp__sub_8237A0E0 __imp__sub_823803B8
#define sub_8237A298 sub_82380570
#define __imp__sub_8237A298 __imp__sub_82380570
#define sub_8237A468 sub_82380740
#define __imp__sub_8237A468 __imp__sub_82380740
#define sub_8237A9F0 sub_82380CC8
#define __imp__sub_8237A9F0 __imp__sub_82380CC8
#define sub_8237AD08 sub_82380FE0
#define __imp__sub_8237AD08 __imp__sub_82380FE0
#define sub_8252E4C8 sub_8254DE48
#define __imp__sub_8252E4C8 __imp__sub_8254DE48
#define sub_82535F78 sub_82555C30
#define __imp__sub_82535F78 __imp__sub_82555C30
#define sub_82580AB8 sub_825A1820
#define __imp__sub_82580AB8 __imp__sub_825A1820
#define sub_825C9BA8 sub_825EC120
#define __imp__sub_825C9BA8 __imp__sub_825EC120
#define sub_825E0A28 sub_826043E0
#define __imp__sub_825E0A28 __imp__sub_826043E0
#define sub_825E4A30 sub_826088C8
#define __imp__sub_825E4A30 __imp__sub_826088C8
#define sub_82779D08 sub_8279FE88
#define __imp__sub_82779D08 __imp__sub_8279FE88
#define sub_8289AF80 sub_828C3088
#define __imp__sub_8289AF80 __imp__sub_828C3088
#define sub_828A4828 sub_828CC930
#define __imp__sub_828A4828 __imp__sub_828CC930
#define sub_8296AF00 sub_82992E30
#define __imp__sub_8296AF00 __imp__sub_82992E30
#else
#define DTR_ADDR(disc, tu1) (disc)
#endif
