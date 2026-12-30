// license:BSD-3-Clause
// copyright-holders:Gaz

#ifndef MAME_CPU_TMS320C54X_TMS320C54X_H
#define MAME_CPU_TMS320C54X_TMS320C54X_H

#pragma once

#include <map>
#include <cstdio>
#include <cstring>
#include <type_traits>
#include <vector>

// Everything the processor itself changes while it runs. Loop skipping and the
// native loops' check mode compare and copy it whole, so a new member of this
// kind belongs here; configuration, callbacks, timers and diagnostics do not.
struct tms320c54x_state
{
	u16 m_pc = 0;
	u8 m_xpc = 0;
	u16 m_op = 0;
	u64 m_a = 0;
	u64 m_b = 0;
	u16 m_t = 0;
	u16 m_trn = 0;
	u16 m_sp = 0;
	u16 m_st0 = 0;
	u16 m_st1 = 0;
	u16 m_pmst = 0;
	u16 m_ar[8] = {};
	u16 m_brc = 0;
	u16 m_bk = 0;
	u16 m_rsa = 0;
	u16 m_rea = 0;
	u16 m_rtn = 0;
	u16 m_rptc = 0;
	u16 m_rpt_iteration = 0;
	bool m_pipeline_xc_active = false;
	u32 m_pipeline_xc_end = 0;
	u8 m_pipeline_xc_skip_words = 0;
	u16 m_ifr = 0;
	u16 m_imr = 0;
	bool m_nmi_pending = false;
	bool m_nmi_asserted = false;
	u16 m_vector_prefetch_word = 0;
	bool m_vector_prefetch_valid = false;
	u8 m_interrupt_entry_stage = 0;
	u16 m_interrupt_vector_pc = 0;
	u16 m_interrupt_stack_address = 0;
	int m_interrupt_ack_source = 0;
	u16 m_clkmd = 0;
	u16 m_swwsr = 0;
	u16 m_bscr = 0;
	u16 m_swcr = 0;
	u32 m_timer_clock = 0;
	u32 m_pending_clock = 0;
	bool m_observed_data_read = false;
	bool m_observed_mvdd_write = false;
	u16 m_observed_data_address = 0, m_observed_data_opcode = 0;
	u32 m_observed_data_instruction = 0;
	bool m_pll_locked = false;
	u16 m_tim = 0xffff;
	u16 m_prd = 0xffff;
	u16 m_tcr = 0;
	u16 m_timer_head_tim = 0xffff;
	bool m_idle = false;
	u8 m_idle_mode = 0;
	u64 m_idle_timer_ticks = 0;
	bool m_illegal = false;
	bool m_pipeline_decode_block_body = false;
	bool m_pipeline_block_active = false;
	bool m_pipeline_block_fetch_enabled = false;
	bool m_pipeline_decode_block_first_final = false;
	u32 m_pipeline_block_start = 0;
	u32 m_pipeline_block_end_address = 0;
	u32 m_pipeline_block_fetch_remaining = 0;
	bool m_pipeline_peripheral_read_pending = false;
	u8 m_pipeline_io_wait_remaining = 0;
	bool m_pipeline_io_ready_required = false;
	u16 m_pipeline_compiler_sp_previous = 0;
	bool m_pipeline_idle_barrier = false;
	bool m_pipeline_idle_resume_pending = false;
	u32 m_pipeline_idle_resume_address = 0;
	bool m_pipeline_intm_follow = false;
	u8 m_pipeline_decode_remaining = 0;
	u16 m_pipeline_decode_extension = 0;
	u16 m_pipeline_decode_word = 0;
	u32 m_pipeline_decode_address = 0;
	u32 m_pipeline_fetch_address = 0;
	u16 m_pipeline_return_pc = 0;
	bool m_pipeline_flush_front = false;
	bool m_pipeline_vector_pending = false;
	u8 m_pipeline_decode_flush = 0;
	u8 m_pipeline_control_words = 0;
	u8 m_pipeline_delay_decode_words = 0;
	u32 m_pipeline_control_address = 0;
	u16 m_pipeline_control_word = 0;
	bool m_pipeline_bc_held = false;
	u16 m_pipeline_bc_word = 0;
	u32 m_pipeline_bc_address = 0;
	bool m_pipeline_bc_block_body = false;
	bool m_pipeline_bc_block_end = false;
	bool m_pipeline_bc_block_first_final = false;
	u8 m_pipeline_retd_stage = 0;
	std::array<u16, 2> m_pipeline_retd_words = {};
	std::array<u32, 2> m_pipeline_retd_addresses = {};
	u32 m_pipeline_retd_target = 0;
	u32 m_pipeline_coefficient_source = 0;
	bool m_pipeline_repeat_coefficient_started = false;
	bool m_pipeline_repeat_active = false;
	bool m_pipeline_repeat_body_latched = false;
	bool m_pipeline_repeat_stream = false;
	bool m_pipeline_repeat_store_pending = false;
	bool m_pipeline_repeat_io_started = false;
	u16 m_pipeline_repeat_io_value = 0;
	u16 m_pipeline_repeat_store_address = 0;
	u16 m_pipeline_repeat_issue_remaining = 0;
	u16 m_pipeline_repeat_word = 0;
	u16 m_pipeline_repeat_source = 0;
	u16 m_pipeline_repeat_status = 0;
	u16 m_pipeline_repeat_sp = 0;
	u32 m_pipeline_repeat_address = 0;
	bool m_pipeline_repeat_redirect_pending = false;
	u32 m_pipeline_repeat_redirect_target = 0;
	u32 m_pipeline_write_a_target = 0;
	u32 m_pipeline_write_a_logical = 0;
	u32 m_pipeline_acc_transfer_target = 0;
	u32 m_pipeline_read_a_source = 0;
	u32 m_pipeline_repeat_program_source = 0;
	// Transfers that hold the pipeline for extra clocks, retired by
	// pipeline_service_pending_transfer. One byte each, so a clock with none
	// pending is recognised with two loads instead of a call.
	struct pending_holds
	{
		u8 compiler_sp_wait = 0;
		u8 dp_wait = 0;
		bool long_store = false;
		bool far_return = false;
		bool acc_transfer = false;
		bool cc = false;
		u8 memory_repeat_wait = 0;
		u8 mvdp_wait = 0;
		u8 write_a_wait = 0;
		u8 read_a_wait = 0;
		bool program_move = false;
		bool coefficient = false;

