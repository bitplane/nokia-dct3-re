// license:BSD-3-Clause
// copyright-holders:Gaz
// Approximate timing: one whole instruction at a time, for a table clock cost.
// Included by tms320c54x.cpp only; see docs/c54x_pipeline_speed.md.
//
// Between instructions the pipeline is empty, which is an ordinary state of
// the model. So the model runs whatever is not covered here, from the same
// state, and saved states work in either mode. What is given up is the clock
// on which things happen: stalls the table does not know, and the exposed
// pipeline latencies that TI tells programmers to pad.

enum serial_kind : u8
{
	SK_EXACT, // left to the model
	SK_NOP, SK_PLAIN, SK_STATUS, SK_ARP, SK_PRODUCT, SK_T, SK_LITERAL_T, SK_CMPR,
	SK_SMEM, SK_SMEM_T, SK_SMEM_LOAD_T, SK_SMEM_ASM, SK_SMEM_LITERAL, SK_SMEM_LITERAL_T, SK_XMEM,
	SK_STORE, SK_SHIFTED, SK_XSTORE, SK_CONDITIONAL_STORE, SK_STORE_LITERAL, SK_RMW,
	SK_PAIR, SK_DST, SK_DUAL, SK_DUAL_MULTIPLY, SK_LOAD_MAC, SK_FIRS, SK_COEFFICIENT,
	SK_PARALLEL, SK_PARALLEL_PRODUCT, SK_PARALLEL_LOAD_T, SK_CMPS, SK_MVDD,
	SK_MMR_LOAD, SK_MMR_STORE, SK_STM, SK_MVMM, SK_MAR, SK_LONG_MAR, SK_FRAME,
	SK_COPY, SK_MOVE, SK_DELAY, SK_PSHM, SK_POPM, SK_PSHD, SK_POPD,
	SK_MVPD, SK_MVDP, SK_READA, SK_WRITA, SK_PORTR, SK_PORTW,
	SK_REPEAT, SK_REPEAT_LONG, SK_REPEAT_SMEM, // the last that can stand in a delay slot
	SK_BLOCK_REPEAT, SK_XC, SK_BRANCH, SK_CONDITIONAL, SK_BANZ, SK_CALL, SK_CONDITIONAL_RETURN, SK_RETURN,
	SK_FAR_BRANCH, SK_FAR_CALL, SK_FAR_RETURN, SK_ACCUMULATOR, SK_INTR, SK_IDLE
};

struct serial_entry { u8 kind, cost, repeat; };

namespace {
serial_kind serial_classify(u16 w)
{
	u8 const m = u8(w), h = w >> 8;
	if (invalid_mmr_long_form(w)) return SK_EXACT;
	if (staged_short_repeat(w)) return SK_REPEAT;
	if (staged_immediate_repeat(w)) return SK_REPEAT_LONG;
	if (staged_memory_repeat(w)) return SK_REPEAT_SMEM;
	if (staged_block_repeat(w)) return SK_BLOCK_REPEAT;
	if (staged_idle(w)) return SK_IDLE;
	if (staged_software_intr(w)) return SK_INTR;
	if (staged_xc(w)) return SK_XC;
	if (staged_banz(w)) return SK_BANZ;
	if (staged_conditional_return(w) || staged_delayed_conditional_return(w)) return SK_CONDITIONAL_RETURN;
	if (w == 0xfc00 || w == 0xfe00 || w == 0xf4eb || w == 0xf49b) return SK_RETURN;
	if (w == 0xf4e4 || w == 0xf4e5) return SK_FAR_RETURN;
	if (w == 0xf6eb || w == 0xf69b || w == 0xf6e4 || w == 0xf6e5) return SK_EXACT;
	if (staged_conditional_branch(w)) return SK_CONDITIONAL;
	if (staged_accumulator_transfer(w)) return SK_ACCUMULATOR;
	if (staged_far_branch(w)) return SK_FAR_BRANCH;
	if (staged_far_call(w)) return SK_FAR_CALL;
	if (staged_call(w)) return SK_CALL;
	if (w == 0xf073 || w == 0xf273) return SK_BRANCH;
	if (w == 0xf495) return SK_NOP;
	if ((w & 0xfcf0) == 0xf4b0) return SK_STATUS;
	if (h == 0xee) return SK_FRAME;
	if (staged_mmr_move(w)) return SK_MVMM;
	if (h == 0x77) return m == 0x58 ? SK_EXACT : SK_STM;
	if (staged_write_a(w)) return SK_WRITA;
	if (staged_read_a(w)) return SK_READA;
	if (staged_data_to_program(w)) return SK_MVDP;
	if (staged_program_move(w)) return SK_MVPD;
	if (staged_delay_copy(w)) return SK_DELAY;
	if (staged_data_copy(w)) return SK_COPY;
	if (staged_move(w)) return SK_MOVE;
	if (staged_memory_dp(w)) return SK_SMEM;
	if (staged_memory_load(w)) return (w & 0xfe00) == 0x1400 ? SK_SMEM_T : SK_SMEM;
	if (staged_mmr_load(w)) return SK_MMR_LOAD;
	if (register_product_form(w)) return SK_PRODUCT;
	if (staged_norm(w)) return SK_T;
	if (staged_dld(w) || staged_long_arithmetic(w)) return SK_PAIR;
	if (staged_dst(w)) return SK_DST;
	if (staged_direct_push(w)) return SK_PSHM;
	if (h == 0x4b) return SK_PSHD;
	if (h == 0x8a) return SK_POPM;
	if (h == 0x8b) return SK_POPD;
	if (staged_accumulator_mmr_store(w)) return SK_MMR_STORE;
	if (staged_store(w)) return SK_STORE;
	if (staged_rmw(w)) return SK_RMW;
	if (h == 0x76) return SK_STORE_LITERAL;
	if (staged_port_write(w)) return SK_PORTW;
	if (staged_port_read(w)) return SK_PORTR;
	if (staged_conditional_store(w)) return SK_CONDITIONAL_STORE;
	if (staged_parallel_product(w)) return SK_PARALLEL_PRODUCT;
	if (staged_parallel_load(w)) return (w & 0xfd00) == 0xe400 ? SK_PARALLEL_LOAD_T : SK_PARALLEL;
	if (staged_parallel_alu(w)) return SK_PARALLEL;
	if (staged_mvdd(w)) return SK_MVDD;
	if (staged_coefficient_mac(w)) return SK_COEFFICIENT;
	if (staged_firs(w)) return SK_FIRS;
	if (staged_dual_multiply(w)) return SK_DUAL_MULTIPLY;
	if (staged_load_mac(w)) return SK_LOAD_MAC;
	if (staged_distance(w) || staged_dual_arithmetic(w) || staged_lms(w)) return SK_DUAL;
	if (staged_cmps(w)) return SK_CMPS;
	if (staged_xmem_store(w)) return SK_XSTORE;
	if (staged_xmem_arithmetic(w) || staged_xmem_load(w) || staged_xmem_bit(w)) return SK_XMEM;
	if (staged_bitfield(w)) return SK_SMEM_LITERAL;
	if (staged_shifted_smem(w)) return SK_SHIFTED;
	if (staged_smem_special(w))
		return h == 0x32 ? SK_SMEM_ASM : staged_bitt(w) || staged_poly(w) || (w & 0xf000) == 0x2000 ?
			(w & 0xfe00) == 0x2600 ? SK_SMEM_LOAD_T : SK_SMEM_T : SK_SMEM_LOAD_T;
	if (staged_smem_arithmetic(w)) return staged_ts_arithmetic(w) ? SK_SMEM_T : SK_SMEM;
	if (staged_absolute_add(w) || staged_memory_logic(w)) return SK_SMEM;
	if (staged_memory_immediate_multiply(w)) return SK_SMEM_LITERAL_T;
	if (staged_immediate_multiply(w)) return SK_LITERAL_T;
	if (staged_mar(w)) return staged_long_mar(w) ? SK_LONG_MAR : SK_MAR;
	if ((w & 0xfcf8) == 0xf4a8) return SK_CMPR;
	if (staged_immediate_arp(w)) return SK_ARP;
	return SK_PLAIN;
}

// Clocks of one instruction (SPRU172C chapter 4, on-chip memory, no conflict)
// and of each later one of a repeat. Branches add what a taken one costs.
inline const std::array<serial_entry, 65536> serial_table = [] {
	std::array<serial_entry, 65536> table{};
	for (unsigned w = 0; w < table.size(); ++w)
	{
		serial_entry &e = table[w];
		// Everything the model refuses stays with it, so it is refused there.
		if (!BIT(staged_opcode_descriptor[w], 5)) continue;
		e.kind = serial_classify(w);
		e.cost = std::max(1, (staged_opcode_descriptor[w] >> 2) & 3); e.repeat = 1;
		switch (e.kind)
		{
		case SK_DST: case SK_STORE_LITERAL: e.repeat = 2; e.cost = std::max<u8>(e.cost, 2); break;
		case SK_REPEAT_SMEM: e.cost += 2; break;
		case SK_MVPD: case SK_FIRS: case SK_COEFFICIENT: ++e.cost; break;
		case SK_MVDP: e.cost += 2; break;
		case SK_READA: case SK_WRITA: e.cost += 4; break;
		case SK_STM: e.cost = 2; break;
		case SK_BLOCK_REPEAT: case SK_BRANCH: case SK_CALL: case SK_FAR_BRANCH: case SK_FAR_CALL: e.cost = BIT(w, 9) ? 2 : 4; break;
		case SK_CONDITIONAL: e.cost = 3; break;
		case SK_CONDITIONAL_RETURN: e.cost = 3; break;
		case SK_RETURN: e.cost = w == 0xfe00 ? 3 : w == 0xf49b ? 3 : 5; break;
		case SK_FAR_RETURN: e.cost = 6; break;
		case SK_ACCUMULATOR: e.cost = BIT(w, 9) ? 4 : 6; break;
		case SK_INTR: e.cost = 3; break;
		case SK_IDLE: e.cost = 4; break;
		default: if (staged_memory_dp(w)) e.cost += 2; break;
		}
	}
	return table; }();
// Words the model must fetch without a gap before those that follow them
bool serial_opener(u16 w)
{
	serial_kind const k = serial_kind(serial_table[w].kind);
	return k == SK_EXACT || k == SK_XC || (k >= SK_REPEAT && k <= SK_REPEAT_SMEM) || (k >= SK_BLOCK_REPEAT && BIT(w, 9)) || w == 0xfe00;
}
}

