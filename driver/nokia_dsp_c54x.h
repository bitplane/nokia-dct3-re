// license:BSD-3-Clause
// copyright-holders:Gaz

#ifndef MAME_NOKIA_NOKIA_DSP_C54X_H
#define MAME_NOKIA_NOKIA_DSP_C54X_H

#include "cpu/tms320c54x/tms320c54x.h"
#include "nokia_cobba.h"
#include "nokia_dsp_backend.h"
#include "nokia_dspif.h"
#include "nokia_dsp_control_state.h"
#include "nokia_dsp_fire_state.h"
#include "tms320c54x_bsp_state.h"

#include <array>
#include <cstdio>
#include <memory>
#include <vector>

class nokia_dsp_c54x_device : public device_t, public nokia_dsp_backend_interface
{
public:
	nokia_dsp_c54x_device(const machine_config &mconfig, const char *tag,
			device_t *owner, u32 clock = 0);
	void set_overlay_end(u16 end) { m_overlay_end = end; }
	DECLARE_INPUT_CHANGED_MEMBER(timing_changed);
	void set_port36_handshake(bool enabled) { m_port36_handshake = enabled; }
	// MAD2 accessory serial (AccIF/FBUS) as the resident ROM6 driver uses it:
	// I/O 34 transmit word (high byte first), 35 receive word, 36 control and
	// status. Requests 0100 (transmit ready) and 0200 (receive word) share the
	// INT2 dispatcher and are acknowledged through port 1. Opt-in research
	// attachment; the byte rate is a declared policy, not a measured clock.
	void set_accif_enabled(bool enabled) { m_accif_enabled = enabled; }
	void set_accif_byte_time(attotime t) { m_accif_byte_time = t; }
	auto accif_tx_cb() { return m_accif_tx_cb.bind(); }
	void accif_rx_byte(u8 data);
	// Raw live-register observation at the modeled P04 compare edge. Packing:
	// P30:P31:P32:P04, high to low16-bit words. This is not a claim about
	// physical SCU payload latching or serial-shift completion.
	auto transfer_compare_cb() { return m_transfer_compare_cb.bind(); }
	// Explicit lab receiver substitution. External data-available exclusively
	// owns INT0, including idle capture periods; do not also inject frame pulses.
	// This is not fitted mux knowledge. Non-laboratory compositions are unchanged.
	void set_external_rf_receive(bool enabled) { m_external_rf_receive = enabled; }
	auto rf_receive_cb() { return m_rf_receive_cb.bind(); }
	auto rf_control_cb() { return m_rf_control_cb.bind(); }
	// Execution/reset state for a lab attachment, not a recovered COBBA pin.
	auto rf_reset_cb() { return m_rf_reset_cb.bind(); }
	// Counter-model facts for explicit lab wiring, not fitted pin semantics.
	attotime lab_counter_deadline(u16 target) const;
	u16 lab_counter_value() const { return frame_counter(); }
	void rf_data_available_w(int state);
	// An attached clock owns every codec transfer, including boot loopback;
	// do not also complete a word synchronously from the BDXR write.
	void set_external_codec_clock(bool enabled) { m_external_codec_clock = enabled; }
	// Completed external serial frames; these methods do not supply clocks.
	bool codec_transmit_frame(u16 &word);
	bool codec_receive_frame(u16 word);
	// Explicit completion of a frame whose TX/RX clock relationship is known.
	bool codec_duplex_frame(u16 input, u16 &output);
	// Explicit external receive pins; no clock is generated here. False means
	// the configured mode is outside the non-DLB, non-autobuffer receive subset
	// (burst, or continuous with FIG=0/1).
	bool codec_receive_clock_w(bool clock, bool sync, bool data);
	// External CLKX/FSX output state (burst, or continuous FIG=0/1);
	// driven=false represents high impedance.
	tms320c54x_bsp_state::transmit_clock_result codec_transmit_clock_w(bool clock, bool sync);

	virtual void tx_commit_w(int state) override;
	virtual void service_pending_w(int state) override { }
	virtual void doorbell_w(int state) override;
	virtual void reset_line_w(int released) override;
	virtual void power_off() override { reset_line_w(0); }
	virtual void shared_002_write_w(int state) override { }
	virtual void shared_006_write_w(int state) override { }
	virtual void shared_0fe_read_w(int state) override { }
	virtual void shared_0fe_write_w(int state) override { }
	virtual void shared_100_read_w(int state) override { }
	virtual void shared_100_write_w(int state) override { }
	virtual void mcu_shared_write(u16 byte_offset) override;

	virtual u32 tone_frequency1() const override { return 0; }
	virtual u32 tone_frequency2() const override { return 0; }
	virtual u16 tone_amplitude() const override { return 0; }