		bool any() const
		{
			u64 low; u32 high;
			std::memcpy(&low, this, sizeof(low));
			std::memcpy(&high, reinterpret_cast<char const *>(this) + sizeof(low), sizeof(high));
			return low | high;
		}
	};
	static_assert(sizeof(pending_holds) == 12);
	pending_holds m_hold;
	// Prefetch, Fetch, Decode, Access, Read, Execute. Addresses and words are
	// owned by their slots; no speculative instruction executes at acceptance.
	struct stage_slot
	{
		u32 address = {};
		u32 physical_address = {};
		u16 word = {};
		u16 operand_address = {};
		u16 operand = {};
		u16 immediate = {};
		u16 extension_first = {};
		u16 direct_status = {};
		u16 alu_mode = {};
		u16 t = {};
		u16 bk = {};
		u16 direct_sp = {};
		u16 far_call_stack = {};
		u8 far_call_page = {};
		bool valid = {};
		bool block_first_final = {};
		bool block_end = {};
		bool block_body = {};
		bool annulled = {};
		bool early_write_deferred = {};
		bool peripheral_wait_paid = {};
		bool io_wait_paid = {};
		bool intm_protected = {};
		bool before_intr = {}; // decoded before an accepted maskable INTR
		bool cmpt = {};
	};
	std::array<stage_slot, 6> m_slot = {};
	u16 m_pipeline_alu_mode_before = {}; // SXM and ASM one clock ago, before Execute
};
static_assert(std::is_trivially_copyable_v<tms320c54x_state>);

enum serial_kind : u8;