// Check mode. The model alone runs the machine, as it does with this mode
// off. From time to time the core goes on a side trip in approximate timing,
// through whatever hand-overs that takes; the trip is undone and what the
// model then does is compared with it, instruction by instruction.
struct tms320c54x_device::serial_check
{
	static constexpr int SHORTEST = 24, LONGEST = 200; // clocks of a trip
	struct entry { u32 pc; u64 a, b; bool loose; u16 word; u32 clock; size_t writes; };
	std::vector<entry> log;
	std::vector<std::pair<u16, u16>> undo, model; // address, word overwritten
	std::vector<std::pair<u16, u16>> wrote;       // address, word written
	tms320c54x_state before;
	size_t good = 0, good_undo = 0;               // what precedes the first access outside
	size_t at = 0;
	unsigned settle = 0, rest = 0;
	bool touched = false, side = false, running = false;
	u64 first = 0, trips = 0, abandoned = 0, instructions = 0, handed = 0, words = 0, clocks = 0, model_clocks = 0;
	std::map<u32, std::pair<u64, std::string>> bad;
};

// Checking, and the clocks now running are the machine's own
bool tms320c54x_device::serial_model() const { return m_serial_check && !m_serial_check->side; }

// Whether this is a side trip, which must end before it reaches anything
// that cannot be undone.
bool tms320c54x_device::serial_touch()
{
	return m_serial_check && m_serial_check->side && (m_serial_check->touched = true);
}

void tms320c54x_device::serial_start()
{
	m_serial_hold = m_serial_moved = m_serial_ldasm = false; m_serial_force = 0;
	m_serial_past.fill({m_a, m_b, m_st0, m_st1});
	m_serial_move_count = m_serial_count - 1;
	if (m_serial_mode != 2) m_serial_check.reset();
	else if (!m_serial_check) m_serial_check = std::make_shared<serial_check>();
	else m_serial_check->running = false; // the totals outlast a reset
}

// The pipeline holds nothing: the state the serial path works from.
bool tms320c54x_device::serial_quiet() const
{
	for (unsigned stage = 0; stage < 5; ++stage) if (m_slot[stage].valid) return false;
	return !(m_illegal || m_idle || m_hold.any() || m_interrupt_entry_stage || m_vector_prefetch_valid || m_pipeline_vector_pending ||
		m_pipeline_repeat_active || m_pipeline_repeat_stream || m_pipeline_repeat_body_latched || m_pipeline_repeat_redirect_pending ||
		m_pipeline_retd_stage || m_pipeline_flush_front || m_pipeline_bc_held || m_pipeline_decode_remaining || m_pipeline_delay_decode_words ||
		m_pipeline_xc_skip_words || m_pipeline_idle_barrier || m_pipeline_idle_resume_pending ||
		m_pipeline_peripheral_read_pending || m_pipeline_io_wait_remaining || m_pipeline_io_ready_required || BIT(m_st1, 5));
}

