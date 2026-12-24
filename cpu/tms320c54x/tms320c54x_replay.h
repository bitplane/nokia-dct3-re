// license:BSD-3-Clause
// copyright-holders:Gaz
// Recorded-span replay: structures and handlers. Included by tms320c54x.cpp only.
//
// The pipeline model decides, clock by clock, which instruction is in which
// stage. From the same control state and program words it always decides the
// same way, so record those decisions once and afterwards do only the data
// work: addresses, reads and Execute, in the model's own order.
#ifndef MAME_CPU_TMS320C54X_REPLAY_H
#define MAME_CPU_TMS320C54X_REPLAY_H

struct tms320c54x_device::replay_op
{
	void (*fn)(tms320c54x_device &, replay_op const &);
	stage_slot *s;      // the instruction acted on
	stage_slot *older;  // the one in Execute on this clock, for the read bypass
	u16 word;
	u16 aux;
	u32 clock;          // a bail-out stops at the end of this one
};

// The model's state at the two points where its clock hands over: after
// Decode, and after everything but Prefetch.
struct tms320c54x_device::replay_frame
{
	std::array<u8, REPLAY_CONTROL> control;
	bool xc_active; u8 xc_skip; u32 xc_end;
	std::array<stage_slot, 6> slots;
	tms320c54x_state::pending_holds hold;
	u64 gates; u32 remaining; u16 st1, brc, rsa, rea, pc; u8 xpc; bool bubble, valid;
};

struct tms320c54x_device::replay_clock // one recorded clock
{
	tms320c54x_state state;
	std::array<replay_frame, 2> frame; // not valid if the clock was held
};

enum : u8 { RC_FAST, RC_DATA, RC_STEP, RC_WAIT }; // own handlers, the model's data stages, the whole model, an I/O wait state

// What a data clock needs, kept together: the control state Decode left, and
// what the stages must leave for the recording to go on.
struct tms320c54x_device::replay_data
{
	u64 gates;
	std::array<s16, 4> source;
	tms320c54x_state::pending_holds hold;
	u32 xc_end, xc_end_after;
	u16 control, control_after; // indexes into the span's controls
	u16 st1, rsa, rea, pc;
	std::array<s16, 2> front;   // Prefetch and Fetch before Prefetch acted: indexes into images
	u16 op;
	u8 xpc, brc, remaining, valid, valid_after, xc_skip, xc_skip_after;
	bool xc_active, xc_active_after, block_active, prefetched_end, after_fast, executed, bubble;
};

// What the pipeline holds at the end of one recorded clock.
struct tms320c54x_device::replay_exit
{
	std::array<replay_span *, 2> follow{}; // what came next after stopping here
	u32 ops;                              // ops up to the end of this clock
	u32 execute;                          // address of the word in Execute
	u32 xc_end, remaining;
	tms320c54x_state::pending_holds hold;
	std::array<s16, 6> source;            // each stage's index into slots, or -1:
	std::array<s16, 6> image;             // then its index into images
	u16 control;                          // index into controls
	u16 execute_word, st1, brc, rsa, rea, pc, op, issue_remaining;
	u8 kind, xpc, xc_skip;
	bool xc_active, block_active, executed, execute_valid;
};

struct tms320c54x_device::replay_span
{
	// The key: a span starts only from this state.
	u64 hash = 0;
	u16 st1, pmst, rsa, rea;
	u8 remaining, brc, xc_skip = 0;
	bool xc_active = false;
	u32 xc_end = 0;
	std::array<u8, REPLAY_CONTROL> control;
	std::array<stage_slot, 6> entry;
	std::unique_ptr<replay_span> next;    // in the same bucket

	std::vector<replay_op> before;        // decisions the first clock takes at once
	std::vector<replay_op> ops;
	std::vector<replay_exit> clocks;      // empty if the recording was too short to use
	std::vector<replay_data> data;
	std::vector<stage_slot> slots;        // the instructions in flight, updated as they run
	std::vector<stage_slot> templates;    // the same as Decode left them
	std::vector<stage_slot> images;       // stages the replay does not run
	std::vector<std::array<u8, REPLAY_CONTROL>> controls;

	// The program words fetched, compared before each use
	struct run { u32 first; std::vector<u16> words; u16 const *base = nullptr; u32 generation = 0; bool rom = false; };
	std::vector<run> program;
	u16 low = 0xffff, high = 0;           // their range, for self-modification
	u32 rom_generation = 0;               // all of the program was unwritable and unchanged
};

struct tms320c54x_device::replay_state
{
	static constexpr unsigned SIZE = 65536;
	static constexpr size_t MAX_BYTES = 128 << 20; // bounds what the recordings can take
	static constexpr unsigned MAX_VARIANTS = 4;    // recordings that differ only in how their first clock decides
	static constexpr unsigned WARM = 2000;         // passes before a place is worth recording
	std::array<std::unique_ptr<replay_span>, SIZE> table;
	size_t bytes = 0;

	// Where to look for a span
	std::array<u16, SIZE> heat{};
	std::array<bool, SIZE> useless{};
	std::array<u8, SIZE> shorts{};
	unsigned clean = 0; // clocks since Decode last held a word replay cannot take
	u32 last = 0;
	bool resumed = false;
	replay_exit *from = nullptr; // where the last replay stopped, at from_cycle
	u64 from_cycle = 0;

