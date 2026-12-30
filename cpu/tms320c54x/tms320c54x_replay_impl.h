// license:BSD-3-Clause
// copyright-holders:Gaz
// Recorded-span replay: recorder, builder, run loop and check mode.
// Included by tms320c54x.cpp only; see docs/c54x_pipeline_speed.md.

// The predictor's state from m_pipeline_decode_block_body to
// m_pipeline_retd_target, with live or stale values zeroed.
void tms320c54x_device::replay_control(tms320c54x_state const &from, std::array<u8, REPLAY_CONTROL> &to)
{
	std::memcpy(to.data(), &from.m_pipeline_decode_block_body, REPLAY_CONTROL);
	auto const clear = [&] (auto const &field) {
		std::memset(to.data() + (reinterpret_cast<u8 const *>(&field) - reinterpret_cast<u8 const *>(&from.m_pipeline_decode_block_body)), 0, sizeof(field)); };
	clear(from.m_pipeline_block_fetch_remaining);
	clear(from.m_pipeline_compiler_sp_previous);
	clear(from.m_pipeline_idle_resume_address);
	clear(from.m_pipeline_return_pc);
	// Left over from finished work: nothing reads these until they are set again.
	// Stage 1 fills the first retained word and stage 2 the second.
	for (unsigned n = 0; n < 2; ++n)
		if (from.m_pipeline_retd_stage < n + 2) { clear(from.m_pipeline_retd_words[n]); clear(from.m_pipeline_retd_addresses[n]); }
	if (!from.m_pipeline_decode_remaining)
	{
		clear(from.m_pipeline_decode_extension); clear(from.m_pipeline_decode_word); clear(from.m_pipeline_decode_address);
		clear(from.m_pipeline_decode_block_body); clear(from.m_pipeline_decode_block_first_final);
	}
	if (!from.m_pipeline_bc_held)
	{
		clear(from.m_pipeline_bc_word); clear(from.m_pipeline_bc_address); clear(from.m_pipeline_bc_block_body);
		clear(from.m_pipeline_bc_block_end); clear(from.m_pipeline_bc_block_first_final);
	}
	if (!from.m_pipeline_control_words && !from.m_pipeline_delay_decode_words) { clear(from.m_pipeline_control_address); clear(from.m_pipeline_control_word); }
	if (!from.m_pipeline_block_active) { clear(from.m_pipeline_block_start); clear(from.m_pipeline_block_end_address); }
}

bool tms320c54x_device::replay_plain() const
{
	return !(m_illegal || m_idle || m_nmi_pending || (!(m_st1 & ST1_INTM) && (m_ifr & m_imr)) || m_hold.any() ||
		m_interrupt_entry_stage || m_vector_prefetch_valid || m_pipeline_vector_pending ||
		m_pipeline_repeat_active || m_pipeline_repeat_stream || m_pipeline_repeat_body_latched || m_pipeline_repeat_redirect_pending ||
		m_pipeline_retd_stage || m_pipeline_flush_front ||
		m_pipeline_idle_barrier || m_pipeline_idle_resume_pending || m_pipeline_intm_follow ||
		m_pipeline_peripheral_read_pending || m_pipeline_io_wait_remaining || m_pipeline_io_ready_required ||
		BIT(m_st1, 5) || m_pipeline_alu_mode_before != (m_st1 & 0x11f));
}

static bool replay_clear(auto const &s)
{
	return !(s.early_write_deferred | s.peripheral_wait_paid | s.io_wait_paid | s.intm_protected | s.before_intr | s.cmpt);
}

// Nothing special about the words in flight, whatever they are.
bool tms320c54x_device::replay_entry() const
{
	for (unsigned stage = 2; stage < 5; ++stage) if (m_slot[stage].valid && !replay_clear(m_slot[stage])) return false;
	return !m_slot[4].valid || m_slot[4].alu_mode == (m_st1 & 0x11f);
}

// A return that has read its target goes there whatever the recording did.
static bool replay_same_return(auto const &a, auto const &b)
{
	return !b.valid || (b.word != 0xfc00 && b.word != 0xfe00) || a.operand == b.operand;
}

static bool replay_same_slot(auto const &a, auto const &b)
{
	return a.valid == b.valid && (!a.valid || (a.address == b.address && a.word == b.word && a.physical_address == b.physical_address && a.annulled == b.annulled &&
		a.block_first_final == b.block_first_final && a.block_end == b.block_end && a.block_body == b.block_body &&
		((a.word & 0xff00) != 0x6f00 || a.immediate == b.immediate)));
}

// Called between clocks. Returns true if it advanced the core.
bool tms320c54x_device::replay_try()
{
	replay_state &r = *m_replay;
	if (r.until) { if (m_pipeline_cycles < r.until) return false; replay_verify(); }
	if (r.check_from) { r.resumed = true; r.clean = 3; r.from = r.check_from; r.from_cycle = m_pipeline_cycles; r.check_from = nullptr; }
	if (r.rec) { replay_record(); if (r.rec) return false; }
	u32 const address = m_slot[5].address;
	bool const jumped = m_slot[5].valid && (address < r.last || address > r.last + 3), resumed = r.resumed;
	if (m_slot[5].valid) r.last = address;
	r.resumed = false;
	if (resumed && r.from && m_pipeline_cycles == r.from_cycle)
	{
		if (!replay_live()) return false;
		if (replay_span *const span = replay_follow(*r.from)) return replay_run(span);
		if (m_slot[2].valid && replay_never[m_slot[2].word]) { r.clean = 0; return false; }
	}
	if (m_slot[2].valid && replay_never[m_slot[2].word]) { r.clean = 0; return false; }
	if (++r.clean < 3 || !(resumed || jumped || r.clean == 3)) return false;
	if (!replay_plain() || !replay_entry()) { r.clean = 2; return false; }
	unsigned const index = (address * 5 ^ m_slot[1].address * 3 ^ m_slot[3].address << 4) & (replay_state::SIZE - 1);
	if (r.heat[index] < replay_state::WARM) { ++r.heat[index]; return false; }
	if (r.useless[index]) { r.clean = 0; return false; } // only spans too short to use so far: try again a little further on
	std::array<u8, REPLAY_CONTROL> control;
	replay_control(*this, control);
	u8 const remaining = std::min<u32>(m_pipeline_block_fetch_remaining, 3), brc = std::min<u16>(m_brc, 2);
	u64 hash = m_pmst | u64(m_st1 & 0xffe0) << 16 | u64(remaining) << 32 | u64(brc) << 40;
	auto const mix = [&hash] (u64 value) { hash = (std::rotl(hash, 23) ^ value) * 0x9e3779b97f4a7c15ULL; };
	for (unsigned n = 0; n + 8 <= control.size(); n += 8) { u64 part; std::memcpy(&part, control.data() + n, 8); mix(part); }
	for (unsigned stage = 0; stage < 5; ++stage) mix(m_slot[stage].valid ? u64(m_slot[stage].physical_address) << 24 | m_slot[stage].word | 1ULL << 63 : stage);
	if (m_slot[4].valid && (m_slot[4].word == 0xfc00 || m_slot[4].word == 0xfe00)) mix(m_slot[4].operand);
	mix(u64(m_pipeline_xc_active) << 40 | u64(m_pipeline_xc_skip_words) << 32 | (m_pipeline_xc_active ? m_pipeline_xc_end : 0));
	hash ^= hash >> 31;
	auto &bucket = r.table[hash & (replay_state::SIZE - 1)];
	replay_span *span = bucket.get();
	unsigned variants = 0;
	for (; span; span = span->next.get())
		if (span->hash == hash && span->remaining == remaining && span->brc == brc && !((span->st1 ^ m_st1) & 0xffe0) && span->pmst == m_pmst && span->xc_active == m_pipeline_xc_active && span->xc_skip == m_pipeline_xc_skip_words && (!m_pipeline_xc_active || span->xc_end == m_pipeline_xc_end) &&
			(!m_pipeline_block_active || (span->rsa == m_rsa && span->rea == m_rea)) && span->control == control &&
			replay_same_slot(span->entry[4], m_slot[4]) && replay_same_slot(span->entry[3], m_slot[3]) && replay_same_slot(span->entry[2], m_slot[2]) &&
			replay_same_slot(span->entry[1], m_slot[1]) && replay_same_slot(span->entry[0], m_slot[0]) && replay_same_return(span->entry[4], m_slot[4]) && (++variants, replay_ready(*span)))
			break;
	if (!span)
	{
		if (variants >= replay_state::MAX_VARIANTS || r.bytes >= replay_state::MAX_BYTES || r.heat[index]++ > 20000) return false;
		// Record from here.
		r.rec = std::make_unique<replay_span>();
		r.rec->st1 = m_st1; r.rec->pmst = m_pmst; r.rec->rsa = m_rsa; r.rec->rea = m_rea; r.rec->remaining = remaining; r.rec->brc = brc; r.rec->control = control;
		r.rec->entry = m_slot; r.rec->hash = hash;
		r.rec->xc_active = m_pipeline_xc_active; r.rec->xc_skip = m_pipeline_xc_skip_words; r.rec->xc_end = m_pipeline_xc_end;
		r.rec_index = index;
		r.known = r.remaining_known = false; r.brc_base = r.remaining_base = 0;
		r.states.clear(); r.states.emplace_back(); copy_state(r.states.back().state);
		r.capture[0].valid = r.capture[1].valid = false;
		m_replay_capture = r.capture.data();
		r.cycle = m_pipeline_cycles;
		return false;
	}
	if (span->clocks.empty()) { r.clean = 0; return false; } // recorded, but too short to be worth it
	if (resumed && r.from && m_pipeline_cycles == r.from_cycle)
	{
		r.from->follow[1] = r.from->follow[0];
		r.from->follow[0] = span;
	}
	return replay_run(span);
}