// Whether the model must still prefetch before it can come to rest: for what
// it was handed, for an instruction it has only part of, or for words that
// belong with one in flight.
bool tms320c54x_device::serial_wanted()
{
	if (m_pipeline_decode_remaining && (serial_opener(m_pipeline_decode_word) || m_pipeline_decode_remaining > unsigned(m_slot[0].valid) + m_slot[1].valid)) return true;
	if (m_serial_force || m_pipeline_delay_decode_words || m_pipeline_xc_skip_words || m_pipeline_retd_stage ||
		m_interrupt_entry_stage || (m_pipeline_repeat_active && !m_pipeline_repeat_body_latched) || BIT(m_st1, 5)) return true;
	return (m_pipeline_bc_held && serial_opener(m_pipeline_bc_word)) || (m_slot[2].valid && serial_opener(m_slot[2].word)) || (m_slot[1].valid && serial_opener(m_slot[1].word)) ||
		(m_slot[0].valid && serial_opener(fetch_word(m_slot[0].physical_address)));
}

u16 tms320c54x_device::serial_address(u8 mode, u16 offset, bool pair)
{
	if (mode < 0x80) return direct_address(mode);
	u16 &ar = m_ar[mode & 7];
	u16 const step = pair ? 2 : 1;
	switch ((mode >> 3) & 15)
	{
	case 0: return ar;
	case 1: { u16 const address = ar; ar -= step; return address; }
	case 2: { u16 const address = ar; ar += step; return address; }
	case 3: return ar += step;
	case 12: case 13: case 14: return long_offset_address(mode, mode & 7, s16(offset));
	case 15: return offset;
	default: { u16 const address = ar; indirect_modify(mode, pair); return address; }
	}
}

// An operand. The status registers and accumulators, where they are mapped,
// are read as they were before the last Execute: that is on the same clock,
// unless this instruction has a second word.
u16 tms320c54x_device::serial_read(u16 address)
{
	if (u16(address - 6) >= 8 || m_serial_cost > 1) [[likely]] return data_word_r(address);
	serial_past const &last = m_serial_past[(m_serial_count - 1) & 3];
	if (address < 8) return address == 6 ? last.st0 : last.st1;
	return u16((address < 0xb ? last.a : last.b) >> (16 * ((address - 8) % 3))) & (address == 0xa || address == 0xd ? 0xff : 0xffff);
}

void tms320c54x_device::serial_dual(u16 word, u16 &x, u16 &y)
{
	unsigned const xar = 2 + ((word >> 4) & 3), yar = 2 + (word & 3);
	x = m_ar[xar]; y = m_ar[yar];
	dual_modify(word >> 4);
	if (xar != yar) dual_modify(u8(word));
}

// What the accumulators and status were before each of the last instructions,
// for those that look at them ahead of Execute.
void tms320c54x_device::serial_remember(serial_past const &before, unsigned cost)
{
	m_serial_past[++m_serial_count & 3] = before;
	m_serial_cost = cost;
	m_serial_ldasm = false;
}

// The write of an MVDD, keeping what it replaces.
void tms320c54x_device::serial_move(u16 address, u16 value)
{
	m_serial_move_count = m_serial_count;
	m_serial_move_address = address;
	m_serial_move_old = address >= 0x60 ? data_word_r(address) : value;
	data_word_w(address, value);
}

