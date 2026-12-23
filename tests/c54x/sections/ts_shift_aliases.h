// license:BSD-3-Clause
// copyright-holders:Gaz
#include "c54x_section_common.h"
namespace c54x_test {
// TI leaves T(5-0) codes 32..47 undefined. One inferred policy covers every TS
// instruction: the code sixteen above, as ROM4 Pow2 requires of NORM.
inline std::vector<clocked_register_case> section_cases()
{
	std::vector<clocked_register_case> cases;
	constexpr s64 before = 0x12345;
	for (unsigned code = 32; code < 48; ++code) for (unsigned form = 0; form < 4; ++form)
	for (bool sign : {false,true}) for (u16 word : {u16(0x8001),u16(0x7ffe)}) {
		s64 const divisor = s64(1) << (48 - code), value = sign ? s64(s16(word)) : s64(word);
		s64 const shifted = value >= 0 ? value / divisor : -((-value + divisor - 1) / divisor);
		s64 const result = form == 0 ? before + shifted : form == 1 ? before - shifted : shifted;
		// ADD/SUB/LD *AR2,TS,B and NORM A,B.
		auto initial = initial_case("TS-code-alias",{std::array<u16,4>{0x0582,0x0d82,0x1582,0xf58f}[form],0xf4e1});
		initial.data = {{0x1002,word}};
		initial.initial.insert(initial.initial.end(), {{r::STATE_ST1,0x800U | (sign ? 0x100 : 0)},{r::STATE_T,code},
			{r::STATE_AR2,0x1002},{r::STATE_A,u64(value) & 0xffffffffffULL},{r::STATE_B,u64(before)}});
		cases.push_back({{{0,std::move(initial)},{32,observation("aliased-shift",
			{{r::STATE_B,u64(result) & 0xffffffffffULL},{r::STATE_T,code}})}},5,32});
	}
	return cases;
}
}