class tms320c54x_device : public cpu_device, private tms320c54x_state
{
public:
	tms320c54x_device(const machine_config &mconfig, const char *tag,
			device_t *owner, u32 clock);
	void set_power_on_imr(u16 value) { m_power_on_imr = value; }
	void set_extended_program(bool enabled) { m_extended_program = enabled; }
	// Input clock for TI-family PLLSTATUS timing and optional rate selection.
	void set_pll_reference_clock(u32 hz) { m_pll_reference_clock = hz; }
	void set_follow_clkmd(bool enabled) { m_follow_clkmd = enabled; }
	void set_reset_clkmd(u16 value, bool enabled = true) { m_reset_clkmd = value; m_reset_clkmd_enabled = enabled; }
	// Opt-in compatibility; retained I/O has bounded RAM-operand acceptance.
	void set_c5416_bus_profile(bool enabled) { m_c5416_bus_profile = enabled; }
	// SPRU131G table 10-2 only; no C5416 BSCR/SWCR or external RAM map implied.
	void set_standard_swwsr(bool enabled) { m_standard_swwsr = enabled; }
	unsigned external_io_wait_states() const { return software_wait_enabled() ? ((m_swwsr >> 12) & 7) * (m_c5416_bus_profile ? 1 + (m_swcr & 1) : 1) : 0; }
	unsigned clkout_divisor() const { return m_c5416_bus_profile ? 1 + ((m_bscr >> 13) & 3) : 1; }
	bool iack_output_enabled() const { return m_c5416_bus_profile && !(m_bscr & 0x1000); }
	auto clkout_divisor_cb() { return m_clkout_divisor_cb.bind(); }
	auto iack_enable_cb() { return m_iack_enable_cb.bind(); }
	auto ready_in_cb() { return m_ready_in_cb.bind(); }
	// Discard live pipeline/interrupt-entry work after fixture state changes.
	// This resets execution state, not architectural registers or peripherals.
	void reset_execution_pipeline();
	u64 pipeline_cycles() const { return m_pipeline_cycles; }
	// The board's promise that data reads at or above data_start, and all
	// program reads, have no side effects and change only between timeslices.
	// Lets execute_run skip the identical iterations of a polling loop.
	void set_pure_reads(u16 data_start) { m_pure_data_start = data_start; }
	// The board's promise that program words read directly from here never
	// change. Program space alone cannot show it: RAM may be written through
	// a handler, from data space or by the host. Replay compares all others
	// with its recordings every time.
	void set_constant_program(u16 const *base, size_t words) { m_constant_program.emplace_back(base, words); }
	auto bio_in_cb() { return m_bio_in_cb.bind(); }
	auto xf_out_cb() { return m_xf_out_cb.bind(); }
	// PMST.OVLY level, driven on every change (and at reset and state load)
	// so a board can switch its program-space overlay map.
	auto ovly_cb() { return m_ovly_cb.bind(); }
	auto peripheral_clock_stop_cb() { return m_peripheral_clock_stop_cb.bind(); }
	auto pll_clock_stop_cb() { return m_pll_clock_stop_cb.bind(); }
	auto system_clock_cb() { return m_system_clock_cb.bind(); }
	// Diagnostic Execute-entry observation, not a pin or retirement signal.
	// Offset is the logical instruction address; data is the captured opcode.
	// Observers must not modify guest state; other registers are live, not a snapshot.
	auto instruction_observer_cb() { return m_instruction_observer_cb.bind(); }
	// Valid only for the matching staged Execute entry; no bus reads or retirement claim.
	bool observe_execute_memory_multiply(offs_t address, u16 opcode, u16 &source, u16 &operand, u16 &immediate) const;
	// Matching staged accumulator-store/direct-PSHM Execute slot; no memory access or write.
	bool observe_execute_memory_store(offs_t address, u16 opcode, u16 &destination, u16 &value) const;
	// Valid only inside an actual staged operand bus read, not forwarded values,
	// debugger peeks, DMA reads or Execute/retirement. Never accesses guest memory.
	bool observe_staged_data_read(u16 address, u32 &instruction, u16 &opcode) const;
	// Actual MVDD destination bus write; source is the retained operand address.
	bool observe_staged_mvdd_write(u16 address, u32 &instruction, u16 &opcode, u16 &source) const;

	enum : unsigned
	{
		STATE_PC = 1,
		STATE_A,
		STATE_B,
		STATE_T,
		STATE_SP,
		STATE_ST0,
		STATE_ST1,
		STATE_PMST,
		STATE_AR0,
		STATE_AR1,
		STATE_AR2,
		STATE_AR3,
		STATE_AR4,
		STATE_AR5,
		STATE_AR6,
		STATE_AR7,
		STATE_BRC,
		STATE_BK,
		STATE_IFR,
		STATE_IMR,
		STATE_IDLE,
		STATE_ILLEGAL,
		STATE_XPC,
		STATE_TIM,
		STATE_PRD,
		STATE_TCR,
		STATE_TRN,
		STATE_RTN,
		STATE_RC,
		STATE_SWWSR,
		STATE_BSCR,
		STATE_SWCR,
		STATE_RSA,
		STATE_REA,
		STATE_READPC,
		STATE_TRACE,
		STATE_REPLAY,
		STATE_APPROXIMATE,
		STATE_NATIVE_LOOPS,
		STATE_EXECPC
	};

protected:
	virtual void device_start() override ATTR_COLD;
	virtual void device_reset() override ATTR_COLD;
	virtual void device_stop() override ATTR_COLD;
	virtual void device_pre_save() override;
	virtual void device_post_load() override;
	virtual void device_clock_changed() override;