	// Recording in progress
	std::unique_ptr<replay_span> rec;
	std::vector<replay_clock> states;
	std::array<replay_frame, 2> capture;
	u64 cycle = 0;
	unsigned rec_index = 0, plain = 0;
	bool known = false, remaining_known = false; // counts loaded from literals
	unsigned brc_base = 0, remaining_base = 0;

	// Replay in progress
	replay_span *span = nullptr;
	u32 end = 0, stop = 0; // replay stops at this op, after this clock; bail-outs lower both
	u64 base = 0;
	int icount = 0, slice = 0;
	replay_exit const *previous = nullptr;
	replay_span *previous_span = nullptr;
	bool live = false;     // the model has finished the clock: nothing to restore
	bool late_move = false, accept = false;

	// Check mode: the replay's result, compared once the model has caught up
	bool check = false;
	u64 until = 0;
	tms320c54x_state expected, before;
	std::vector<std::pair<u16, u16>> undo, memory;
	replay_exit *check_from = nullptr;
	replay_span *check_span = nullptr;
	unsigned check_clocks = 0;
	int limit = std::numeric_limits<int>::max(); // clocks the next replay may run
	u64 touched = 0;                            // the clock that reached the board, or 0

	// Reported at the end
	u64 clocks = 0, stepped = 0, spans = 0, recorded = 0, checked = 0;
};

