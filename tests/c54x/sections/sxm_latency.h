// license:BSD-3-Clause
// copyright-holders:Gaz
#include "c54x_section_common.h"
namespace c54x_test {
// SPRU131G table 7-20: an instruction affected by SXM sees a new value one
// instruction late, whichever listed writer changed ST1. A long-offset operand
// (example 7-50) and the unlisted STM have no latency.
// The core stops on the listed POPD, MVDM and MVKD to ST1, so those
// are not here.
inline std::vector<clocked_register_case> section_cases()
{
	std::vector<clocked_register_case> cases;
	constexpr u64 MASK = 0xffffffffffULL, A = 0xff80000002ULL;
	struct writer { char const *name; std::vector<u16> set, clear; bool immediate; };
	struct consumer { char const *name; std::vector<u16> words; bool long_offset; };
	for (bool sign : {false,true}) for (unsigned gap = 0; gap < 2; ++gap) {
		u16 const next = 0x0800 | (sign ? 0x100 : 0), previous = next ^ 0x100;
		writer const writers[]{
			{"SSBX-RSBX",{0xf7b8},{0xf6b8},false}, {"STLM",{0x8907},{0x8907},false},
			{"STL",{0x8107},{0x8107},false}, {"ORM-ANDM",{0x6907,0x0100},{0x6807,0xfeff},false},
			{"POPM",{0x8a07},{0x8a07},false},
			{"STM",{0x7707,next},{0x7707,next},true}};
		consumer const consumers[]{
			{"LD",{0x1182},false}, {"LD-16",{0x4582},false}, {"ADD",{0x0182},false}, {"LD-TS",{0x1582},false},
			{"DLD",{0x5782},false}, {"DADD",{0x5182},false}, {"ADD-dual",{0xa100},false}, {"LD-Xmem-shift",{0x9500},false},
			{"SFTA",{0xf57f},false}, {"ADD-accumulator",{0xf51f},false}, {"LD-accumulator",{0xf55f},false},
			{"ADD-literal",{0xf300,0x8000},false}, {"ADD-Smem-shift",{0x6f82,0x0f00},false}, {"POLY",{0x3682},false},
			{"LMS",{0xe100},false}, {"STH-saturated",{0x8283,0xf495,0xf495,0x1283},false},
			{"LD-long-offset",{0x11e2,0},true}, {"ADD-long-offset",{0x01e2,0},true}, {"ADDM",{0x6b82,0},false}};
		for (auto const &w : writers) for (unsigned index = 0; index < std::size(consumers); ++index) {
			auto const &use = consumers[index];
			bool const seen = gap || use.long_offset || w.immediate ? sign : !sign;
			u64 const B = next, word = seen ? MASK - 0x7fff : 0x8000, half = seen ? 0xffc0000001ULL : 0x7fc0000001ULL;
			u64 a = A, b = B;
			switch (index) {
			case 0: case 3: case 7: case 16: b = word; break;
			case 1: b = (word << 16) & MASK; break;
			case 2: case 11: case 12: case 17: b = (B + word) & MASK; break;
			case 4: b = seen ? 0xff80000001ULL : 0x80000001ULL; break;
			case 5: b = seen ? 0xff00000003ULL : 3; break;
			case 6: b = seen ? 0xff00000000ULL : 0x100000000ULL; break;
			case 8: case 10: b = half; break;
			case 9: b = (B + half) & MASK; break;
			case 13: a = 0; b = (word << 16) & MASK; break;
			case 14: a = seen ? 0xff00008002ULL : 0x8002; b = B + 0x40000000; break;
			case 15: a = seen ? 0x8000 : 0xffff; break;
			}
			std::vector<u16> program = sign ? w.set : w.clear;
			if (gap) program.push_back(0xf495);
			program.insert(program.end(), use.words.begin(), use.words.end());
			program.push_back(0xf4e1);
			auto initial = initial_case(use.name, {program[0]});
			for (unsigned i = 0; i < program.size(); ++i) initial.program.at(i).value = program[i];
			initial.data = {{0x1000,next},{0x1002,0x8000},{0x1003,1},{0x1008,next}};
			initial.initial.insert(initial.initial.end(), {{STATE_GENPC,0x600},{r::STATE_ST0,0},{r::STATE_ST1,previous},
				{r::STATE_PMST,index == 15 ? 1U : 0U},{r::STATE_SP,0x1000},{r::STATE_T,0},{r::STATE_AR2,0x1002},{r::STATE_AR3,0x1010},
				{r::STATE_A,A},{r::STATE_B,B}});
			auto final = observation(w.name,{{r::STATE_ST1,next},{r::STATE_A,a},{r::STATE_B,b}});
			// ADDM #0 overflows only when its 8000h operand is taken as unsigned.
			if (index == 18) final.expected.push_back({r::STATE_ST0,seen ? 0U : 0x400U});
			cases.push_back({{{0,std::move(initial)},{40,std::move(final)}},gap ? 5U : 6U,40});
		}
	}
	return cases;
}
}