	virtual u32 execute_min_cycles() const noexcept override { return 1; }
	virtual u32 execute_max_cycles() const noexcept override { return 5; }
	virtual void execute_run() override;
	virtual void execute_set_input(int inputnum, int state) override;

	virtual space_config_vector memory_space_config() const override;
	virtual std::unique_ptr<util::disasm_interface> create_disassembler() override;
	virtual void state_import(const device_state_entry &entry) override;
	virtual void state_export(const device_state_entry &entry) override;

private:
	static constexpr u64 ACC_MASK = (u64(1) << 40) - 1;
	static constexpr u16 TIMER_TDDR_MASK = 0x000f;
	static constexpr u16 TIMER_TSS = 0x0010;
	static constexpr u16 TIMER_TRB = 0x0020;
	static constexpr u16 TIMER_PSC_MASK = 0x03c0;
	static constexpr u16 TIMER_WRITABLE_MASK = 0x0c1f; // Free, Soft, TSS and TDDR; reserved bits read zero.

	TIMER_CALLBACK_MEMBER(timer_expired);
	TIMER_CALLBACK_MEMBER(pll_transition_complete);
	TIMER_CALLBACK_MEMBER(selected_clock_complete);
	void write_clkmd(u16 value);
	void publish_selected_clock();
	void update_timer_counter();
	void arm_timer();
	u64 timer_remaining_ticks() const;
	void leave_idle();
	void update_xf(bool force = false);
	void update_ovly(bool force = false);
	u16 fetch();
	u32 logical_program_address(u16 address) const { return (u32(m_extended_program ? m_xpc : 0) << 16) | address; }
	u32 physical_program_address(u32 address) const
	{
		address &= m_extended_program ? 0x7fffff : 0xffff;
		// SPRU131G 3.2.5: OVLY shares the lower 32K across extended pages.
		// DMA accesses the address space directly and does not use this CPU mapping.
		return m_extended_program && BIT(m_pmst, 5) && !(address & 0x8000) ? address & 0xffff : address;
	}
	u32 program_address(u16 address) const { return physical_program_address(logical_program_address(address)); }
	u16 data_read(u16 address);
	void data_write(u16 address, u16 value, unsigned owner_stage = 5);
	void internal_data_map(address_map &map);
	void publish_bus_controls();
	u16 register_read(u16 address);
	void register_write(u16 address, u16 value);
	u16 direct_address(u8 mode) const;
	u16 short_smem_address(u8 mode, unsigned stage = 6) const;
	u16 mmr_address(u8 mode, unsigned stage = 6);
	u16 long_offset_address(u8 mode, unsigned ar, s16 offset, unsigned stage = 6);
	bool indirect_compatibility(unsigned stage) const;
	unsigned indirect_ar(u8 mode, unsigned stage = 6) const;
	void indirect_modify(u8 mode, bool long_operand = false, unsigned stage = 6);
	void dual_modify(u8 operand, unsigned stage = 6);
	void circular_modify(unsigned ar, s16 step, unsigned stage = 6);
	void execute_register_effects(u16 op);
	bool software_wait_enabled() const { return m_standard_swwsr || m_c5416_bus_profile; }
	// Stop the core at a form or composition the model does not implement.
	// The first refusal is reported on the console, since the owner of a
	// stopped DSP otherwise just stops responding.
	template <typename... Params>
	ATTR_COLD void reject(char const *format, Params &&... args)
	{
		std::string const reason = util::string_format(format, std::forward<Params>(args)...);
		logerror("%s", reason);
		if (!m_illegal)
			osd_printf_error("%s: C54x stopped: %s", tag(), reason);
		m_illegal = true;
	}
	bool staged_bus_control(u16 op) const { return (software_wait_enabled() && op == 0x7728) || (m_c5416_bus_profile && (op == 0x7729 || op == 0x772b)); }
	bool staged_timer_control(u16 op) const { return op >= 0x7724 && op <= 0x7726; }
	bool staged_clock_control(u16 op) const { return op == 0x7758; }
	// BDXR retains its immediate until Execute, like BSPC. It must not use
	// the address-generator STM early-write path. Peripheral phase is partial.
	bool staged_serial_control(u16 op) const { return op == 0x7721 || op == 0x7722; }
	bool accept_interrupt();
	void interrupt_entry_step();
	void reset_pipeline();
	// A completed retained transfer still consumes its clock without advancing slots.
	enum class pipeline_cycle_result { proceed, consumed, rejected };
	pipeline_cycle_result pipeline_service_bus_wait();
	pipeline_cycle_result pipeline_service_pending_transfer();
	struct pipeline_arbitration_result
	{
		pipeline_cycle_result cycle;
		// Captured before slot advancement; consumed by this clock's Read path.
		bool defer_clock_read;
	};
	pipeline_arbitration_result pipeline_arbitrate_peripheral();
	void pipeline_step();
	bool pipeline_execute();
	bool pipeline_operate(u32 address);
	void coverage_count(u32 address, u16 word);
	void pipeline_publish_read_results(u64 gates, bool smem_t_product_read);
	void pipeline_prefetch(bool prefetch_bubble, bool software_intr_prefetch, u32 software_intr_physical);
	void pipeline_accept_interrupt();
	void pipeline_delay_compiler_sp(u16 previous);
	void pipeline_begin_repeat_stream();
	void pipeline_repeat_port();
	void pipeline_finish_repeat_iteration();
	void pipeline_resume_after_repeat();
	void pipeline_request_coefficient(u16 address);
	void pipeline_update_braf(u32 address);
	bool pipeline_early_braf_clear(unsigned stage, u16 value) const;
	void pipeline_restore_block_on_return(u32 address);
	void enter_idle(u8 mode);
	u64 data_operand(u16 value) const;
	u64 shifted_by_t(u16 memory, u16 t) const;
	u16 add_memory_word(u16 value, u16 immediate, bool publish_status = true);
	u16 pipeline_read_data(u16 address, unsigned stage = 4);
	u16 pipeline_observed_read(u16 address, unsigned stage);
	u16 pipeline_store_word() const;
	u16 pipeline_rmw_word(bool publish_status);
	bool pipeline_mapped_accumulator_write(u16 address) const;
	u64 shifted_load(u64 source, int shift, bool destination_b);
	u64 add_sub(u64 source, u64 operand, bool subtract, bool destination_b, bool partial_carry = false);
	u64 conditional_subtract(u64 source, u16 memory, bool destination_b);
	void long_word_arithmetic(u16 op, u16 high, u16 low_word, u16 t);
	void accumulator_memory_multiply(u16 op, u16 memory);
	void polynomial_step(u16 memory, u16 t);
	void square_accumulate_result(u16 word, u16 memory);
	void register_product_result(u16 word, u16 t);
	u64 memory_t_multiply(u16 op, u16 memory, u16 t, u64 source);
	s64 multiply_product(s64 product) const;
	u64 multiply_result(s64 result, bool destination_b);
	u32 saturated_store(u64 value, bool sign_extension) const;
	u64 arithmetic_shift_right(u64 value, unsigned shift) const;
	// SXM and ASM as the executing instruction sees them: its own Read sample
	// (SPRU131G tables 7-20/7-22). A repeated instruction keeps one context.
	u16 alu_mode() const { return m_pipeline_repeat_stream ? m_st1 : m_slot[5].alu_mode; }
	bool sxm() const { return BIT(alu_mode(), 8); }
	// A right shift extends the sign only while SXM is set.
	u64 shift_accumulator(u64 value, int shift) const
	{
		return shift < 0 ? sxm() ? arithmetic_shift_right(value, -shift) : value >> -shift :
				(value << shift) & ACC_MASK;
	}
	// Single-address operand of the repeated instruction: indirect, SP or DP relative.
	u16 repeat_smem_address(u8 mode)
	{
		return BIT(mode, 7) ? short_smem_address(mode) : BIT(m_pipeline_repeat_status, 14)
				? u16(m_pipeline_repeat_sp + mode) : u16((m_pipeline_repeat_status & 0x1ff) << 7) | mode;
	}
	bool sample_branch_condition(u16 word);
	u64 &accumulator(bool b) { return b ? m_b : m_a; }

