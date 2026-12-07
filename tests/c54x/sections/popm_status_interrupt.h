// license:BSD-3-Clause
// copyright-holders:Gaz
#include "c54x_section_common.h"
namespace c54x_test {
inline std::vector<clocked_register_case> section_cases()
{
	// A foreground POPM ST1 decoded before an accepted INTR executes ahead of
	// it (SPRU131G 7.2), so the ISR always samples the INTM that INTR set,
	// whichever clock the request arrives on. The ROM6 8210 lab call reached
	// its per-sample earpiece filter with INTM clear when this write landed
	// during entry, and the filter ran its 160-sample frame form instead.
	std::vector<clocked_register_case> cases;
	for (unsigned arrival = 2; arrival != 14; ++arrival) {
		auto initial = initial_case("foreground-POPM-ST1-cannot-undo-INTR-INTM",{0x4a07});
		initial.program.clear();
		u16 const code[] = {0x4a07,0xf495,0xf495,0x8a07};
		for (unsigned i = 0; i != 64; ++i) initial.program.push_back({0x600+i,u16(i < 4 ? code[i] : 0xf4e1)});
		initial.program.insert(initial.program.end(),{{0x40,0x4907},{0x41,0xf4eb}}); // LDM ST1,B; RETE
		initial.initial.insert(initial.initial.end(),{{STATE_GENPC,0x600},{r::STATE_PMST,0},{r::STATE_ST0,0},
			{r::STATE_ST1,0},{r::STATE_IMR,1},{r::STATE_SP,0x1000},{r::STATE_B,0x1234}});
		clocked_register_case c{{{0,std::move(initial)},{1,observation("POPM-ST1-transaction-running",{})},
			{64,observation("ISR-sampled-INTM-and-foreground-restored-ST1",{{r::STATE_B,0x800},{r::STATE_ST1,0},
				{r::STATE_SP,0x1000},{r::STATE_IFR,0}})}},std::array<unsigned,3>{5,9,14}[arrival%3],64};
		c.actions = {{arrival,{},false,{},{{0,ASSERT_LINE}}},{arrival+1,{},false,{},{{0,CLEAR_LINE}}}};
		c.irqs = {{0,0,~0U,0}};
		c.reset_cpu_before_case = true; // each arrival starts from the same cold pipeline
		cases.push_back(std::move(c));
	}
	return cases;
}
}
