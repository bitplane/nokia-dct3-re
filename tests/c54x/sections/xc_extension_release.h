// license:BSD-3-Clause
// copyright-holders:Gaz
#include "c54x_section_common.h"
namespace c54x_test {
// SPRU131G 6.10: XC 2 defers interrupts across the two following words only.
// Every two-word follower must release that hold when it retires.
inline std::vector<clocked_register_case> section_cases()
{
	std::vector<clocked_register_case> cases;
	// ADD #lk,A (control), MVPD pmad,Smem, RPT #lk, RPTZ A,#lk, RPTZ B,#lk.
	u16 const followers[][2] = {{0xf000,1},{0x7c61,0x700},{0xf070,2},{0xf071,2},{0xf171,2}};
	for (auto const &follower : followers)
		for (bool const nmi : {false,true}) {
			u16 const vector = nmi ? 4 : 0x48;
			auto initial = initial_case("XC-two-word-follower-releases-interrupts",{0xff00,follower[0],follower[1]});
			initial.program.push_back({0x614,0xf4e1});
			initial.program.push_back({0x700,0x1234});
			initial.program.insert(initial.program.end(),{{vector,0xe907},{vector+1U,0xf4eb}});
			initial.initial.insert(initial.initial.end(),{{r::STATE_ST0,0},{r::STATE_ST1,0},{r::STATE_IMR,4}});
			clocked_register_case c{{{0,std::move(initial)},{1,observation("XC-follower-running",{})},
				{64,observation("interrupt-taken-and-returned",{{r::STATE_B,7},{r::STATE_SP,0x1000},{r::STATE_IFR,0}})}},3,64};
			int const line = nmi ? INPUT_LINE_NMI : 2;
			c.program_events = {{false,0x600,0xff00,0,false},{false,vector,0xe907,0,false}};
			c.program_events.front().raise_input = line;
			c.irqs = {{line,0,~0U,0}};
			cases.push_back(std::move(c));
		}
	return cases;
}
}