// One instruction that is not a control transfer. The operand fields and the
// operation are the model's; the stages simply follow one another.
void tms320c54x_device::serial_operate(u16 const op, serial_kind const kind, u32 const pc, unsigned const issue, unsigned const left)
{
	stage_slot &s = m_slot[5];
	u8 const mode = u8(op);
	u16 first = 0, last = 0;
	if (unsigned const extra = staged_opcode_descriptor[op] & 3; extra || kind == SK_STM)
	{
		u32 const page = pc & 0x7f0000;
		last = fetch_word(physical_program_address(page | u16(pc + 1)));
		if (extra == 2) { first = last; last = fetch_word(physical_program_address(page | u16(pc + 2))); }
	}
	// SXM and ASM as Read samples them: before the previous Execute, but for
	// LD ASM, which has no latency (SPRU131G tables 7-20 and 7-22).
	u16 const alu = m_pipeline_alu_mode_before;
	s.alu_mode = alu; s.word = op; s.address = pc;
	m_pipeline_alu_mode_before = m_st1 & 0x11f;
	auto const smem = [&] (u16 offset) { return serial_address(mode, offset); };
	switch (kind)
	{
	case SK_NOP: return;
	case SK_PLAIN: s.operand = s.immediate = last; break;
	case SK_STATUS:
	{
		if (m_serial_check && (op & 0xfeff) == 0xf6bd) { m_serial_check->touched = true; return; } // XF
		m_op = op; replay_operate(); update_xf();
		return;
	}
	case SK_ARP: m_st0 = (m_st0 & 0x1fff) | ((op & 7) << 13); return;
	case SK_PRODUCT: s.operand = m_t; break;
	case SK_T: s.immediate = m_t; break;
	case SK_LITERAL_T: s.operand = m_t; s.immediate = last; break;
	case SK_CMPR:
	{
		u16 const l = m_ar[mode & 7], r = m_ar[0];
		unsigned const c = (op >> 8) & 3;
		s.operand = c == 0 ? l == r : c == 1 ? l < r : c == 2 ? l > r : l != r;
		break;
	}
	case SK_SMEM: s.operand = serial_read(s.operand_address = smem(last)); break;
	case SK_SMEM_T: s.operand = serial_read(s.operand_address = smem(last)); s.immediate = m_t; break;
	case SK_SMEM_LOAD_T: s.immediate = m_t; m_t = s.operand = serial_read(s.operand_address = smem(last)); break;
	case SK_SMEM_ASM:
		s.operand = serial_read(smem(last)); m_op = op; replay_operate();
		m_pipeline_alu_mode_before = (m_pipeline_alu_mode_before & ~0x1f) | (m_st1 & 0x1f);
		m_serial_ldasm = true;
		return;
	case SK_SMEM_LITERAL: s.operand = serial_read(s.operand_address = smem(first)); s.immediate = last; break;
	case SK_SMEM_LITERAL_T: m_t = s.operand = serial_read(s.operand_address = smem(first)); s.immediate = last; break;
	case SK_SHIFTED:
		s.operand_address = smem(first); s.immediate = last;
		if (!staged_shifted_memory_store(op, last)) s.operand = serial_read(s.operand_address);
		break;
	case SK_XMEM: s.operand_address = m_ar[2 + ((op >> 4) & 3)]; dual_modify(mode >> 4); s.operand = serial_read(s.operand_address); break;
	case SK_STORE: s.operand_address = smem(last); s.immediate = alu & 31; break;
	case SK_XSTORE: s.operand_address = m_ar[2 + ((op >> 4) & 3)]; dual_modify(mode >> 4); break;
	case SK_CONDITIONAL_STORE:
		s.operand_address = m_ar[2 + ((op >> 4) & 3)]; dual_modify(mode >> 4);
		s.operand = serial_read(s.operand_address); s.immediate = alu & 31;
		break;
	case SK_STORE_LITERAL: data_word_w(smem(first), last); return;
	case SK_RMW: s.operand = serial_read(s.operand_address = smem(first)); s.immediate = last; break;
	case SK_PAIR:
		s.operand_address = serial_address(mode, last, true); s.t = m_t;
		s.operand = serial_read(s.operand_address); s.immediate = serial_read(s.operand_address ^ 1);
		break;
	case SK_DST:
	{
		u16 const address = serial_address(mode, last, true);
		u32 const value = saturated_store(accumulator(BIT(op, 8)), BIT(alu, 8));
		data_word_w(address, u16(value >> 16)); data_word_w(address ^ 1, u16(value));
		return;
	}
	case SK_DUAL: case SK_DUAL_MULTIPLY: case SK_LOAD_MAC:
	{
		u16 x, y;
		serial_dual(op, x, y);
		s.operand = serial_read(x); s.immediate = serial_read(y); s.t = m_t;
		if (kind == SK_DUAL_MULTIPLY) m_t = s.operand;
		break;
	}
	case SK_FIRS:
	{
		u16 x, y;
		serial_dual(op, x, y);
		s.operand = serial_read(x); s.t = serial_read(y);
		s.immediate = fetch_word(physical_program_address((pc & 0x7f0000) | u16(last + issue)));
		break;
	}
	case SK_COEFFICIENT:
		m_t = s.operand = serial_read(s.operand_address = smem(first));
		s.immediate = fetch_word(physical_program_address((pc & 0x7f0000) | u16(last + issue)));
		break;
	case SK_PARALLEL: case SK_PARALLEL_PRODUCT: case SK_PARALLEL_LOAD_T:
	{
		u16 x;
		serial_dual(op, x, s.operand_address);
		s.operand = serial_read(x); s.immediate = m_t; s.direct_status = alu & 31;
		if (kind == SK_PARALLEL_LOAD_T) m_t = s.operand;
		break;
	}
	case SK_CMPS:
	{
		u64 const source = accumulator(BIT(op, 8));
		s16 const high = u16(source >> 16), low = u16(source);
		s.operand_address = smem(0);
		s.immediate = high <= low; s.operand = high > low ? u16(high) : u16(low);
		break;
	}
	case SK_MVDD:
	{
		u16 x, y;
		serial_dual(op, x, y);
		// Read precedes the write of a move just before, so two can swap words.
		u16 const value = m_serial_move_count == m_serial_count - 1 && x == m_serial_move_address ? m_serial_move_old : serial_read(x);
		serial_move(y, value);
		return;
	}
	case SK_MMR_LOAD: s.operand = serial_read(mmr_address(mode)); break;
	case SK_MMR_STORE: s.operand_address = mmr_address(mode); break;
	case SK_STM: data_word_w(mode < 0x80 ? mode : m_ar[mode & 7] & 0x7f, last); return;
	case SK_MVMM:
	{
		unsigned const from = (op >> 4) & 15, to = op & 15;
		u16 const value = from == 8 ? m_sp : m_ar[from];
		if (to == 8) m_sp = value; else m_ar[to] = value;
		return;
	}
	case SK_MAR: indirect_modify(mode); return;
	case SK_LONG_MAR: long_offset_address(mode, mode & 7, s16(last)); return;
	case SK_FRAME: m_sp += s8(mode); return;
	case SK_COPY:
	{
		u16 const to = staged_direct_mvdm(op) ? mode : smem(first);
		data_word_w(to, serial_read(u16(last + issue)));
		return;
	}
	case SK_MOVE: { u16 const value = serial_read(staged_direct_mvmd(op) ? mode : smem(first)); data_word_w(u16(last + issue), value); return; }
	case SK_DELAY:
	{
		u16 const address = smem(last), value = serial_read(address);
		if (!BIT(op, 8)) m_t = value;
		data_word_w(u16(address + 1), value);
		return;
	}
	case SK_PSHM: { u16 const value = serial_read(mode < 0x80 ? mode : mmr_address(mode)); data_word_w(--m_sp, value); return; }
	case SK_POPM: { u16 const to = mmr_address(mode), value = serial_read(m_sp++); data_word_w(to, value); return; }
	case SK_PSHD:
	{
		u16 const from = smem(last), ar = m_ar[mode & 7];
		// This copy and the next have already moved a pointer that is pushed.
		bool const own = left > 1 && mode >= 0x80 && from == 0x10 + (mode & 7);
		if (own) smem(last);
		u16 const value = left && from == 0x18 ? m_sp - 1 : serial_read(from);
		if (own) m_ar[mode & 7] = ar;
		data_word_w(--m_sp, value);
		return;
	}
	case SK_POPD:
	{
		u16 const to = smem(last), value = serial_read(m_sp++);
		if (!left || !popd_own_pointer(op, to)) data_word_w(to, value);
		return;
	}
	case SK_MVPD: data_word_w(smem(first), fetch_word(physical_program_address((pc & 0x7f0000) | u16(last + issue)))); return;
	case SK_MVDP:
	case SK_WRITA:
	{
		if (m_serial_check) { m_serial_check->touched = true; return; }
		u16 const value = serial_read(smem(kind == SK_WRITA ? last : first));
		if (!issue) m_pipeline_write_a_logical = kind == SK_WRITA ? u32(m_a) & (m_extended_program ? 0x7fffff : 0xffff) : (pc & 0x7f0000) | last;
		program_word_w(physical_program_address(kind == SK_WRITA ? m_pipeline_write_a_logical + issue :
			(m_pipeline_write_a_logical & 0x7f0000) | u16(m_pipeline_write_a_logical + issue)), value);
		return;
	}
	case SK_READA:
	{
		if (!issue) m_pipeline_read_a_source = u32(m_a);
		u16 const to = smem(last);
		data_word_w(to, fetch_word(physical_program_address(m_pipeline_read_a_source + issue)));
		return;
	}
	case SK_PORTR:
	case SK_PORTW:
	{
		if (m_serial_check) { m_serial_check->touched = true; return; }
		int const wait = external_io_wait_states();
		m_icount -= wait; m_pipeline_cycles += wait;
		m_pc = u16(pc + 1); m_xpc = pc >> 16; // at its second word, as the model reports it
		u16 const address = smem(first);
		if (kind == SK_PORTW) io_word_w(last, serial_read(address)); else data_word_w(address, io_word_r(last));
		return;
	}
	default: break;
	}
	m_op = op;
	replay_operate();
	if ((op & 0xffe0) == 0xed00) m_serial_ldasm = true, m_pipeline_alu_mode_before = (m_pipeline_alu_mode_before & ~0x1f) | (m_st1 & 0x1f);
}