// What can change between two spans without the pipeline deciding it.
bool tms320c54x_device::replay_live() const
{
	return !(m_illegal || m_idle || m_nmi_pending || (!(m_st1 & ST1_INTM) && (m_ifr & m_imr)) || m_hold.any() || BIT(m_st1, 5));
}

// A given clock of a span always leaves the same pipeline state, so what followed
// it before follows again if the registers in the key agree.
tms320c54x_device::replay_span *tms320c54x_device::replay_follow(replay_exit const &from)
{
	bool const r_active = from.block_active;
	for (replay_span *const next : from.follow)
		if (next && next->remaining == std::min<u32>(m_pipeline_block_fetch_remaining, 3) && next->brc == std::min<u16>(m_brc, 2) &&
			!((next->st1 ^ m_st1) & 0xffe0) && next->pmst == m_pmst &&
			(!r_active || (next->rsa == m_rsa && next->rea == m_rea)) && replay_same_return(next->entry[4], m_slot[4]) && replay_ready(*next))
			return next;
	return nullptr;
}

// Whether the first clock's conditions go the way they were recorded
bool tms320c54x_device::replay_ready(replay_span &span)
{
	replay_state &r = *m_replay;
	r.span = &span;
	r.end = r.stop = 1;
	for (replay_op const &op : span.before) { op.fn(*this, op); if (!r.stop) return false; }
	return true;
}

bool tms320c54x_device::replay_run(replay_span *span)
{
	replay_state &r = *m_replay;
	if (m_slot[4].valid && m_slot[4].alu_mode != (m_st1 & 0x11f)) return false;
	u64 const cycles = m_pipeline_cycles;
	int const m_icount0 = m_icount;
	replay_span *const start = span;
	int const limit = r.limit;
	int left = std::min(m_icount, limit);
	r.limit = std::numeric_limits<int>::max(); r.touched = 0;
	replay_span *done = nullptr;
	replay_exit *exit = nullptr;
	r.previous = nullptr; r.previous_span = nullptr; r.live = false;
	for (;;)
	{
		bool same = true, rom = true;
		if (span->rom_generation != m_fetch_generation) for (auto &run : span->program)
		{
			if (run.generation != m_fetch_generation) replay_map(run);
			if (run.rom) continue;
			rom = false;
			if (run.base) { if (std::memcmp(run.base, run.words.data(), run.words.size() * 2)) { same = false; break; } continue; }
			u32 at = run.first;
			for (u16 const word : run.words) if (fetch_word(at++) != word) { same = false; break; }
			if (!same) break;
		}
		if (!same) break; // the program has changed
		if (rom) span->rom_generation = m_fetch_generation;
		if (r.check && !done) { copy_state(r.before); r.undo.clear(); m_replay_undo = &r.undo; }
		r.span = span; r.base = m_pipeline_cycles; r.icount = left;
		unsigned const clocks = std::min<unsigned>(left, unsigned(span->clocks.size()));
		for (unsigned stage = 2; stage < 5; ++stage) span->slots[4 - stage] = m_slot[stage];
		r.end = span->clocks[clocks - 1].ops;
		r.stop = clocks;
		replay_op const *const ops = span->ops.data();
		r.slice = 0; r.accept = false;
		for (u32 at = 0; at < r.end; ++at) { m_replay_now = &ops[at]; ops[at].fn(*this, ops[at]); }
		m_replay_now = nullptr;
		exit = &span->clocks[r.stop - 1];
		m_pipeline_cycles = r.base;
		done = span;
		left -= int(r.stop);
		m_pipeline_cycles += r.stop;
		++r.spans; r.clocks += r.stop;
		r.previous = exit; r.previous_span = span;
		left += r.slice;
		if (r.touched || r.live) break; // a port access may have cut the slice short
		if (exit->executed) m_op = exit->op;
		for (unsigned stage = 2; stage < 5; ++stage)
			m_slot[stage] = exit->source[stage] >= 0 ? span->slots[exit->source[stage]] : span->images[exit->image[stage]];
		if (left <= 0 || r.slice || r.accept) break;
		if (exit->execute_valid)
		{
			u32 const address = exit->execute;
			if (address < m_spin.last)
			{
				// The run loop looks at backward jumps. It needs the machine's
				// state only for a loop that came round without any effect.
				if (r.check || m_state_trace || exit->execute_word == ACS_BODY[0] || exit->execute_word == BITS_BODY[0] ||
					(address == m_spin.head && m_spin.run == m_run_serial && m_spin.effects == m_effects && m_pipeline_cycles - m_spin.cycles <= SPIN_PERIOD_MAX)) break;
				if (m_pure_data_start < 0x10000) spin_backward(address);
			}
			m_spin.last = address;
		}
		if (!replay_live()) break;
		span = replay_follow(*exit);
		if (!span) break;
	}
	if (!done) return false;
	m_icount = m_icount0;
	int const ran = std::min(m_icount0, limit) - left;
	if (r.touched)
	{
		// Checking: the board must see every access once, from the model. Go
		// back and check the clocks before this one.
		int const before = int(r.touched - cycles) - 1;
		m_replay_undo = nullptr;
		replay_undo(cycles);
		if (before <= 0) return false;
		r.limit = before;
		return replay_run(start);
	}
	if (!r.live) { replay_restore(*done, *exit); if (r.accept) { pipeline_accept_interrupt(); r.live = true; } }
	m_replay_undo = nullptr;
	if (r.check)
	{
		copy_state(r.expected);
		r.memory.clear();
		for (auto const &[address, value] : r.undo) r.memory.emplace_back(address, data_word_r(address));
		replay_undo(cycles);
		r.until = cycles + ran;
		r.check_span = done; r.check_clocks = ran;
		r.check_from = r.live ? nullptr : exit;
		return false;
	}
	r.resumed = true; r.clean = 3; r.last = m_slot[5].address;
	r.from = r.live ? nullptr : exit; r.from_cycle = m_pipeline_cycles;
	m_icount = left;
	return true;
}

void tms320c54x_device::replay_undo(u64 cycles)
{
	replay_state &r = *m_replay;
	for (auto entry = r.undo.rbegin(); entry != r.undo.rend(); ++entry) data_word_w(entry->first, entry->second);
	std::memcpy(static_cast<tms320c54x_state *>(this), &r.before, sizeof(tms320c54x_state));
	m_pipeline_cycles = cycles;
}

// Checking: this clock reaches the board, which must not see it twice.
u16 tms320c54x_device::replay_touched()
{
	if (serial_touch()) return 0;
	replay_state &r = *m_replay;
	if (!r.touched) r.touched = m_pipeline_cycles;
	r.end = 0;
	return 0;
}

// Program words that are consecutive plain memory; those the board
// calls constant are compared once per change of the program map.
template <typename Run> void tms320c54x_device::replay_map(Run &run)
{
	run.generation = m_fetch_generation;
	run.base = nullptr; run.rom = false;
	u32 const last = run.first + run.words.size() - 1;
	if (last >= DIRECT_FETCH_LIMIT) return;
	u16 *base = nullptr;
	bool rom = true;
	for (u32 page = run.first >> DIRECT_SHIFT; page <= last >> DIRECT_SHIFT; ++page)
	{
		u32 const at = std::max(run.first, page << DIRECT_SHIFT);
		direct_page const &entry = m_fetch_pages[page];
		u16 *const found = entry.generation == m_fetch_generation ? entry.base : fetch_page(at);
		if (!found) return;
		u16 *const word = found + (at & ((1 << DIRECT_SHIFT) - 1));
		if (!base) base = word; else if (word != base + (at - run.first)) return;
		size_t const words = std::min<size_t>(last + 1 - at, (1 << DIRECT_SHIFT) - (at & ((1 << DIRECT_SHIFT) - 1)));
		rom &= std::any_of(m_constant_program.begin(), m_constant_program.end(), [&] (auto const &range) {
			return std::greater_equal<>()(word, range.first) && std::less_equal<>()(word + words, range.first + range.second); });
	}
	run.base = base;
	run.rom = rom && !std::memcmp(base, run.words.data(), run.words.size() * 2);
}