	void set_transport_tag(char const *tag) { m_transport.set_tag(tag); }
	void set_cobba_tag(char const *tag) { m_cobba.set_tag(tag); }
	void set_program_rom_tag(char const *tag) { m_program_rom.set_tag(tag); }
	void set_data_rom_tag(char const *tag) { m_data_rom.set_tag(tag); }

protected:
	virtual void device_add_mconfig(machine_config &config) override;
	virtual ioport_constructor device_input_ports() const override ATTR_COLD;
	virtual void device_start() override;
	virtual void device_reset() override;
	virtual void device_stop() override;

private:
	TIMER_CALLBACK_MEMBER(slot_timer_expired);
	TIMER_CALLBACK_MEMBER(transfer_timer_expired);
	TIMER_CALLBACK_MEMBER(frame_timer_expired);
	TIMER_CALLBACK_MEMBER(port36_complete);
	TIMER_CALLBACK_MEMBER(accif_tx_done);
	TIMER_CALLBACK_MEMBER(accif_rx_ready);
	void accif_schedule_rx();
	void arm_slot_timer(u16 quarter_symbols);
	void arm_transfer_timer(u16 quarter_symbols);
	void arm_compare_timer(emu_timer *timer, u16 quarter_symbols, u16 &delay);
	void arm_frame_timer();
	u32 frame_period() const;
	u16 frame_counter() const;
	attotime prescaler_edge() const;
	void data_map(address_map &map) ATTR_COLD;
	void io_map(address_map &map) ATTR_COLD;
	template <typename Space> void map_data_reads(Space &space, offs_t base, u16 first, u16 last);
	u16 overlay_r(offs_t offset);
	void overlay_w(offs_t offset, u16 data);
	u16 unacquired_r(offs_t offset);
	u16 unacquired_page1_r(offs_t offset);
	u16 program_escape_r(offs_t offset);
	void ovly_w(int state);
	u16 data_r(offs_t offset);
	void data_w(offs_t offset, u16 data);
	u16 io_r(offs_t offset, u16 mem_mask);
	void io_w(offs_t offset, u16 data, u16 mem_mask);
	u16 io_port_r(offs_t offset);
	void io_port_w(offs_t offset, u16 data);
	void io_census(bool write, offs_t address, u16 value, u16 mem_mask);
	void io_census_stop();
	u16 host_request() const;
	void acknowledge_host_command(u16 mask);
	void update_host_command_line();

	required_device<tms320c54x_device> m_cpu;
	required_ioport m_timing;
	required_device<nokia_dspif_device> m_transport;
	required_device<nokia_cobba_device> m_cobba;
	required_region_ptr<u16> m_program_rom;
	required_region_ptr<u16> m_data_rom;
	devcb_write64 m_transfer_compare_cb;
	devcb_read16 m_rf_receive_cb;
	devcb_write16 m_rf_control_cb;
	devcb_write_line m_rf_reset_cb;
	bool m_external_rf_receive = false;
	std::array<u16, 0x10000> m_program{};
	// Program page 1 (XPC bit 0), when the program region supplies it.
	std::unique_ptr<std::array<u16, 0x10000>> m_program_page1;
	memory_view m_overlay;
	memory_view m_overlay_page1;
	// A captured (two-page) program image has only zero padding under the
	// overlay window and nothing above page 1. Reads of either are counted
	// natively, since a Lua tap on every fetch costs half the run time.
	bool m_captured_program = false;
	u32 m_unacquired_reads = 0;
	u32 m_program_escapes = 0;
	std::array<u16, 0x10000> m_data{};
	std::array<u16, 0x100> m_io{};
	tms320c54x_bsp_state m_bsp;
	nokia_dsp_control_state m_port36;
	nokia_dsp_fire_state m_fire;
	bool m_port36_handshake = false;
	bool m_accif_enabled = false;
	attotime m_accif_byte_time = attotime::from_nsec(86806); // 10 bits at 115200
	devcb_write8 m_accif_tx_cb;
	emu_timer *m_accif_tx_timer = nullptr;
	emu_timer *m_accif_rx_timer = nullptr;
	u16 m_accif_request = 0;
	u16 m_accif_rx_word = 0;
	std::array<u8, 1024> m_accif_rx_queue{};
	u16 m_accif_rx_head = 0;
	u16 m_accif_rx_count = 0;
	emu_timer *m_port36_timer = nullptr;
	bool m_host_command_line = false;
	bool m_reset_released = false;
	u16 m_overlay_end = 0x2800;
	bool m_external_codec_clock = false;
	u16 m_host_command_vector = 0;
	// Port 2 in-service mask: a DSP register, not the MCU's shared 0aa word.
	u16 m_service_mask = 0;
	emu_timer *m_slot_timer = nullptr;
	emu_timer *m_transfer_timer = nullptr;
	emu_timer *m_frame_timer = nullptr;
	u16 m_slot_frame_length = 0;
	u16 m_slot_delay = 0;
	u16 m_transfer_delay = 0;
	u16 m_frame_counter_base = 0;
	attotime m_frame_counter_epoch;
	bool m_slot_compare_written = false;
	bool m_slot_request_pending = false;
	bool m_transfer_compare_written = false;
	bool m_transfer_request_pending = false;
	u64 m_slot_timer_expiries = 0;
	u64 m_transfer_timer_expiries = 0;
	u64 m_frame_timer_expiries = 0;
	bool m_trace_enabled = false; // -verbose
	u32 m_io_trace_count = 0;
	u32 m_rf_trace_count = 0;
	u32 m_rf_port38_reads = 0;
	u32 m_rf_port39_reads = 0;
	u16 m_rf_port31 = 0;
	u16 m_rf_port32 = 0;
	u32 m_rf_port32_writes = 0;
	u32 m_completion_strobes = 0;
	u32 m_boot_mailbox_writes = 0;
	// Passive observer census of every I/O access (rom6_native_radio.lua),
	// kept natively because a Lua tap on all ports costs a fifth of a run.
	// An observer enables it by writing the write-stream cap into this save
	// item; zero (the default) leaves the I/O path untouched.
	struct io_census_port
	{
		u32 count = 0;
		double first = 0, last = 0;
		std::vector<u32> values, pcs;
		bool values_capped = false, pcs_capped = false;
	};
	u32 m_io_census_cap = 0;
	u32 m_io_census_writes = 0;
	bool m_io_census_overflow = false;
	std::FILE *m_io_census_stream = nullptr;
	std::vector<std::unique_ptr<io_census_port>> m_io_census_ports;
};

DECLARE_DEVICE_TYPE(NOKIA_DSP_C54X, nokia_dsp_c54x_device)

#endif // MAME_NOKIA_NOKIA_DSP_C54X_H