namespace {
constexpr bool replay_no_status1(u16 w) // does not write ST1 (SXM, ASM, INTM, modes)
{
	return !((w & 0xfef0) == 0xf6b0 || (w & 0xff00) == 0x3200 || (w & 0xffe0) == 0xed00);
}
enum : u8 { RA_NONE, RA_SMEM, RA_SMEM2, RA_ABS_IMM, RA_ABS_OP, RA_LONG_IMM, RA_LONG_OP, RA_DUAL, RA_PARALLEL, RA_XMEM, RA_STM, RA_STLM, RA_MMR, RA_MAR, RA_LONG_MAR, RA_CMPR, RA_BANZ, RA_BRANCH, RA_MVDM, RA_MOVE, RA_POPM, RA_RET, RA_CALL, RA_XC, RA_FRAME, RA_MVMM, RA_PSHD, RA_BRC, RA_RPTB };
enum : u16 { RR_NONE = 0, RR_STORE = 1, RR_XSTORE = 2, RR_MEM = 4, RR_DUAL = 8, RR_PARALLEL = 16, RR_PAIR = 32, RR_T = 64, RR_PUSH = 128, RR_POP = 256, RR_COPY = 512, RR_CMPS = 1024, RR_MVDD = 2048, RR_COND = 4096, RR_RET = 8192, RR_DST = 16384, RR_PSHD = 32768 };
struct replay_kind { bool ok = false; u8 access = RA_NONE; unsigned read = 0; bool late_slot_t = false, late_t = false, late_operand_t = false, late_load_t = false, status = false, circular = false, store = false, guard = false, whole = false; };

replay_kind replay_classify(u16 w, u16 immediate)
{
	replay_kind k;
	u8 const m = u8(w);
	auto const smem = [&] (u8 absolute, u8 offset, bool pair = false) {
		k.access = m == 0xf8 ? absolute : m >= 0xe0 ? offset : pair ? RA_SMEM2 : RA_SMEM;
		k.status = m < 0x80;
		k.circular = (m >= 0xc0 && m < 0xe0) || (m >= 0xf0 && m < 0xf8);
	};
	if (!replay_no_status1(w)) return k;
	bool const mmr = (m >= 0x10 && m <= 0x17) || m == 0x19 || m == 0x0e; // ARx, BK and T
	if (staged_direct_push(w)) { k.ok = k.whole = k.store = m < 0x20 || (m >= 0x60 && m < 0x80); k.read = RR_PUSH; return k; }
	if ((w & 0xff00) == 0x8a00)
	{
		// Status and loop registers change what the pipeline decides.
		k.ok = k.whole = m == 0x06 || (m >= 0x08 && m <= 0x17) || m == 0x19; k.access = RA_POPM; k.read = RR_POP;
		return k;
	}
	if (w == 0xf074 || w == 0xf274) { k.ok = k.whole = true; k.access = RA_CALL; return k; }
	if (w == 0xfc00 || w == 0xfe00) { k.ok = k.whole = true; k.access = RA_RET; k.read = RR_RET; return k; }
	if (staged_xc(w)) { k.ok = k.whole = (w & 0xfe) != 2; k.access = RA_XC; return k; }
	if (staged_port_read(w) || staged_port_write(w))
	{
		smem(RA_ABS_OP, RA_LONG_OP); k.ok = k.whole = true; k.store = staged_port_read(w); k.read = RR_MEM;
		return k;
	}
	if (staged_cmps(w)) { smem(RA_NONE, RA_NONE); k.ok = k.whole = k.store = true; k.read = RR_CMPS; return k; }
	if (staged_mvdd(w)) { k.ok = k.whole = k.store = true; k.access = RA_PARALLEL; k.read = RR_MVDD; k.circular = (w & 0xc0) == 0xc0 || (w & 0x0c) == 0x0c; return k; }
	if (staged_conditional_store(w)) { k.ok = k.whole = k.store = true; k.access = RA_XMEM; k.read = RR_COND; k.circular = (w & 0xc0) == 0xc0; return k; }
	if (staged_dst(w)) { smem(RA_ABS_IMM, RA_LONG_IMM, true); k.ok = k.whole = k.store = true; k.read = RR_DST; return k; }
	if (staged_data_copy(w))
	{
		if (immediate < 0x60) return k;
		if (staged_direct_mvdm(w)) { k.ok = k.whole = mmr; k.access = RA_MVDM; k.read = RR_COPY; }
		else if ((w & 0xff00) == 0x7000) { smem(RA_ABS_OP, RA_LONG_OP); k.ok = k.whole = k.store = true; k.read = RR_COPY; }
		return k;
	}
	if (staged_move(w))
	{
		if (immediate < 0x60 && !(immediate >= 0x10 && immediate <= 0x17) && immediate != 0x19) return k;
		if (staged_direct_mvmd(w)) k.ok = m >= 0x10 && m <= 0x17;
		else if ((w & 0xff00) == 0x7100) { smem(RA_ABS_OP, RA_LONG_OP); k.ok = true; }
		k.whole = k.ok; k.access = RA_MOVE;
		return k;
	}
	if ((w & 0xff00) == 0xee00) { k.ok = k.whole = true; k.access = RA_FRAME; return k; }
	if (staged_mmr_move(w)) { k.ok = k.whole = (w & 15) <= 8 && ((w >> 4) & 15) <= 8; k.access = RA_MVMM; return k; }
	if (w == 0x4bf8) { k.ok = k.whole = k.store = immediate >= 0x60; k.access = RA_PSHD; k.read = RR_PSHD; return k; }
	if (w == 0x8bf8) { k.ok = k.whole = k.store = immediate >= 0x60; k.access = RA_ABS_IMM; k.read = RR_POP; return k; }
	if (w == 0x771a) { k.ok = k.whole = true; k.access = RA_BRC; return k; }
	if (staged_short_repeat(w) || staged_immediate_repeat(w)) { k.ok = k.whole = true; return k; }
	if (staged_block_repeat(w)) { k.ok = k.whole = true; k.access = RA_RPTB; return k; }
	if ((w & 0xff00) == 0x7600)
	{
		k.access = m == 0xf8 ? RA_ABS_OP : m >= 0x90 ? RA_SMEM : RA_NONE; k.store = k.whole = true;
		k.ok = m == 0xf8 || (m >= 0x80 && m < 0x98);
		return k;
	}
	if (staged_program_coefficient(w) || staged_memory_dp(w)) return k;
	if (staged_dual_multiply(w) || staged_lms(w) || staged_load_mac(w) || staged_dual_arithmetic(w) || staged_distance(w))
	{
		k.ok = true; k.access = RA_DUAL; k.read = RR_DUAL; k.circular = (w & 0xc0) == 0xc0 || (w & 0x0c) == 0x0c;
		k.late_load_t = staged_load_mac(w); k.late_t = staged_dual_multiply(w);
		return k;
	}
	if (staged_parallel_alu(w) || staged_parallel_product(w) || staged_parallel_load(w))
	{
		k.ok = true; k.access = RA_PARALLEL; k.read = RR_PARALLEL; k.store = true; k.circular = (w & 0xc0) == 0xc0 || (w & 0x0c) == 0x0c;
		k.late_slot_t = staged_parallel_product(w); k.late_t = staged_parallel_load(w) && (w & 0xfd00) == 0xe400;
		return k;
	}
	if (staged_xmem_store(w)) { k.ok = k.store = true; k.read = RR_XSTORE; k.circular = (w & 0xc0) == 0xc0; return k; }
	if (staged_xmem_load(w) || staged_xmem_arithmetic(w) || staged_xmem_bit(w)) { k.ok = true; k.access = RA_XMEM; k.read = RR_MEM; k.circular = (w & 0xc0) == 0xc0; return k; }
	if (staged_store(w))
	{
		if ((w & 0xfe00) == 0x8c00 && m == 0xf8) return k;
		k.ok = k.store = true; k.read = RR_STORE; k.status = m < 0x80; k.circular = (m >= 0xc0 && m < 0xe0) || (m >= 0xf0 && m < 0xf8);
		return k;
	}
	if (staged_smem_arithmetic(w) || staged_smem_special(w))
	{
		smem(RA_ABS_IMM, RA_LONG_IMM); k.ok = true;
		k.read = RR_MEM | (staged_bitt(w) || staged_ts_arithmetic(w) ? RR_T : 0);
		if (staged_smem_special(w))
		{
			k.late_slot_t = (w & 0xf000) == 0x2000 || staged_poly(w);
			k.late_t = (w & 0xfe00) == 0x2600 || ((w & 0xf000) != 0x2000 && !staged_poly(w) && !staged_bitt(w));
		}
		return k;
	}
	if (staged_bitfield(w)) { smem(RA_ABS_OP, RA_LONG_OP); k.ok = true; k.read = RR_MEM; return k; }
	if (staged_shifted_smem(w))
	{
		k.ok = true;
		if (staged_shifted_memory_store(w, immediate)) { if (m >= 0xe0) k.ok = false; k.store = true; k.read = RR_STORE; k.status = m < 0x80; k.circular = m >= 0xc0; return k; }
		smem(RA_ABS_OP, RA_LONG_OP); k.read = RR_MEM; return k;
	}
	if (staged_memory_load(w)) { smem(RA_ABS_IMM, RA_LONG_IMM); k.ok = true; k.read = RR_MEM | ((w & 0xfe00) == 0x1400 ? RR_T : 0); return k; }
	if (staged_memory_logic(w)) { smem(RA_ABS_IMM, RA_LONG_IMM); k.ok = true; k.read = RR_MEM; return k; }
	if (staged_rmw(w) && m < 0xe0) { smem(RA_ABS_OP, RA_LONG_OP); k.ok = k.store = true; k.read = RR_MEM; return k; }
	if (staged_dld(w) || staged_long_arithmetic(w)) { smem(RA_ABS_IMM, RA_LONG_IMM, true); k.ok = true; k.read = RR_PAIR; return k; }
	if (staged_mmr_load(w) && m >= 0x10 && m <= 0x17) { k.ok = true; k.access = RA_MMR; k.read = 0; return k; }
	if ((w & 0xff00) == 0x7700 && ((m >= 0x10 && m <= 0x17) || m == 0x19 || m == 0x0e)) { k.ok = true; k.access = RA_STM; return k; }
	if (staged_accumulator_mmr_store(w) && ((m >= 0x10 && m <= 0x17) || m == 0x19 || m == 0x0e)) { k.ok = true; k.access = RA_STLM; return k; }
	if (staged_mar(w)) { k.ok = true; k.circular = true; k.access = staged_long_mar(w) ? RA_LONG_MAR : RA_MAR; return k; }
	if (staged_norm(w)) { k.ok = true; k.read = RR_T; return k; }
	if ((w & 0xfcf8) == 0xf4a8) { k.ok = true; k.access = RA_CMPR; return k; }
	if ((w & 0xfeff) == 0xf066 || (w & 0xfcff) == 0xf067) return k;
	if (register_product_form(w)) { k.ok = true; k.late_operand_t = true; return k; }
	if (w == 0xf273 || w == 0xf073) { k.ok = true; k.access = RA_BRANCH; return k; }
	if (staged_banz(w) && !staged_extended_banz(w)) { k.ok = k.guard = true; k.access = RA_BANZ; k.circular = true; return k; }
	if (staged_conditional_branch(w) && !staged_conditional_call(w) && !staged_bio_branch(w) && (w & 0xfde7) != 0xf860) { k.ok = k.guard = true; k.access = RA_BRANCH; return k; }
	if ((w & 0xfcf0) == 0xf4b0) { k.ok = !BIT(w, 9); return k; }
	u8 const h = w >> 8;
	if (w == 0xf495 || h == 0xe8 || h == 0xe9 || (w & 0xfe00) == 0xea00 || (h >= 0xf0 && h < 0xf4 && staged_immediate_alu(w)) || (h >= 0xf0 && h < 0xf4 && staged_accumulator_logic(w)) ||
		staged_minmax(w) || (w & 0xfeff) == 0xf48d || staged_immediate_multiply(w)) k.ok = !staged_memory_immediate_multiply(w);
	else if (h >= 0xf4 && h < 0xf8 && execute_entry_table[w] >= 74) k.ok = true;
	else if (h >= 0xf0 && h < 0xf4 && execute_entry_table[w] >= 59 && !staged_immediate_repeat(w) && !staged_block_repeat(w)) k.ok = true;
	return k;
}
}