// Recordings hold no emulated state: forget them all.
void tms320c54x_device::replay_start()
{
	m_replay.reset();
	m_replay_undo = nullptr; m_replay_capture = nullptr; m_replay_now = nullptr;
	if (!m_replay_mode) return;
	m_replay = std::make_shared<replay_state>();
	m_replay->check = m_replay_mode == 2;
}

void tms320c54x_device::replay_operate() { pipeline_operate(m_slot[5].address); }

void tms320c54x_device::replay_restore(replay_span const &span, replay_exit const &e)
{
	u32 const fetch_remaining = m_pipeline_block_fetch_remaining, resume = m_pipeline_idle_resume_address;
	u16 const previous = m_pipeline_compiler_sp_previous, return_pc = m_pipeline_return_pc;
	std::memcpy(static_cast<void *>(&m_pipeline_decode_block_body), span.controls[e.control].data(), REPLAY_CONTROL);
	m_pipeline_block_fetch_remaining = fetch_remaining; m_pipeline_idle_resume_address = resume;
	m_pipeline_compiler_sp_previous = previous; m_pipeline_return_pc = return_pc;
	m_pipeline_xc_active = e.xc_active; m_pipeline_xc_skip_words = e.xc_skip; m_pipeline_xc_end = e.xc_end;
	for (unsigned stage = 0; stage < 6; ++stage)
		m_slot[stage] = e.source[stage] >= 0 ? span.slots[e.source[stage]] : span.images[e.image[stage]];
	if (e.kind == RC_FAST) m_slot[4].alu_mode = m_slot[5].alu_mode = m_pipeline_alu_mode_before = m_st1 & 0x11f;
	m_pc = e.pc; m_xpc = e.xpc;
	if (e.executed) m_op = e.op;
	if (m_pipeline_repeat_body_latched) m_pipeline_repeat_issue_remaining = e.issue_remaining;
}

// A fast handler reaches a register or the board: that may read the time, end
// the slice or raise an interrupt, all of which act at this clock.
u16 tms320c54x_device::replay_outside(u16 address, bool write, u16 value)
{
	replay_state &r = *m_replay;
	replay_op const &op = *m_replay_now;
	if (address < 0x20 && (address >= 6 && address < 0x1d))
	{
		if (!write) return m_data.read_word(address);
		m_data.write_word(address, value);
		return 0;
	}
	m_pipeline_cycles = r.base + op.clock;
	if (r.check && address >= 0x20) { replay_ops::bail(*this, op); return replay_touched(); }
	int const icount = m_icount = r.icount - int(op.clock - 1);
	if (write) m_data.write_word(address, value); else value = m_data.read_word(address);
	if (m_icount != icount)
	{
		r.slice += m_icount - icount;
		replay_ops::bail(*this, op);
	}
	if (m_nmi_pending || (!(m_st1 & ST1_INTM) && (m_ifr & m_imr))) { r.accept = true; replay_ops::bail(*this, op); }
	return value;
}

void tms320c54x_device::replay_capture(bool published, u64 gates, bool bubble)
{
	replay_frame &f = m_replay_capture[published];
	std::memcpy(f.control.data(), &m_pipeline_decode_block_body, REPLAY_CONTROL);
	f.xc_active = m_pipeline_xc_active; f.xc_skip = m_pipeline_xc_skip_words; f.xc_end = m_pipeline_xc_end;
	f.slots = m_slot; f.hold = m_hold; f.gates = gates; f.remaining = m_pipeline_block_fetch_remaining;
	f.st1 = m_st1; f.brc = m_brc; f.rsa = m_rsa; f.rea = m_rea; f.pc = m_pc; f.xpc = m_xpc; f.bubble = bubble; f.valid = true;
}

bool tms320c54x_device::replay_data_stages(u64 gates) { return pipeline_data_stages(gates, late_state()); }

// The recorded Decode, then the model's own Access, Read and Execute. What
// they decide is compared with the recording before Prefetch acts on it.
void tms320c54x_device::replay_data_clock(unsigned clock, unsigned index)
{
	replay_state &r = *m_replay;
	replay_span &span = *r.span;
	m_replay_now = nullptr;
	replay_data const &e = span.data[index];
	if (e.after_fast || (clock == 1 && r.previous && r.previous->kind == RC_FAST))
	{
		m_pipeline_alu_mode_before = m_st1 & 0x11f;
		if (e.source[3] >= 0) span.slots[e.source[3]].alu_mode = m_st1 & 0x11f;
	}
	for (unsigned n = 0; n < 4; ++n)
		if (e.source[n] >= 0) m_slot[n + 2] = span.slots[e.source[n]]; else m_slot[n + 2].valid = false;
	m_slot[0].valid = BIT(e.valid, 0); m_slot[1].valid = BIT(e.valid, 1);
	m_slot[0].block_body = BIT(e.valid, 6); m_slot[1].block_body = BIT(e.valid, 7);
	if (e.executed) m_op = e.op;
	u8 *const control = reinterpret_cast<u8 *>(&m_pipeline_decode_block_body);
	u32 const remaining = m_pipeline_block_fetch_remaining, resume = m_pipeline_idle_resume_address;
	u16 const previous = m_pipeline_compiler_sp_previous, return_pc = m_pipeline_return_pc;
	std::memcpy(control, span.controls[e.control].data(), REPLAY_CONTROL);
	m_pipeline_block_fetch_remaining = remaining; m_pipeline_idle_resume_address = resume;
	m_pipeline_compiler_sp_previous = previous; m_pipeline_return_pc = return_pc;
	m_pipeline_xc_active = e.xc_active; m_pipeline_xc_skip_words = e.xc_skip; m_pipeline_xc_end = e.xc_end;
	// Decode has issued this clock's copy of a repeated word. The model needs
	// the count of those left if it takes over below.
	if (m_pipeline_repeat_body_latched) m_pipeline_repeat_issue_remaining = span.clocks[clock - 1].issue_remaining;
	if (m_hold.compiler_sp_wait) --m_hold.compiler_sp_wait;
	m_pc = e.pc; m_xpc = e.xpc;
	m_pipeline_cycles = r.base + clock;
	int const icount = m_icount = r.icount - int(clock - 1);
	bool const running = replay_data_stages(e.gates);
	bool same = running;
	if (same)
	{
		// What the stages decided, apart from the counts and addresses that are data
		static auto const mask = [this] { std::array<u8, REPLAY_CONTROL> all, to; all.fill(0xff); tms320c54x_state probe; std::memset(static_cast<void *>(&probe), 0xff, sizeof(probe)); probe.m_pipeline_decode_remaining = 1; to = all;
			auto const drop = [&] (auto const &field) { std::memset(to.data() + (reinterpret_cast<u8 const *>(&field) - reinterpret_cast<u8 const *>(&m_pipeline_decode_block_body)), 0, sizeof(field)); };
			drop(m_pipeline_block_fetch_remaining); drop(m_pipeline_idle_resume_address); drop(m_pipeline_compiler_sp_previous); drop(m_pipeline_return_pc);
			return to; }();
		u8 const *const expected = span.controls[e.control_after].data();
		u8 different = 0;
		for (unsigned n = 0; n < REPLAY_CONTROL; ++n) different |= (control[n] ^ expected[n]) & mask[n];
		u64 hold_low, want_low; u32 hold_high, want_high;
		std::memcpy(&hold_low, &m_hold, 8); std::memcpy(&hold_high, reinterpret_cast<u8 const *>(&m_hold) + 8, 4);
		std::memcpy(&want_low, &e.hold, 8); std::memcpy(&want_high, reinterpret_cast<u8 const *>(&e.hold) + 8, 4);
		same = !different && m_pipeline_xc_active == e.xc_active_after && m_pipeline_xc_skip_words == e.xc_skip_after && (!m_pipeline_xc_active || m_pipeline_xc_end == e.xc_end_after) &&
			hold_low == want_low && hold_high == want_high && !((m_st1 ^ e.st1) & 0xffe0) && m_pmst == span.pmst &&
			std::min<u32>(m_pipeline_block_fetch_remaining, 3) == e.remaining && std::min<u16>(m_brc, 2) == e.brc &&
			(!e.block_active || (m_rsa == e.rsa && m_rea == e.rea)) && m_icount == icount &&
			!m_idle && !m_illegal && !m_nmi_pending && !(!(m_st1 & ST1_INTM) && (m_ifr & m_imr));
		for (unsigned stage = 0; stage < 6; ++stage) same &= m_slot[stage].valid == BIT(e.valid_after, stage);
	}
	if (!same)
	{
		for (unsigned stage = 0; stage < 2; ++stage) { bool const valid = m_slot[stage].valid; m_slot[stage] = span.images[e.front[stage]]; m_slot[stage].valid = valid; }
		if (running) { pipeline_prefetch(e.bubble, false, 0); pipeline_accept_interrupt(); }
		r.live = true; r.stop = clock; r.end = 0; r.slice = m_icount - icount;
		return;
	}
	for (unsigned n = 0; n < 4; ++n) if (e.source[n] >= 0) span.slots[e.source[n]] = m_slot[n + 2];
	if (e.prefetched_end) --m_pipeline_block_fetch_remaining;
	u16 const written = m_slot[5].operand_address;
	if (e.source[3] >= 0 && u16(written - span.low + 1) <= u16(span.high - span.low + 2)) replay_ops::bail(*this, replay_op{nullptr, nullptr, nullptr, 0, 0, clock});
}