	address_space_config m_program_config;
	address_space_config m_data_config;
	address_space_config m_io_config;
	devcb_read_line m_bio_in_cb;
	devcb_read_line m_ready_in_cb;
	devcb_write_line m_xf_out_cb;
	bool m_xf_level = true;
	devcb_write_line m_ovly_cb;
	bool m_ovly_level = false;
	devcb_write_line m_peripheral_clock_stop_cb;
	devcb_write_line m_pll_clock_stop_cb;

	memory_access<23, 1, -1, ENDIANNESS_LITTLE>::cache m_cache;
	memory_access<23, 1, -1, ENDIANNESS_LITTLE>::specific m_program;
	memory_access<16, 1, -1, ENDIANNESS_LITTLE>::specific m_data;
	memory_access<16, 1, -1, ENDIANNESS_LITTLE>::specific m_io;

	// Direct word pointers for 64-word pages that are plain memory (no
	// handler, tap or view boundary inside). A page whose base is null takes
	// the ordinary access path. Any map change (an OVLY view switch, a tap or
	// watchpoint) bumps the generation, so pages are rebuilt on next use.
	struct direct_page { u16 *base = nullptr; u32 generation = 0; };
	static constexpr unsigned DIRECT_SHIFT = 6;
	static constexpr u32 DIRECT_FETCH_LIMIT = 0x20000;
	std::unique_ptr<direct_page[]> m_fetch_pages, m_data_read_pages, m_data_write_pages;
	u32 m_fetch_generation = 1, m_data_read_generation = 1, m_data_write_generation = 1;
	util::notifier_subscription m_program_change, m_data_change;
	template <typename Lookup> static u16 *direct_page_base(u32 first, Lookup &&lookup);
	u16 *fetch_page(u32 address);
	u16 *data_read_page(u16 address);
	u16 *data_write_page(u16 address);
	u16 fetch_word(u32 address)
	{
		if (address < DIRECT_FETCH_LIMIT)
		{
			direct_page const &page = m_fetch_pages[address >> DIRECT_SHIFT];
			u16 *const base = page.generation == m_fetch_generation ? page.base : fetch_page(address);
			if (base) return base[address & ((1 << DIRECT_SHIFT) - 1)];
		}
		return m_cache.read_word(address);
	}

