// license:BSD-3-Clause
// copyright-holders:Gaz
#include "c54x_section_common.h"
namespace c54x_test {
// RPT #k; LD #lk,SHFT,dst (NSB-3/NSK-3 ROM4 uploads use RPT #19 as a delay).
// SPRU131G's single-cycle repeat table omits LD #lk, so each later iteration
// keeps two clocks; every iteration reloads the retained literal under SXM.
inline std::vector<clocked_register_case> section_cases()
{
	std::vector<clocked_register_case> cases;
	for (unsigned count : {0U,1U,19U,255U}) for (unsigned shift : {0U,4U,15U}) for (bool sxm : {false,true})
	for (bool dst_b : {false,true}) for (u16 literal : {u16(0x06a0),u16(0x8000)})
	{
		u16 const opcode = 0xf020 | (dst_b ? 0x100 : 0) | shift;
		auto initial = initial_case("repeated-long-immediate-load", {u16(0xec00 | count),opcode,literal,0xf4e1});
		u64 const other = 0x12345678ULL, prior = 0xff00aa5511ULL;
		initial.initial.insert(initial.initial.end(),{{r::STATE_A,dst_b ? other : prior},{r::STATE_B,dst_b ? prior : other},
			{r::STATE_ST0,0},{r::STATE_ST1,sxm ? 0x100U : 0U}});
		u64 const extended = sxm && (literal & 0x8000) ? 0xffffff0000ULL | literal : literal;
		u64 const loaded = (extended << shift) & 0xffffffffffULL;
		auto final = observation("repeat-reloads-retained-literal",{{STATE_GENPC,0x604},{r::STATE_RC,0},
			{r::STATE_A,dst_b ? other : loaded},{r::STATE_B,dst_b ? loaded : other}});
		unsigned const finish = 40 + 2 * count;
		clocked_register_case c{{{0,std::move(initial)},{finish,std::move(final)}},count > 1 ? 9 + count : 3,finish};
		for (unsigned i = 1; i <= count; ++i)
			c.states.insert(c.states.end()-1,{8 + 2*i,observation("two-clocks-per-later-iteration",{{r::STATE_RC,count-i}})});
		c.forbid_data_access = true;
		// The literal is fetched once: a later program write must not reach the repeat.
		clocked_register_action poison{};poison.tick=5;poison.program={{0x602,0xdead}};c.actions.push_back(poison);
		cases.push_back(std::move(c));
	}
	return cases;
}
}