// A held clock, or one whose bus use the recording cannot decide.
void tms320c54x_device::replay_step_clock(unsigned clock)
{
	replay_state &r = *m_replay;
	replay_span &span = *r.span;
	replay_exit const &e = span.clocks[clock - 1];
	m_replay_now = nullptr;
	if (clock > 1) replay_restore(span, span.clocks[clock - 2]);
	else if (r.previous) replay_restore(*r.previous_span, *r.previous);
	m_pipeline_cycles = r.base + clock - 1;
	int const icount = m_icount = r.icount - int(clock - 1);
	pipeline_step();
	std::array<u8, REPLAY_CONTROL> control;
	replay_control(*this, control);
	bool same = control == span.controls[e.control] && m_pipeline_xc_active == e.xc_active && m_pipeline_xc_skip_words == e.xc_skip && m_pipeline_xc_end == e.xc_end &&
		!std::memcmp(&m_hold, &e.hold, sizeof(m_hold)) && !((m_st1 ^ e.st1) & 0xffe0) && m_pmst == span.pmst &&
		std::min<u32>(m_pipeline_block_fetch_remaining, 3) == std::min<u32>(e.remaining, 3) && std::min<u16>(m_brc, 2) == std::min<u16>(e.brc, 2) &&
		(!m_pipeline_block_active || (m_rsa == e.rsa && m_rea == e.rea)) && m_icount == icount &&
		!m_idle && !m_illegal && !m_nmi_pending && !(!(m_st1 & ST1_INTM) && (m_ifr & m_imr)) && !m_interrupt_entry_stage && !m_pipeline_vector_pending;
	for (unsigned stage = 0; stage < 6 && same; ++stage)
	{
		stage_slot const &now = m_slot[stage], &then = span.images[e.image[stage]];
		same = replay_same_slot(now, then) && (!now.valid || (now.early_write_deferred == then.early_write_deferred &&
			now.peripheral_wait_paid == then.peripheral_wait_paid && now.io_wait_paid == then.io_wait_paid));
	}
	if (!same) { r.live = true; r.stop = clock; r.end = 0; r.slice = m_icount - icount; return; }
	for (unsigned stage = 2; stage < 6; ++stage) if (e.source[stage] >= 0) span.slots[e.source[stage]] = m_slot[stage];
	u16 const written = m_slot[5].operand_address;
	if (e.source[5] >= 0 && (u16(written - span.low + 1) <= u16(span.high - span.low + 2) || u16((written ^ 1) - span.low + 1) <= u16(span.high - span.low + 2)))
		replay_ops::bail(*this, replay_op{nullptr, nullptr, nullptr, 0, 0, clock});
}

// Repeated words that keep ordinary pipeline slots and take nothing from the
// repeat's own state: a literal count of them can be unrolled.
static bool replay_unrolled(u16 word)
{
	return staged_pipelined_repeat(word) && !staged_repeat_advancing_literal(word) && !staged_repeat_extension_shift(word) && !staged_firs(word) && !staged_coefficient_mac(word);
}

// One clock of the recording has just been run by the model.
void tms320c54x_device::replay_record()
{
	replay_state &r = *m_replay;
	if (m_pipeline_cycles == r.cycle) return; // slice boundary
	tms320c54x_state const &before = r.states.back().state;
	replay_frame const &front = r.capture[0], &mid = r.capture[1];
	bool const moved = front.valid && mid.valid;
	bool stop = m_pipeline_cycles != r.cycle + r.states.size() || front.valid != mid.valid || m_illegal || m_idle || m_nmi_pending ||
		(!(m_st1 & ST1_INTM) && (m_ifr & m_imr)) || m_interrupt_entry_stage || m_vector_prefetch_valid || m_pipeline_vector_pending ||
		m_pipeline_repeat_stream || m_pipeline_repeat_redirect_pending || (m_pipeline_repeat_body_latched && !replay_unrolled(m_pipeline_repeat_word)) ||
		m_pipeline_idle_barrier || m_pipeline_idle_resume_pending || BIT(m_st1, 5) || m_pmst != before.m_pmst;
	bool finish = false;
	for (unsigned stage = 2; stage < 6 && !stop; ++stage) stop = m_slot[stage].valid && (replay_never[m_slot[stage].word] || m_slot[stage].cmpt || m_slot[stage].before_intr);
	if (!stop)
	{
		u32 const was = before.m_pipeline_block_fetch_remaining, now = m_pipeline_block_fetch_remaining;
		// A taken branch inside a block restarts its fetch count from BRC.
		// Loop setup from literals leaves counts the recording knows exactly.
		bool const counted = moved && mid.slots[3].valid && mid.slots[3].word == 0x771a && !mid.slots[3].block_body, looped = moved && mid.slots[2].valid && staged_block_repeat(mid.slots[2].word);
		if (counted) { r.known = true; r.brc_base = r.states.size(); }
		if (looped) { r.remaining_base = r.states.size(); r.remaining_known = r.known; }
		bool const reload = moved && ((front.slots[4].valid && front.slots[4].block_body && staged_conditional_branch(front.slots[4].word) && !BIT(front.slots[4].word, 9) && front.slots[4].immediate) ||
			(front.slots[3].valid && front.slots[3].block_body && staged_banz(front.slots[3].word) && front.slots[3].immediate));
		if (reload || (moved && front.remaining != was)) stop = true;
		else if (!looped && (moved ? mid.remaining != front.remaining : now != was)) finish = true;
		if (!counted && m_brc != before.m_brc && m_brc != u16(before.m_brc - 1)) finish = true;
		if (!looped && (m_rsa != before.m_rsa || m_rea != before.m_rea)) finish = true;
		// One count each at most, so that a class of large counts behaves alike.
		if (!finish && !stop && !(r.remaining_known && r.remaining_base) && r.remaining_base != r.states.size()) stop = r.states[r.remaining_base].state.m_pipeline_block_fetch_remaining - now > 1;
		if (!finish && !stop && !r.known) stop = u16(r.states.front().state.m_brc - m_brc) > 1;
	}
	if (!stop)
	{
		r.states.emplace_back(); copy_state(r.states.back().state); r.states.back().frame = r.capture;
	}
	r.capture[0].valid = r.capture[1].valid = false;
	unsigned const length = r.states.size() - 1;
	bool const jumped = m_slot[5].valid && before.m_slot[5].valid && (m_slot[5].address < r.states[length ? length - 1 : 0].state.m_slot[5].address);
	bool const plain = replay_plain() && replay_entry();
	if (!stop && plain) r.plain = length;
	if (!stop && !finish && length < 120 && !(plain && ((jumped && length > 6) || length >= 64))) return;
	// Where a finish is not plain, or an ineligible clock followed, end at the last plain one.
	m_replay_capture = nullptr;
	auto span = std::move(r.rec);
	++r.recorded;
	r.states.resize(r.plain + 1);
	if (r.plain > 3) replay_build(*span, r.states);
	r.plain = 0;
	if (!span->clocks.empty()) r.shorts[r.rec_index] = 0xff;
	else if (r.shorts[r.rec_index] < 3) ++r.shorts[r.rec_index];
	r.useless[r.rec_index] = r.shorts[r.rec_index] == 3;
	r.bytes += replay_bytes(*span);
	auto &bucket = r.table[span->hash & (replay_state::SIZE - 1)];
	span->next = std::move(bucket);
	bucket = std::move(span);
}

// An absolute operand names the same register every time, so a plain read of
// it can stay on the fast path.
static bool replay_register_operand(replay_kind const &k, u16 word, u16 address)
{
	return (k.access == RA_ABS_IMM || k.access == RA_ABS_OP) && k.read == RR_MEM && !k.store && !staged_port_read(word) && !staged_port_write(word) &&
		((address >= 0x08 && address <= 0x17) || address == 0x19);
}