void tms320c54x_device::serial_note(u32 pc, u16 word, bool loose)
{
	serial_check &c = *m_serial_check;
	if (c.touched) { m_icount = 0; return; }
	c.log.push_back({pc, m_a & ACC_MASK, m_b & ACC_MASK, loose, word, u32(m_pipeline_cycles - c.first), c.undo.size()});
}

// An instruction, or a repeat and its body. Returns the words it took.
unsigned tms320c54x_device::serial_instruction(u16 const op, u32 const pc)
{
	serial_entry const e = serial_table[op];
	unsigned words = (staged_opcode_descriptor[op] >> 2) & 3;
	serial_remember({m_a, m_b, m_st0, m_st1}, e.cost);
	m_icount -= e.cost; m_pipeline_cycles += e.cost;
	if (e.kind < SK_REPEAT) [[likely]]
	{
		serial_operate(op, serial_kind(e.kind), pc, 0, 0);
		if (e.cost >= words + 2) serial_remember({m_a, m_b, m_st0, m_st1}, 2);
		if (m_serial_check) [[unlikely]] serial_note(pc, op, false);
		return words;
	}
	u32 const page = pc & 0x7f0000;
	unsigned count = u8(op);
	if (e.kind == SK_REPEAT_LONG)
	{
		count = fetch_word(physical_program_address(page | u16(pc + 1)));
		if (BIT(op, 0)) accumulator(BIT(op, 8)) = 0;
	}
	else if (e.kind == SK_REPEAT_SMEM)
		count = data_word_r(serial_address(u8(op), u8(op) >= 0xe0 ? fetch_word(physical_program_address(page | u16(pc + 1))) : 0));
	m_pipeline_alu_mode_before = m_st1 & 0x11f;
	if (m_serial_check) [[unlikely]] serial_note(pc, op, false);
	u32 const at = page | u16(pc + words);
	u16 const body = fetch_word(physical_program_address(at));
	serial_entry const b = serial_table[body];
	m_serial_cost = b.cost + count * b.repeat;
	m_icount -= b.cost; m_pipeline_cycles += b.cost;
	auto const next = [this, &b] { m_icount -= b.repeat; m_pipeline_cycles += b.repeat; };
	if (b.kind == SK_MVDD)
	{
		// Read of one copy precedes the write of the one before it, so an
		// overlapping move sees the old word (SPRU131G 7.3.2).
		u16 to = 0, value = 0;
		for (unsigned n = 0; n <= count; ++n)
		{
			u16 x, y;
			serial_dual(body, x, y);
			u16 const read = data_word_r(x);
			if (n) { next(); data_word_w(to, value); }
			to = y; value = read;
		}
		serial_move(to, value);
	}
	else if (b.kind != SK_NOP)
		for (unsigned n = 0; n <= count; ++n)
		{
			if (n) next(); // each copy reaches the board on its own clock
			serial_operate(body, serial_kind(b.kind), at, n, count - n + 1);
		}
	else { m_icount -= int(count); m_pipeline_cycles += count; }
	if (b.cost >= ((staged_opcode_descriptor[body] >> 2) & 3) + 2) serial_remember({m_a, m_b, m_st0, m_st1}, 2);
	if (m_serial_check) [[unlikely]] serial_note(at, body, true);
	return words + ((staged_opcode_descriptor[body] >> 2) & 3);
}

// Whether the instruction at pc, with the body of a repeat, is all covered.
unsigned tms320c54x_device::serial_covers(u32 pc)
{
	u16 const op = fetch_word(physical_program_address(pc));
	serial_entry const e = serial_table[op];
	unsigned const words = (staged_opcode_descriptor[op] >> 2) & 3;
	if (e.kind == SK_EXACT || e.kind >= SK_BLOCK_REPEAT) return 0;
	if (e.kind < SK_REPEAT) return words;
	u16 const body = fetch_word(physical_program_address((pc & 0x7f0000) | u16(pc + words)));
	return serial_table[body].kind == SK_EXACT || serial_table[body].kind >= SK_REPEAT ? 0 : words + ((staged_opcode_descriptor[body] >> 2) & 3);
}

bool tms320c54x_device::serial_delay_covers(u32 pc)
{
	unsigned const words = serial_covers(pc);
	return words == 2 || (words == 1 && serial_covers((pc & 0x7f0000) | u16(pc + 1)) == 1);
}

void tms320c54x_device::serial_delay(u32 pc)
{
	u32 const page = pc & 0x7f0000;
	unsigned const words = serial_instruction(fetch_word(physical_program_address(pc)), pc);
	if (words == 1) { u32 const next = page | u16(pc + 1); serial_instruction(fetch_word(physical_program_address(next)), next); }
}

void tms320c54x_device::serial_interrupt(u32 &pc)
{
	m_pc = u16(pc); m_xpc = pc >> 16;
	if (!accept_interrupt()) return;
	m_interrupt_entry_stage = 0;
	m_rtn = u16(pc);
	m_interrupt_vector_pc = (m_pmst & 0xff80) | (m_interrupt_vector_pc & 0x7f);
	if (m_interrupt_ack_source != INPUT_LINE_NMI)
	{
		m_st1 |= ST1_INTM;
		m_ifr &= ~(u16(1) << m_interrupt_ack_source);
	}
	standard_irq_callback(m_interrupt_ack_source, pc);
	data_word_w(--m_sp, m_rtn);
	pc = (pc & 0x7f0000) | m_interrupt_vector_pc;
	m_icount -= 5; m_pipeline_cycles += 5;
	serial_remember({m_a, m_b, m_st0, m_st1}, 5);
	m_pipeline_alu_mode_before = m_st1 & 0x11f;
}