	u32 m_debug_pc = 0;
	u32 m_debug_pipeline_pc = 0xffffffff;
	u16 m_debug_timer = 0;
	u16 m_power_on_imr = 0;
	bool m_extended_program = false;
	bool m_c5416_bus_profile = false;
	bool m_standard_swwsr = false;
	devcb_write8 m_clkout_divisor_cb;
	devcb_write_line m_iack_enable_cb;
	u32 m_pll_reference_clock = 0;
	bool m_follow_clkmd = false;
	u16 m_reset_clkmd = 0;
	bool m_reset_clkmd_enabled = false;
	u32 m_reset_clock = 0;
	emu_timer *m_clock_timer = nullptr;
	devcb_write32 m_system_clock_cb;
	devcb_write16 m_instruction_observer_cb;
	emu_timer *m_pll_timer = nullptr;
	emu_timer *m_timer = nullptr;
	u64 m_pipeline_cycles = 0;
	// Allocated only for explicit verbose coverage; never architectural state.
	struct opcode_coverage
	{
		static constexpr unsigned MAX_TUPLES = 4096;
		std::array<u32, 0x10000> first_pc{};
		std::array<u64, 0x10000> count{};
		struct extension_observation { u32 first_pc; u64 count = 0; };
		std::map<std::array<u16, 4>, extension_observation> extensions;
		u64 dropped_tuples = 0;
	};
	// Each pipeline stage's slot: the instruction it holds and what that
	// instruction has sampled so far. Slots move one stage older per clock.
	std::unique_ptr<opcode_coverage> m_coverage;
	// Development state-trace oracle (see start_state_trace).
	bool m_state_trace = false;
	u8 m_debug_trace = 0;
	u64 m_state_trace_hash = 0;
	std::vector<memory_passthrough_handler> m_state_trace_taps;
	void start_state_trace();
	void trace_mix(u64 value);
	void trace_cycle();
	void trace_clock(std::array<u64, 7> const &values);
	// Spin skipping (see spin_backward). Every access with an effect outside
	// the core bumps m_effects; reads below m_pure_data_start count too.
	static constexpr unsigned SPIN_PERIOD_MAX = 64;
	struct spin_watch
	{
		u32 head = ~0U;
		u32 last = ~0U;
		u32 run = 0;
		u64 cycles = 0;
		u64 effects = 0;
		u64 period = 0;
		bool armed = false;
	};
	u32 m_pure_data_start = 0x10000;
	std::vector<std::pair<u16 const *, size_t>> m_constant_program;
	u64 m_effects = 0;
	u32 m_run_serial = 0;
	spin_watch m_spin;
	tms320c54x_state m_spin_state;
	std::array<std::array<u64, 7>, SPIN_PERIOD_MAX> m_spin_trace{};
	// Opcodes counted by coverage since the last backward jump.
	std::array<u16, SPIN_PERIOD_MAX> m_spin_ops{};
	unsigned m_spin_op_count = 0;
	void spin_backward(u32 address);
	bool same_state(tms320c54x_state const &other) const { return !std::memcmp(static_cast<tms320c54x_state const *>(this), &other, sizeof(other)); }
	void copy_state(tms320c54x_state &to) const { std::memcpy(&to, static_cast<tms320c54x_state const *>(this), sizeof(to)); }
	// Native add-compare-select loop (see acs_loop). The check mode runs the
	// model over the same clocks and compares everything.
	enum : u8 { ACS_OFF, ACS_ON, ACS_CHECK };
	u8 m_acs_mode = ACS_ON;
	struct acs_check
	{
		u64 until = 0;
		tms320c54x_state expected;
		std::vector<std::pair<u16, u16>> memory;
		bool bits = false;
		std::array<u64, 2> passed{}; // butterfly, bit loop
	};
	std::unique_ptr<acs_check> m_acs_check;
	std::vector<std::pair<u16, u16>> *m_acs_undo = nullptr;
	void acs_loop(bool bits);
	// Recorded-span replay (tms320c54x_replay.h). REPLAY: 0 off, 1 on, 2 check
	// every chain against the model.
	static constexpr size_t REPLAY_CONTROL = offsetof(tms320c54x_state, m_pipeline_retd_target) - offsetof(tms320c54x_state, m_pipeline_decode_block_body);
	struct replay_op; struct replay_frame; struct replay_clock; struct replay_data; struct replay_exit; struct replay_span; struct replay_state; struct replay_ops;
	std::shared_ptr<replay_state> m_replay; // shared: its type is complete only in the .cpp
	u8 m_replay_mode = 1;
	replay_op const *m_replay_now = nullptr;                    // the fast handler running
	replay_frame *m_replay_capture = nullptr;                   // recording: where a clock puts its frames
	std::vector<std::pair<u16, u16>> *m_replay_undo = nullptr;  // checking: words overwritten
	void replay_start();
	void replay_report() const;
	static void replay_control(tms320c54x_state const &from, std::array<u8, REPLAY_CONTROL> &to);
	bool replay_plain() const;
	bool replay_entry() const;
	bool replay_live() const;
	bool replay_try();
	replay_span *replay_follow(replay_exit const &from);
	bool replay_ready(replay_span &span);
	bool replay_run(replay_span *span);
	void replay_restore(replay_span const &span, replay_exit const &e);
	void replay_operate();
	void replay_data_clock(unsigned clock, unsigned index);
	bool replay_data_stages(u64 gates);
	void replay_step_clock(unsigned clock);
	u16 replay_outside(u16 address, bool write, u16 value);
	u16 replay_touched();
	template <typename Run> void replay_map(Run &run);
	void replay_capture(bool published, u64 gates, bool bubble);
	void replay_record();
	void replay_build(replay_span &span, std::vector<replay_clock> const &states);
	static size_t replay_bytes(replay_span const &span);
	void replay_undo(u64 cycles);
	void replay_verify();
	static void clear_leftovers(tms320c54x_state &s); // also before a save
	// Approximate timing (tms320c54x_serial.h). APPROXIMATE: 0 off, 1 on, 2
	// check windows of instructions against the model.
	struct serial_check;
	std::shared_ptr<serial_check> m_serial_check;
	u8 m_serial_mode = 0;
	u8 m_serial_force = 0;      // words the model must still prefetch
	bool m_serial_hold = false, m_serial_moved = false; // the model is coming to rest: no prefetch
	u32 m_serial_prefetched = 0, m_serial_target = 0; // words, and those before the last redirection
	struct serial_past { u64 a = 0, b = 0; u16 st0 = 0, st1 = 0; };
	std::array<serial_past, 4> m_serial_past;
	u32 m_serial_count = 0, m_serial_cost = 0;
	u32 m_serial_move_count = ~0U; // instruction of the last MVDD, the word it wrote and what was there
	u16 m_serial_move_address = 0, m_serial_move_old = 0;
	bool m_serial_ldasm = false; // the last instruction was LD ASM, which has no latency
	void serial_remember(serial_past const &before, unsigned cost);
	u16 serial_read(u16 address);
	void serial_move(u16 address, u16 value);
	void serial_start();
	bool serial_quiet() const;
	bool serial_wanted();
	u16 serial_address(u8 mode, u16 offset, bool pair = false);
	void serial_dual(u16 word, u16 &x, u16 &y);
	void serial_operate(u16 op, enum serial_kind kind, u32 pc, unsigned issue, unsigned left);
	void serial_note(u32 pc, u16 word, bool loose);
	unsigned serial_instruction(u16 op, u32 pc);
	unsigned serial_covers(u32 pc);
	bool serial_delay_covers(u32 pc);
	void serial_delay(u32 pc);
	void serial_interrupt(u32 &pc);
	bool serial_run();
	void serial_leave(u32 pc);
	void serial_step();
	void serial_check_step();
	void serial_side();
	template <typename Clock> bool serial_clock(Clock clock);
	void serial_bad(u32 pc, std::string &&text);
	std::string serial_trail(size_t end) const;
	void serial_compare();
	void serial_verify();
	void serial_report() const;
	bool serial_model() const;
	bool serial_touch();
	struct late_state { u8 entry_stage = 0; bool software_intr_prefetch = false; u32 software_intr_target = 0; bool defer_clock_read = false; };
	bool pipeline_data_stages(u64 gates, late_state const &late);
	bool acs_quiet(unsigned words, unsigned fetched) const;
	bool acs_plain(u16 first, unsigned words, bool write);
	bool acs_ready(unsigned iterations);
	bool bits_ready();
	void bits_run(unsigned iterations);
	void acs_run(unsigned iterations);
	void acs_store(u16 address, u16 value);
	void acs_verify();
	u16 data_word_r(u16 address)
	{
		m_effects += address < m_pure_data_start;
		direct_page const &page = m_data_read_pages[address >> DIRECT_SHIFT];
		u16 *const base = page.generation == m_data_read_generation ? page.base : data_read_page(address);
		if (base) return base[address & ((1 << DIRECT_SHIFT) - 1)];
		if (m_replay_now) [[unlikely]] return replay_outside(address, false, 0);
		if (m_replay_undo && address >= 0x20 && !serial_model()) [[unlikely]] return replay_touched();
		return m_data.read_word(address);
	}
	void data_word_w(u16 address, u16 value)
	{
		++m_effects;
		direct_page const &page = m_data_write_pages[address >> DIRECT_SHIFT];
		u16 *const base = page.generation == m_data_write_generation ? page.base : data_write_page(address);
		if (m_replay_undo && base) [[unlikely]] m_replay_undo->emplace_back(address, base[address & ((1 << DIRECT_SHIFT) - 1)]);
		if (base) base[address & ((1 << DIRECT_SHIFT) - 1)] = value;
		else if (m_replay_now) [[unlikely]] replay_outside(address, true, value);
		else if (m_replay_undo && address >= 0x20 && !serial_model()) [[unlikely]] replay_touched();
		else m_data.write_word(address, value);
	}
	void program_word_w(u32 address, u16 value) { if (m_replay_undo && serial_touch()) return; ++m_effects; m_program.write_word(address, value); }
	u16 io_word_r(u16 address) { if (m_replay_undo && serial_touch()) return 0; ++m_effects; return m_io.read_word(address); }
	void io_word_w(u16 address, u16 value) { if (m_replay_undo && serial_touch()) return; ++m_effects; m_io.write_word(address, value); }
	bool bio() { if (m_replay_undo && serial_touch()) return false; ++m_effects; return m_bio_in_cb(); }
	bool ready() { if (m_replay_undo && serial_touch()) return true; ++m_effects; return m_ready_in_cb(); }
	int m_icount = 0;
};

DECLARE_DEVICE_TYPE(TMS320C54X, tms320c54x_device)

#endif // MAME_CPU_TMS320C54X_TMS320C54X_H