namespace {
// Repeats, Idle, software interrupts and program writes stay with the model.
inline const std::array<bool, 65536> replay_never = [] { std::array<bool, 65536> t{};
	for (unsigned w = 0; w < t.size(); ++w) t[w] = staged_memory_repeat(w) || staged_idle(w) || staged_software_intr(w) || staged_write_a(w) || staged_data_to_program(w);
	return t; }();
}

// Handlers. Compatibility mode is off in every span, so ARx is named directly.
struct tms320c54x_device::replay_ops
{
	using D = tms320c54x_device;
	using O = replay_op;
	static void bail(D &d, O const &o) { replay_state &r = *d.m_replay; if (o.clock < r.stop) { r.stop = o.clock; r.end = o.clock ? r.span->clocks[o.clock - 1].ops : 0; } }
	static void mapped(D &d, O const &o, u16 a) { if (a < 0x60) bail(d, o); }

	static void sample_status(D &d, O const &o) { o.s->direct_status = (d.m_st0 & 0x1ff) | (d.m_st1 & 0x4000); }
	static void const_status(D &d, O const &o) { o.s->direct_status = o.aux | (d.m_st1 & 0x4000); }
	static void sample_bk(D &d, O const &o) { o.s->bk = d.m_bk; }

	static void circular(D &d, unsigned ar, s16 step, u16 bk)
	{
		if (!bk) { d.m_ar[ar] += step; return; }
		u32 const mask = bk >= 0x8000 ? 0xffff : (1U << (32 - std::countl_zero(u32(bk)))) - 1;
		u16 const base = d.m_ar[ar] & ~mask;
		s32 index = s32(d.m_ar[ar] & mask) + step;
		while (index >= bk) index -= bk;
		while (index < 0) index += bk;
		d.m_ar[ar] = base | u16(index);
	}
	static void modify(D &d, O const &o, u8 mode, s16 step)
	{
		u16 &ar = d.m_ar[mode & 7];
		switch ((mode >> 3) & 15)
		{
		case 1: ar -= step; break;
		case 2: case 3: ar += step; break;
		case 4: ar = reverse_carry_index(ar, d.m_ar[0], true); break;
		case 5: ar -= d.m_ar[0]; break;
		case 6: ar += d.m_ar[0]; break;
		case 7: ar = reverse_carry_index(ar, d.m_ar[0], false); break;
		case 8: circular(d, mode & 7, -step, o.s->bk); break;
		case 9: circular(d, mode & 7, -s16(d.m_ar[0]), o.s->bk); break;
		case 10: circular(d, mode & 7, step, o.s->bk); break;
		case 11: circular(d, mode & 7, s16(d.m_ar[0]), o.s->bk); break;
		default: break;
		}
	}
	static void dual(D &d, O const &o, u8 operand)
	{
		unsigned const ar = 2 + (operand & 3);
		switch ((operand >> 2) & 3)
		{
		case 1: --d.m_ar[ar]; break;
		case 2: ++d.m_ar[ar]; break;
		case 3: circular(d, ar, s16(d.m_ar[0]), o.s->bk); break;
		default: break;
		}
	}
	static u16 long_offset(D &d, O const &o, u8 mode, s16 offset)
	{
		unsigned const ar = mode & 7;
		if ((mode & 0x78) == 0x70) { circular(d, ar, offset, o.s->bk); return d.m_ar[ar]; }
		u16 const address = d.m_ar[ar] + offset;
		if ((mode & 0x78) == 0x68) d.m_ar[ar] = address;
		return address;
	}
	static void a_store_sp(D &d, O const &o) { o.s->direct_sp = d.m_sp; }
	template <int STEP> static u16 smem(D &d, O const &o)
	{
		u8 const mode = u8(o.word);
		u16 address;
		if (mode < 0x80)
			address = BIT(o.s->direct_status, 14) ? u16(d.m_sp + mode) : u16((o.s->direct_status & 0x1ff) << 7) | mode;
		else if ((mode & 0x78) == 0x18) address = d.m_ar[mode & 7] += STEP;
		else { address = d.m_ar[mode & 7]; modify(d, o, mode, STEP); }
		return address;
	}
	static void a_smem(D &d, O const &o) { mapped(d, o, o.s->operand_address = smem<1>(d, o)); }
	static void a_smem2(D &d, O const &o) { mapped(d, o, o.s->operand_address = smem<2>(d, o)); }
	static void a_same(D &d, O const &o) { mapped(d, o, o.s->operand_address = d.m_ar[o.word & 7]); }
	static void a_inc(D &d, O const &o) { mapped(d, o, o.s->operand_address = d.m_ar[o.word & 7]++); }
	static void a_dec(D &d, O const &o) { mapped(d, o, o.s->operand_address = d.m_ar[o.word & 7]--); }
	static void a_register(D &, O const &o) { o.s->operand_address = o.aux; }
	static void a_abs(D &d, O const &o) { mapped(d, o, o.s->operand_address = o.aux); }
	static void a_long(D &d, O const &o) { mapped(d, o, o.s->operand_address = long_offset(d, o, u8(o.word), s16(o.aux))); }
	static void a_dual(D &d, O const &o)
	{
		u8 const x = o.word >> 4, y = u8(o.word);
		unsigned const xar = 2 + (x & 3), yar = 2 + (y & 3);
		o.s->operand_address = d.m_ar[xar]; o.s->immediate = d.m_ar[yar];
		dual(d, o, x);
		if (xar != yar) dual(d, o, y);
		mapped(d, o, o.s->operand_address); mapped(d, o, o.s->immediate);
	}
	static void a_parallel(D &d, O const &o)
	{
		u8 const x = o.word >> 4, y = u8(o.word);
		unsigned const xar = 2 + (x & 3), yar = 2 + (y & 3);
		o.s->immediate = d.m_ar[xar]; o.s->operand_address = d.m_ar[yar];
		dual(d, o, x);
		if (xar != yar) dual(d, o, y);
		mapped(d, o, o.s->operand_address); mapped(d, o, o.s->immediate);
	}
	static void a_xmem(D &d, O const &o)
	{
		u8 const x = o.word >> 4;
		o.s->operand_address = d.m_ar[2 + (x & 3)];
		dual(d, o, x);
		mapped(d, o, o.s->operand_address);
	}
	static void a_mar(D &d, O const &o) { modify(d, o, u8(o.word), 1); }
	static void a_long_mar(D &d, O const &o) { long_offset(d, o, u8(o.word), s16(o.aux)); }
	static void a_stm(D &d, O const &o)
	{
		u8 const r = u8(o.word);
		if (r == 0x0e) d.m_t = o.aux; else if (r == 0x19) d.m_bk = o.aux; else d.m_ar[r & 7] = o.aux;
	}
	static void a_stlm(D &, O const &o) { o.s->operand_address = u8(o.word); }
	static void a_mmr(D &, O const &o) { o.s->operand_address = u8(o.word); }
	static void r_mmr(D &d, O const &o) { o.s->operand = d.m_ar[o.word & 7]; }
	static void a_cmpr(D &d, O const &o)
	{
		u16 const l = d.m_ar[o.word & 7], r = d.m_ar[0];
		unsigned const c = (o.word >> 8) & 3;
		o.s->operand = c == 0 ? l == r : c == 1 ? l < r : c == 2 ? l > r : l != r;
	}
	static void a_banz(D &d, O const &o) { o.s->immediate = o.aux; modify(d, o, u8(o.word), 1); }
	// Read
	static void r_store(D &d, O const &o)
	{
		u16 a;
		u8 const mode = u8(o.word);
		if (mode >= 0xe0 && (o.word & 0xff00) != 0x6f00) a = mode == 0xf8 ? o.aux : long_offset(d, o, mode, s16(o.aux));
		else a = mode < 0x80 && BIT(o.s->direct_status, 14) ? u16(o.s->direct_sp + mode) : smem<1>(d, o);
		o.s->operand_address = a;
		if (staged_asm_store(o.word)) o.s->immediate = d.m_st1 & 0x1f;
		mapped(d, o, a);
	}
	static void r_xstore(D &d, O const &o) { a_xmem(d, o); }
	static u16 read(D &d, O const &o, u16 a)
	{
		if (o.older)
		{
			// The older instruction stores this clock: use the model's bypass.
			d.m_slot[5] = *o.older; d.m_slot[5].alu_mode = d.m_st1 & 0x11f;
			d.m_slot[4].word = o.word; d.m_slot[4].address = o.s->address; d.m_slot[4].valid = true;
			return d.pipeline_read_data(a);
		}
		return d.data_word_r(a);
	}
	static void r_mem(D &d, O const &o) { o.s->operand = read(d, o, o.s->operand_address); }
	static void r_mem_fast(D &d, O const &o) { o.s->operand = d.data_word_r(o.s->operand_address); }
	static void r_dual(D &d, O const &o) { u16 const x = read(d, o, o.s->operand_address); o.s->immediate = read(d, o, o.s->immediate); o.s->operand = x; }
	static void r_dual_fast(D &d, O const &o) { o.s->operand = d.data_word_r(o.s->operand_address); o.s->immediate = d.data_word_r(o.s->immediate); }
	static void r_parallel(D &d, O const &o) { o.s->operand = read(d, o, o.s->immediate); o.s->direct_status = d.m_st1 & 31; }
	static void r_pair(D &d, O const &o) { o.s->t = d.m_t; o.s->operand = read(d, o, o.s->operand_address); o.s->immediate = read(d, o, o.s->operand_address ^ 1); }
	static void r_t(D &d, O const &o) { o.s->immediate = d.m_t; }
	static void l_slot_t(D &d, O const &o) { o.s->immediate = d.m_t; }
	static void l_operand_t(D &d, O const &o) { o.s->operand = d.m_t; }
	static void l_load_t(D &d, O const &o) { o.s->t = d.m_t; }
	static void l_t(D &d, O const &o) { d.m_t = o.s->operand; }
	// Execute, by the model's own code
	static void x(D &d, O const &o)
	{
		d.m_slot[5] = *o.s;
		d.m_slot[5].alu_mode = d.m_st1 & 0x11f;
		d.pipeline_execute();
	}
	// The same without the hooks and end-of-repeat checks that cannot apply
	static void y(D &d, O const &o)
	{
		d.m_slot[5] = *o.s;
		d.m_slot[5].alu_mode = d.m_st1 & 0x11f;
		d.m_op = o.word;
		d.replay_operate();
	}
	static void y_effects(D &d, O const &o)
	{
		d.m_slot[5].operand = o.s->operand; d.m_slot[5].immediate = o.s->immediate;
		d.m_slot[5].alu_mode = d.m_st1 & 0x11f;
		d.execute_register_effects(o.word);
	}
	static void y_store(D &d, O const &o)
	{
		y(d, o);
		replay_span const &span = *d.m_replay->span;
		if (o.s->operand_address >= span.low && o.s->operand_address <= span.high) bail(d, o);
	}
	// -verbose counts a word that has nothing left to do at Execute, too.
	static void x_count(D &d, O const &o) { d.coverage_count(o.s->address, o.word); }
	static void x_store(D &d, O const &o)
	{
		x(d, o);
		replay_span const &span = *d.m_replay->span;
		if (o.s->operand_address >= span.low && o.s->operand_address <= span.high) bail(d, o);
	}
	static bool condition(D &d, u16 w)
	{
		if (staged_tc_branch(w)) return BIT(d.m_st0, 12) == BIT(w, 4);
		if ((w & 0xfdfb) == 0xf808) return BIT(d.m_st0, 11) == BIT(w, 2);
		return staged_accumulator_condition(w, d.accumulator(BIT(w, 3)));
	}
	// BCD decides at the end of its Read clock; the redirect acts a clock later.
	static void g_delayed(D &d, O const &o) { bool const taken = condition(d, o.word); o.s->immediate = taken; if (taken != bool(o.aux)) bail(d, o); }
	// BC and BANZ decide at the start of the next clock: stop before it.
	static void g_branch(D &d, O const &o) { if (condition(d, o.word) != bool(o.aux)) bail(d, o); }
	static void g_pointer(D &d, O const &o) { if (d.m_ar[o.word & 7] < 0x60) bail(d, o); }
	static void g_banz(D &d, O const &o) { if ((d.m_ar[o.word & 7] != 0) != bool(o.aux)) bail(d, o); }
	static void g_decided(D &d, O const &o) { if (bool(d.m_slot[4].immediate) != bool(o.aux)) bail(d, o); }
	static void set_immediate(D &, O const &o) { o.s->immediate = o.aux; }
	static void d_immediate(D &, O const &o) { o.s->immediate = o.aux; }
	static void d_address(D &, O const &o) { o.s->operand_address = o.aux; }
	// Mixed clocks
	static void d_slot(D &, O const &o) { *o.s = *o.older; }
	static void sample_sp(D &d, O const &o) { o.s->direct_sp = d.m_sp; }
	static bool xc_condition(D &d, u16 word)
	{
		bool execute = BIT(word, 6) ? (word & 7) == 0 || staged_accumulator_condition(word, d.accumulator(BIT(word, 3))) :
			BIT(word, 5) ? BIT(d.m_st0, 12) == BIT(word, 4) : BIT(word, 3) ? BIT(d.m_st0, 11) == BIT(word, 2) : true;
		if (BIT(word, 6) && BIT(word, 5)) execute = execute && bool(d.m_st0 & (1U << (10 - BIT(word, 3)))) == BIT(word, 4);
		return execute;
	}
	static void g_xc(D &d, O const &o) { if (xc_condition(d, o.word) != bool(o.aux)) bail(d, o); }
	static void a_xc(D &d, O const &o) { o.s->operand = o.aux; if (BIT(o.word, 6) && BIT(o.word, 5)) d.m_st0 &= ~(1U << (10 - BIT(o.word, 3))); }
	static void g_taken(D &d, O const &o) { if (bool(o.s->immediate) != bool(o.aux)) bail(d, o); }
	static void g_ret(D &d, O const &o) { if (o.s->operand != o.aux) bail(d, o); }
	static void g_alu(D &d, O const &o) { u16 const now = d.m_st1 & 0x11f; if (d.m_pipeline_alu_mode_before != now || (o.s && o.s->alu_mode != now)) bail(d, o); }
	// The bus wait depends on these addresses: leave a clock that needs it to the model.
	static void g_bus(D &d, O const &o) { if (u16(o.s->operand_address - 0x20) < 0x40 || (o.aux && u16(o.s->immediate - 0x20) < 0x40)) bail(d, o); }
	static void g_entry_bus(D &d, O const &o) { for (unsigned s = 3; s < 5; ++s) if (d.m_slot[s].valid && (u16(d.m_slot[s].operand_address - 0x20) < 0x40 || ((staged_mvdd(d.m_slot[s].word) || staged_parallel_load(d.m_slot[s].word)) && u16(d.m_slot[s].immediate - 0x20) < 0x40))) bail(d, o); }
	static void g_check(D &d, O const &o) { if (d.m_replay->check) bail(d, o); } // cannot be undone
	static void c_data(D &d, O const &o) { d.replay_data_clock(o.clock, o.aux); }
	static void c_step(D &d, O const &o) { d.replay_step_clock(o.clock); }
	// Stack, control transfers and memory-to-memory moves
	static void fetched(D &d, O const &o, u16 a) { replay_span const &span = *d.m_replay->span; if (a >= span.low && a <= span.high) bail(d, o); }
	static void r_push(D &d, O const &o) { o.s->operand = d.data_read(u8(o.word)); o.s->operand_address = --d.m_sp; mapped(d, o, d.m_sp); }
	static void a_popm(D &, O const &o) { o.s->operand_address = u8(o.word); }
	static void r_popm(D &d, O const &o)
	{
		u8 const m = u8(o.word);
		o.s->operand = d.data_read(d.m_sp++);
		if (m >= 0x10 && m <= 0x17) d.m_ar[m & 7] = o.s->operand; else if (m == 0x19) d.m_bk = o.s->operand;
	}
	static void a_call(D &d, O const &o) { d.m_rtn = o.s->immediate; }
	static void s_call(D &d, O const &o) { o.s->operand_address = --d.m_sp; o.s->immediate = o.aux; }
	static void w_call(D &d, O const &o) { d.data_word_w(o.s->operand_address, o.s->immediate); mapped(d, o, o.s->operand_address); fetched(d, o, o.s->operand_address); }
	static void c_repeat(D &d, O const &) { d.m_pipeline_repeat_active = true; }
	static void c_latch(D &d, O const &o) { d.m_pipeline_repeat_body_latched = true; d.m_pipeline_repeat_address = o.s->address; d.m_pipeline_repeat_word = o.word; d.m_pipeline_repeat_coefficient_started = false; }
	static void c_wait(D &d, O const &) { --d.m_hold.compiler_sp_wait; }
	static void a_frame(D &d, O const &o) { u16 const before = d.m_sp; d.m_sp = u16(before + s8(o.word)); d.pipeline_delay_compiler_sp(before); }
	static void a_mvmm(D &d, O const &o)
	{
		unsigned const to = o.word & 15; u16 const sp = d.m_sp;
		if (to < 8) d.m_ar[to] = o.s->operand; else { d.m_sp = o.s->operand; d.pipeline_delay_compiler_sp(sp); }
	}
	static void s_mvmm(D &d, O const &o)
	{
		unsigned const from = (o.word >> 4) & 15;
		o.s->operand = from == 8 ? u16(d.m_sp - (o.aux == 2)) : o.aux == 1 && d.m_ar[from] >= 0x60 ? u16(d.m_ar[from] + 1) : d.m_ar[from];
	}
	static void a_pshd(D &d, O const &o) { o.s->operand = o.s->immediate; o.s->immediate = d.m_sp; o.s->operand_address = --d.m_sp; mapped(d, o, d.m_sp); }
	static void r_pshd(D &d, O const &o) { o.s->operand = read(d, o, o.s->operand); }
	static void a_brc(D &d, O const &o) { d.m_brc = o.s->immediate; }
	static void s_rptb(D &d, O const &o)
	{
		d.m_rsa = u16(o.s->address + (BIT(o.word, 9) ? 4 : 2)); d.m_rea = o.s->immediate; d.m_st1 |= ST1_BRAF;
		d.m_pipeline_block_fetch_remaining = u32(d.m_brc) + 1;
	}
	static void a_ret(D &d, O const &o) { o.s->operand_address = d.m_sp++; }
	static void r_ret(D &d, O const &o)
	{
		o.s->operand = d.data_read(o.s->operand_address);
		if (o.word == 0xfe00) d.m_pipeline_retd_target = (o.s->address & 0x7f0000) | o.s->operand;
		if (o.s->operand != o.aux) bail(d, o); // another caller
	}
	static void r_copy(D &d, O const &o)
	{
		u16 const value = o.s->operand = read(d, o, o.s->immediate), to = o.s->operand_address;
		if (to >= 0x20) return;
		if (to == 0x0e) d.m_t = value; else if (to == 0x19) d.m_bk = value; else d.m_ar[to & 7] = value;
	}
	static void a_move(D &d, O const &o)
	{
		u8 const mode = u8(o.word);
		bool const direct = staged_direct_mvmd(o.word);
		u16 const literal = o.s->operand_address, to = o.s->immediate;
		// A pre-increment changes the address; every other modification follows the read.
		u16 const source = direct ? mode : mode == 0xf8 ? literal : mode >= 0xe0 ? long_offset(d, o, mode, s16(literal)) :
			mode < 0x80 ? (BIT(o.s->direct_status, 14) ? u16(d.m_sp + mode) : u16(u16((o.s->direct_status & 0x1ff) << 7) | mode)) : d.m_ar[mode & 7];
		o.s->operand_address = source;
		bool late = false;
		if (o.older)
		{
			d.m_slot[5] = *o.older; d.m_slot[5].alu_mode = d.m_st1 & 0x11f; d.m_slot[5].valid = true;
			late = d.pipeline_mapped_accumulator_write(source);
			if (!late) { d.m_slot[3].word = o.word; d.m_slot[3].address = o.s->address; d.m_slot[3].valid = true; o.s->operand = d.pipeline_read_data(source, 3); }
		}
		else o.s->operand = d.data_word_r(source);
		if (!direct && mode >= 0x80 && mode < 0xe0) modify(d, o, mode, 1);
		d.m_replay->late_move = late;
		if (!late) moved(d, to, o.s->operand);
	}
	static void moved(D &d, u16 to, u16 value) { if (to >= 0x10 && to <= 0x17) d.m_ar[to & 7] = value; else if (to == 0x19) d.m_bk = value; }
	static void l_move(D &d, O const &o) { if (d.m_replay->late_move) { o.s->operand = d.data_word_r(o.s->operand_address); moved(d, o.s->immediate, o.s->operand); } }
	static void w_move(D &d, O const &o) { d.data_word_w(o.s->immediate, o.s->operand); fetched(d, o, o.s->immediate); }
	static void r_cmps(D &d, O const &o)
	{
		u64 const source = d.accumulator(BIT(o.word, 8));
		s16 const high = u16(source >> 16), low = u16(source);
		o.s->immediate = high <= low;
		o.s->operand = high > low ? u16(high) : u16(low);
	}
	static void r_mvdd(D &d, O const &o) { o.s->operand = read(d, o, o.s->immediate); }
	static void r_cond(D &d, O const &o) { o.s->operand = read(d, o, o.s->operand_address); o.s->immediate = d.m_st1 & 31; }
	static void l_dst(D &d, O const &o)
	{
		u32 const value = d.saturated_store(d.accumulator(BIT(o.word, 8)), BIT(d.m_st1, 8));
		o.s->operand = u16(value >> 16); o.s->immediate = u16(value);
	}
	static void h_dst(D &d, O const &o) { u16 const a = o.s->operand_address ^ 1; d.data_word_w(a, o.s->immediate); d.m_hold.long_store = false; fetched(d, o, a); }
	static void c_brc(D &d, O const &) { --d.m_brc; }
	static void c_remaining(D &d, O const &) { --d.m_pipeline_block_fetch_remaining; }
	static void c_braf(D &d, O const &) { d.m_st1 &= ~ST1_BRAF; }
};

#endif