// Runs to the end of the timeslice, IDLE, or an instruction for the model,
// for which it returns false. The pipeline is empty before and after.
bool tms320c54x_device::serial_run()
{
	u32 pc = m_pipeline_fetch_address;
	bool covered = true, guard = m_pipeline_intm_follow;
	m_slot[5].valid = false;
	m_slot[5].annulled = false;
	m_pipeline_block_active = m_pipeline_block_fetch_enabled = false;
	m_pipeline_intm_follow = false;
	// A block's last pass clears BRAF as it starts, also when an interrupt
	// handler returns to its first word.
	auto const last_pass = [this, &pc]
	{
		if (!(m_st1 & ST1_BRAF) || m_brc || u16(pc) != m_rsa) return;
		m_st1 &= ~ST1_BRAF;
		m_serial_past[m_serial_count & 3].st1 &= ~ST1_BRAF;
	};
	last_pass();
	while (m_icount > 0)
	{
		if (((m_ifr & m_imr) | (m_st1 & 0x20) | u16(m_nmi_pending)) && !guard) [[unlikely]]
		{
			if (BIT(m_st1, 5)) { covered = false; break; }
			if (m_nmi_pending || !(m_st1 & ST1_INTM))
			{
				if (m_serial_check) { m_serial_check->touched = true; break; }
				serial_interrupt(pc);
				continue;
			}
		}
		guard = false;
		if (m_serial_check) [[unlikely]]
		{
			if (m_serial_check->touched) break;
			m_serial_check->good = m_serial_check->log.size(); m_serial_check->good_undo = m_serial_check->undo.size();
		}
		u32 const page = pc & 0x7f0000;
		u16 const op = fetch_word(physical_program_address(pc));
		serial_kind const kind = serial_kind(serial_table[op].kind);
		u32 next;
		if (kind < SK_REPEAT && kind != SK_EXACT) [[likely]]
		{
			next = page | u16(pc + serial_instruction(op, pc));
			guard = (op & 0xfeff) == 0xf6bb; // the instruction after a change of INTM is protected
		}
		else if (kind <= SK_REPEAT_SMEM)
		{
			if (!serial_covers(pc)) { covered = false; break; }
			next = page | u16(pc + serial_instruction(op, pc));
		}
		else
		{
			unsigned const words = (staged_opcode_descriptor[op] >> 2) & 3;
			bool const delayed = BIT(op, 9) && kind != SK_XC && kind != SK_IDLE && kind != SK_INTR;
			next = page | u16(pc + words);
			if (delayed && !serial_delay_covers(next)) { covered = false; break; }
			u16 const literal = words > 1 ? fetch_word(physical_program_address(page | u16(pc + words - 1))) : 0;
			u32 const after = page | u16(pc + words + (delayed ? 2 : 0));
			u32 target = after;
			bool taken = true;
			int cost = serial_table[op].cost;
			bool const gap = cost > int(words); // clocks between the delay words and the target
			u16 const mode = m_st1 & 0x11f;
			unsigned const previous = m_serial_cost;
			serial_remember({m_a, m_b, m_st0, m_st1}, cost);
			switch (kind)
			{
			case SK_BLOCK_REPEAT:
				m_rsa = u16(after); m_rea = literal;
				if (m_brc) m_st1 |= ST1_BRAF; else m_st1 &= ~ST1_BRAF;
				taken = false;
				break;
			case SK_XC:
			{
				if ((op & 0xfe) == 2 && m_serial_check) { m_serial_check->touched = true; taken = false; break; }
				// Decided two clocks ahead of Execute, so what the instructions
				// of those clocks do comes too late (SPRU131G 6.8).
				serial_past now{m_a, m_b, m_st0, m_st1};
				serial_past const &then = m_serial_past[(m_serial_count - (previous > 1 ? 1 : 2)) & 3];
				m_a = then.a; m_b = then.b; m_st0 = then.st0;
				bool const met = (op & 0xfe) == 2 ? bool(bio()) != BIT(op, 0) : replay_ops::xc_condition(*this, op);
				m_a = now.a; m_b = now.b; m_st0 = now.st0;
				if (!met)
				{
					unsigned const skipped = BIT(op, 9) ? 2 : 1;
					target = next = page | u16(next + skipped); cost += skipped; m_serial_cost = cost;
				}
				if (BIT(op, 6) && BIT(op, 5)) m_st0 &= ~(1U << (10 - BIT(op, 3)));
				taken = false;
				break;
			}
			case SK_BRANCH: target = page | literal; break;
			case SK_FAR_BRANCH: target = (u32(op & 0x7f) << 16) | literal; break;
			case SK_CONDITIONAL:
				if (staged_bio_branch(op) && m_serial_check) { m_serial_check->touched = true; taken = false; break; }
				taken = sample_branch_condition(op);
				if (staged_conditional_call(op))
				{
					if (u8(op) == 0x76) { taken = taken && BIT(m_st0, 10); m_st0 &= ~u16(0x0400); }
					if (taken) data_word_w(--m_sp, m_rtn = u16(after));
				}
				if (taken) { target = page | literal; cost += delayed ? 0 : 2; }
				break;
			case SK_BANZ:
				if (staged_extended_banz(op))
					taken = long_offset_address(u8(op), op & 7, s16(fetch_word(physical_program_address(page | u16(pc + 1))))) != 0;
				else { taken = m_ar[op & 7] != 0; indirect_modify(u8(op)); }
				if (taken) { target = page | literal; cost += delayed ? 0 : 2; }
				break;
			case SK_CALL: data_word_w(--m_sp, m_rtn = u16(after)); target = page | literal; break;
			case SK_FAR_CALL:
				data_word_w(--m_sp, u16(after)); data_word_w(--m_sp, page >> 16);
				target = (u32(op & 0x7f) << 16) | literal;
				break;
			case SK_ACCUMULATOR:
			{
				bool const far = staged_accumulator_far_call(op) || staged_accumulator_far_branch(op);
				u64 const source = accumulator(BIT(op, 8));
				target = far ? source & 0x7fffff : page | u16(source);
				if (staged_accumulator_call(op))
				{
					data_word_w(--m_sp, u16(after));
					if (far) data_word_w(--m_sp, page >> 16); else m_rtn = u16(after);
				}
				break;
			}
			case SK_CONDITIONAL_RETURN:
			{
				u16 const word = op & 0xfdff;
				if ((word & 0xfe) == 2 && m_serial_check) { m_serial_check->touched = true; taken = false; break; }
				taken = (word & 0xfe) == 2 ? bool(bio()) != BIT(word, 0) : (word & 0xffef) == 0xfc20 ? BIT(m_st0, 12) == BIT(word, 4) :
					staged_accumulator_condition(word, accumulator(BIT(word, 3)));
				if (taken) { target = page | data_word_r(m_sp++); cost += delayed ? 0 : 2; }
				break;
			}
			case SK_RETURN:
				if (op == 0xf49b) { target = page | m_rtn; ++m_sp; }
				else target = page | data_word_r(m_sp++);
				if (op == 0xf4eb || op == 0xf49b) m_st1 &= ~ST1_INTM;
				break;
			case SK_FAR_RETURN:
				target = u32(data_word_r(m_sp++) & 0x7f) << 16;
				target |= data_word_r(m_sp++);
				if (BIT(op, 0)) m_st1 &= ~ST1_INTM;
				break;
			case SK_INTR:
				data_word_w(--m_sp, m_rtn = u16(next));
				if ((op & 0xffe0) == 0xf7c0) { m_st1 |= ST1_INTM; if (BIT(op, 4)) m_ifr &= ~u16(1U << (op & 15)); }
				target = page | (m_pmst & 0xff80) | ((op & 31) << 2);
				break;
			case SK_IDLE:
				if (m_serial_check) { m_serial_check->touched = true; break; }
				m_pipeline_idle_resume_address = next;
				m_pipeline_idle_resume_pending = true;
				enter_idle(BIT(op, 9) ? 2 : BIT(op, 8) ? 3 : 1);
				if (m_nmi_pending || (m_ifr & m_imr)) leave_idle();
				break;
			default: break;
			}
			m_icount -= cost; m_pipeline_cycles += cost;
			m_pipeline_alu_mode_before = mode;
			if (m_serial_check) [[unlikely]] serial_note(pc, op, false);
			if (delayed)
			{
				serial_delay(next);
				if (gap) { m_pipeline_alu_mode_before = m_st1 & 0x11f; serial_remember({m_a, m_b, m_st0, m_st1}, 1); }
			}
			if (taken && cost >= int(words) + 2) serial_remember({m_a, m_b, m_st0, m_st1}, 2);
			if (kind == SK_IDLE) { pc = next; break; }
			if (taken)
			{
				// The last words of a repeated block count even when they branch or call.
				bool const end = (m_st1 & ST1_BRAF) && u16(after - 1) == m_rea && kind != SK_BLOCK_REPEAT;
				bool const again = end && m_brc;
				if (again) --m_brc;
				if (end && !(again && (m_brc || kind == SK_CALL || kind == SK_FAR_CALL))) m_st1 &= ~ST1_BRAF;
				// A call that ended the block returns to the word after it.
				if ((kind == SK_RETURN || kind == SK_FAR_RETURN || kind == SK_CONDITIONAL_RETURN) && (m_st1 & ST1_BRAF) && u16(target) == u16(m_rea + 1))
					target = (target & 0x7f0000) | m_rsa;
				pc = target;
				last_pass();
				continue;
			}
			next = target;
			if (kind == SK_BLOCK_REPEAT) { pc = next; continue; }
		}
		if ((m_st1 & ST1_BRAF) && u16(next - 1) == m_rea)
		{
			if (m_brc)
			{
				next = (next & 0x7f0000) | m_rsa;
				if (!--m_brc) m_st1 &= ~ST1_BRAF; // from the start of the last pass
			}
			else m_st1 &= ~ST1_BRAF;
			if (!(m_st1 & ST1_BRAF)) m_serial_past[m_serial_count & 3].st1 &= ~ST1_BRAF; // not by an Execute
		}
		pc = next;
	}
	serial_leave(pc);
	return covered;
}