// The register reads that finish after the older Execute, and the auxiliary
// register reads that precede the younger Access.
static bool replay_late_register(u16 word, u16 address, auto const &older)
{
	return (older.valid && (staged_immediate_multiply(older.word) || staged_immediate_alu(older.word)) && address <= 0x0d && (address >= 0x0b) == bool(BIT(older.word, 8))) ||
		(address == 0x0e && staged_smem_special(word) && (word & 0xf000) == 0x2000);
}

static bool replay_early_register(u16 word, u16 address)
{
	return address >= 0x10 && address <= 0x17 && (staged_mmr_load(word) || (staged_memory_load(word) && ((word & 0xfc00) == 0x1000 || (word & 0xfe00) == 0x4400)) ||
		staged_absolute_add(word) || (staged_smem_arithmetic(word) && ((word & 0xfe00) == 0 || (word & 0xfe00) == 0x0800)));
}

size_t tms320c54x_device::replay_bytes(replay_span const &span)
{
	auto const size = [] (auto const &v) { return v.capacity() * sizeof(v[0]); };
	size_t bytes = sizeof(span) + size(span.before) + size(span.ops) + size(span.clocks) + size(span.data) + size(span.slots) +
		size(span.templates) + size(span.images) + size(span.controls) + size(span.program);
	for (auto const &run : span.program) bytes += size(run.words);
	return bytes;
}

