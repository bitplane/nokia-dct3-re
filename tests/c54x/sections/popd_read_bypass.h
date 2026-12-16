// license:BSD-3-Clause
// copyright-holders:Gaz
#include "c54x_section_common.h"
namespace c54x_test {
// SPRU131G 7.3.2: a same-location on-chip read bypasses a pending write.
// POPD's memory destination is written in Execute like any store, so an
// adjacent consumer reads the popped word, not the RAM word it replaces.
// The 3310 DSP's stealing-flag weighting is POPD *AR4; MPYA *AR4.
inline std::vector<clocked_register_case> section_cases()
{
	std::vector<clocked_register_case> cases;
	for (unsigned layout = 0; layout < 3; ++layout) for (unsigned pattern = 0; pattern < 2; ++pattern) {
		bool const gap = layout == 1, other = layout == 2;
		u16 const popped = pattern ? 0xfff9 : 0x0003, stale = pattern ? 0xfff7 : 0x0005, neighbour = 0x0007;
		s32 const multiplier = pattern ? 0x16c0 : 2;
		std::vector<u16> words{0x8b84};
		if (gap) words.push_back(0xf495);
		words.push_back(other ? 0x3185 : 0x3184);
		words.push_back(0xf4e1);
		auto initial = initial_case("POPD-then-same-address-MPYA", {words[0]});
		for (unsigned i = 1; i != words.size(); ++i) initial.program.at(i).value = words[i];
		initial.initial.insert(initial.initial.end(), {{r::STATE_SP,0x3000}, {r::STATE_AR4,0x4000},
			{r::STATE_AR5,0x4001}, {r::STATE_A,u64(u32(multiplier) << 16)}});
		initial.data = {{0x3000,popped}, {0x4000,stale}, {0x4001,neighbour}};
		u16 const operand = other ? neighbour : popped;
		u64 const product = u64(s64(s16(operand)) * multiplier) & 0xffffffffffULL;
		auto final = observation("popped-word-reaches-adjacent-reader",
			{{r::STATE_B,product}, {r::STATE_T,operand}, {r::STATE_SP,0x3001}},
			{{0x4000,popped}, {0x4001,neighbour}});
		cases.push_back(clocked_register_case{{{0,std::move(initial)}, {16,std::move(final)}}, 6, 16});
	}
	return cases;
}
}