// Leave the state the model would hold with nothing in flight.
void tms320c54x_device::serial_leave(u32 pc)
{
	m_pipeline_fetch_address = pc;
	m_pc = u16(pc); m_xpc = pc >> 16;
	m_slot[5].valid = false;
	m_pipeline_block_start = m_pipeline_block_end_address = m_pipeline_block_fetch_remaining = 0;
	if (!(m_st1 & ST1_BRAF) || u16(pc) < m_rsa || u16(pc) > m_rea) return;
	if (!m_brc && u16(pc) != m_rsa) { m_st1 &= ~ST1_BRAF; return; }
	m_pipeline_block_start = (pc & 0x7f0000) | m_rsa;
	m_pipeline_block_end_address = (pc & 0x7f0000) | m_rea;
	m_pipeline_block_fetch_remaining = u32(m_brc) + 1;
	m_pipeline_block_active = m_pipeline_block_fetch_enabled = true;
}

// One round of the approximate mode: a serial run, or a clock of the model.
void tms320c54x_device::serial_step()
{
	if (!m_serial_force && serial_quiet())
	{
		m_pipeline_xc_active = false;
		m_pipeline_control_words = m_pipeline_decode_flush = 0;
		m_serial_moved = false;
		// Coming to rest took clocks that the program did not have.
		serial_past const &last = m_serial_past[m_serial_count & 3];
		m_pipeline_alu_mode_before = (last.st1 & 0x100) | (m_serial_ldasm ? m_st1 & 0x1f : last.st1 & 0x1f);
		if (!serial_run() && m_icount > 0) m_serial_force = 1;
		return;
	}
	u32 const fetch = m_pipeline_fetch_address, prefetched = m_serial_prefetched;
	u16 const op = m_op;
	serial_past const now{m_a, m_b, m_st0, m_st1};
	m_serial_hold = !serial_wanted();
	bool const entry = m_interrupt_entry_stage || m_pipeline_vector_pending;
	u16 const to = m_slot[4].operand_address;
	bool const move = m_slot[4].valid && staged_mvdd(m_slot[4].word) && to >= 0x60;
	u16 const old = move ? data_word_r(to) : 0;
	m_op = 0xffff; // set by Execute
	pipeline_step();
	--m_icount;
	bool const fresh = m_serial_prefetched != prefetched;
	if (m_op == 0xffff) m_op = op;
	else if (!m_slot[5].annulled)
	{
		serial_remember(now, std::max<unsigned>(1, serial_table[m_op].cost));
		if (move && staged_mvdd(m_op)) { m_serial_move_count = m_serial_count; m_serial_move_address = to; m_serial_move_old = old; }
		m_serial_ldasm = (m_op & 0xffe0) == 0xed00 || (m_op & 0xff00) == 0x3200;
		if (serial_table[m_op].cost >= ((staged_opcode_descriptor[m_op] >> 2) & 3) + 2) serial_remember({m_a, m_b, m_st0, m_st1}, 2);
	}
	if (entry) serial_remember({m_a, m_b, m_st0, m_st1}, 2);
	if (m_serial_force && fresh) --m_serial_force;
	// A transfer of control discards the words prefetched after it. Once it
	// has moved Prefetch, those held back must not be made up from its target.
	if (fresh ? m_slot[0].address != fetch : m_pipeline_fetch_address != fetch) { m_serial_moved = true; m_serial_target = m_serial_prefetched - fresh; }
	if (m_serial_moved)
	{
		unsigned const front = unsigned(m_slot[0].valid) + m_slot[1].valid, target = m_serial_prefetched - m_serial_target;
		m_pipeline_decode_flush = std::min<unsigned>(m_pipeline_decode_flush, front - std::min(front, target));
		if (target >= 2) m_serial_moved = false;
	}
	m_serial_hold = false;
}

// Runs a clock of the model and tells whether an instruction executed.
template <typename Clock> bool tms320c54x_device::serial_clock(Clock clock)
{
	u16 const op = m_op;
	m_op = 0xffff; // set by Execute
	clock();
	if (m_op != 0xffff) return !m_illegal && !m_slot[5].annulled;
	m_op = op;
	return false;
}