void tms320c54x_device::replay_build(replay_span &span, std::vector<replay_clock> const &states)
{
	using R = replay_ops;
	unsigned const clocks = states.size() - 1;
	// How each clock can be replayed
	std::vector<u8> kinds(clocks + 1, RC_FAST);
	auto const bus = [] (stage_slot const &s) { return s.valid && (u16(s.operand_address - 0x20) < 0x40 || ((staged_mvdd(s.word) || staged_parallel_load(s.word)) && u16(s.immediate - 0x20) < 0x40)); };
	for (unsigned k = 1; k <= clocks; ++k)
	{
		tms320c54x_state const &now = states[k].state, &was = states[k - 1].state;
		static constexpr tms320c54x_state::pending_holds long_store = [] { tms320c54x_state::pending_holds h; h.long_store = true; return h; }();
		auto const holds = [] (tms320c54x_state const &state, tms320c54x_state::pending_holds const &h) { auto was = state.m_hold; was.compiler_sp_wait = 0; return !std::memcmp(&was, &h, sizeof(h)); };
		bool const sp_wait = was.m_hold.compiler_sp_wait || now.m_hold.compiler_sp_wait;
		if (!states[k].frame[0].valid)
		{
			auto const paid = [&] (unsigned stage) { return was.m_slot[stage].valid && was.m_slot[stage].io_wait_paid; };
			if (!was.m_hold.any() && !now.m_hold.any() && was.m_pipeline_io_wait_remaining && now.m_pipeline_io_wait_remaining == was.m_pipeline_io_wait_remaining - 1 && !was.m_pipeline_peripheral_read_pending &&
				(paid(3) || paid(4)) && now.m_ifr == was.m_ifr) { kinds[k] = RC_WAIT; continue; }
			kinds[k] = !sp_wait && holds(was, long_store) && holds(now, {}) && was.m_slot[5].valid && staged_dst(was.m_slot[5].word) && was.m_slot[5].operand_address >= 0x60 ? RC_FAST : RC_STEP;
			continue;
		}
		replay_frame const &front = states[k].frame[0];
		auto const &s = front.slots;
		auto const control = [&] (stage_slot const &x) { return x.valid && (staged_bus_control(x.word) || staged_timer_control(x.word) || staged_serial_control(x.word) || staged_clock_control(x.word) || staged_clock_destination_move(x.word, x.immediate)); };
		if (was.m_pipeline_peripheral_read_pending || was.m_pipeline_io_wait_remaining || was.m_pipeline_io_ready_required || bus(was.m_slot[3]) || bus(was.m_slot[4]) ||
			control(s[3]) || control(s[4]) || control(s[5]) || (s[4].valid && staged_port_read(s[4].word)) || (s[5].valid && staged_port_write(s[5].word)) ||
			(s[3].valid && staged_extended_banz(s[3].word)) || (s[3].valid && staged_xc(s[3].word) && (s[3].word & 0xfe) == 2) ||
			(s[4].valid && staged_bio_branch(s[4].word)) ||
			(s[4].valid && staged_conditional_branch(s[4].word) && !BIT(s[4].word, 9) && !replay_classify(s[4].word, s[4].immediate).guard))
			{ kinds[k] = RC_STEP; continue; }
		bool fast = holds(was, {}) && (holds(now, {}) || (holds(now, long_store) && s[5].valid && staged_dst(s[5].word))) && !((now.m_st1 ^ was.m_st1) & 0x7fff) &&
			(states[k].frame[1].remaining == front.remaining || (s[2].valid && staged_block_repeat(s[2].word))) && !(s[3].valid && s[3].block_body && (replay_classify(s[3].word, 0).access == RA_BRANCH || replay_classify(s[3].word, 0).access == RA_CALL) && !staged_conditional_branch(s[3].word)) &&
			!(s[5].valid && s[5].block_body && staged_conditional_branch(s[5].word) && BIT(s[5].word, 9)) && !(s[4].valid && s[4].block_body && staged_conditional_branch(s[4].word) && BIT(s[4].word, 9));
		for (unsigned stage = 2; stage < 6 && fast; ++stage)
		{
			if (!s[stage].valid) continue;
			replay_kind const kind = replay_classify(s[stage].word, s[stage].immediate);
			stage_slot const &after = now.m_slot[stage];
			fast = kind.ok && after.valid && !((s[stage].annulled && s[stage].word != 0xf495) | s[stage].early_write_deferred | after.early_write_deferred);
			if (sp_wait && (kind.status || BIT(decode_facts[s[stage].word], unsigned(decode_fact::data_push)))) fast = false; // may use the delayed SP
			if (stage == 3 && kind.status && s[4].valid && staged_direct_push(s[4].word) == false && (s[4].word & 0xff00) == 0x4b00) fast = false;
			if ((was.m_pipeline_repeat_active || now.m_pipeline_repeat_active) && kind.whole && !staged_short_repeat(s[stage].word) && !staged_immediate_repeat(s[stage].word)) fast = false; // repeats treat some of these differently
			if (kind.access == RA_BRC && s[stage].block_body) fast = false;
			if (kind.access == RA_RET && (front.xc_active || (was.m_st1 & ST1_BRAF))) fast = false; // may adjust those
			if (stage == 4 && s[5].valid && (kind.read & RR_POP) && (staged_direct_push(s[5].word) || s[5].word == 0x4bf8)) fast = false; // takes the word after Execute
			if (stage == 4 && s[5].valid && (kind.read & RR_PUSH) && (staged_direct_push(s[5].word) || (u8(s[4].word) == 0x0e && (s[5].word == 0x8a0e || (s[5].word & 0xfeff) == 0x880e)))) fast &= u8(s[4].word) < 0x60 && !(u8(s[4].word) == 0x0e && !staged_direct_push(s[5].word));
			if (fast && stage >= 3 && after.operand_address < 0x60 && !(replay_register_operand(kind, s[stage].word, after.operand_address) &&
				!(stage == 4 && replay_late_register(s[4].word, after.operand_address, s[5]))))
				fast = !((kind.access != RA_NONE && kind.access <= RA_XMEM) || (stage >= 4 && (kind.read & (RR_STORE | RR_XSTORE))));
		}
		kinds[k] = fast ? RC_FAST : RC_DATA;
	}
	span.slots.resize(clocks + 3);
	span.clocks.reserve(clocks);
	std::vector<stage_slot> templates;
	templates.reserve(clocks); // ops point into it
	// Snapshots repeat from clock to clock: keep one of each.
	auto const image = [&span] (stage_slot const &s) -> s16 {
		for (size_t n = span.images.size(), low = n > 16 ? n - 16 : 0; n-- > low; ) if (!std::memcmp(&span.images[n], &s, sizeof(s))) return n;
		span.images.push_back(s);
		return span.images.size() - 1; };
	auto const shared = [&span] (std::array<u8, REPLAY_CONTROL> const &control) -> u16 {
		for (size_t n = span.controls.size(), low = n > 8 ? n - 8 : 0; n-- > low; ) if (span.controls[n] == control) return n;
		span.controls.push_back(control);
		return span.controls.size() - 1; };
	std::array<s16, 6> id{-1, -1, -1, -1, -1, -1};
	for (unsigned stage = 2; stage < 5; ++stage) if (states[0].state.m_slot[stage].valid) id[stage] = 4 - stage;
	unsigned fresh = 3;
	// What the next clock decides before anything else, from registers as they are now
	auto const decide = [&] (unsigned k, std::vector<replay_op> &ops) {
		if (k >= clocks) return;
		tms320c54x_state const &now = states[k].state;
		u8 const kind = kinds[k + 1];
		auto const add = [&] (void (*fn)(tms320c54x_device &, replay_op const &), unsigned stage, u16 aux) { ops.push_back({fn, id[stage] < 0 ? nullptr : &span.slots[id[stage]], nullptr, now.m_slot[stage].word, aux, k}); };
		if (kind == RC_WAIT) return;
		if (!states[k + 1].frame[0].valid && kind == RC_FAST) return; // the second write of a double store
		if (kind == RC_STEP)
		{
			ops.push_back({&R::g_check, nullptr, nullptr, 0, 0, k});
			return;
		}
		replay_frame const &front = states[k + 1].frame[0];
		stage_slot const &s2 = now.m_slot[2], &s3 = now.m_slot[3];
		if (kind == RC_FAST && k && kinds[k] != RC_FAST) add(&R::g_alu, 4, 0);
		if (kind == RC_DATA)
			for (unsigned stage = 3; stage < 5; ++stage)
				if (now.m_slot[stage].valid) add(&R::g_bus, stage, staged_mvdd(now.m_slot[stage].word) || staged_parallel_load(now.m_slot[stage].word));
		if (s3.valid && staged_conditional_branch(s3.word) && !BIT(s3.word, 9)) add(&R::g_branch, 3, front.slots[4].immediate);
		if (s2.valid && staged_banz(s2.word)) add(&R::g_banz, 2, front.slots[3].immediate);
		if (s2.valid && (s2.word & 0xfff8) == 0x7680) add(&R::g_pointer, 2, 0); // else an early register write
		if (s2.valid && staged_xc(s2.word)) add(&R::g_xc, 2, front.slots[3].operand);
	};
	if (stage_slot const &s = states[0].state.m_slot[4]; s.valid && staged_conditional_branch(s.word) && BIT(s.word, 9))
		span.before.push_back({&R::g_decided, nullptr, nullptr, s.word, s.immediate, 0});
	decide(0, span.before);
	for (auto &op : span.before) if (op.s) op.s = nullptr; // entry slots are still in the pipeline
	span.before.erase(std::remove_if(span.before.begin(), span.before.end(), [] (replay_op const &op) { return op.fn == &R::g_bus; }), span.before.end());
	if (kinds[1] == RC_DATA) span.before.push_back({&R::g_entry_bus, nullptr, nullptr, 0, 0, 0});
	for (unsigned k = 1; k <= clocks; ++k)
	{
		tms320c54x_state const &now = states[k].state, &was = states[k - 1].state;
		bool const moved = states[k].frame[0].valid;
		u32 const first = span.ops.size();
		if (moved)
		{
			id[5] = id[4]; id[4] = id[3]; id[3] = id[2]; id[2] = -1;
			if (states[k].frame[0].slots[2].valid) { id[2] = fresh++; span.slots[id[2]] = states[k].frame[0].slots[2]; }
			for (unsigned stage = 2; stage < 6; ++stage) if (!states[k].frame[0].slots[stage].valid) id[stage] = -1;
		}
		auto const &in = moved ? states[k].frame[0].slots : now.m_slot;
		auto const kind = [&] (unsigned stage) { return id[stage] < 0 ? replay_kind() : replay_classify(in[stage].word, in[stage].immediate); };
		replay_kind const k2 = kind(2), k3 = kind(3), k4 = kind(4), k5 = kind(5);
		auto const emit = [&] (void (*fn)(tms320c54x_device &, replay_op const &), unsigned stage, u16 aux = 0, stage_slot *older = nullptr) {
			span.ops.push_back({fn, id[stage] < 0 ? nullptr : &span.slots[id[stage]], older, id[stage] < 0 ? u16(0) : in[stage].word, aux, 0}); };
		if (moved && in[1].valid)
		{
			u32 const at = in[1].physical_address;
			if (span.program.empty() || span.program.back().first + span.program.back().words.size() != at) span.program.push_back({at, {}});
			span.program.back().words.push_back(in[1].word);
			span.low = std::min<u16>(span.low, u16(at)); span.high = std::max<u16>(span.high, u16(at));
		}
		bool mixed = false; // some clock of the word now in Decode runs the model's stages
		for (unsigned n = k; n <= clocks && n < k + 4; ++n) mixed |= kinds[n] != RC_FAST;
		mixed |= clocks < k + 4 && id[2] >= 0;
		if (kinds[k] == RC_STEP)
		{
			emit(&R::c_step, 5);
			// Control does not show yet where these go.
			if (id[4] >= 0 && now.m_slot[4].valid && staged_conditional_branch(in[4].word) && BIT(in[4].word, 9)) emit(&R::g_taken, 4, now.m_slot[4].immediate);
			if (id[4] >= 0 && now.m_slot[4].valid && (k4.read & RR_RET)) emit(&R::g_ret, 4, now.m_slot[4].operand);
		}
		else if (kinds[k] == RC_WAIT) ;
		else if (!moved) emit(&R::h_dst, 5);
		else
		{
			if (now.m_pipeline_repeat_active && !was.m_pipeline_repeat_active) emit(&R::c_repeat, 5);
			// Decided before Decode
			if (k3.access == RA_BANZ) emit(&R::a_banz, 3, in[3].immediate);
			if (id[3] >= 0 && staged_xc(in[3].word)) emit(&R::a_xc, 3, in[3].operand);
			if (k4.guard && k4.access == RA_BRANCH && !BIT(in[4].word, 9)) emit(&R::set_immediate, 4, in[4].immediate);
			if (k3.access == RA_CMPR) emit(&R::a_cmpr, 3);
			// Decode samples. A literal that a later stage overwrites is put back.
			if (id[2] >= 0 && (mixed || k2.whole || kinds[k] == RC_DATA)) { templates.push_back(in[2]); emit(&R::d_slot, 2, 0, &templates.back()); }
			else if (id[2] >= 0 && (staged_opcode_descriptor[in[2].word] & 3))
			{
				if ((k2.read & (RR_PAIR | RR_T)) || k2.late_slot_t) emit(&R::d_immediate, 2, in[2].immediate);
				if (k2.access == RA_ABS_OP || k2.access == RA_LONG_OP || (k2.access <= RA_SMEM && (k2.read & (RR_MEM | RR_STORE)))) emit(&R::d_address, 2, in[2].operand_address);
			}
			bool const samples = id[2] >= 0 && BIT(decode_facts[in[2].word], unsigned(decode_fact::direct_status_sample));
			if (k2.status || samples)
			{
				int literal = -1;
				for (unsigned stage = 5; stage > 2; --stage) if (id[stage] >= 0 && (in[stage].word & 0xfe00) == 0xea00) literal = in[stage].word & 0x1ff;
				if (literal >= 0) emit(&R::const_status, 2, literal); else emit(&R::sample_status, 2);
			}
			if (k2.circular || (id[2] >= 0 && !k2.ok)) emit(&R::sample_bk, 2);
			if (id[2] >= 0 && BIT(decode_facts[in[2].word], unsigned(decode_fact::data_push))) emit(&R::sample_sp, 2);
			if (now.m_pipeline_repeat_body_latched && !was.m_pipeline_repeat_body_latched) emit(&R::c_latch, 2);
			if (kinds[k] == RC_DATA)
			{
				replay_frame const &front = states[k].frame[0], &mid = states[k].frame[1];
				replay_data d{};
				d.control = shared(front.control); d.control_after = shared(mid.control); d.gates = front.gates; d.hold = mid.hold;
				d.xc_active = front.xc_active; d.xc_skip = front.xc_skip; d.xc_end = front.xc_end; d.xc_active_after = mid.xc_active; d.xc_skip_after = mid.xc_skip; d.xc_end_after = mid.xc_end;
				d.st1 = mid.st1; d.rsa = mid.rsa; d.rea = mid.rea; d.pc = front.pc; d.xpc = front.xpc;
				d.brc = std::min<u16>(mid.brc, 2); d.remaining = std::min<u32>(mid.remaining, 3);
				d.block_active = mid.control[reinterpret_cast<u8 const *>(&m_pipeline_block_active) - reinterpret_cast<u8 const *>(&m_pipeline_decode_block_body)];
				d.prefetched_end = now.m_pipeline_block_fetch_remaining != mid.remaining;
				d.after_fast = k > 1 && kinds[k - 1] == RC_FAST;
				for (unsigned stage = 0; stage < 6; ++stage) { d.valid |= front.slots[stage].valid << stage; d.valid_after |= mid.slots[stage].valid << stage; }
				for (unsigned stage = 2; stage < 6; ++stage) d.source[stage - 2] = id[stage];
				d.valid |= front.slots[0].block_body << 6 | front.slots[1].block_body << 7;
				d.executed = d.after_fast && span.clocks.back().executed; d.op = was.m_op;
				for (unsigned stage = 0; stage < 2; ++stage) d.front[stage] = image(front.slots[stage]);
				d.bubble = front.bubble;
				emit(&R::c_data, 5, span.data.size());
				span.data.push_back(d);
				if (id[4] >= 0 && staged_conditional_branch(in[4].word) && BIT(in[4].word, 9)) emit(&R::g_taken, 4, now.m_slot[4].immediate);
				if (k4.read & RR_RET) emit(&R::g_ret, 4, now.m_slot[4].operand);
			}
			else
			{
				if (was.m_hold.compiler_sp_wait) emit(&R::c_wait, 5);
				if (k4.access == RA_MMR) emit(&R::r_mmr, 4);
				bool const early = id[4] >= 0 && replay_register_operand(k4, in[4].word, now.m_slot[4].operand_address) && replay_early_register(in[4].word, now.m_slot[4].operand_address);
				if (early) emit(&R::r_mem, 4, 0, id[5] >= 0 ? &span.slots[id[5]] : nullptr);
				if (id[3] >= 0 && (in[3].word & 0xfff8) == 0x7680) emit(&R::a_same, 3);
				if (k3.access == RA_STM) emit(&R::a_stm, 3, was.m_slot[2].immediate);
				if (id[4] >= 0 && (in[4].word & 0xfff8) == 0x7688) emit(&R::a_dec, 4);
				if (k4.read & RR_STORE) emit(&R::r_store, 4, (in[4].word & 0xff00) == 0x6f00 ? 0 : was.m_slot[3].immediate);
				if (k4.read & RR_XSTORE) emit(&R::r_xstore, 4);
				if ((k3.read & RR_STORE) && k3.status) emit(&R::a_store_sp, 3);
				if (k3.access == RA_BRC) emit(&R::a_brc, 3);
				if (k3.access == RA_CALL) emit(&R::a_call, 3);
				stage_slot *const older = k5.store ? &span.slots[id[5]] : nullptr;
				if (k4.read & RR_COPY) emit(&R::r_copy, 4, 0, older);
				if (k4.read & RR_CMPS) emit(&R::r_cmps, 4);
				u8 const mode3 = u8(in[3].word);
				switch (k3.access)
				{
				case RA_SMEM: emit(mode3 >= 0x80 && mode3 < 0x88 ? &R::a_same : mode3 >= 0x88 && mode3 < 0x90 ? &R::a_dec : mode3 >= 0x90 && mode3 < 0x98 ? &R::a_inc : &R::a_smem, 3); break;
				case RA_SMEM2: emit(&R::a_smem2, 3); break;
				case RA_ABS_IMM: emit(replay_register_operand(k3, in[3].word, was.m_slot[2].immediate) ? &R::a_register : &R::a_abs, 3, was.m_slot[2].immediate); break;
				case RA_ABS_OP: emit(replay_register_operand(k3, in[3].word, was.m_slot[2].operand_address) ? &R::a_register : &R::a_abs, 3, was.m_slot[2].operand_address); break;
				case RA_LONG_IMM: emit(&R::a_long, 3, was.m_slot[2].immediate); break;
				case RA_LONG_OP: emit(&R::a_long, 3, was.m_slot[2].operand_address); break;
				case RA_DUAL: emit(&R::a_dual, 3); break;
				case RA_PARALLEL: emit(&R::a_parallel, 3); break;
				case RA_XMEM: emit(&R::a_xmem, 3); break;
				case RA_STLM: emit(&R::a_stlm, 3); break;
				case RA_MMR: emit(&R::a_mmr, 3); break;
				case RA_MAR: emit(&R::a_mar, 3); break;
				case RA_MVDM: case RA_POPM: emit(&R::a_popm, 3); break;
				case RA_MOVE: emit(&R::a_move, 3, 0, id[5] >= 0 ? &span.slots[id[5]] : nullptr); break;
				case RA_LONG_MAR: emit(&R::a_long_mar, 3, was.m_slot[2].immediate); break;
				default: break;
				}
				// Read
				if ((k4.read & RR_MEM) && id[4] >= 0 && replay_register_operand(k4, in[4].word, now.m_slot[4].operand_address)) { if (!early) emit(&R::r_mem, 4, 0, id[5] >= 0 ? &span.slots[id[5]] : nullptr); }
				else if (k4.read & RR_MEM) emit(older ? &R::r_mem : &R::r_mem_fast, 4, 0, older);
				if (id[4] >= 0 && staged_memory_immediate_multiply(in[4].word)) emit(&R::l_t, 4);
				if (k4.read & RR_DUAL) emit(older ? &R::r_dual : &R::r_dual_fast, 4, 0, older);
				if (k4.read & RR_PARALLEL) emit(&R::r_parallel, 4, 0, older);
				if (k4.read & RR_T) emit(&R::r_t, 4);
				if (k4.read & RR_PAIR) emit(&R::r_pair, 4, 0, older);
				if (k4.read & RR_MVDD) emit(&R::r_mvdd, 4, 0, older);
				if (k4.read & RR_COND) emit(&R::r_cond, 4, 0, older);
				if (k4.read & RR_PUSH) emit(&R::r_push, 4);
				if (k4.read & RR_POP) emit(&R::r_popm, 4);
				if (id[4] >= 0 && (in[4].word & 0xfff8) == 0x7680) emit(&R::a_same, 4);
				if (k3.access == RA_FRAME) emit(&R::a_frame, 3);
				if (k4.read & RR_PSHD) emit(&R::r_pshd, 4, 0, older);
				if (k3.access == RA_PSHD) emit(&R::a_pshd, 3);
				if (k3.access == RA_RET) emit(&R::a_ret, 3);
				if (k4.read & RR_RET) emit(&R::r_ret, 4, now.m_slot[4].operand);
				// Execute
				if (id[5] >= 0 && in[5].word != 0xf495 && k5.access != RA_BRANCH && k5.access != RA_BANZ && k5.access != RA_MAR && k5.access != RA_LONG_MAR && k5.access != RA_STM &&
					k5.access != RA_MVDM && k5.access != RA_MOVE && k5.access != RA_RET && k5.access != RA_CALL && k5.access != RA_XC &&
					k5.access != RA_FRAME && k5.access != RA_MVMM && k5.access != RA_BRC && k5.access != RA_RPTB)
				{
					// Without observers, repeats or status changes only the operation itself is left.
					bool const bare = m_instruction_observer_cb.isunset() && !m_coverage && !was.m_pipeline_repeat_active && !now.m_pipeline_repeat_active && !now.m_pipeline_vector_pending;
					emit(!bare ? (k5.store ? &R::x_store : &R::x) : k5.store ? &R::y_store : execute_entry_table[in[5].word] == 75 ? &R::y_effects : &R::y, 5);
				}
				else if (id[5] >= 0 && m_coverage) emit(&R::x_count, 5);
				// After Execute
				if (k4.guard && k4.access == RA_BRANCH && BIT(in[4].word, 9)) emit(&R::g_delayed, 4, now.m_slot[4].immediate);
				if (k3.access == RA_MOVE && id[5] >= 0) emit(&R::l_move, 3);
				if (k4.access == RA_MOVE && in[4].immediate >= 0x60) emit(&R::w_move, 4);
				if (k4.read & RR_DST) emit(&R::l_dst, 4);
				if (k2.access == RA_CALL) emit(&R::s_call, 2, now.m_slot[2].immediate);
				if (k4.access == RA_CALL) emit(&R::w_call, 4);
				if (k4.late_slot_t) emit(&R::l_slot_t, 4);
				if (k4.late_operand_t) emit(&R::l_operand_t, 4);
				if (k4.late_load_t) emit(&R::l_load_t, 4);
				if (k4.late_t) emit(&R::l_t, 4);
				if (k3.access == RA_MVMM) emit(&R::a_mvmm, 3);
				if (k2.access == RA_MVMM)
				{
					unsigned const from = (in[2].word >> 4) & 15;
					bool const increment = in[3].valid && (in[3].word & 0xfcf8) == 0x8090 && (in[3].word & 7) == from;
					bool const push = from == 8 && (in[2].word & 15) < 8 && in[3].valid && staged_direct_push(in[3].word);
					emit(&R::s_mvmm, 2, push ? 2 : increment ? 1 : 0);
				}
				if (k2.access == RA_RPTB) emit(&R::s_rptb, 2);
				if (((was.m_st1 & ST1_BRAF) || k2.access == RA_RPTB) && !(now.m_st1 & ST1_BRAF)) emit(&R::c_braf, 5);
				if (now.m_brc == u16((k3.access == RA_BRC ? in[3].immediate : was.m_brc) - 1)) emit(&R::c_brc, 5);
				if (k2.access != RA_RPTB && now.m_pipeline_block_fetch_remaining != was.m_pipeline_block_fetch_remaining) emit(&R::c_remaining, 5);
			}
		}
		for (u32 at = first; at < span.ops.size(); ++at) span.ops[at].clock = k;
		if (moved) for (unsigned stage = 2; stage < 6; ++stage) if (!now.m_slot[stage].valid) id[stage] = -1; // flushed
		decide(k, span.ops);
		replay_exit e;
		e.kind = kinds[k];
		e.ops = span.ops.size();
		std::array<u8, REPLAY_CONTROL> control;
		replay_control(now, control);
		e.control = shared(control);
		e.xc_active = now.m_pipeline_xc_active; e.xc_skip = now.m_pipeline_xc_skip_words; e.xc_end = now.m_pipeline_xc_end;
		e.hold = now.m_hold; e.st1 = now.m_st1; e.brc = now.m_brc; e.rsa = now.m_rsa; e.rea = now.m_rea; e.remaining = now.m_pipeline_block_fetch_remaining;
		e.block_active = now.m_pipeline_block_active;
		e.execute = now.m_slot[5].address; e.execute_word = now.m_slot[5].word; e.execute_valid = now.m_slot[5].valid;
		e.source = id;
		for (unsigned stage = 0; stage < 6; ++stage) e.image[stage] = id[stage] < 0 || e.kind == RC_STEP ? image(now.m_slot[stage]) : -1;
		e.pc = now.m_pc; e.xpc = now.m_xpc; e.op = now.m_op;
		e.issue_remaining = now.m_pipeline_repeat_issue_remaining;
		e.executed = k5.ok || (id[5] >= 0) || (k > 1 && span.clocks.back().executed);
		span.clocks.push_back(e);
	}
	span.templates = templates;
	for (replay_op &op : span.ops) if (op.fn == &R::d_slot) op.older = span.templates.data() + (op.older - templates.data());
	span.ops.shrink_to_fit(); span.before.shrink_to_fit(); span.data.shrink_to_fit(); span.images.shrink_to_fit(); span.controls.shrink_to_fit(); span.program.shrink_to_fit();
}

