// license:BSD-3-Clause
// copyright-holders:Gaz
#include "c54x_section_common.h"
namespace c54x_test {
// RPTB body with a one-word DELAY Smem that is not the block's last
// instruction (NSK-1/NSK-3/NSB-3/NSE-2 ROM4 TCH uploads run DELAY *AR4 and
// DELAY *AR5 inside b6d7..b6e7). Each pass copies Smem to Smem+1 and applies
// its own address modification once (SPRU172C DELAY; SPRU131G 6.11.2 places
// no restriction on DELAY inside a block). A final-position DELAY stays refused.
inline std::vector<clocked_register_case> section_cases()
{
	std::vector<clocked_register_case> cases;
	// Forms: *AR4, *AR4+, *AR4-, and direct DP offset 3 (DP 0xc0 -> 0x6003).
	for (unsigned count : {0U,1U,2U,7U}) for (unsigned form = 0; form < 4; ++form) for (bool lead : {false,true})
	for (bool delayed : {false,true})
	{
		u16 const mode = std::array<u16,4>{0x84,0x94,0x8c,0x03}[form];
		u16 const start_ar4 = form == 2 ? 0x6008 : 0x6000;
		// RPTB, or RPTBD with two NOP delay words (the uploads' form), then the
		// body [MAR *AR5+]; DELAY; NOP. The pmad names the body's last word.
		u16 const body = delayed ? 0x604 : 0x602, last = u16(body + (lead ? 2 : 1));
		std::vector<u16> program{u16(delayed ? 0xf272 : 0xf072),last};
		if (delayed) program.insert(program.end(),{0xf495,0xf495});
		if (lead) program.push_back(0x6d95);
		program.insert(program.end(),{u16(0x4d00 | mode),0xf495});
		auto initial = initial_case("block-body-delay",{0xf272});
		for (unsigned i = 0; i < program.size(); ++i) initial.program[i].value = program[i];
		// IDLE well after the block, clear of its exit (as block_delay_shift_store).
		initial.program[0x10].value = 0xf4e1;
		std::map<u16,u16> memory;
		for (u16 a = 0x5ff8; a < 0x6018; ++a) memory[a] = 0x1000 | (a & 0xff);
		for (auto const &[address,value] : memory) initial.data.push_back({address,value});
		initial.initial.insert(initial.initial.end(),{{r::STATE_BRC,count},{r::STATE_AR4,start_ar4},{r::STATE_AR5,0x7000},
			{r::STATE_ST0,0xc0},{r::STATE_ST1,0x800}});
		u16 ar4 = start_ar4;
		std::map<u16,u16> written;
		for (unsigned pass = 0; pass <= count; ++pass)
		{
			u16 const source = form == 3 ? 0x6003 : ar4;
			memory[source + 1] = memory[source];
			written[source + 1] = memory[source];
			if (form == 1) ++ar4;
			if (form == 2) --ar4;
		}
		u16 const end = 0x611;
		auto final = observation("delay-copies-each-pass",{{STATE_GENPC,end},{r::STATE_AR4,ar4},
			{r::STATE_AR5,u16(0x7000 + (lead ? count + 1 : 0))},{r::STATE_BRC,0},{r::STATE_RSA,body},
			{r::STATE_REA,last},{r::STATE_ST0,0xc0}});
		for (auto const &[address,value] : written) final.expected_data.push_back({address,value});
		unsigned const finish = 64 + 6 * (count + 1);
		clocked_register_case c{{{0,std::move(initial)},{finish,std::move(final)}},4 + count,finish};
		cases.push_back(std::move(c));
	}
	return cases;
}
}