// Checking: a clock of the machine, compared with the last side trip.
void tms320c54x_device::serial_check_step()
{
	serial_check &c = *m_serial_check;
	if (c.rest) --c.rest;
	else if (!c.running) serial_side();
	if (c.running) m_replay_undo = &c.model;
	bool const executed = serial_clock([this] { pipeline_step(); });
	m_replay_undo = nullptr;
	--m_icount;
	if (!c.running) return;
	// The trip had no interrupt.
	if (m_interrupt_entry_stage || m_pipeline_vector_pending) { c.running = false; ++c.abandoned; return; }
	if (executed) serial_compare();
	if (c.at == c.log.size() && !m_pipeline_repeat_active && ++c.settle > 16) serial_verify();
}

void tms320c54x_device::serial_side()
{
	serial_check &c = *m_serial_check;
	int const icount = m_icount;
	u64 const cycles = m_pipeline_cycles;
	if (icount < c.SHORTEST) return;
	copy_state(c.before);
	c.log.clear(); c.undo.clear(); c.model.clear(); c.wrote.clear();
	c.at = c.settle = 0; c.touched = false; c.first = cycles;
	m_icount = std::min(icount / 2, c.LONGEST);
	m_serial_force = 0; m_serial_moved = m_serial_ldasm = false;
	m_serial_past.fill({m_a, m_b, m_st0, m_st1});
	m_serial_move_count = m_serial_count - 1;
	m_replay_undo = &c.undo;
	c.side = true;
	size_t handed = 0;
	while (m_icount > 0 && !c.touched && !m_illegal && !m_idle)
	{
		c.good = c.log.size(); c.good_undo = c.undo.size();
		size_t const logged = c.log.size();
		if (serial_clock([this] { serial_step(); }) && c.log.size() == logged) { serial_note(m_slot[5].address, m_op, false); ++handed; }
	}
	bool const stopped = m_illegal;
	if (!c.touched) { c.good = c.log.size(); c.good_undo = c.undo.size(); }
	c.side = false;
	m_replay_undo = nullptr;
	// Words written, oldest first: each was overwritten by the next to its address.
	std::map<u16, u16> now;
	c.wrote.resize(c.undo.size());
	for (size_t n = c.undo.size(); n--; )
	{
		auto const [address, old] = c.undo[n];
		auto const [entry, fresh] = now.try_emplace(address, 0);
		if (fresh) entry->second = data_word_r(address);
		c.wrote[n] = {address, entry->second};
		entry->second = old;
	}
	for (auto entry = c.undo.rbegin(); entry != c.undo.rend(); ++entry) data_word_w(entry->first, entry->second);
	std::memcpy(static_cast<tms320c54x_state *>(this), &c.before, sizeof(tms320c54x_state));
	m_pipeline_cycles = cycles; m_icount = icount;
	m_serial_force = 0; m_serial_hold = m_serial_moved = false;
	if (stopped) serial_bad(c.log.empty() ? 0 : c.log.back().pc, "stopped after " + serial_trail(c.log.size()));
	c.wrote.resize(c.good_undo); c.log.resize(c.good);
	c.running = c.good != 0;
	c.rest = c.running ? 0 : 5;
	if (c.running) { ++c.trips; c.handed += std::min(handed, c.good); }
}

// The trip's last instructions before the given one, oldest first
std::string tms320c54x_device::serial_trail(size_t end) const
{
	std::string text;
	for (size_t n = end - std::min<size_t>(end, 6); n < end; ++n) text += util::string_format("%s%06x:%04x", text.empty() ? "" : " ", m_serial_check->log[n].pc, m_serial_check->log[n].word);
	return text;
}

void tms320c54x_device::serial_bad(u32 pc, std::string &&text)
{
	auto &entry = m_serial_check->bad[pc];
	if (!entry.first++) entry.second = std::move(text);
	m_serial_check->running = false;
}

void tms320c54x_device::serial_compare()
{
	serial_check &c = *m_serial_check;
	if (c.at == c.log.size()) return;
	u32 const pc = m_slot[5].address;
	serial_check::entry const *const last = c.at ? &c.log[c.at - 1] : nullptr;
	if (last && last->loose && last->pc == pc) return; // a later copy of a repeat's body
	serial_check::entry const &e = c.log[c.at];
	if (e.pc != pc)
	{
		serial_bad(last ? last->pc : pc, util::string_format("went to %06x, model %06x; ", e.pc, pc) + serial_trail(c.at));
		return;
	}
	if (!e.loose && (e.a != (m_a & ACC_MASK) || e.b != (m_b & ACC_MASK)))
	{
		serial_bad(pc, util::string_format("a=%010x b=%010x, model a=%010x b=%010x; ", e.a, e.b, m_a & ACC_MASK, m_b & ACC_MASK) + serial_trail(c.at + 1));
		return;
	}
	++c.instructions;
	if (++c.at == c.log.size()) { c.clocks += e.clock; c.model_clocks += m_pipeline_cycles - c.first; }
}

// The model is past the trip: its writes must begin with those of the trip.
void tms320c54x_device::serial_verify()
{
	serial_check &c = *m_serial_check;
	c.running = false;
	std::map<u16, u16> now;
	std::map<u16, std::vector<u16>> wrote;
	for (size_t n = c.model.size(); n--; )
	{
		auto const [address, old] = c.model[n];
		auto const [entry, fresh] = now.try_emplace(address, 0);
		if (fresh) entry->second = data_word_r(address);
		wrote[address].push_back(entry->second);
		entry->second = old;
	}
	c.words += c.wrote.size();
	for (size_t n = 0; n < c.wrote.size(); ++n)
	{
		auto const [address, value] = c.wrote[n];
		auto &values = wrote[address];
		if (values.empty() || values.back() != value)
		{
			size_t from = 0;
			while (from + 1 < c.log.size() && c.log[from].writes <= n) ++from;
			serial_bad(c.log[from].pc, util::string_format("wrote %04x to %04x, model %s; ", value, address,
				values.empty() ? std::string("nothing") : util::string_format("%04x", values.back())) + serial_trail(from + 1));
			return;
		}
		values.pop_back();
	}
}

void tms320c54x_device::serial_report() const
{
	serial_check const &c = *m_serial_check;
	osd_printf_info("C54x approximate timing: %llu trips (%llu abandoned), %llu instructions (%llu by the model) and %llu writes checked, %u places differ, clocks %.3f of the model's\n",
		(unsigned long long)c.trips, (unsigned long long)c.abandoned, (unsigned long long)c.instructions, (unsigned long long)c.handed, (unsigned long long)c.words, unsigned(c.bad.size()),
		double(c.clocks) / std::max<u64>(1, c.model_clocks));
	std::vector<std::pair<u64, std::string>> order;
	for (auto const &[pc, entry] : c.bad) order.emplace_back(entry.first, entry.second);
	std::sort(order.rbegin(), order.rend());
	for (size_t n = 0; n < std::min<size_t>(order.size(), 60); ++n)
		osd_printf_info("C54x approximate timing: %llu times: %s\n", (unsigned long long)order[n].first, order[n].second);
}