// Values of finished work that nothing reads again. Replay leaves others there
// than the model does, so a saved state must not hold them.
void tms320c54x_device::clear_leftovers(tms320c54x_state &s)
{
	u32 const remaining = s.m_pipeline_block_fetch_remaining, resume = s.m_pipeline_idle_resume_address;
	u16 const previous = s.m_pipeline_compiler_sp_previous, return_pc = s.m_pipeline_return_pc;
	std::array<u8, REPLAY_CONTROL> control;
	replay_control(s, control);
	std::memcpy(static_cast<void *>(&s.m_pipeline_decode_block_body), control.data(), REPLAY_CONTROL);
	s.m_pipeline_block_fetch_remaining = remaining; s.m_pipeline_idle_resume_address = resume;
	s.m_pipeline_compiler_sp_previous = previous; s.m_pipeline_return_pc = return_pc;
	if (!s.m_pipeline_xc_active) s.m_pipeline_xc_end = 0;
	if (!s.m_pipeline_repeat_body_latched) s.m_pipeline_repeat_issue_remaining = 0;
	if (!s.m_observed_data_read) { s.m_observed_data_address = s.m_observed_data_opcode = 0; s.m_observed_data_instruction = 0; }
	for (unsigned stage = 2; stage < 6; ++stage)
	{
		stage_slot &m = s.m_slot[stage];
		if (!m.valid)
		{
			// RETD puts a word it kept into Decode, on top of the flags there.
			stage_slot const was = m;
			m = {};
			if (stage == 2 && s.m_pipeline_retd_stage) { m.block_first_final = was.block_first_final; m.block_end = was.block_end; m.block_body = was.block_body; m.annulled = was.annulled; }
			continue;
		}
		replay_kind const k = replay_classify(m.word, m.immediate);
		if (!k.ok) continue;
		bool const store = k.read & (RR_STORE | RR_XSTORE), read = stage == 4, done = stage == 5 && !s.m_hold.any() && !s.m_pipeline_io_wait_remaining && !s.m_pipeline_peripheral_read_pending;
		auto const drop = [&] (bool used, u16 &value) { if (!used || done) value = 0; };
		drop((k.status && stage < (store ? 4 : 3)) || (read && (k.read & RR_PARALLEL)) || (k.whole && k.status && stage < 4), m.direct_status);
		drop(k.circular && stage < (store || k.whole ? 4 : 3), m.bk);
		drop((k.status && store && stage == 3) || k.access == RA_MVMM || k.access == RA_FRAME || BIT(decode_facts[m.word], unsigned(decode_fact::data_push)), m.direct_sp);
		drop((k.access != RA_NONE && k.access <= RA_XMEM && stage >= 3) || (store && read) || ((k.access == RA_STLM || k.access == RA_MMR) && stage >= 3) || k.access == RA_ABS_OP || k.access == RA_LONG_OP || k.whole, m.operand_address);
		drop((!k.read && k.access == RA_NONE && !k.late_operand_t) || (read && ((k.read & ~(RR_STORE | RR_XSTORE | RR_T)) || k.late_operand_t || k.access == RA_MMR)) || (k.access == RA_CMPR && stage >= 3) || k.whole || k.access == RA_BRANCH || k.access == RA_BANZ, m.operand);
		drop(k.guard ? stage >= (k.access == RA_BANZ ? 3 : 4) : k.whole || (staged_opcode_descriptor[m.word] & 3) || (stage >= 3 && (k.read & (RR_DUAL | RR_PARALLEL))) ||
			(stage >= 4 && ((k.read & (RR_PAIR | RR_T)) || k.late_slot_t || staged_asm_store(m.word))), m.immediate);
		drop(read, m.alu_mode);
		if (done) m.intm_protected = false;
		drop((read && ((k.read & RR_PAIR) || k.late_load_t)) || (k.whole && stage >= 4), m.t);
	}
}

// The model has run the clocks of a chain that was replayed and undone. Every
// byte of state must agree, but for what clear_leftovers drops. Checking clears
// those after every clock the model runs, so one still needed would show too.
void tms320c54x_device::replay_verify()
{
	replay_state &r = *m_replay;
	r.until = 0; ++r.checked;
	clear_leftovers(*this);
	clear_leftovers(r.expected);
	std::string bad;
	if (!same_state(r.expected))
	{
		auto const *const model = reinterpret_cast<u8 const *>(static_cast<tms320c54x_state const *>(this));
		auto const *const replay = reinterpret_cast<u8 const *>(&r.expected);
		size_t const slots = reinterpret_cast<u8 const *>(&r.expected.m_slot) - replay;
		for (size_t n = 0; n < sizeof(r.expected); ++n) if (model[n] != replay[n])
		{
			if (n >= slots && n < slots + sizeof(r.expected.m_slot))
			{
				unsigned const stage = (n - slots) / sizeof(stage_slot);
				bad += util::string_format(" stage%u.%04x+%u:%02x/%02x", stage, m_slot[stage].word, unsigned((n - slots) % sizeof(stage_slot)), replay[n], model[n]);
			}
			else bad += util::string_format(" %u:%02x/%02x", unsigned(n), replay[n], model[n]);
		}
	}
	for (auto const &[address, value] : r.memory)
		if (data_word_r(address) != value) bad += util::string_format(" [%04x]:%04x/%04x", address, value, data_word_r(address));
	if (bad.empty()) return;
	std::string words;
	for (auto const &run : r.check_span->program) { words += util::string_format(" %06x:", run.first); for (u16 w : run.words) words += util::string_format(" %04x", w); }
	fatalerror("C54x replay: differs at clock %llu after %u clocks (offset:replay/model)%s; program%s\n", (unsigned long long)m_pipeline_cycles, r.check_clocks, bad, words);
}

void tms320c54x_device::replay_report() const
{
	replay_state const &r = *m_replay;
	osd_printf_info("C54x replay: replayed=%llu stepped=%llu (%.1f%%) spans=%llu recorded=%llu (%u MB)\n", (unsigned long long)r.clocks, (unsigned long long)r.stepped,
		100.0 * r.clocks / std::max<u64>(1, r.clocks + r.stepped), (unsigned long long)r.spans, (unsigned long long)r.recorded, unsigned(r.bytes >> 20));
	if (r.check) osd_printf_info("C54x replay: %llu chains checked against the model\n", (unsigned long long)r.checked);
}
