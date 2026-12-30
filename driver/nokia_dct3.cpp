// license:BSD-3-Clause
// copyright-holders:Sandro Ronco, Gaz
/*
    Driver for Nokia phones based on the Texas Instruments MAD2 family
    (ARM7TDMI + DSP). The Nokia 3210 uses MAD2PR1; later products use other
    revisions, including MAD2WD1.

    Driver based on documentation found here:
        http://nokix.sourceforge.net/help/blacksphere/sub_050main.htm
        http://tudor.rdslink.ro/MADos/

*/

// if anybody has solid information to aid in the emulation of this (or other phones) please contribute.

#include "emu.h"
#include "emuopts.h"
#include "nokia_dct3_state.h"
#include "nokia_dct3_research.h"

#include <algorithm>
#include <array>
#include <optional>
#include <unordered_map>

#include "cpu/arm7/arm7.h"
#include "cpu/tms320c54x/tms320c54x.h"
#include "machine/i2cmem.h"
#include "machine/clock.h"
#include "machine/intelfsh.h"
#include "sound/beep.h"
#include "speaker.h"
#include "video/pcd8544.h"
#include "video/sed1520.h"
#include "multibyte.h"

#include "nokia_ccont.h"
#include "nokia_cobba.h"
#include "nokia_dsp_c54x.h"
#include "nokia_dsp_hle.h"
#include "nokia_dspif.h"
#include "nokia_external_service.h"
#include "nokia_gensio.h"
#include "nokia_gsm_call_adapter.h"
#include "nokia_gsm_network.h"
#include "nokia_gsm_session.h"
#include "nokia_gsm_voice_peer.h"
#include "nokia_lapdm_link.h"
#include "nokia_kbgpio.h"
#include "nokia_mad2.h"
#include "nokia_mad2_pcm.h"
#include "nokia_mbus.h"
#include "nokia_mbus_terminal.h"
#include "nokia_pup.h"
#include "nokia_radio_peer.h"
#include "nokia_sim_card.h"
#include "nokia_simi.h"
#include "nokia_uif.h"

#include "emupal.h"
#include "screen.h"

#include <cstring>

#define LOG_CCONT_RTC               (1U << 3)
#define LOG_CCONT_WATCHDOG          (1U << 4)
#define LOG_DISPLAY                 (1U << 5)
#define LOG_DISPLAY_IO              (1U << 6)
#define LOG_DISPLAY_PROFILE         (1U << 7)
#define LOG_DSP_BOUNDARY            (1U << 8)
#define LOG_DSP_SHARED              (1U << 9)
#define LOG_GENSIO                  (1U << 10)
#define LOG_MAD2_CLOCKS             (1U << 12)
#define LOG_MAD2_INTERRUPTS         (1U << 13)
#define LOG_MAD2_LEDGER             (1U << 14)
#define LOG_MAD2_TIMERS             (1U << 15)
#define LOG_MBUS                    (1U << 16)
#define LOG_FLASH                   (1U << 17)

#define VERBOSE (LOG_CCONT_RTC | LOG_CCONT_WATCHDOG | LOG_DISPLAY | LOG_DISPLAY_IO | \
		LOG_DISPLAY_PROFILE | LOG_DSP_BOUNDARY | LOG_DSP_SHARED | LOG_GENSIO | \
		LOG_MAD2_CLOCKS | LOG_MAD2_INTERRUPTS | LOG_MAD2_LEDGER | \
		LOG_MAD2_TIMERS | LOG_MBUS | LOG_FLASH)
#include "logmacro.h"

namespace nokia_dct3 {

static const char * nokia_mad2_reg_desc(uint8_t offset)
{
	switch(offset)
	{
	case 0x00:  return "[CTSI] DCT3 ASIC version Primary hardware version (r)";
	case 0x01:  return "[CTSI] MCU reset control register (rw)";
	case 0x02:  return "[CTSI] DSP reset control register (rw)";
	case 0x03:  return "[CTSI] ASIC watchdog write register (w)";
	case 0x04:  return "[CTSI] Timer 1 counter (MSB) (r)";
	case 0x05:  return "[CTSI] Timer 1 counter (LSB) (r)";
	case 0x06:  return "[CTSI] Timer 1 destination (MSB) (r)";
	case 0x07:  return "[CTSI] Timer 1 destination (LSB) (r)";
	case 0x08:  return "[CTSI] FIQ lines active (rw)";
	case 0x09:  return "[CTSI] IRQ lines active (rw)";
	case 0x0A:  return "[CTSI] FIQ lines mask (rw)";
	case 0x0B:  return "[CTSI] IRQ lines mask (rw)";
	case 0x0C:  return "[CTSI] Interrupt control register (rw)";
	case 0x0D:  return "[CTSI] Peripheral clock gates (bit 5 SIM clock) (rw)";
	case 0x0E:  return "[CTSI] External three-bit status input (r)";
	case 0x0F:  return "[CTSI] Programmable timer clock divider (rw)";
	case 0x10:  return "[CTSI] Programmable timer counter (MSB) (r)";
	case 0x11:  return "[CTSI] Programmable timer counter (LSB) (r)";
	case 0x12:  return "[CTSI] Programmable timer destination (MSB) (rw)";
	case 0x13:  return "[CTSI] Programmable timer destination (LSB) (rw)";
	case 0x15:  return "[PUP] PUP control (rw)";
	case 0x16:  return "[CTSI] FIQ 8 (timer?) interrupt control (rw)";
	case 0x18:  return "[MBUS] control (rw)";
	case 0x19:  return "[MBUS] status (rw)";
	case 0x1A:  return "[MBUS] RX/TX (rw)";
	case 0x1B:  return "[PUP] Vibrator mode and parameter (w)";
	case 0x1C:  return "[PUP] Buzzer clock divider high (w)";
	case 0x1D:  return "[PUP] Buzzer clock divider low (w)";
	case 0x1E:  return "[PUP] Buzzer volume (w)";
	case 0x20:  return "[PUP] McuGenIO signal lines (rw)";
	case 0x22:  return "[PUP] ? (?)";
	case 0x24:  return "[PUP] McuGenIO I/O direction (rw)";
	case 0x28:  return "[UIF/KBGPIO] Keyboard ROW signal lines (rw)";
	case 0x29:  return "[UIF/KBGPIO] Keyboard ROW ?? (rw)";
	case 0x2A:  return "[UIF/KBGPIO] Keyboard COL signal lines (rw)";
	case 0x2B:  return "[UIF/KBGPIO] Keyboard COL ?? (rw)";
	case 0x2C:  return "[UIF/GENSIO] CCont write (w)";
	case 0x2D:  return "[UIF/GENSIO] GENSIO start transaction (w)";
	case 0x2E:  return "[UIF/GENSIO] LCD data write (w)";
	case 0x30:  return "[UIF] CTRL I/O 0 signal latch (rw)";
	case 0x31:  return "[UIF] CTRL I/O 1 signal latch (rw)";
	case 0x32:  return "[UIF] CTRL I/O 2 signal latch (rw)";
	case 0x33:  return "[UIF] CTRL I/O 3 signal latch (rw)";
	case 0x36:  return "[SIMI] SIM UART TxD (w)";
	case 0x37:  return "[SIMI] SIM UART RxD (r)";
	case 0x38:  return "[SIMI] SIM UART Interrupt Identification (r)";
	case 0x39:  return "[SIMI] SIM Control (rw)";
	case 0x3A:  return "[SIMI] SIM Clock Control (rw)";
	case 0x3B:  return "[SIMI] SIM UART TxD Low Water Mark (?)";
	case 0x3C:  return "[SIMI] SIM UART RxD queue fill (r)";
	case 0x3D:  return "[SIMI] SIM RxD flags (?)";
	case 0x3E:  return "[SIMI] SIM TxD flags (?)";
	case 0x3F:  return "[SIMI] SIM UART TxD queue fill (r)";
	case 0x68:  return "[UIF/KBGPIO] Keyboard ROW ?? 2 (rw)";
	case 0x69:  return "[UIF/KBGPIO] Keyboard ROW interrupt (rw)";
	case 0x6A:  return "[UIF/KBGPIO] Keyboard COL ?? 2 (rw)";
	case 0x6B:  return "[UIF/KBGPIO] Keyboard COL interrupt mask (rw)";
	case 0x6C:  return "[UIF/GENSIO] CCont read (r)";
	case 0x6D:  return "[UIF/GENSIO] GENSIO status (r)";
	case 0x6E:  return "[UIF/GENSIO] LCD command write (w)";
	case 0x6F:  return "[UIF/GENSIO] GENSIO ?? (3/SELECT1) (?)";
	case 0x70:  return "[UIF] CTRL I/O 0 I/O direction (1) (rw)";
	case 0x71:  return "[UIF] CTRL I/O 1 I/O direction (1) (rw)";
	case 0x72:  return "[UIF] CTRL I/O 2 I/O direction (1) (rw)";
	case 0x73:  return "[UIF] CTRL I/O 3 I/O direction (1) (rw)";
	case 0xA8:  return "[UIF/KBGPIO] Keyboard ROW I/O direction (rw)";
	case 0xA9:  return "[UIF/KBGPIO] Keyboard ROW ?? 3 (rw)";
	case 0xAA:  return "[UIF/KBGPIO] Keyboard COL I/O direction 0=in 1=out (rw)";
	case 0xAB:  return "[UIF/KBGPIO] Keyboard COL ?? 3 (rw)";
	case 0xAD:  return "[UIF/GENSIO] GENSIO ?? (1/SELECT2) (?)";
	case 0xAE:  return "[UIF/GENSIO] GENSIO ?? (2/SELECT2) (?)";
	case 0xAF:  return "[UIF/GENSIO] GENSIO ?? (3/SELECT2) (?)";
	case 0xB0:  return "[UIF] CTRL I/O 0 I/O direction (2) (rw)";
	case 0xB1:  return "[UIF] CTRL I/O 1 I/O direction (2) (rw)";
	case 0xB2:  return "[UIF] CTRL I/O 2 I/O direction (2) (rw)";
	case 0xB3:  return "[UIF] CTRL I/O 3 I/O direction (2) (rw)";
	case 0xED:  return "[UIF/GENSIO] GENSIO ?? (1/SELECT3) (?)";
	case 0xEE:  return "[UIF/GENSIO] GENSIO ?? (2/SELECT3) (?)";
	case 0xEF:  return "[UIF/GENSIO] GENSIO ?? (3/SELECT3) (?)";
	case 0xF0:  return "[UIF] CTRL I/O 0 input (r)";
	case 0xF1:  return "[UIF] CTRL I/O 1 input (r)";
	case 0xF2:  return "[UIF] CTRL I/O 2 input (r)";
	case 0xF3:  return "[UIF] CTRL I/O 3 input (r)";
	default:    return "<Unknown>";
	}
}

// ============================================================================
// Firmware-address traces are quarantined in nokia_dct3_trace.inc. Add no
// forced firmware results or messages. See docs/driver_structure.md.
// ============================================================================
void nokia_dct3_state::machine_start()
{
	// Keep the semantic seam as a device_interface so a future cpu_device can
	// implement it without inheriting device_t twice.
	if (bool(m_dsp_hle) == bool(m_dsp_c54x))
		throw emu_fatalerror("Nokia DCT3 configuration requires exactly one DSP backend");
	m_dsp_backend = m_dsp_c54x ?
			static_cast<nokia_dsp_backend_interface *>(&*m_dsp_c54x) :
			static_cast<nokia_dsp_backend_interface *>(&*m_dsp_hle);

	// Passive research logging uses MAME's standard -verbose switch.  Product
	// composition and hardware timing are configured by machine_config.
	m_trace_enabled = machine().options().verbose();
	if (m_trace_enabled && m_dsp_c54x)
		machine().add_notifier(MACHINE_NOTIFY_EXIT, machine_notify_delegate(&nokia_dct3_state::xcpu_report, this));
	m_pup->set_trace(m_trace_enabled);
	m_kbgpio->set_trace(m_trace_enabled);
	// A BIOS-specific override replaces the whole bootstrap contract rather
	// than mutating one phase. Products without a matching evidenced variant
	// retain their base contract and cannot inherit another image's tokens.
	if (m_dsp_hle && m_product.dsp_bootstrap_override &&
			system_bios() == m_product.dsp_bootstrap_override->bios)
		m_dsp_hle->set_bootstrap_contract(
				m_product.dsp_bootstrap_override->contract);
	m_ram = std::make_unique<uint16_t[]>((NOKIA_RAM_END - NOKIA_RAM_BASE) >> 1);

	m_timer_watchdog = timer_alloc(FUNC(nokia_dct3_state::timer_watchdog), this);
	save_pointer(NAME(m_ram), (NOKIA_RAM_END - NOKIA_RAM_BASE) >> 1);
	save_item(NAME(m_ccont_irq_state));
	save_item(NAME(m_baseband_powered));
	save_item(NAME(m_mad2_regs));
	save_item(NAME(m_mcuif_regs));
	// The MU-4 HLE (5510 keyboard) and the AccIF logger: without these a
	// restored 5510 drops every key until the phone sends another frame.
	save_item(NAME(m_mu4_fbus_saved));
	save_item(NAME(m_mu4_fbus_saved_count));
	save_item(NAME(m_mu4_fbus_seq));
	save_item(NAME(m_mu4_powerup_sent));
	machine().save().register_presave(save_prepost_delegate(FUNC(nokia_dct3_state::pre_save), this));
	machine().save().register_postload(save_prepost_delegate(FUNC(nokia_dct3_state::post_load), this));
}

void nokia_dct3_state::pre_save()
{
	if (m_mu4_fbus_in.size() > m_mu4_fbus_saved.size())
		logerror("mu4_fbus: %u-byte partial frame truncated in save\n", unsigned(m_mu4_fbus_in.size()));
	m_mu4_fbus_saved_count = std::min(m_mu4_fbus_in.size(), m_mu4_fbus_saved.size());
	std::copy_n(m_mu4_fbus_in.begin(), m_mu4_fbus_saved_count, m_mu4_fbus_saved.begin());
}

void nokia_dct3_state::post_load()
{
	m_mu4_fbus_in.assign(m_mu4_fbus_saved.begin(), m_mu4_fbus_saved.begin() + m_mu4_fbus_saved_count);
	dsp_tone_update_w(1);
}

void nokia_dct3_state::apply_product_config(nokia_product_config const &product)
{
	m_product = product;
	if (m_dsp_hle)
		m_dsp_hle->set_bootstrap_contract(product.dsp_bootstrap);
	m_mad2->set_dsp_reset_wiring_contract(product.dsp_reset_wiring);
	m_mad2->set_clock_stop_enabled(product.mad2_clock_stop);
	m_mad2->set_sleep_wake_irq3(product.mad2_sleep_wake_irq3);
	m_mad2->set_sleep_wake_enable(product.mad2_sleep_wake_enable);
	m_mbus->set_timer_clock_enabled(product.mbus_timer_enabled);
	m_mbus_terminal->set_enabled(product.mbus_terminal);
	m_kbgpio->set_wiring_contract(product.keypad_wiring);
	m_gensio->set_wiring_contract(product.gensio_wiring);
	m_pup->set_eeprom_scl_bit(product.pup_eeprom_scl_bit);
	if (!product.display.valid())
		fatalerror("DCT3: invalid product display geometry %ux%u/%ux%u",
				product.display.controller_width,
				product.display.controller_height,
				product.display.visible_width,
				product.display.visible_height);
	m_lcd->set_geometry(product.display.controller_width,
			product.display.controller_height, product.display.visible_width,
			product.display.visible_height);
	m_lcd->set_x_mirror(product.display.x_mirror);
	screen_device *const screen = subdevice<screen_device>("screen");
	screen->set_size(product.display.visible_width, product.display.visible_height);
	screen->set_visarea(0, product.display.visible_width - 1,
			0, product.display.visible_height - 1);
	if (m_dsp_hle)
	{
		m_dsp_hle->set_service_enabled(product.dsp_service);
		m_dsp_hle->set_external_service_enabled(product.external_service_transport);
		m_dsp_hle->set_service_control_contract(product.dsp_service_control);
		m_dsp_hle->set_service_delay_us(product.dsp_service_delay_us);
		m_dsp_hle->set_peer_poll_ms(product.dsp_peer_poll_ms);
		m_dsp_hle->set_speech_control_contract(product.dsp_speech_control);
		m_dsp_hle->set_tone_control_contract(product.dsp_tone_control);
	}
	m_mad2_pcm->set_bus_profile(product.cobba_pcm);
	m_cobba->set_pcm_sample_bits(product.cobba_pcm.sample_bits);
	// This explicitly configures the HLE's internal-handset path. A future
	// real DSP backend must instead select paths through COBBA's serial
	// control transport; MCU speech state must never mutate this fallback.
	m_cobba->set_hle_voice_profile(product.cobba_hle_voice);
	m_external_service_peer->set_application_contract(product.external_service);
	m_sim_card->set_subscriber_profile(product.subscriber);
	m_gsm_network->set_subscriber_profile(product.subscriber);
	m_external_service_peer->set_enabled(product.external_service_transport);
	m_radio_peer->set_protocol_contract(product.radio);
	m_radio_peer->set_enabled(product.radio.enabled());
}

void nokia_dct3_state::apply_sms_config()
{
	static constexpr std::array PROFILES = {
		nokia_gsm_network_device::sms_profile::valid,
		nokia_gsm_network_device::sms_profile::two_sequential,
		nokia_gsm_network_device::sms_profile::duplicate,
		nokia_gsm_network_device::sms_profile::invalid_originating_address,
		nokia_gsm_network_device::sms_profile::unsupported_dcs,
		nokia_gsm_network_device::sms_profile::truncated_user_data,
		nokia_gsm_network_device::sms_profile::inconsistent_user_data_length,
		nokia_gsm_network_device::sms_profile::fill_capacity
	};
	static constexpr std::array OUTCOMES = {
		nokia_gsm_network_device::outgoing_sms_outcome::accept,
		nokia_gsm_network_device::outgoing_sms_outcome::rp_error,
		nokia_gsm_network_device::outgoing_sms_outcome::cp_silence,
		nokia_gsm_network_device::outgoing_sms_outcome::rp_silence
	};
	static constexpr std::array EMS_PROFILES = {
		nokia_gsm_network_device::ems_profile::none,
		nokia_gsm_network_device::ems_profile::formatted_ucs2,
		nokia_gsm_network_device::ems_profile::plain_ucs2,
		nokia_gsm_network_device::ems_profile::malformed_formatting
	};
	const u8 config = m_sms_config.read_safe(0x00);
	m_gsm_network->set_sms_profile(PROFILES[config & 0x07]);
	m_gsm_network->set_ems_profile(
			EMS_PROFILES[m_ems_config.read_safe(0x00) & 0x03]);
	m_gsm_network->set_outgoing_sms_outcome(OUTCOMES[(config >> 3) & 3]);
}

void nokia_dct3_state::machine_reset()
{
	reset_board_state(true);
}

void nokia_dct3_state::reset_board_state(bool clear_sram)
{
	if (clear_sram)
		std::fill_n(m_ram.get(), (NOKIA_RAM_END - NOKIA_RAM_BASE) >> 1, 0);

	// The MAD2 mask ROM is undumped. Its established exit contract branches to
	// flash at 0x200040, so execute that branch through the normal ARM reset
	// vector instead of forcing CPU state. Products with an unidentified MAD
	// revision retain an erased reset-vector frontier rather than borrowing
	// this HLE.
	if (m_product.boot_rom_hle)
	{
		m_ram[0] = u16(NOKIA_BOOT_HLE_BRANCH >> 16);
		m_ram[1] = u16(NOKIA_BOOT_HLE_BRANCH);
	}

	memset(m_mad2_regs, 0, 0x100);
	dsp_tone_update_w(1);
	std::fill(std::begin(m_mad2_trace_read), std::end(m_mad2_trace_read), false);
	std::fill(std::begin(m_mad2_trace_write), std::end(m_mad2_trace_write), false);
	std::fill(std::begin(m_dspif_trace_read), std::end(m_dspif_trace_read), false);
	std::fill(std::begin(m_dspif_trace_write), std::end(m_dspif_trace_write), false);
	m_dsp_shared_trace_reads.clear();
	std::fill(std::begin(m_mcuif_trace_read), std::end(m_mcuif_trace_read), false);
	std::fill(std::begin(m_mcuif_trace_write), std::end(m_mcuif_trace_write), false);
	std::fill(std::begin(m_mcuif_regs), std::end(m_mcuif_regs), 0);
	m_gensio_trace_count = 0;
	m_display_io_trace_count = 0;
	m_mad2_timer_trace_count = 0;
	m_mad2_interrupt_trace_count = 0;
	m_mad2_clock_trace_count = 0;
	m_mbus_trace_count = 0;
	const u8 hardware = m_hw_config.read_safe(0x3f);
	if (BIT(m_diag_config.read_safe(0x00), 0))
		machine().logerror("dspif_fixture: conformance=%02x\n", m_dspif->run_conformance_checks());
	if (BIT(m_diag_config.read_safe(0x00), 1))
		machine().logerror("cobba_fixture: control_conformance=%02x\n",
				m_cobba->run_control_conformance_checks());
	// Load the deterministic product-level selector tuple. Electrical signal
	// names and units remain deliberately unassigned where board evidence is absent.
	for (unsigned id = 0; id < 8; id++)
		m_ccont->set_adc_source(id, m_product.ccont_board.channel_defaults[id]);
	m_mad2->set_external_status(m_product.mad2_external_status);
	const u8 research_external_status = m_research_external_status.read_safe(0xff);
	if (research_external_status <= 7)
	{
		m_mad2->set_external_status(research_external_status);
		machine().logerror("mad2_external_config: raw=%x external_input=1\n", research_external_status);
	}
	const u16 research_adc0 = m_research_adc0.read_safe(0xffff);
	if (research_adc0 <= 0x3ff)
	{
		m_ccont->set_adc_source(0, research_adc0);
		machine().logerror("ccont_adc0_config: raw=%03x external_input=1\n", research_adc0);
	}
	const u16 research_adc2 = m_research_adc2.read_safe(0xffff);
	if (research_adc2 <= 0x3ff)
	{
		m_ccont->set_adc_source(2, research_adc2);
		machine().logerror("ccont_adc2_config: raw=%03x external_input=1\n", research_adc2);
	}
	m_ccont->set_wddisx_grounded(m_product.ccont_wddisx_grounded);
	m_ccont->set_ready(BIT(hardware, 0));
	m_simi->set_enabled(m_product.simi_controller && BIT(hardware, 1));
	m_simi->set_card_present(m_product.synthetic_sim_card && BIT(hardware, 1) &&
			!BIT(m_sim_removed.read_safe(0x00), 0));
	if (m_dsp_hle)
	{
		m_dsp_hle->set_service_enabled(m_product.dsp_service && BIT(hardware, 2));
		m_dsp_hle->set_external_service_enabled(
				m_product.external_service_transport && BIT(hardware, 3));
	}
	m_external_service_peer->set_enabled(
			m_product.external_service_transport && BIT(hardware, 3));
	m_radio_peer->set_enabled(m_product.radio.enabled() && BIT(hardware, 4));
	m_mad2_pcm->set_enabled(BIT(hardware, 5));
	const u16 network = m_network_config.read_safe(0x00);
	apply_sms_config();
	m_gsm_network->set_ussd_outcome(
			nokia_gsm_network_device::ussd_outcome(
					m_ussd_config.read_safe(0x00) & 0x07));
	static constexpr std::array SMART_MESSAGE_PROFILES = {
		nokia_gsm_network_device::smart_message_profile::valid,
		nokia_gsm_network_device::smart_message_profile::missing_second_part,
		nokia_gsm_network_device::smart_message_profile::mismatched_reference,
		nokia_gsm_network_device::smart_message_profile::incorrect_total,
		nokia_gsm_network_device::smart_message_profile::duplicate_first_part,
		nokia_gsm_network_device::smart_message_profile::second_part_first,
		nokia_gsm_network_device::smart_message_profile::wrong_destination_port,
		nokia_gsm_network_device::smart_message_profile::truncated_udh,
		nokia_gsm_network_device::smart_message_profile::invalid_rtpl_command,
		nokia_gsm_network_device::smart_message_profile::missing_rtpl_terminator,
		nokia_gsm_network_device::smart_message_profile::stale_then_valid
	};
	const unsigned smart_message_profile =
			m_smart_message_config.read_safe(0x00) & 0x0f;
	m_gsm_network->set_smart_message_profile(
			SMART_MESSAGE_PROFILES[
					std::min<unsigned>(smart_message_profile,
							SMART_MESSAGE_PROFILES.size() - 1)]);
	static constexpr std::array CELL_PROFILES = {
		nokia_gsm_network_device::cell_profile::suitable,
		nokia_gsm_network_device::cell_profile::barred,
		nokia_gsm_network_device::cell_profile::unattainable_rxlev,
		nokia_gsm_network_device::cell_profile::unavailable
	};
	static constexpr std::array PAGING_PROFILES = {
		nokia_gsm_network_device::paging_profile::matched,
		nokia_gsm_network_device::paging_profile::wrong_group,
		nokia_gsm_network_device::paging_profile::unmatched_identity,
		nokia_gsm_network_device::paging_profile::malformed_request
	};
	m_gsm_network->set_assignment_profile(
			BIT(m_assignment_config.read_safe(0x00), 0) ?
				nokia_gsm_network_device::assignment_profile::
						mismatched_request_reference :
				nokia_gsm_network_device::assignment_profile::
						matched_request);
	m_gsm_network->set_paging_profile(
			PAGING_PROFILES[m_page_config.read_safe(0x00) & 0x03]);
	static constexpr std::array OUTGOING_CALL_OUTCOMES = {
		nokia_gsm_network_device::outgoing_call_outcome::connect,
		nokia_gsm_network_device::outgoing_call_outcome::busy,
		nokia_gsm_network_device::outgoing_call_outcome::no_answer,
		nokia_gsm_network_device::outgoing_call_outcome::service_reject
	};
	m_gsm_network->set_outgoing_call_outcome(
			OUTGOING_CALL_OUTCOMES[
					m_outgoing_call_config.read_safe(0x00) & 0x03]);
	m_gsm_session->set_outgoing_decision_delay_ms(
			BIT(m_outgoing_call_delay_config.read_safe(0x00), 0) ? 3000 : 0);
	const bool host_call_adapter =
			BIT(m_outgoing_call_host_config.read_safe(0x00), 0);
	m_gsm_session->set_outgoing_fallback_enabled(!host_call_adapter);
	m_gsm_session->set_outgoing_sms_fallback_enabled(!host_call_adapter);
	m_gsm_session->set_ussd_fallback_enabled(!host_call_adapter);
	m_gsm_call_adapter->set_enabled(host_call_adapter);
	m_radio_peer->set_host_voice_peer(host_call_adapter);
	static constexpr std::array CIPHER_ALGORITHMS = {
		gsm::a5::algorithm::a5_0,
		gsm::a5::algorithm::a5_1
	};
	m_gsm_network->set_cipher_algorithm(
			CIPHER_ALGORITHMS[m_cipher_config.read_safe(0x00) & 0x01]);
	m_gsm_network->set_periodic_update_timer(
			gsm::mobility::periodic_update_timer(
					BIT(m_mobility_config.read_safe(0x00), 0) ? 1 : 0));
	static constexpr std::array MOBILITY_PROFILES = {
		nokia_gsm_network_device::mobility_profile::single_cell,
		nokia_gsm_network_device::mobility_profile::two_cell_same_lac,
		nokia_gsm_network_device::mobility_profile::two_cell_different_lac,
		nokia_gsm_network_device::mobility_profile::two_cell_loss_recovery,
		nokia_gsm_network_device::mobility_profile::two_cell_persistent_loss,
		nokia_gsm_network_device::mobility_profile::two_cell_stable,
		nokia_gsm_network_device::mobility_profile::two_cell_delayed_persistent_loss,
		nokia_gsm_network_device::mobility_profile::single_cell
	};
	m_gsm_network->set_mobility_profile(
			MOBILITY_PROFILES[
					(m_mobility_config.read_safe(0x00) >> 1) & 0x07]);
	// The laboratory topology is independently configurable in GSM 900 or
	// DCS 1800 terms. ARFCNs 823/824 are adjacent DCS carriers; this is network
	// composition, not a product-specific acquisition outcome.
	switch ((m_neighbour_config.read_safe(0x00) >> 2) & 0x03)
	{
	case 1:
		m_gsm_network->set_cell_carriers(88, 89);
		break;
	case 2:
		m_gsm_network->set_cell_carriers(823, 824);
		break;
	case 3:
		m_gsm_network->set_cell_carriers(1, 823);
		break;
	default:
		break;
	}
	if (BIT(m_neighbour_config.read_safe(0x00), 5))
		m_gsm_network->set_cell_carriers(86, 87);
	if (BIT(m_neighbour_config.read_safe(0x00), 7))
		m_gsm_network->set_cell_carriers(60, 61);
	if (BIT(m_neighbour_config.read_safe(0x00), 8))
		m_gsm_network->set_cell_carriers(4, 5);
	if (BIT(m_neighbour_config.read_safe(0x00), 9))
		m_gsm_network->set_cell_carriers(19, 20);
	if (BIT(m_neighbour_config.read_safe(0x00), 10))
		m_gsm_network->set_cell_carriers(35, 36);
	const bool pcs1900 = BIT(m_neighbour_config.read_safe(0x00), 6);
	m_gsm_network->set_pcs1900_band(pcs1900);
	if (pcs1900)
		m_gsm_network->set_cell_carriers(600, 601);
	if (BIT(m_neighbour_config.read_safe(0x00), 4))
		m_gsm_network->set_neighbour_bsic(0);
	static constexpr std::array NEIGHBOUR_FAULT_PROFILES = {
		nokia_gsm_network_device::neighbour_fault_profile::none,
		nokia_gsm_network_device::neighbour_fault_profile::
				malformed_system_information,
		nokia_gsm_network_device::neighbour_fault_profile::unstable_bsic,
		nokia_gsm_network_device::neighbour_fault_profile::forbidden_plmn,
		nokia_gsm_network_device::neighbour_fault_profile::
				access_class_excluded,
		nokia_gsm_network_device::neighbour_fault_profile::stale_measurement,
		nokia_gsm_network_device::neighbour_fault_profile::none,
		nokia_gsm_network_device::neighbour_fault_profile::none
	};
	const auto neighbour_fault = NEIGHBOUR_FAULT_PROFILES[
			m_neighbour_fault_config.read_safe(0x00) & 0x07];
	m_gsm_network->set_neighbour_fault_profile(neighbour_fault);
	// Apply RF/suitability composition after topology construction so the
	// single-cell and neighbour selectors address their intended cells rather
	// than being overwritten by the mobility profile.
	m_gsm_network->set_cell_profile(
			CELL_PROFILES[m_cell_config.read_safe(0x00) & 0x03]);
	m_gsm_network->set_neighbour_cell_profile(
			CELL_PROFILES[m_neighbour_config.read_safe(0x00) & 0x03]);
	m_gsm_session->set_authentication_required(
			BIT(m_authentication_config.read_safe(0x00), 0) ||
			m_gsm_network->cipher_algorithm() != gsm::a5::algorithm::a5_0);
	m_gsm_network->set_location_update_outcome(
			BIT(m_authentication_config.read_safe(0x00), 1)
			? nokia_gsm_network_device::location_update_outcome::plmn_not_allowed
			: nokia_gsm_network_device::location_update_outcome::accept);
	const u8 laboratory_plmn = m_authentication_config.read_safe(0x00) & 0x0c;
	if (laboratory_plmn)
	{
		for (unsigned index = 0; index < m_gsm_network->cell_count(); ++index)
		{
			auto cell = *m_gsm_network->cell_at(index);
			cell.location.plmn = laboratory_plmn == 0x08
					? std::array<u8, 3>{ 0x32, 0xf4, 0x51 }
					: laboratory_plmn == 0x0c
						? std::array<u8, 3>{ 0x13, 0x00, 0x62 }
						: std::array<u8, 3>{ 0x00, 0xf1, 0x20 };
			m_gsm_network->set_cell(index, cell);
		}
	}
	m_radio_peer->set_page_after_registration(
			BIT(network, 0) || BIT(network, 1) || BIT(network, 2) ||
			BIT(network, 3) || ((network >> 8) & 0x03) != 0);
	m_radio_peer->set_page_requires_reselection(
			BIT(m_page_config.read_safe(0x00), 2));
	m_radio_peer->set_incoming_call_after_registration(BIT(network, 1));
	m_radio_peer->set_incoming_sms_after_registration(BIT(network, 2));
	m_radio_peer->set_incoming_smart_message_after_registration(BIT(network, 3));
	m_radio_peer->set_incoming_ussd_profile((network >> 8) & 0x03);
	m_radio_peer->set_call_waiting_profile(
			nokia_radio_peer_device::call_waiting_profile(
					(m_outgoing_call_config.read_safe(0x00) >> 2) & 0x03));
	m_radio_peer->set_speech_loopback(BIT(network, 4));
	m_radio_peer->set_lab_voice_source(BIT(network, 5));
	m_radio_peer->set_handover_enabled(
			BIT(m_handover_config.read_safe(0x00), 0));
	m_radio_peer->set_handover_failure(
			BIT(m_handover_config.read_safe(0x00), 1));
	m_radio_peer->set_downlink_tch_burst_error_profile(
			BIT(network, 6) ? 144 : 0, BIT(network, 6) ? 4 : 0);
	m_radio_peer->set_uplink_tch_burst_error_profile(
			BIT(network, 7) ? 144 : 0, BIT(network, 7) ? 4 : 0);
	m_sim_card->set_cphs_aoc(false);
	m_sim_card->set_forbidden_test_plmn(
			neighbour_fault ==
					nokia_gsm_network_device::neighbour_fault_profile::
							forbidden_plmn);
	m_sim_card->set_cached_location(false);
	m_sim_card->set_toolkit_profile(nokia_sim_card_device::toolkit_profile(
			m_sim_toolkit_config.read_safe(0x00) & 0x0f));
	const u8 atr[] = { 0x3b, 0x10, 0x05 };
	m_sim_card->set_atr(atr, std::size(atr));
	if (m_eeprom)
		m_eeprom->write_scl(1);
	m_ccont_irq_state = false;
	m_timer_watchdog->adjust(attotime::from_hz(1), 0, attotime::from_hz(1));

	// Child devices reset in declaration order, so the LCD controller resets
	// before GENSIO drives SCLK to its idle-high level. The PCD8544 shift
	// register counts that rising edge as a data bit and every later command
	// and pixel byte arrives one bit misaligned. Reset the LCD after GENSIO
	// has settled so the serial link starts aligned, as reset_digital_baseband
	// already does for firmware-initiated resets.
	if (m_lcd) m_lcd->reset();
	if (m_sed_lcd) m_sed_lcd->reset();
}

void nokia_dct3_state::mad2_fiq_w(int state)
{
	m_maincpu->set_input_line(1, state ? ASSERT_LINE : CLEAR_LINE);
}

void nokia_dct3_state::mad2_irq_w(int state)
{
	m_maincpu->set_input_line(0, state ? ASSERT_LINE : CLEAR_LINE);
}

void nokia_dct3_state::mad2_sleep_w(int state)
{
	if (state)
		m_maincpu->suspend(SUSPEND_REASON_HALT, true);
	else
		m_maincpu->resume(SUSPEND_REASON_HALT);
}

void nokia_dct3_state::mad2_reset_w(int state)
{
	if (state)
		machine().scheduler().synchronize(
				timer_expired_delegate(FUNC(nokia_dct3_state::deferred_mad2_reset), this));
}

TIMER_CALLBACK_MEMBER(nokia_dct3_state::deferred_mad2_reset)
{
	// MCU reset does not remove SRAM supply. Firmware consumes its saved
	// restart reason before clearing its ordinary workspace on the next boot.
	reset_digital_baseband(true);
	// A software reset is not a new rail-on event. Both 3210/6210 startup
	// readers distinguish cold-power bit 0 from software-reset bit 2.
	m_mad2->set_reset_status(0x04);
}

void nokia_dct3_state::mad2_irq_ack_w(u16 mask)
{
	if (mask & (u16(1) << KEYPAD_IRQ_LINE_NUM))
		m_kbgpio->irq_acknowledge();
}

void nokia_dct3_state::kbgpio_irq_w(int state)
{
	const u16 before = m_mad2->irq_status();
	m_mad2->set_irq_line(KEYPAD_IRQ_LINE_NUM, state);
	const u16 after = m_mad2->irq_status();
	if (m_trace_enabled)
		LOGMASKED(LOG_MAD2_INTERRUPTS,
				"keypad_route: state=%u before=%03x after=%03x mask=%02x ctrl=%02x pc=%08x t=%.9f\n",
				state, before, after, m_mad2->reg(MAD2_IRQ_MASK),
				m_mad2->reg(MAD2_IRQ_CTRL), m_maincpu->pc(),
				machine().time().as_double());
	if (before != after && m_trace_enabled && m_mad2_interrupt_trace_count++ < 4096)
		LOGMASKED(LOG_MAD2_INTERRUPTS, "mad2_interrupt: event=levels domain=IRQ keypad=%u ccont=%u pending_before=%03x pending_after=%03x t=%.9f\n",
				state, m_ccont_irq_state, before, after, machine().time().as_double());
}

template <unsigned Column>
u8 nokia_dct3_state::keypad_matrix_r()
{
	static_assert(Column < 5);
	static constexpr const char *tags[] = {
		"COL.0", "COL.1", "COL.2", "COL.3", "COL.4"
	};
	ioport_port *const port = ioport(tags[Column]);
	// KBGPIO remains awake while video is quiescent. Refresh this board input
	// locally before sampling it; changed callbacks may re-enter this function.
	if (!m_keypad_port_refresh)
	{
		m_keypad_port_refresh = true;
		port->frame_update();
		m_keypad_port_refresh = false;
	}
	return port->read();
}

void nokia_dct3_state::pup_vibrator_w(int state)
{
	m_vibration = state;
}

void nokia_dct3_state::pup_buzzer_clock_w(u32 frequency)
{
	m_buzzer->set_clock(frequency);
}

void nokia_dct3_state::pup_buzzer_enable_w(int state)
{
	m_buzzer->set_state(state);
}

void nokia_dct3_state::ccont_irq_w(int state)
{
	// CCONT retains its indication until the source is cleared through GENSIO.
	m_mad2->set_irq_line(CCONT_IRQ_LINE_NUM, state);
	if (m_trace_enabled && state != m_ccont_irq_state)
		LOGMASKED(LOG_CCONT_RTC, "ccont_route: state=%u irq_line=%u pending=%03x mask=%02x ctrl=%02x t=%.9f\n",
			state, CCONT_IRQ_LINE_NUM, m_mad2->irq_status(), m_mad2->reg(MAD2_IRQ_MASK),
			m_mad2->reg(MAD2_IRQ_CTRL), machine().time().as_double());
	m_ccont_irq_state = bool(state);
}

void nokia_dct3_state::ccont_power_w(int state)
{
	if (m_trace_enabled && bool(state) != m_baseband_powered)
	{
		LOGMASKED(LOG_CCONT_RTC, "ccont_route: event=power state=%u pc=%08x lr=%08x t=%.9f\n",
			state, m_maincpu->pc(), m_maincpu->state_int(arm7_cpu_device::ARM7_R14),
			machine().time().as_double());
		const uint32_t sp = m_maincpu->state_int(arm7_cpu_device::ARM7_R13);
		if (!state && !(sp & 3) && sp >= 0x100000 && sp <= 0x17ffec)
		{
			auto &space = m_maincpu->space(AS_PROGRAM);
			LOGMASKED(LOG_CCONT_RTC, "ccont_route: event=off_stack sp=%08x words=%08x/%08x/%08x/%08x/%08x\n",
				sp, space.read_dword(sp), space.read_dword(sp + 4),
				space.read_dword(sp + 8), space.read_dword(sp + 12), space.read_dword(sp + 16));
		}
	}
	if (!state && m_baseband_powered)
	{
		m_baseband_powered = false;
		m_maincpu->set_input_line(INPUT_LINE_RESET, ASSERT_LINE);
		m_dsp_backend->power_off();
		m_radio_peer->power_off();
	}
	else if (state && !m_baseband_powered)
	{
		// CCONT controls the digital baseband rails. A physical wake rising
		// edge restarts the complete MAD2 digital domain; CCONT itself retains
		// the reset-cause latch, while flash and EEPROM retain their contents.
		reset_digital_baseband();
		m_baseband_powered = true;
		m_maincpu->set_input_line(INPUT_LINE_RESET, CLEAR_LINE);
	}
}

void nokia_dct3_state::reset_digital_baseband(bool retain_sram)
{
	// These blocks share the switched digital-baseband domain. CCONT, flash and
	// EEPROM intentionally survive this reset and retain their state.
	m_maincpu->reset();
	m_mad2->reset();
	m_kbgpio->reset();
	m_kbgpio->clear_power_on_latch();
	m_pup->reset();
	m_uif->reset();
	m_gensio->reset();
	m_mbus->reset();
	m_dspif->reset();
	m_dsp_backend->reset_backend();
	m_external_service_peer->reset();
	m_gsm_session->reset();
	m_lapdm_link->reset();
	m_radio_peer->reset();
	m_simi->reset();
	m_sim_card->reset();
	if (m_lcd) m_lcd->reset();
	if (m_sed_lcd) m_sed_lcd->reset();
	// nokia_gsm_network_device contains immutable cell data; the session, link
	// and radio peers above own the reset-sensitive protocol phases.
	reset_board_state(!retain_sram);
}

void nokia_dct3_state::sim_irq_w(int state)
{
	if (state)
		m_mad2->assert_fiq(6);
}

void nokia_dct3_state::sim_detect_w(int state)
{
	if (state)
	{
		if (m_trace_enabled)
			LOGMASKED(LOG_MAD2_INTERRUPTS,
					"sim_detect: present=%u control=%02x fiq_before=%03x t=%.9f\n",
					m_simi->card_present(), m_simi->control_r(),
					m_mad2->fiq_status(), machine().time().as_double());
		m_mad2->assert_fiq(7);
	}
}

void nokia_dct3_state::xcpu_note(xcpu_signal signal)
{
	// DSP->ARM signals: how far the ARM's clock has already run past the
	// DSP's. ARM->DSP signals: how far the ARM is ahead of the DSP that will
	// see them. Both are bounded by the scheduler slice (MAD2 timer 0 ends one
	// every 30.25 us), not by anything the silicon does.
	if (!m_trace_enabled || !m_dsp_c54x)
		return;
	device_execute_interface &arm = *m_maincpu;
	device_execute_interface &dsp = *subdevice<cpu_device>("dsp_c54x:cpu");
	const bool late = signal <= XCPU_SERVICE_IRQ;
	const attotime ahead = late ? arm.local_time() : machine().time();
	const attotime behind = late ? machine().time() : dsp.local_time();
	const double us = ahead > behind ? (ahead - behind).as_double() * 1e6 : 0.0;
	static constexpr double edges_us[6] = { 0.001, 1, 10, 100, 577, 4615 };
	unsigned bucket = 0;
	while (bucket < 6 && us >= edges_us[bucket])
		bucket++;
	xcpu_stat &stat = m_xcpu[signal];
	stat.count++;
	stat.bucket[bucket]++;
	stat.sum_us += us;
	if (us > stat.max_us)
	{
		stat.max_us = us;
		stat.max_at = machine().time().as_double();
	}
}

void nokia_dct3_state::xcpu_report()
{
	static char const *const names[XCPU_SIGNALS] = { "fiq0", "fiq1", "service_irq", "doorbell", "mailbox", "dsp_reset" };
	for (unsigned signal = 0; signal < XCPU_SIGNALS; signal++)
	{
		xcpu_stat const &stat = m_xcpu[signal];
		if (stat.count)
			osd_printf_info("xcpu_latency: signal=%s direction=%s count=%u mean_us=%.3f max_us=%.3f max_at=%.6f "
					"buckets_us=<0.001:%u,<1:%u,<10:%u,<100:%u,<577:%u,<4615:%u,more:%u\n",
					names[signal], signal <= XCPU_SERVICE_IRQ ? "dsp_to_arm_late" : "arm_to_dsp_early",
					unsigned(stat.count), stat.sum_us / stat.count, stat.max_us, stat.max_at,
					unsigned(stat.bucket[0]), unsigned(stat.bucket[1]), unsigned(stat.bucket[2]), unsigned(stat.bucket[3]),
					unsigned(stat.bucket[4]), unsigned(stat.bucket[5]), unsigned(stat.bucket[6]));
	}
}

void nokia_dct3_state::dsp_fiq0_w(int state)
{
	if (state)
	{
		xcpu_note(XCPU_FIQ0);
		m_mad2->assert_fiq(0);
	}
}

void nokia_dct3_state::dsp_fiq1_w(int state)
{
	if (state)
	{
		xcpu_note(XCPU_FIQ1);
		m_mad2->assert_fiq(1);
	}
}

void nokia_dct3_state::dsp_service_irq_w(int state)
{
	if (state)
	{
		xcpu_note(XCPU_SERVICE_IRQ);
		m_mad2->assert_irq(4);
	}
}

void nokia_dct3_state::dsp_tx_commit_w(int state)
{
	m_dsp_backend->tx_commit_w(state);
}

void nokia_dct3_state::dsp_service_pending_w(int state)
{
	m_dsp_backend->service_pending_w(state);
}

void nokia_dct3_state::dsp_doorbell_w(int state)
{
	xcpu_note(XCPU_DOORBELL);
	m_dsp_backend->doorbell_w(state);
}

void nokia_dct3_state::dsp_reset_w(int state)
{
	xcpu_note(XCPU_DSP_RESET);
	m_dsp_backend->reset_line_w(state);
	if (state && m_dsp_c54x)
	{
		// The ROM4 loader polls a DSP-owned header immediately after releasing
		// reset. End the current ARM slice and tightly interleave both processors
		// for the bootstrap exchange; this models concurrent silicon without
		// manufacturing the DSP's response.
		machine().scheduler().perfect_quantum(attotime::from_usec(100));
		machine().scheduler().abort_timeslice();
	}
}

void nokia_dct3_state::dsp_shared_002_write_w(int state)
{
	m_dsp_backend->shared_002_write_w(state);
}

void nokia_dct3_state::dsp_shared_006_write_w(int state)
{
	m_dsp_backend->shared_006_write_w(state);
}

void nokia_dct3_state::dsp_shared_0fe_read_w(int state)
{
	m_dsp_backend->shared_0fe_read_w(state);
}

void nokia_dct3_state::dsp_shared_0fe_write_w(int state)
{
	m_dsp_backend->shared_0fe_write_w(state);
}

void nokia_dct3_state::dsp_shared_100_read_w(int state)
{
	m_dsp_backend->shared_100_read_w(state);
}

void nokia_dct3_state::dsp_shared_100_write_w(int state)
{
	m_dsp_backend->shared_100_write_w(state);
}

void nokia_dct3_state::mbus_fiq2_w(int state)
{
	m_mad2->set_fiq_line(2, state);
}

void nokia_dct3_state::mbus_fiq3_w(int state)
{
	if (state)
		m_mad2->assert_fiq(3);
}

void nokia_dct3_state::mbus_tx_w(u8 data)
{
	m_mbus_terminal->receive_phone_byte(data);
	if (m_trace_enabled && m_mbus_trace_count++ < 8192)
		LOGMASKED(LOG_MBUS, "mbus: event=TX data=%02x pc=%08x t=%.9f\n", data,
				m_maincpu->pc(), machine().time().as_double());
}

void nokia_dct3_state::trace_interrupt_register(char operation, offs_t offset, uint8_t data)
{
	if (m_trace_enabled &&
			m_mad2_interrupt_trace_count++ < 4096)
		LOGMASKED(LOG_MAD2_INTERRUPTS, "mad2_interrupt: event=reg_%c off=%02x data=%02x fiq=%03x irq=%03x fiqmask=%02x irqmask=%02x ctrl=%02x extctrl=%02x t=%.9f\n",
				operation, u32(offset), data, m_mad2->fiq_status(), m_mad2->irq_status(),
				m_mad2->reg(MAD2_FIQ_MASK), m_mad2->reg(MAD2_IRQ_MASK),
				m_mad2->reg(MAD2_IRQ_CTRL), m_mad2->reg(MAD2_FIQ8_CTRL),
				machine().time().as_double());
}

TIMER_CALLBACK_MEMBER(nokia_dct3_state::timer_watchdog)
{
	// CCONT watchdog
	if (m_ccont->watchdog_tick())
	{
		if (m_trace_enabled)
				LOGMASKED(LOG_CCONT_WATCHDOG, "ccont_watchdog_expired: t=%.6f\n", machine().time().as_double());
		// CCONT supervises the switched digital-baseband domain, so expiry has
		// the same reset extent as a CCONT-controlled rail restart. CCONT itself,
		// flash and EEPROM remain outside this domain and retain their state.
		reset_digital_baseband();
	}

	// MAD2 watchdog
	if (m_mad2->watchdog_tick())
	{
		// The ASIC watchdog resets the same digital baseband that an explicit
		// MCU reset-control request does; only the retained cause differs.
		reset_digital_baseband();
		m_mad2->set_reset_cause(0x02);
	}
}

// Hardware RAM read entry point: the 32-bit bus in one call, without MAME's unit splitter.
uint32_t nokia_dct3_state::ram_r32(offs_t offset, uint32_t mem_mask)
{
	return ((uint32_t(m_ram[offset * 2]) << 16) | m_ram[offset * 2 + 1]) & mem_mask;
}

// Hardware RAM write entry point registered in the address map.
void nokia_dct3_state::ram_w(offs_t offset, uint16_t data, uint16_t mem_mask)
{
#if DCT3_RESEARCH_TRACES
	const uint16_t old_data = m_ram[offset];
#endif
	COMBINE_DATA(&m_ram[offset]);
#if DCT3_RESEARCH_TRACES
	const offs_t address = NOKIA_RAM_BASE + (offset << 1);
	if (m_trace_enabled && old_data != m_ram[offset])
	{
		trace_dsp_audio_shadow_write(address, old_data, m_ram[offset]);
		trace_radio_pending_primitive_write(
				address, old_data, m_ram[offset]);
	}
#endif
}

uint16_t nokia_dct3_state::dsp_ram_r(offs_t offset)
{
	offset &= 0x7ff;
	const uint16_t data = m_dspif->shared_r(offset);
	if (!m_trace_enabled)
		return data;
	const uint32_t pc = m_maincpu->pc();
	const uint64_t trace_key = (uint64_t(pc) << 11) | offset;
	const unsigned byte_offset = offset << 1;
	const bool dsp_tx_packet_word = byte_offset < 0x0a4;
	if (m_trace_enabled &&
			!dsp_tx_packet_word &&
			(byte_offset == 0x0a6 ||
			 byte_offset == 0x0a8 || byte_offset == 0x0aa || byte_offset == 0x0e0 ||
			 byte_offset == 0x0e4 || byte_offset == 0x0fe || byte_offset == 0x100 ||
			 byte_offset == 0x1c8))
		LOGMASKED(LOG_DSP_SHARED, "dsp_shared_observe: off=%03x data=%04x pc=%08x t=%.6f\n",
				byte_offset, data, pc, machine().time().as_double());
	if (m_trace_enabled && !dsp_tx_packet_word)
	{
		auto [trace_item, inserted] = m_dsp_shared_trace_reads.emplace(trace_key, data);
		if (inserted || trace_item->second != data)
		{
			trace_item->second = data;
				LOGMASKED(LOG_DSP_SHARED, "dsp_shared_read: off=%03x data=%04x pc=%08x t=%.6f\n",
					byte_offset, data, pc, machine().time().as_double());
		}
	}
	return data;
}

void nokia_dct3_state::dsp_ram_w(offs_t offset, uint16_t data, uint16_t mem_mask)
{
	offset &= 0x7ff;
	const uint16_t old_data = m_dspif->shared_word(offset);
	m_dspif->shared_w(offset, data, mem_mask);
	const uint16_t new_data = m_dspif->shared_word(offset);
	const unsigned byte_offset = offset << 1;
	// Words below the TX producer at 0x0a4 are the DSP-to-MCU packet ring.
	// Semantic packet tracing happens in DSPIF after a complete packet is
	// available and can redact cipher-control key material.  Raw word logging
	// here would disclose Kc before that classification is possible.
	const bool dsp_tx_packet_word = byte_offset < 0x0a4;
	if (m_trace_enabled && old_data != new_data && !dsp_tx_packet_word)
		LOGMASKED(LOG_DSP_SHARED,
				"dsp_shared_write: off=%03x old=%04x data=%04x pc=%08x t=%.6f\n",
				byte_offset, old_data, new_data, m_maincpu->pc(),
				machine().time().as_double());
	if (m_trace_enabled && byte_offset == 0x0a8 && old_data != new_data)
		LOGMASKED(LOG_DSP_SHARED,
				"dsp_control_write: data=%04x pc=%08x r4=%08x r7=%08x sp=%08x lr=%08x t=%.6f\n",
				new_data, m_maincpu->pc(),
				m_maincpu->state_int(arm7_cpu_device::ARM7_R4),
				m_maincpu->state_int(arm7_cpu_device::ARM7_R7),
				m_maincpu->state_int(arm7_cpu_device::ARM7_R13),
				m_maincpu->state_int(arm7_cpu_device::ARM7_R14),
				machine().time().as_double());
	m_dsp_backend->mcu_shared_write(byte_offset);
	if (byte_offset == 0x0fe || byte_offset == 0x100)
		xcpu_note(XCPU_MAILBOX);
	if (m_dsp_c54x && (byte_offset == 0x0fe || byte_offset == 0x100))
	{
		// These are the alternating ownership mailboxes used by the ROM4
		// upload protocol. Let the peer observe each handoff before the ARM can
		// exhaust its bounded acknowledgement poll.
		machine().scheduler().perfect_quantum(attotime::from_usec(100));
		machine().scheduler().abort_timeslice();
	}
}

#if DCT3_RESEARCH_TRACES
#include "nokia_dct3_trace.inc"
#endif

uint16_t nokia_dct3_state::flash_r(offs_t offset, uint16_t mem_mask)
{
#if DCT3_RESEARCH_TRACES
	// Both traces below log only under -verbose; skip the PC read otherwise.
	if (!m_trace_enabled)
		return m_flash->read(offset) & mem_mask;
	// Every ARM flash access passes here; read the PC directly, not through
	// the generic state table.
	const u32 pc = downcast<arm7_cpu_device &>(*m_maincpu).current_pc();
	const u32 addr = NOKIA_FLASH1_BASE + (offset << 1);
	// Every hook observes the fetch of its own instruction.
	if (pc == addr)
		flash_firmware_traces(pc, addr);
#endif
	const u16 data = m_flash->read(offset) & mem_mask;
#if DCT3_RESEARCH_TRACES
	if (m_product.flash_persistent_start && addr >= m_product.flash_persistent_start)
	{
		// One record per caller/page captures catalogue scans and checksum
		// walks without logging every halfword in a large erased partition.
		const u64 key = (u64(pc) << 24) | ((addr >> 8) & 0x00ffffff);
		if (m_flash_persistent_trace_reads.insert(key).second)
			LOGMASKED(LOG_FLASH,
					"flash_persistent_read: pc=%08x page=%08x first=%08x "
					"data=%04x mask=%04x task=%02x t=%.6f\n",
					pc, addr & ~u32(0xff), addr, data, mem_mask,
					trace_running_task(),
					machine().time().as_double());
	}
#endif
	return data;
}

// The ARM fetches through a 32-bit bus. Reading both halfwords here replaces
// MAME's unit splitter with one handler call, in the splitter's own order:
// the low bits (the higher-addressed halfword on this big-endian bus) first,
// each only when the access selects it.
uint32_t nokia_dct3_state::flash_r32(offs_t offset, uint32_t mem_mask)
{
	// In read-array mode the device would return these same four bytes.
	if (u8 const *const array = m_flash->plain_array(); array && !(DCT3_RESEARCH_TRACES && m_trace_enabled))
		return get_u32be(array + offset * 4) & mem_mask;
	uint32_t result = 0;
	if (mem_mask & 0x0000ffff)
		result |= flash_r(offset * 2 + 1, mem_mask & 0xffff);
	if (mem_mask & 0xffff0000)
		result |= uint32_t(flash_r(offset * 2, mem_mask >> 16)) << 16;
	return result;
}

void nokia_dct3_state::flash_w(offs_t offset, uint16_t data, uint16_t mem_mask)
{
#if DCT3_RESEARCH_TRACES
	const u32 addr = NOKIA_FLASH1_BASE + (offset << 1);
	if (m_trace_enabled && m_product.flash_persistent_start &&
			addr >= m_product.flash_persistent_start)
		LOGMASKED(LOG_FLASH,
				"flash_persistent_write: pc=%08x address=%08x data=%04x "
				"mask=%04x task=%02x t=%.6f\n",
				m_maincpu->pc(), addr, data, mem_mask,
				trace_running_task(),
				machine().time().as_double());
#endif
	m_flash->write(offset, data);
}

uint32_t nokia_dct3_state::rom2_mirror_r(offs_t offset, uint32_t mem_mask)
{
	memory_region *flash = memregion("flash");
	if (!flash || flash->bytes() == 0)
		return 0xffffffff;

	const offs_t byte_addr = (offset << 2) % flash->bytes();
	const uint8_t *base = flash->base();
	const uint32_t b0 = base[(byte_addr + 0) % flash->bytes()];
	const uint32_t b1 = base[(byte_addr + 1) % flash->bytes()];
	const uint32_t b2 = base[(byte_addr + 2) % flash->bytes()];
	const uint32_t b3 = base[(byte_addr + 3) % flash->bytes()];
	return (b0 << 24) | (b1 << 16) | (b2 << 8) | b3;
}

void nokia_dct3_state::rom2_mirror_w(offs_t offset, uint32_t data, uint32_t mem_mask)
{
}

uint8_t nokia_dct3_state::mad2_io_r(offs_t offset)
{
	const uint8_t data = mad2_register_r(offset);
	trace_mad2_read(offset, data);
	return data;
}

uint8_t nokia_dct3_state::mad2_register_r(offs_t offset)
{
	uint8_t data = nokia_pup_device::owns(offset) ? m_pup->read(offset) :
			(m_kbgpio->owns(offset) ? m_kbgpio->read(offset) :
			(nokia_uif_device::owns(offset) ? m_uif->read(offset) :
			(offset <= MAD2_FIQ8_CTRL ? m_mad2->read(offset) :
			(offset >= MAD2_MBUS_CTRL && offset <= 0x1a ? m_mbus->read(offset - MAD2_MBUS_CTRL) :
			(m_gensio->owns(offset) ? m_gensio->read(offset) : m_mad2_regs[offset])))));

	switch(offset)
	{
		case 0x37:  // SIM UART RxD
			if (m_simi->enabled())
				data = m_simi->rxd_r();
			break;
		case 0x38:  // SIM UART interrupt identification
			if (m_simi->enabled())
				data = m_simi->iir_r();
			break;
		case 0x39:  // SIM control and live-interface status
			if (m_simi->enabled())
				data = m_simi->control_r();
			break;
		case 0x3c:  // SIM UART RxD queue fill
			if (m_simi->enabled())
				data = m_simi->rx_count_r();
			break;
		case 0x3f:  // SIM UART TxD queue fill
			if (m_simi->enabled())
				data = m_simi->tx_count_r();
			break;
	}

	return data;
}

void nokia_dct3_state::trace_mad2_read(offs_t offset, uint8_t data)
{
	// These retained board latches are not owned by the GENSIO endpoint.
	const bool select_latch = offset == 0x6f ||
			(offset >= 0xad && offset <= 0xaf) || (offset >= 0xed && offset <= 0xef);
	if (m_trace_enabled && select_latch && m_gensio_trace_count++ < GENSIO_TRACE_LIMIT)
		LOGMASKED(LOG_GENSIO, "gensio_select: R off=%02x data=%02x pc=%08x t=%.9f\n",
				offset, data, m_maincpu->pc(), machine().time().as_double());
	if (m_trace_enabled &&
			m_gensio->owns(offset) &&
			m_gensio_trace_count++ < GENSIO_TRACE_LIMIT)
		LOGMASKED(LOG_GENSIO, "gensio: R off=%02x data=%02x pc=%08x t=%.9f\n", offset, data,
				m_maincpu->pc(), machine().time().as_double());
	if (m_trace_enabled &&
			((offset >= 0x08 && offset <= 0x13) || offset == 0x0a) &&
			m_mad2_timer_trace_count++ < 4096)
		LOGMASKED(LOG_MAD2_TIMERS, "mad2_timer: event=R off=%02x data=%02x pc=%08x t=%.9f\n",
				u32(offset), data, m_maincpu->pc(), machine().time().as_double());
	if (m_trace_enabled &&
			(offset == MAD2_MCU_RESET_CTRL || offset == MAD2_WATCHDOG ||
			 (offset >= MAD2_TIMER1_COUNTER_MSB && offset <= MAD2_TIMER1_DESTINATION_LSB) ||
			 offset == MAD2_CLOCK_CTRL) && m_mad2_clock_trace_count++ < 4096)
		LOGMASKED(LOG_MAD2_CLOCKS, "mad2_clock: event=R off=%02x data=%02x counter=%04x pc=%08x t=%.9f\n",
				u32(offset), data, m_mad2->timer1_counter(), m_maincpu->pc(), machine().time().as_double());
	if (m_trace_enabled &&
			(offset == MAD2_MBUS_CTRL || offset == MAD2_MBUS_STATUS || offset == MAD2_MBUS_DATA ||
			 offset == MAD2_FIQ_STATUS || offset == MAD2_FIQ_MASK) && m_mbus_trace_count++ < 8192)
		LOGMASKED(LOG_MBUS, "mbus: event=R off=%02x data=%02x ctrl=%02x status=%02x fiq=%03x mask=%02x pc=%08x t=%.9f\n",
				u32(offset), data, m_mbus->control(), m_mbus->status(),
				m_mad2->fiq_status(), m_mad2->reg(MAD2_FIQ_MASK), m_maincpu->pc(), machine().time().as_double());
	if (offset == MAD2_FIQ_STATUS || offset == MAD2_IRQ_STATUS ||
			offset == MAD2_FIQ_MASK || offset == MAD2_IRQ_MASK ||
			offset == MAD2_IRQ_CTRL || offset == MAD2_FIQ8_CTRL)
		trace_interrupt_register('R', offset, data);

	if (m_trace_enabled && !m_mad2_trace_read[offset])
	{
		m_mad2_trace_read[offset] = true;
			LOGMASKED(LOG_MAD2_LEDGER, "mad2_ledger: R off=%02x data=%02x pc=%08x t=%.6f %s\n", offset, data,
				m_maincpu->pc(), machine().time().as_double(), nokia_mad2_reg_desc(offset));
	}
}

void nokia_dct3_state::mad2_io_w(offs_t offset, uint8_t data)
{
	const uint8_t old_data = mad2_register_peek(offset);
	mad2_register_w(offset, data);
	if (offset == MAD2_FIQ_MASK)
		m_mbus->fiq_mask_w(old_data, data);
	trace_mad2_write(offset, data, old_data);
}

uint8_t nokia_dct3_state::mad2_register_peek(offs_t offset)
{
	const bool core_register = offset <= MAD2_FIQ8_CTRL && !nokia_pup_device::owns(offset);
	const bool mbus_register = offset >= MAD2_MBUS_CTRL && offset <= MAD2_MBUS_DATA;
	const bool gensio_register = m_gensio->owns(offset);
	return nokia_pup_device::owns(offset) ? m_pup->peek(offset) :
			(m_kbgpio->owns(offset) ? m_kbgpio->peek(offset) :
			(nokia_uif_device::owns(offset) ? m_uif->read(offset) : core_register ? m_mad2->read(offset) :
			(mbus_register ? (offset == MAD2_MBUS_CTRL ? m_mbus->control() :
				offset == MAD2_MBUS_STATUS ? m_mbus->status() : m_mbus->data()) : gensio_register ?
				m_gensio->peek(offset) :
				m_mad2_regs[offset])));
}

void nokia_dct3_state::mad2_register_w(offs_t offset, uint8_t data)
{
	const bool pup_register = nokia_pup_device::owns(offset);
	const bool kbgpio_register = m_kbgpio->owns(offset);
	const bool uif_register = nokia_uif_device::owns(offset);
	const bool core_register = offset <= MAD2_FIQ8_CTRL && !pup_register;
	const bool mbus_register = offset >= MAD2_MBUS_CTRL && offset <= MAD2_MBUS_DATA;
	const bool gensio_register = m_gensio->owns(offset);
	if (pup_register)
		m_pup->write(offset, data);
	else if (kbgpio_register)
		m_kbgpio->write(offset, data);
	else if (uif_register)
		m_uif->write(offset, data);
	else if (core_register)
		m_mad2->write(offset, data);
	else if (mbus_register)
		m_mbus->write(offset - MAD2_MBUS_CTRL, data);
	else if (gensio_register)
		m_gensio->write(offset, data);
	else
		m_mad2_regs[offset] = data;

	if (offset == MAD2_SIM_TXD && m_simi->enabled())
		m_simi->txd_w(data);
	else if (offset == MAD2_SIM_IIR && m_simi->enabled())
		m_simi->iir_w(data);
	else if (offset == MAD2_SIM_CONTROL && m_simi->enabled())
		m_simi->control_w(data);
	else if (offset == MAD2_SIM_RX_FLAGS && m_simi->enabled())
		m_simi->rx_fifo_control_w(data);
	else if (offset == MAD2_SIM_TX_FLAGS && m_simi->enabled())
		m_simi->tx_fifo_control_w(data);
}

void nokia_dct3_state::trace_mad2_write(offs_t offset, uint8_t data, uint8_t old_data)
{
	const bool gensio_register = m_gensio->owns(offset);
	const bool select_latch = offset == 0x6f ||
			(offset >= 0xad && offset <= 0xaf) || (offset >= 0xed && offset <= 0xef);
	if (m_trace_enabled && select_latch && m_gensio_trace_count++ < GENSIO_TRACE_LIMIT)
		LOGMASKED(LOG_GENSIO, "gensio_select: W off=%02x data=%02x old=%02x pc=%08x t=%.9f\n",
				offset, data, old_data, m_maincpu->pc(), machine().time().as_double());
	if (m_trace_enabled &&
			(offset >= 0x08 && offset <= 0x13) &&
			m_mad2_timer_trace_count++ < 4096)
		LOGMASKED(LOG_MAD2_TIMERS, "mad2_timer: event=W off=%02x data=%02x old=%02x pc=%08x t=%.9f\n",
				u32(offset), data, old_data, m_maincpu->pc(), machine().time().as_double());
	if (m_trace_enabled &&
			(offset == MAD2_MCU_RESET_CTRL || offset == MAD2_WATCHDOG ||
			 (offset >= MAD2_TIMER1_COUNTER_MSB && offset <= MAD2_TIMER1_DESTINATION_LSB) ||
			 offset == MAD2_CLOCK_CTRL) && m_mad2_clock_trace_count++ < 4096)
		LOGMASKED(LOG_MAD2_CLOCKS, "mad2_clock: event=W off=%02x data=%02x old=%02x counter=%04x pc=%08x t=%.9f\n",
				u32(offset), data, old_data, m_mad2->timer1_counter(), m_maincpu->pc(), machine().time().as_double());
	if (m_trace_enabled &&
			(offset == MAD2_MBUS_CTRL || offset == MAD2_MBUS_STATUS || offset == MAD2_MBUS_DATA ||
			 offset == MAD2_FIQ_STATUS || offset == MAD2_FIQ_MASK) && m_mbus_trace_count++ < 8192)
		LOGMASKED(LOG_MBUS, "mbus: event=W off=%02x data=%02x old=%02x ctrl=%02x status=%02x fiq=%03x mask=%02x pc=%08x t=%.9f\n",
				u32(offset), data, old_data, m_mbus->control(), m_mbus->status(),
				m_mad2->fiq_status(), m_mad2->reg(MAD2_FIQ_MASK), m_maincpu->pc(), machine().time().as_double());
	if (m_trace_enabled &&
			gensio_register &&
			m_gensio_trace_count++ < GENSIO_TRACE_LIMIT)
		LOGMASKED(LOG_GENSIO, "gensio: W off=%02x data=%02x old=%02x pc=%08x t=%.9f\n", offset, data,
				old_data, m_maincpu->pc(), machine().time().as_double());
	if (m_trace_enabled &&
			(offset == MAD2_GENSIO_CONTROL || offset == MAD2_LCD_DATA ||
			 offset == MAD2_LCD_COMMAND) &&
			m_display_io_trace_count++ < 4096)
		LOGMASKED(LOG_DISPLAY_IO, "display_io: off=%02x data=%02x old=%02x pc=%08x t=%.9f\n", offset,
				data, old_data, m_maincpu->pc(), machine().time().as_double());
	if (m_trace_enabled && !m_mad2_trace_write[offset])
	{
		m_mad2_trace_write[offset] = true;
			LOGMASKED(LOG_MAD2_LEDGER, "mad2_ledger: W off=%02x data=%02x old=%02x pc=%08x t=%.6f %s\n", offset,
				data, old_data, m_maincpu->pc(), machine().time().as_double(), nokia_mad2_reg_desc(offset));
	}

	if (offset == MAD2_FIQ_STATUS || offset == MAD2_IRQ_STATUS ||
			offset == MAD2_FIQ_MASK || offset == MAD2_IRQ_MASK ||
			offset == MAD2_IRQ_CTRL || offset == MAD2_FIQ8_CTRL)
		trace_interrupt_register('W', offset, data);
	if (m_trace_enabled &&
			offset == MAD2_IRQ_STATUS && BIT(data, CCONT_IRQ_LINE_NUM))
		LOGMASKED(LOG_CCONT_RTC, "ccont_route: event=mad_ack data=%02x pc=%08x t=%.9f\n",
			data, m_maincpu->pc(), machine().time().as_double());
}

void nokia_dct3_state::dsp_tone_update_w(int state)
{
	const unsigned frequency1 = m_dsp_backend->tone_frequency1();
	const unsigned frequency2 = m_dsp_backend->tone_frequency2();
	const u16 amplitude = m_dsp_backend->tone_amplitude();
	if (frequency1 != 0)
		m_dsp_tone1->set_clock(frequency1);
	if (frequency2 != 0)
		m_dsp_tone2->set_clock(frequency2);
	m_dsp_tone1->set_state(amplitude != 0 && frequency1 != 0);
	m_dsp_tone2->set_state(amplitude != 0 && frequency2 != 0);
	if (m_trace_enabled)
		LOGMASKED(LOG_DSP_BOUNDARY, "dsp_tone: frequency=%u/%u amplitude=%04x active=%u/%u t=%.6f\n",
				frequency1, frequency2, amplitude,
				amplitude != 0 && frequency1 != 0, amplitude != 0 && frequency2 != 0,
				machine().time().as_double());
}

uint8_t nokia_dct3_state::mad2_dspif_r(offs_t offset)
{
	offset &= 3;
	const u8 data = m_dspif->dspif_r(offset);
	if (m_trace_enabled && !m_dspif_trace_read[offset])
	{
		m_dspif_trace_read[offset] = true;
			LOGMASKED(LOG_MAD2_LEDGER, "mad2_ledger: R bus=DSPIF off=%02x data=%02x pc=%08x t=%.6f DSP API control\n",
				u32(offset), data, m_maincpu->pc(), machine().time().as_double());
	}
	return data;
}

void nokia_dct3_state::mad2_dspif_w(offs_t offset, uint8_t data)
{
	offset &= 3;
	const u8 old_data = m_dspif->dspif_r(offset);
	if (m_trace_enabled && !m_dspif_trace_write[offset])
	{
		m_dspif_trace_write[offset] = true;
			LOGMASKED(LOG_MAD2_LEDGER, "mad2_ledger: W bus=DSPIF off=%02x data=%02x old=%02x pc=%08x t=%.6f DSP API control\n",
				u32(offset), data, old_data, m_maincpu->pc(), machine().time().as_double());
	}
	m_dspif->dspif_w(offset, data);
}

uint8_t nokia_dct3_state::mad2_mcuif_r(offs_t offset)
{
	offset &= 3;
	const u8 data = m_mcuif_regs[offset];
	if (m_trace_enabled && !m_mcuif_trace_read[offset])
	{
		m_mcuif_trace_read[offset] = true;
			LOGMASKED(LOG_MAD2_LEDGER, "mad2_ledger: R bus=MCUIF off=%02x data=%02x pc=%08x t=%.6f memory-window control\n",
				u32(offset), data, m_maincpu->pc(), machine().time().as_double());
	}
	return data;
}

void nokia_dct3_state::mad2_mcuif_w(offs_t offset, uint8_t data)
{
	offset &= 3;
	const u8 old_data = m_mcuif_regs[offset];
	m_mcuif_regs[offset] = data;
	if (m_trace_enabled && !m_mcuif_trace_write[offset])
	{
		m_mcuif_trace_write[offset] = true;
			LOGMASKED(LOG_MAD2_LEDGER, "mad2_ledger: W bus=MCUIF off=%02x data=%02x old=%02x pc=%08x t=%.6f memory-window control\n",
				u32(offset), data, old_data, m_maincpu->pc(), machine().time().as_double());
	}
}

void nokia_dct3_state::dct3_map(address_map &map)
{
	map.global_mask(0x00ffffff);
	map(0x00000000, 0x0000ffff).mirror(0x80000).r(FUNC(nokia_dct3_state::ram_r32)).w(FUNC(nokia_dct3_state::ram_w));                // boot ROM / RAM
	map(0x00010000, 0x00010fff).mirror(0x8f000).rw(FUNC(nokia_dct3_state::dsp_ram_r), FUNC(nokia_dct3_state::dsp_ram_w));        // DSP shared memory
	map(0x00020000, 0x000200ff).mirror(0x8ff00).rw(FUNC(nokia_dct3_state::mad2_io_r), FUNC(nokia_dct3_state::mad2_io_w));         // IO (Primary I/O range, configures peripherals)
	map(0x00030000, 0x00030003).mirror(0x8fffc).rw(FUNC(nokia_dct3_state::mad2_dspif_r), FUNC(nokia_dct3_state::mad2_dspif_w));   // DSPIF (API control register)
	map(0x00040000, 0x00040003).mirror(0x8fffc).rw(FUNC(nokia_dct3_state::mad2_mcuif_r), FUNC(nokia_dct3_state::mad2_mcuif_w));   // MCUIF (Secondary I/O range, configures memory ranges)
	map(0x00100000, 0x0017ffff).r(FUNC(nokia_dct3_state::ram_r32)).w(FUNC(nokia_dct3_state::ram_w));                                   // RAMSelX
	map(0x00200000, 0x005fffff).r(FUNC(nokia_dct3_state::flash_r32)).w(FUNC(nokia_dct3_state::flash_w));     // ROM1SelX
	map(0x00600000, 0x009fffff).rw(FUNC(nokia_dct3_state::rom2_mirror_r), FUNC(nokia_dct3_state::rom2_mirror_w));   // ROM2SelX mirror/window
	// Supported boards have no parallel device attached to EEPROMSelX.
	// Their permanent memory is either serial I2C or flash-backed.
	map(0x00a00000, 0x00dfffff).unmaprw();                                                                   // EEPROMSelX
	map(0x00e00000, 0x00ffffff).unmaprw();                                                                   // Reserved
}

void nokia_dct3_state::dct3_nhm9_map(address_map &map)
{
	dct3_map(map);
	// NHM-2/5/6/9 General Information, issue 2, p7: 3350 has 2-Mbit
	// SRAM. Upper aliases are unproved rather than extra writable memory.
	map(0x00140000, 0x0017ffff).unmaprw();
}

void nokia_dct3_state::dct3_nsb1_map(address_map &map)
{
	dct3_map(map);
	// Minimum research window covering own startup stacks through 10fd44.
	// Fitted SRAM size and upper aliases are not yet established.
	map(0x00110000, 0x0017ffff).unmaprw();
}

void nokia_dct3_state::dct3_nse2_map(address_map &map)
{
	dct3_map(map);
	// Own reset stack 10fb98 fits this minimum research window. Physical
	// SRAM size/aliases remain unproved; the acquired flash input is 2 MiB.
	map(0x00110000, 0x0017ffff).unmaprw();
	map(0x00400000, 0x005fffff).unmaprw();
}

void nokia_dct3_state::dct3_nse3_map(address_map &map)
{
	map.global_mask(0x00ffffff);
	map(0x00000000, 0x0000ffff).mirror(0x80000).r(FUNC(nokia_dct3_state::ram_r32)).w(FUNC(nokia_dct3_state::ram_w));                // boot ROM / RAM
	map(0x00010000, 0x00010fff).mirror(0x8f000).rw(FUNC(nokia_dct3_state::dsp_ram_r), FUNC(nokia_dct3_state::dsp_ram_w));        // DSP shared memory
	map(0x00020000, 0x000200ff).mirror(0x8ff00).rw(FUNC(nokia_dct3_state::mad2_io_r), FUNC(nokia_dct3_state::mad2_io_w));         // IO
	map(0x00030000, 0x00030003).mirror(0x8fffc).rw(FUNC(nokia_dct3_state::mad2_dspif_r), FUNC(nokia_dct3_state::mad2_dspif_w));   // DSPIF
	map(0x00040000, 0x00040003).mirror(0x8fffc).rw(FUNC(nokia_dct3_state::mad2_mcuif_r), FUNC(nokia_dct3_state::mad2_mcuif_w));   // MCUIF
	// NSE-3's parts list establishes the physical extents. Undocumented
	// ROM2/alias decode remains unmapped rather than borrowing a later board.
	map(0x00100000, 0x0010ffff).r(FUNC(nokia_dct3_state::ram_r32)).w(FUNC(nokia_dct3_state::ram_w));       // 64 KiB SRAM
	map(0x00110000, 0x001fffff).unmaprw();
	map(0x00200000, 0x002fffff).r(FUNC(nokia_dct3_state::flash_r32)).w(FUNC(nokia_dct3_state::flash_w));   // 1 MiB TE28F800
	map(0x00300000, 0x009fffff).unmaprw();
	// The 24C64 is reached through PUP's documented serial signals. No NSE-3
	// evidence establishes a parallel EEPROMSelX alias.
	map(0x00a00000, 0x00ffffff).unmaprw();
}

INPUT_CHANGED_MEMBER( nokia_dct3_state::key_irq )
{
	m_kbgpio->input_changed();
}

INPUT_CHANGED_MEMBER( nokia_dct3_state::power_key_irq )
{
	if (machine().phase() == machine_phase::RUNNING)
		m_ccont->set_power_key_input(newval == 0);
	m_kbgpio->input_changed();
}

INPUT_CHANGED_MEMBER( nokia_dct3_state::charger_irq )
{
	m_ccont->set_charger_input(m_product.ccont_board.charger_voltage_channel, newval != 0,
		m_product.ccont_board.charger_connected_raw);
}

INPUT_CHANGED_MEMBER( nokia_dct3_state::mbus_rx_byte )
{
	// A live event-port write represents a byte arriving at the external MBUS pin.
	// Unlike positional inputs, output events are not coalesced at video cadence.
	// Bit 8 is a fixture strobe: toggling it delivers repeated identical bytes.
	if (newval != oldval && machine().phase() == machine_phase::RUNNING)
	{
		const bool accepted = m_mbus->receive_byte(u8(newval));
		LOGMASKED(LOG_MBUS, "mbus_fixture: data=%02x accepted=%u t=%.9f\n",
				u8(newval), accepted, machine().time().as_double());
	}
}

INPUT_CHANGED_MEMBER( nokia_dct3_state::sms_config_changed )
{
	apply_sms_config();
}

INPUT_CHANGED_MEMBER( nokia_dct3_state::sim_removed_changed )
{
	if (machine().phase() == machine_phase::RUNNING)
		m_simi->set_card_present(m_product.synthetic_sim_card && newval == 0);
}

INPUT_PORTS_START( dct3_network_config )
	PORT_START("MBUS_RX")
	PORT_BIT(0x1ff, 0x00, IPT_OUTPUT) PORT_NAME("MBUS receive byte event")
		PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::mbus_rx_byte), 0)

	PORT_START("SIM_REMOVED")
	PORT_BIT(0x01, IP_ACTIVE_HIGH, IPT_OTHER) PORT_NAME("Remove SIM card") PORT_TOGGLE
	PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::sim_removed_changed), 0)

	PORT_START("SATCFG")
	PORT_CONFNAME(0x0f, 0x00, "SIM Application Toolkit card profile")
	PORT_CONFSETTING(0x00, "Phase 2 (no toolkit)")
	PORT_CONFSETTING(0x01, "Phase 2+ with one DISPLAY TEXT command")
	PORT_CONFSETTING(0x02, "Phase 2+ with DISPLAY TEXT and GET INKEY")
	PORT_CONFSETTING(0x03, "Phase 2+ with DISPLAY TEXT, GET INKEY and GET INPUT")
	PORT_CONFSETTING(0x04, "Phase 2+ with interactive commands and SET UP MENU")
	PORT_CONFSETTING(0x05, "Phase 2+ menu sending one SMS")
	PORT_CONFSETTING(0x06, "Phase 2+ menu setting up one call")
	PORT_CONFSETTING(0x07, "Phase 2+ menu presenting SELECT ITEM")
	PORT_CONFSETTING(0x08, "Phase 2+ menu installing event downloads")
	PORT_CONFSETTING(0x09, "Phase 2+ menu requesting SIM refresh")
	PORT_CONFSETTING(0x0a, "Phase 2+ menu changing the polling interval")
	PORT_CONFSETTING(0x0b, "Phase 2+ menu playing one tone")
	PORT_CONFSETTING(0x0c, "Phase 2+ menu calling and sending DTMF")
	PORT_CONFSETTING(0x0d, "Phase 2+ menu launching a browser")
	PORT_CONFSETTING(0x0e, "Phase 2+ menu starting a toolkit timer")
	PORT_CONFSETTING(0x0f, "Phase 2+ menu sending an unknown required TLV")

	// External network-event fixtures may queue a bounded incoming service.
	// The default cell remains passive after registration.
	PORT_START("NETCFG")
	PORT_CONFNAME(0x01, 0x00, "Queue one incoming page after registration")
	PORT_CONFSETTING(0x00, DEF_STR(Off))
	PORT_CONFSETTING(0x01, DEF_STR(On))
	PORT_CONFNAME(0x02, 0x00, "Queue one incoming call after registration")
	PORT_CONFSETTING(0x00, DEF_STR(Off))
	PORT_CONFSETTING(0x02, DEF_STR(On))
	PORT_CONFNAME(0x04, 0x00, "Queue one incoming SMS after registration")
	PORT_CONFSETTING(0x00, DEF_STR(Off))
	PORT_CONFSETTING(0x04, DEF_STR(On))
	PORT_CONFNAME(0x08, 0x00, "Queue one incoming Smart Messaging ringtone")
	PORT_CONFSETTING(0x00, DEF_STR(Off))
	PORT_CONFSETTING(0x08, DEF_STR(On))
	PORT_CONFNAME(0x10, 0x00, "Laboratory network speech loopback")
	PORT_CONFSETTING(0x00, DEF_STR(Off))
	PORT_CONFSETTING(0x10, DEF_STR(On))
	PORT_CONFNAME(0x20, 0x00, "Laboratory remote 1 kHz voice source")
	PORT_CONFSETTING(0x00, DEF_STR(Off))
	PORT_CONFSETTING(0x20, DEF_STR(On))
	PORT_CONFNAME(0x40, 0x00, "Four-burst downlink TCH fade per six multiframes")
	PORT_CONFSETTING(0x00, DEF_STR(Off))
	PORT_CONFSETTING(0x40, DEF_STR(On))
	PORT_CONFNAME(0x80, 0x00, "Four-burst uplink TCH fade per six multiframes")
	PORT_CONFSETTING(0x00, DEF_STR(Off))
	PORT_CONFSETTING(0x80, DEF_STR(On))
	PORT_CONFNAME(0x300, 0x00, "Queue one network-initiated USSD operation")
	PORT_CONFSETTING(0x000, DEF_STR(Off))
	PORT_CONFSETTING(0x100, "Interactive request")
	PORT_CONFSETTING(0x200, "Notification")

	PORT_START("SMSCFG")
	PORT_CONFNAME(0x07, 0x00, "Incoming ordinary SMS profile") PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::sms_config_changed), 0)
	PORT_CONFSETTING(0x00, "Valid hello from 5551234")
	PORT_CONFSETTING(0x01, "Sequential hello/world messages")
	PORT_CONFSETTING(0x02, "Duplicate hello delivery")
	PORT_CONFSETTING(0x03, "Invalid originating-address length")
	PORT_CONFSETTING(0x04, "Unsupported data-coding scheme")
	PORT_CONFSETTING(0x05, "Truncated user data")
	PORT_CONFSETTING(0x06, "Inconsistent user-data length")
	PORT_CONFSETTING(0x07, "Eleven messages (capacity boundary)")
	PORT_CONFNAME(0x18, 0x00, "Outgoing SMS network outcome") PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::sms_config_changed), 0)
	PORT_CONFSETTING(0x00, "Accepted")
	PORT_CONFSETTING(0x08, "RP-ERROR: short message transfer rejected")
	PORT_CONFSETTING(0x10, "No CP response")
	PORT_CONFSETTING(0x18, "CP-ACK then no RP response")

	PORT_START("EMSCFG")
	PORT_CONFNAME(0x03, 0x00, "Incoming SMS content") PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::sms_config_changed), 0)
	PORT_CONFSETTING(0x00, "Ordinary text")
	PORT_CONFSETTING(0x01, "EMS formatted UCS-2 text")
	PORT_CONFSETTING(0x02, "Plain UCS-2 text control")
	PORT_CONFSETTING(0x03, "Malformed EMS formatting IE")

	PORT_START("USSDCFG")
	PORT_CONFNAME(0x07, 0x00, "Laboratory USSD outcome")
	PORT_CONFSETTING(0x00, "ReturnResult")
	PORT_CONFSETTING(0x01, "ReturnError: system failure")
	PORT_CONFSETTING(0x02, "Reject: general problem")
	PORT_CONFSETTING(0x03, "No network response")
	PORT_CONFSETTING(0x04, "Continued request conformance")

	PORT_START("SMARTCFG")
	PORT_CONFNAME(0x0f, 0x00, "Incoming Smart Message envelope")
	PORT_CONFSETTING(0x00, "Valid two-part port-0x1581 RTPL")
	PORT_CONFSETTING(0x01, "Missing second part")
	PORT_CONFSETTING(0x02, "Mismatched concatenation reference")
	PORT_CONFSETTING(0x03, "Incorrect total count")
	PORT_CONFSETTING(0x04, "Duplicate first part")
	PORT_CONFSETTING(0x05, "Segment two before segment one")
	PORT_CONFSETTING(0x06, "Wrong destination port")
	PORT_CONFSETTING(0x07, "Truncated UDH")
	PORT_CONFSETTING(0x08, "Invalid RTPL command")
	PORT_CONFSETTING(0x09, "Missing RTPL terminator")
	PORT_CONFSETTING(0x0a, "Incomplete set followed by a fresh valid pair")

	PORT_START("CELLCFG")
	PORT_CONFNAME(0x03, 0x00, "Laboratory serving-cell profile")
	PORT_CONFSETTING(0x00, "Suitable")
	PORT_CONFSETTING(0x01, "Access barred")
	PORT_CONFSETTING(0x02, "Unattainable RXLEV_ACCESS_MIN")

	PORT_START("PAGECFG")
	PORT_CONFNAME(0x03, 0x00, "Laboratory paging profile")
	PORT_CONFSETTING(0x00, "Matched subscriber and group")
	PORT_CONFSETTING(0x01, "Wrong paging group")
	PORT_CONFSETTING(0x02, "Unmatched IMSI")
	PORT_CONFSETTING(0x03, "Malformed Paging Request")
	PORT_CONFNAME(0x04, 0x00, "Queued page delivery policy")
	PORT_CONFSETTING(0x00, "After registration")
	PORT_CONFSETTING(0x04, "After serving-cell reselection")

	PORT_START("ASSIGNCFG")
	PORT_CONFNAME(0x01, 0x00, "Immediate Assignment request reference")
	PORT_CONFSETTING(0x00, "Match CHANNEL REQUEST")
	PORT_CONFSETTING(0x01, "Mismatched random-access octet")

	PORT_START("AUTHCFG")
	PORT_CONFNAME(0x01, 0x00, "Require GSM MM authentication during registration")
	PORT_CONFSETTING(0x00, DEF_STR(Off))
	PORT_CONFSETTING(0x01, DEF_STR(On))
	PORT_CONFNAME(0x02, 0x00, "Laboratory Location Updating outcome")
	PORT_CONFSETTING(0x00, "Accept")
	PORT_CONFSETTING(0x02, "Reject: PLMN not allowed")
	PORT_CONFNAME(0x0c, 0x00, "Laboratory serving PLMN")
	PORT_CONFSETTING(0x00, "Subscriber home PLMN")
	PORT_CONFSETTING(0x04, "Visited test PLMN 001-02")
	PORT_CONFSETTING(0x08, "Visited PLMN 234-15 (laboratory cell)")
	PORT_CONFSETTING(0x0c, "Visited PLMN 310-260")

	PORT_START("CIPHERCFG")
	PORT_CONFNAME(0x01, 0x00, "Laboratory GSM cipher policy")
	PORT_CONFSETTING(0x00, "A5/0 (unciphered)")
	PORT_CONFSETTING(0x01, "A5/1")

	PORT_START("MOBILITYCFG")
	PORT_CONFNAME(0x01, 0x00, "Periodic Location Updating (SI3 T3212)")
	PORT_CONFSETTING(0x00, "Disabled (T3212=0)")
	PORT_CONFSETTING(0x01, "Every 6 minutes (T3212=1)")
	PORT_CONFNAME(0x0e, 0x00, "Idle mobility topology")
	PORT_CONFSETTING(0x00, "Single stable cell")
	PORT_CONFSETTING(0x02, "Two cells, same location area; serving cell loss")
	PORT_CONFSETTING(0x04, "Two cells, different location areas; serving cell loss")
	PORT_CONFSETTING(0x06, "All-cell loss followed by serving-cell RF recovery")
	PORT_CONFSETTING(0x08, "Persistent all-cell loss")
	PORT_CONFSETTING(0x0a, "Two stable cells (dedicated-mode handover)")

	PORT_START("NEIGHBORCFG")
	PORT_CONFNAME(0x03, 0x00, "Neighbour-cell radio/suitability profile")
	PORT_CONFSETTING(0x00, "Suitable and receivable")
	PORT_CONFSETTING(0x01, "Cell barred")
	PORT_CONFSETTING(0x02, "RXLEV_ACCESS_MIN unattainable")
	PORT_CONFSETTING(0x03, "Carrier unavailable")
	PORT_CONFNAME(0x0c, 0x00, "Laboratory multi-cell carriers")
	PORT_CONFSETTING(0x00, "GSM 900 (ARFCN 1/2)")
	PORT_CONFSETTING(0x04, "GSM 900 (ARFCN 88/89)")
	PORT_CONFSETTING(0x08, "DCS 1800 (ARFCN 823/824)")
	PORT_CONFSETTING(0x0c, "GSM 900 serving / DCS 1800 neighbour")
	PORT_CONFNAME(0x10, 0x00, "Laboratory neighbour BSIC")
	PORT_CONFSETTING(0x00, "BSIC 0x22")
	PORT_CONFSETTING(0x10, "BSIC 0x00")
	PORT_CONFNAME(0x20, 0x00, "NSM-5 laboratory carrier pair")
	PORT_CONFSETTING(0x00, DEF_STR(Off))
	PORT_CONFSETTING(0x20, "GSM 900 (ARFCN 86/87)")
	PORT_CONFNAME(0x40, 0x00, "Laboratory PCS 1900 carriers")
	PORT_CONFSETTING(0x00, DEF_STR(Off))
	PORT_CONFSETTING(0x40, "PCS 1900 (ARFCN 600/601)")
	PORT_CONFNAME(0x80, 0x00, "Laboratory GSM 900 carrier pair 60/61")
	PORT_CONFSETTING(0x00, DEF_STR(Off))
	PORT_CONFSETTING(0x80, "GSM 900 (ARFCN 60/61)")
	PORT_CONFNAME(0x100, 0x00, "Laboratory GSM 900 carrier pair 4/5")
	PORT_CONFSETTING(0x00, DEF_STR(Off))
	PORT_CONFSETTING(0x100, "GSM 900 (ARFCN 4/5)")
	PORT_CONFNAME(0x200, 0x00, "Laboratory GSM 900 carrier pair 19/20")
	PORT_CONFSETTING(0x00, DEF_STR(Off))
	PORT_CONFSETTING(0x200, "GSM 900 (ARFCN 19/20)")
	PORT_CONFNAME(0x400, 0x00, "Laboratory GSM 900 carrier pair 35/36")
	PORT_CONFSETTING(0x00, DEF_STR(Off))
	PORT_CONFSETTING(0x400, "GSM 900 (ARFCN 35/36)")

	PORT_START("NEIGHBORFAULT")
	PORT_CONFNAME(0x07, 0x00, "Neighbour validation fault")
	PORT_CONFSETTING(0x00, "None")
	PORT_CONFSETTING(0x01, "Malformed system information")
	PORT_CONFSETTING(0x02, "Unstable BSIC")
	PORT_CONFSETTING(0x03, "Forbidden PLMN")
	PORT_CONFSETTING(0x04, "Subscriber access class barred")
	PORT_CONFSETTING(0x05, "Candidate lost after measurement")

	PORT_START("CALLCFG")
	PORT_CONFNAME(0x03, 0x00, "Laboratory outgoing-call outcome")
	PORT_CONFSETTING(0x00, "Connect")
	PORT_CONFSETTING(0x01, "Remote user busy")
	PORT_CONFSETTING(0x02, "Remote user does not answer")
	PORT_CONFSETTING(0x03, "MM service rejected")
	PORT_CONFNAME(0x0c, 0x00, "Incoming call-waiting composition")
	PORT_CONFSETTING(0x00, DEF_STR(Off))
	PORT_CONFSETTING(0x04, "Valid second SETUP")
	PORT_CONFSETTING(0x08, "Duplicate second SETUP")
	PORT_CONFSETTING(0x0c, "Malformed bearer capability")

	PORT_START("CALLDELAY")
	PORT_CONFNAME(0x01, 0x00, "Laboratory outgoing-call decision delivery")
	PORT_CONFSETTING(0x00, "Immediate")
	PORT_CONFSETTING(0x01, "Deferred by 3 emulated seconds")

	PORT_START("CALLHOST")
	PORT_CONFNAME(0x01, 0x00, "Host telephony adapter")
	PORT_CONFSETTING(0x00, DEF_STR(Off))
	PORT_CONFSETTING(0x01, DEF_STR(On))

	PORT_START("HANDOVERCFG")
	PORT_CONFNAME(0x01, 0x00, "Dedicated-mode handover to neighbour cell")
	PORT_CONFSETTING(0x00, DEF_STR(Off))
	PORT_CONFSETTING(0x01, DEF_STR(On))
	PORT_CONFNAME(0x02, 0x00, "Target cell handover response")
	PORT_CONFSETTING(0x00, "Physical Information")
	PORT_CONFSETTING(0x02, "No response")

	// Standard MAME configuration inputs keep negative-composition tests out of
	// process-global environment state. These are shared hardware boundaries,
	// not properties of any one product's keypad matrix.
	PORT_START("HWCFG")
	PORT_CONFNAME(HWCFG_CCONT_READY, HWCFG_CCONT_READY, "CCONT readiness")
	PORT_CONFSETTING(0x00, DEF_STR(Off))
	PORT_CONFSETTING(HWCFG_CCONT_READY, DEF_STR(On))
	PORT_CONFNAME(HWCFG_SIM_DEVICE, HWCFG_SIM_DEVICE, "SIM interface")
	PORT_CONFSETTING(0x00, DEF_STR(Off))
	PORT_CONFSETTING(HWCFG_SIM_DEVICE, DEF_STR(On))
	PORT_CONFNAME(HWCFG_DSP_SERVICE, HWCFG_DSP_SERVICE, "DSP service HLE")
	PORT_CONFSETTING(0x00, DEF_STR(Off))
	PORT_CONFSETTING(HWCFG_DSP_SERVICE, DEF_STR(On))
	PORT_CONFNAME(HWCFG_EXTERNAL_SERVICE, HWCFG_EXTERNAL_SERVICE, "External service HLE")
	PORT_CONFSETTING(0x00, DEF_STR(Off))
	PORT_CONFSETTING(HWCFG_EXTERNAL_SERVICE, DEF_STR(On))
	PORT_CONFNAME(HWCFG_RADIO_PEER, HWCFG_RADIO_PEER, "Radio peer HLE")
	PORT_CONFSETTING(0x00, DEF_STR(Off))
	PORT_CONFSETTING(HWCFG_RADIO_PEER, DEF_STR(On))
	PORT_CONFNAME(HWCFG_PCM_LINK, HWCFG_PCM_LINK, "MAD2/COBBA PCM link")
	PORT_CONFSETTING(0x00, DEF_STR(Off))
	PORT_CONFSETTING(HWCFG_PCM_LINK, DEF_STR(On))

	PORT_START("DIAGCFG")
	PORT_CONFNAME(0x01, 0x00, "Run DSPIF conformance check")
	PORT_CONFSETTING(0x00, DEF_STR(Off))
	PORT_CONFSETTING(0x01, DEF_STR(On))
	PORT_CONFNAME(0x02, 0x00, "Run COBBA control conformance check")
	PORT_CONFSETTING(0x00, DEF_STR(Off))
	PORT_CONFSETTING(0x02, DEF_STR(On))
INPUT_PORTS_END

static INPUT_PORTS_START( noki3210 )
	PORT_INCLUDE(dct3_network_config)

	// Nokia 3210 v5.01/v6.00 share this ROM-derived matrix. COL.n is the
	// firmware read bit and bits 1..4 are driven rows; power uses the special
	// all-rows scan. Names describe the handset controls, while PORT_CODE gives
	// practical default host bindings which remain user-remappable in MAME.
	PORT_START("COL.0")
	PORT_BIT( 0x01, IP_ACTIVE_LOW, IPT_UNUSED )
	PORT_BIT( 0x1e, IP_ACTIVE_LOW, IPT_UNUSED )

	PORT_START("COL.1")
	PORT_BIT( 0x01, IP_ACTIVE_LOW, IPT_UNUSED )
	PORT_BIT( 0x02, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Navi / Left Softkey") PORT_CODE(KEYCODE_ENTER) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x04, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Scroll Down") PORT_CODE(KEYCODE_DOWN) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x08, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 1") PORT_CODE(KEYCODE_1) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x10, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 2") PORT_CODE(KEYCODE_2) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)

	PORT_START("COL.2")
	PORT_BIT( 0x01, IP_ACTIVE_LOW, IPT_UNUSED )
	PORT_BIT( 0x02, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("C / Right Softkey") PORT_CODE(KEYCODE_BACKSPACE) PORT_CODE(KEYCODE_DEL) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x04, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 0") PORT_CODE(KEYCODE_0) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x08, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 3") PORT_CODE(KEYCODE_3) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x10, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 5") PORT_CODE(KEYCODE_5) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)

	PORT_START("COL.3")
	PORT_BIT( 0x01, IP_ACTIVE_LOW, IPT_UNUSED )
	PORT_BIT( 0x02, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Scroll Up") PORT_CODE(KEYCODE_UP) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x04, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad #") PORT_CODE(KEYCODE_MINUS) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x08, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 4") PORT_CODE(KEYCODE_4) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x10, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 8") PORT_CODE(KEYCODE_8) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)

	PORT_START("COL.4")
	PORT_BIT( 0x01, IP_ACTIVE_LOW, IPT_UNUSED )
	PORT_BIT( 0x02, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad *") PORT_CODE(KEYCODE_ASTERISK) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x04, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 6") PORT_CODE(KEYCODE_6) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x08, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 7") PORT_CODE(KEYCODE_7) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x10, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 9") PORT_CODE(KEYCODE_9) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)

	PORT_START("PWR")
	PORT_BIT( 0x01, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Power") PORT_CODE(KEYCODE_SPACE) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::power_key_irq), 0)
	PORT_BIT( 0x1e, IP_ACTIVE_LOW, IPT_UNUSED )

	PORT_START("CHARGER")
	PORT_BIT( 0x01, IP_ACTIVE_HIGH, IPT_OTHER ) PORT_NAME("Charger connected") PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::charger_irq), 0)

INPUT_PORTS_END

INPUT_PORTS_START( noki5210 )
	PORT_INCLUDE(dct3_network_config)

	// NSM Family-A matrix: key index = row * 5 + column.  Row zero is
	// reserved for the separate power scan; column zero carries the side and
	// call keys fitted to the 5210.
	PORT_START("COL.0")
	PORT_BIT( 0x01, IP_ACTIVE_LOW, IPT_UNUSED )
	PORT_BIT( 0x02, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Volume Down") PORT_CODE(KEYCODE_PGDN) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x04, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Send") PORT_CODE(KEYCODE_S) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x08, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("End") PORT_CODE(KEYCODE_E) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x10, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Volume Up") PORT_CODE(KEYCODE_PGUP) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)

	PORT_START("COL.1")
	PORT_BIT( 0x01, IP_ACTIVE_LOW, IPT_UNUSED )
	PORT_BIT( 0x02, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Left Softkey / Menu") PORT_CODE(KEYCODE_ENTER) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x04, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Scroll Up") PORT_CODE(KEYCODE_UP) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x08, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Scroll Down") PORT_CODE(KEYCODE_DOWN) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x10, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Right Softkey / C") PORT_CODE(KEYCODE_BACKSPACE) PORT_CODE(KEYCODE_DEL) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)

	PORT_START("COL.2")
	PORT_BIT( 0x01, IP_ACTIVE_LOW, IPT_UNUSED )
	PORT_BIT( 0x02, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 1") PORT_CODE(KEYCODE_1) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x04, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 4") PORT_CODE(KEYCODE_4) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x08, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 7") PORT_CODE(KEYCODE_7) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x10, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad *") PORT_CODE(KEYCODE_ASTERISK) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)

	PORT_START("COL.3")
	PORT_BIT( 0x01, IP_ACTIVE_LOW, IPT_UNUSED )
	PORT_BIT( 0x02, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 2") PORT_CODE(KEYCODE_2) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x04, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 5") PORT_CODE(KEYCODE_5) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x08, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 8") PORT_CODE(KEYCODE_8) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x10, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 0") PORT_CODE(KEYCODE_0) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)

	PORT_START("COL.4")
	PORT_BIT( 0x01, IP_ACTIVE_LOW, IPT_UNUSED )
	PORT_BIT( 0x02, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 3") PORT_CODE(KEYCODE_3) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x04, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 6") PORT_CODE(KEYCODE_6) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x08, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 9") PORT_CODE(KEYCODE_9) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x10, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad #") PORT_CODE(KEYCODE_MINUS) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)

	PORT_START("PWR")
	PORT_BIT( 0x01, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Power") PORT_CODE(KEYCODE_SPACE) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::power_key_irq), 0)
	PORT_BIT( 0x1e, IP_ACTIVE_LOW, IPT_UNUSED )

	PORT_START("CHARGER")
	PORT_BIT( 0x01, IP_ACTIVE_HIGH, IPT_OTHER ) PORT_NAME("Charger connected") PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::charger_irq), 0)
INPUT_PORTS_END

static INPUT_PORTS_START( noki7110 )
	PORT_INCLUDE(dct3_network_config)
	PORT_START("ROLLER")
	// Mechanical contact position only. IRQ7 delivery remains unvalidated.
	PORT_BIT( 0x03, 0x00, IPT_POSITIONAL ) PORT_NAME("Navi Roller") PORT_POSITIONS(3) PORT_WRAPS PORT_SENSITIVITY(100) PORT_KEYDELTA(1) PORT_CODE_DEC(KEYCODE_DOWN) PORT_CODE_INC(KEYCODE_UP)
	// NSE-5 raw index = row * 5 + column. Column zero is not scanned.
	// Roller rotation is a separate UIF+ contact input, not Up/Down keys.
	PORT_START("COL.0")
	PORT_BIT( 0x1f, IP_ACTIVE_LOW, IPT_UNUSED )
	PORT_START("COL.1")
	PORT_BIT( 0x01, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Send") PORT_CODE(KEYCODE_S) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x02, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("End") PORT_CODE(KEYCODE_E) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x04, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 1") PORT_CODE(KEYCODE_1) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x08, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 2") PORT_CODE(KEYCODE_2) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x10, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 3") PORT_CODE(KEYCODE_3) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_START("COL.2")
	PORT_BIT( 0x01, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Left Softkey / Menu") PORT_CODE(KEYCODE_ENTER) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x02, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 0") PORT_CODE(KEYCODE_0) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x04, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Roller Push") PORT_CODE(KEYCODE_R) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x08, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 5") PORT_CODE(KEYCODE_5) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x10, IP_ACTIVE_LOW, IPT_UNUSED )
	PORT_START("COL.3")
	PORT_BIT( 0x01, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Right Softkey / C") PORT_CODE(KEYCODE_BACKSPACE) PORT_CODE(KEYCODE_DEL) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x02, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad #") PORT_CODE(KEYCODE_MINUS) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x04, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 4") PORT_CODE(KEYCODE_4) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x08, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 8") PORT_CODE(KEYCODE_8) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x10, IP_ACTIVE_LOW, IPT_UNUSED )
	PORT_START("COL.4")
	PORT_BIT( 0x01, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad *") PORT_CODE(KEYCODE_ASTERISK) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x02, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 6") PORT_CODE(KEYCODE_6) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x04, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 7") PORT_CODE(KEYCODE_7) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x08, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 9") PORT_CODE(KEYCODE_9) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x10, IP_ACTIVE_LOW, IPT_UNUSED )
	PORT_START("PWR")
	PORT_BIT( 0x01, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Power") PORT_CODE(KEYCODE_SPACE) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::power_key_irq), 0)
	PORT_BIT( 0x1e, IP_ACTIVE_LOW, IPT_UNUSED )
	PORT_START("CHARGER")
	PORT_BIT( 0x01, IP_ACTIVE_HIGH, IPT_OTHER ) PORT_NAME("Charger connected") PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::charger_irq), 0)
INPUT_PORTS_END

static INPUT_PORTS_START( noki6210 )
	// Independently checked NPE-3 normal/special tables and board switches;
	// reuse the identical logical matrix, not the NSM-5 hardware profile.
	PORT_INCLUDE(noki5210)
INPUT_PORTS_END

static INPUT_PORTS_START( dct3_lab_bts )
	PORT_START("LAB_BTS")
	PORT_BIT( 0x01, IP_ACTIVE_HIGH, IPT_OTHER ) PORT_NAME("Laboratory BTS page")
		PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(dct3_rf_adc_fixture_state::bts_page_w), 0)
	PORT_CONFNAME(0x02, 0x00, "Laboratory GSM900 initial MS power ceiling")
	PORT_CONFSETTING(0x00, "39 dBm (power-control level 0)")
	PORT_CONFSETTING(0x02, "33 dBm (power-control level 5)")
	PORT_CONFNAME(0x04, 0x00, "Laboratory BTS incoming call after paging")
	PORT_CONFSETTING(0x00, DEF_STR( Off ))
	PORT_CONFSETTING(0x04, DEF_STR( On ))
	PORT_CONFNAME(0x08, 0x00, "Laboratory BTS traffic assignment")
	PORT_CONFSETTING(0x00, DEF_STR( Off ))
	PORT_CONFSETTING(0x08, DEF_STR( On ))
	PORT_CONFNAME(0x10, 0x00, "Laboratory BTS acknowledge CC I-frames without assignment")
	PORT_CONFSETTING(0x00, DEF_STR( Off ))
	PORT_CONFSETTING(0x10, DEF_STR( On ))
	PORT_CONFNAME(0x20, 0x00, "Laboratory BTS clear rejected call")
	PORT_CONFSETTING(0x00, DEF_STR( Off ))
	PORT_CONFSETTING(0x20, DEF_STR( On ))
	PORT_CONFNAME(0x40, 0x00, "Laboratory BTS SACCH/4 system information")
	PORT_CONFSETTING(0x00, DEF_STR( Off ))
	PORT_CONFSETTING(0x40, DEF_STR( On ))
	PORT_CONFNAME(0x80, 0x00, "Laboratory BTS defer assignment until CONNECT")
	PORT_CONFSETTING(0x00, DEF_STR( Off ))
	PORT_CONFSETTING(0x80, DEF_STR( On ))
	PORT_CONFNAME(0x100, 0x00, "Laboratory BTS accept outgoing call service")
	PORT_CONFSETTING(0x00, DEF_STR( Off ))
	PORT_CONFSETTING(0x100, DEF_STR( On ))
	PORT_CONFNAME(0x200, 0x00, "Laboratory BTS proceed with outgoing call")
	PORT_CONFSETTING(0x00, DEF_STR( Off ))
	PORT_CONFSETTING(0x200, DEF_STR( On ))
	PORT_CONFNAME(0x400, 0x00, "Laboratory BTS uniquely identified paging blocks")
	PORT_CONFSETTING(0x000, DEF_STR( Off ))
	PORT_CONFSETTING(0x400, DEF_STR( On ))
	PORT_CONFNAME(0x800, 0x00, "Laboratory BTS traffic-channel speech (1 kHz tone)")
	PORT_CONFSETTING(0x000, DEF_STR( Off ))
	PORT_CONFSETTING(0x800, DEF_STR( On ))
	PORT_CONFNAME(0x1000, 0x00, "Laboratory handset microphone")
	PORT_CONFSETTING(0x0000, "Lab 500 Hz tone")
	PORT_CONFSETTING(0x1000, "Host input (COBBA MIC2)")
	PORT_CONFNAME(0x2000, 0x00, "Laboratory BTS traffic-channel impairment (1/3 bit errors, 208 frames)")
	PORT_CONFSETTING(0x0000, DEF_STR( Off ))
	PORT_CONFSETTING(0x2000, DEF_STR( On ))
	PORT_CONFNAME(0x4000, 0x00, "Laboratory BTS SMS (session-driven SDCCH; page delivers SMS)")
	PORT_CONFSETTING(0x0000, DEF_STR( Off ))
	PORT_CONFSETTING(0x4000, DEF_STR( On ))
	PORT_CONFNAME(0x8000, 0x0000, "Laboratory BTS coverage")
	PORT_CONFSETTING(0x0000, "In range")
	PORT_CONFSETTING(0x8000, "No signal")
INPUT_PORTS_END

// The promoted machines start with the calls their lab gates configure:
// incoming calls after a page and outgoing calls, each on TCH/F with SACCH
// system information and the lab's 1 kHz speech tone, and clearing of
// rejected calls (as the 6210's two-way SIP soak runs it).
static INPUT_PORTS_START( dct3_lab_call_defaults )
	PORT_MODIFY("LAB_BTS")
	PORT_CONFNAME(0x04, 0x04, "Laboratory BTS incoming call after paging")
	PORT_CONFSETTING(0x00, DEF_STR( Off ))
	PORT_CONFSETTING(0x04, DEF_STR( On ))
	PORT_CONFNAME(0x08, 0x08, "Laboratory BTS traffic assignment")
	PORT_CONFSETTING(0x00, DEF_STR( Off ))
	PORT_CONFSETTING(0x08, DEF_STR( On ))
	PORT_CONFNAME(0x10, 0x10, "Laboratory BTS acknowledge CC I-frames without assignment")
	PORT_CONFSETTING(0x00, DEF_STR( Off ))
	PORT_CONFSETTING(0x10, DEF_STR( On ))
	PORT_CONFNAME(0x20, 0x20, "Laboratory BTS clear rejected call")
	PORT_CONFSETTING(0x00, DEF_STR( Off ))
	PORT_CONFSETTING(0x20, DEF_STR( On ))
	PORT_CONFNAME(0x40, 0x40, "Laboratory BTS SACCH/4 system information")
	PORT_CONFSETTING(0x00, DEF_STR( Off ))
	PORT_CONFSETTING(0x40, DEF_STR( On ))
	PORT_CONFNAME(0x100, 0x100, "Laboratory BTS accept outgoing call service")
	PORT_CONFSETTING(0x00, DEF_STR( Off ))
	PORT_CONFSETTING(0x100, DEF_STR( On ))
	PORT_CONFNAME(0x200, 0x200, "Laboratory BTS proceed with outgoing call")
	PORT_CONFSETTING(0x00, DEF_STR( Off ))
	PORT_CONFSETTING(0x200, DEF_STR( On ))
	PORT_CONFNAME(0x800, 0x800, "Laboratory BTS traffic-channel speech (1 kHz tone)")
	PORT_CONFSETTING(0x000, DEF_STR( Off ))
	PORT_CONFSETTING(0x800, DEF_STR( On ))
INPUT_PORTS_END

// The ROM6 lab gates also hold the handset to the 33 dBm ceiling; the ROM4
// gates leave it at 39 dBm.
static INPUT_PORTS_START( dct3_lab_cell_defaults )
	PORT_INCLUDE(dct3_lab_call_defaults)
	PORT_MODIFY("LAB_BTS")
	PORT_CONFNAME(0x02, 0x02, "Laboratory GSM900 initial MS power ceiling")
	PORT_CONFSETTING(0x00, "39 dBm (power-control level 0)")
	PORT_CONFSETTING(0x02, "33 dBm (power-control level 5)")
INPUT_PORTS_END

static INPUT_PORTS_START( npe3_raw_bts )
	PORT_INCLUDE(noki6210)
	PORT_INCLUDE(dct3_lab_bts)
INPUT_PORTS_END

static INPUT_PORTS_START( noki8290 )
	// NSB-7's own 25-byte normal and five-byte special maps match exactly.
	PORT_INCLUDE(noki5210)
	PORT_MODIFY("HWCFG")
	PORT_CONFNAME(HWCFG_RADIO_PEER, 0x00, "Radio peer HLE")
	PORT_CONFSETTING(0x00, DEF_STR(Off))
	PORT_CONFSETTING(HWCFG_RADIO_PEER, DEF_STR(On))
INPUT_PORTS_END

static INPUT_PORTS_START( noki6250 )
	// Own NHM-3 table 0x288f7c matches this existing five-row layout.
	// The separate power table 0x288f98 selects column 4.
	PORT_INCLUDE(noki5210)
INPUT_PORTS_END

static INPUT_PORTS_START( nhm3_raw_bts )
	PORT_INCLUDE(noki6250)
	PORT_INCLUDE(dct3_lab_bts)
INPUT_PORTS_END

static INPUT_PORTS_START( noki3310 )
	PORT_INCLUDE(dct3_network_config)

	// NHM-5 v6.39 keymap: raw key = row * 5 + column. Unlike the
	// four-active-row 3210 layout, the 3310 uses every row of the MAD2 5x5 scan.
	PORT_START("COL.0")
	PORT_BIT( 0x1f, IP_ACTIVE_LOW, IPT_UNUSED )

	PORT_START("COL.1")
	PORT_BIT( 0x01, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Scroll Up") PORT_CODE(KEYCODE_UP) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x02, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Scroll Down") PORT_CODE(KEYCODE_DOWN) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x0c, IP_ACTIVE_LOW, IPT_UNUSED )
	PORT_BIT( 0x10, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 3") PORT_CODE(KEYCODE_3) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)

	PORT_START("COL.2")
	PORT_BIT( 0x01, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 0") PORT_CODE(KEYCODE_0) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x02, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 1") PORT_CODE(KEYCODE_1) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x04, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 6") PORT_CODE(KEYCODE_6) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x08, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 9") PORT_CODE(KEYCODE_9) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x10, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad #") PORT_CODE(KEYCODE_MINUS) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)

	PORT_START("COL.3")
	PORT_BIT( 0x01, IP_ACTIVE_LOW, IPT_UNUSED )
	PORT_BIT( 0x02, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 2") PORT_CODE(KEYCODE_2) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x04, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 5") PORT_CODE(KEYCODE_5) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x08, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 8") PORT_CODE(KEYCODE_8) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x10, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Menu") PORT_CODE(KEYCODE_ENTER) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)

	PORT_START("COL.4")
	PORT_BIT( 0x01, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Names / C") PORT_CODE(KEYCODE_BACKSPACE) PORT_CODE(KEYCODE_DEL) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x02, IP_ACTIVE_LOW, IPT_UNUSED )
	PORT_BIT( 0x04, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 4") PORT_CODE(KEYCODE_4) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x08, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 7") PORT_CODE(KEYCODE_7) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x10, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad *") PORT_CODE(KEYCODE_ASTERISK) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)

	PORT_START("PWR")
	PORT_BIT( 0x01, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Power") PORT_CODE(KEYCODE_SPACE) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::power_key_irq), 0)
	PORT_BIT( 0x1e, IP_ACTIVE_LOW, IPT_UNUSED )

	PORT_START("CHARGER")
	PORT_BIT( 0x01, IP_ACTIVE_HIGH, IPT_OTHER ) PORT_NAME("Charger connected") PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::charger_irq), 0)
INPUT_PORTS_END

static INPUT_PORTS_START( noki8850 )
	PORT_INCLUDE(noki3310)
	// NSM-2 v5.31 table 33f504: raw row * 5 + column, rows 1..4.
	// Send/End are the 0e/0f entries; 11/10 are not call controls.
	// Row 4 is 10,1a,0c,0a,0b: Star is column 2, Hash column 4.
	PORT_MODIFY("COL.0")
	PORT_BIT( 0x04, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Call / Send") PORT_CODE(KEYCODE_F1) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x08, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("End") PORT_CODE(KEYCODE_F2) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x13, IP_ACTIVE_LOW, IPT_UNUSED )
	PORT_MODIFY("COL.1")
	PORT_BIT( 0x01, IP_ACTIVE_LOW, IPT_UNUSED )
	PORT_BIT( 0x02, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Menu") PORT_CODE(KEYCODE_ENTER) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x04, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Scroll Up") PORT_CODE(KEYCODE_UP) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x08, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Scroll Down") PORT_CODE(KEYCODE_DOWN) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x10, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Names / C") PORT_CODE(KEYCODE_BACKSPACE) PORT_CODE(KEYCODE_DEL) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_MODIFY("COL.2")
	PORT_BIT( 0x01, IP_ACTIVE_LOW, IPT_UNUSED )
	PORT_BIT( 0x02, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 1") PORT_CODE(KEYCODE_1) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x04, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 4") PORT_CODE(KEYCODE_4) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x08, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 7") PORT_CODE(KEYCODE_7) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x10, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad *") PORT_CODE(KEYCODE_ASTERISK) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_MODIFY("COL.3")
	PORT_BIT( 0x01, IP_ACTIVE_LOW, IPT_UNUSED )
	PORT_BIT( 0x02, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 2") PORT_CODE(KEYCODE_2) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x04, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 5") PORT_CODE(KEYCODE_5) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x08, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 8") PORT_CODE(KEYCODE_8) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x10, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 0") PORT_CODE(KEYCODE_0) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_MODIFY("COL.4")
	PORT_BIT( 0x01, IP_ACTIVE_LOW, IPT_UNUSED )
	PORT_BIT( 0x02, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 3") PORT_CODE(KEYCODE_3) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x04, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 6") PORT_CODE(KEYCODE_6) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x08, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 9") PORT_CODE(KEYCODE_9) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x10, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad #") PORT_CODE(KEYCODE_MINUS) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
INPUT_PORTS_END

static INPUT_PORTS_START( nsm2_raw_bts )
	PORT_INCLUDE(noki8850)
	PORT_INCLUDE(dct3_lab_bts)
INPUT_PORTS_END

static INPUT_PORTS_START( noki8890 )
	// Own NSB-6 v12.20 table 339f4c has the same 25 decoded matrix
	// entries, including Menu=19 and Send/End=0e/0f.
	PORT_INCLUDE(noki8850)
INPUT_PORTS_END

static INPUT_PORTS_START( nsb6_raw_bts )
	PORT_INCLUDE(noki8890)
	PORT_INCLUDE(dct3_lab_bts)
INPUT_PORTS_END

static INPUT_PORTS_START( noki8210 )
	PORT_INCLUDE(noki8890)
	// Own NSM-3 v5.31 normal decoder table 33ee78 matches all 25 entries.
INPUT_PORTS_END

static INPUT_PORTS_START( nsm3_raw_bts )
	PORT_INCLUDE(noki8210)
	PORT_INCLUDE(dct3_lab_bts)
INPUT_PORTS_END

static INPUT_PORTS_START( noki2100 )
	PORT_INCLUDE(dct3_network_config)

	// NAM-2 v5.84 table at flash offset 0x13e420 (v5.21: 0x13dbf0),
	// indexed as row * 5 + column.  Both ROMs contain the same map.
	PORT_START("COL.0")
	PORT_BIT( 0x1f, IP_ACTIVE_LOW, IPT_UNUSED )

	PORT_START("COL.1")
	PORT_BIT( 0x01, IP_ACTIVE_LOW, IPT_UNUSED )
	PORT_BIT( 0x02, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Left Softkey / Menu") PORT_CODE(KEYCODE_ENTER) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x04, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Scroll Up") PORT_CODE(KEYCODE_UP) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x08, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Scroll Down") PORT_CODE(KEYCODE_DOWN) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x10, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Right Softkey / C") PORT_CODE(KEYCODE_BACKSPACE) PORT_CODE(KEYCODE_DEL) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)

	PORT_START("COL.2")
	PORT_BIT( 0x01, IP_ACTIVE_LOW, IPT_UNUSED )
	PORT_BIT( 0x02, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 1") PORT_CODE(KEYCODE_1) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x04, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 4") PORT_CODE(KEYCODE_4) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x08, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 7") PORT_CODE(KEYCODE_7) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x10, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad *") PORT_CODE(KEYCODE_ASTERISK) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)

	PORT_START("COL.3")
	PORT_BIT( 0x01, IP_ACTIVE_LOW, IPT_UNUSED )
	PORT_BIT( 0x02, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 2") PORT_CODE(KEYCODE_2) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x04, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 5") PORT_CODE(KEYCODE_5) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x08, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 8") PORT_CODE(KEYCODE_8) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x10, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 0") PORT_CODE(KEYCODE_0) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)

	PORT_START("COL.4")
	PORT_BIT( 0x01, IP_ACTIVE_LOW, IPT_UNUSED )
	PORT_BIT( 0x02, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 3") PORT_CODE(KEYCODE_3) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x04, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 6") PORT_CODE(KEYCODE_6) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x08, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 9") PORT_CODE(KEYCODE_9) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x10, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad #") PORT_CODE(KEYCODE_MINUS) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)

	PORT_START("PWR")
	PORT_BIT( 0x01, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Power") PORT_CODE(KEYCODE_SPACE) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::power_key_irq), 0)
	PORT_BIT( 0x1e, IP_ACTIVE_LOW, IPT_UNUSED )

	PORT_START("CHARGER")
	PORT_BIT( 0x01, IP_ACTIVE_HIGH, IPT_OTHER ) PORT_NAME("Charger connected") PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::charger_irq), 0)
INPUT_PORTS_END

INPUT_PORTS_START( noki5110 )
	PORT_INCLUDE(dct3_network_config)

	// NSE-1 v5.30 serial-keypad scan: raw key = row * 5 + column.
	// Row zero is unused except for the separate power scan. Down is the
	// product-specific raw-key 15 cell (row 3, column 0).
	PORT_START("COL.0")
	PORT_BIT( 0x07, IP_ACTIVE_LOW, IPT_UNUSED )
	PORT_BIT( 0x08, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Scroll Down") PORT_CODE(KEYCODE_DOWN) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x10, IP_ACTIVE_LOW, IPT_UNUSED )

	PORT_START("COL.1")
	PORT_BIT( 0x01, IP_ACTIVE_LOW, IPT_UNUSED )
	PORT_BIT( 0x02, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Names / C") PORT_CODE(KEYCODE_BACKSPACE) PORT_CODE(KEYCODE_DEL) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x04, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Menu") PORT_CODE(KEYCODE_ENTER) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x08, IP_ACTIVE_LOW, IPT_UNUSED )
	PORT_BIT( 0x10, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Scroll Up") PORT_CODE(KEYCODE_UP) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)

	PORT_START("COL.2")
	PORT_BIT( 0x01, IP_ACTIVE_LOW, IPT_UNUSED )
	PORT_BIT( 0x02, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 1") PORT_CODE(KEYCODE_1) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x04, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 4") PORT_CODE(KEYCODE_4) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x08, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 7") PORT_CODE(KEYCODE_7) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x10, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad *") PORT_CODE(KEYCODE_ASTERISK) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)

	PORT_START("COL.3")
	PORT_BIT( 0x01, IP_ACTIVE_LOW, IPT_UNUSED )
	PORT_BIT( 0x02, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 2") PORT_CODE(KEYCODE_2) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x04, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 5") PORT_CODE(KEYCODE_5) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x08, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 8") PORT_CODE(KEYCODE_8) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x10, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 0") PORT_CODE(KEYCODE_0) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)

	PORT_START("COL.4")
	PORT_BIT( 0x01, IP_ACTIVE_LOW, IPT_UNUSED )
	PORT_BIT( 0x02, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 3") PORT_CODE(KEYCODE_3) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x04, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 6") PORT_CODE(KEYCODE_6) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x08, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 9") PORT_CODE(KEYCODE_9) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x10, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad #") PORT_CODE(KEYCODE_MINUS) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)

	PORT_START("PWR")
	PORT_BIT( 0x01, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Power") PORT_CODE(KEYCODE_SPACE) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::power_key_irq), 0)
	PORT_BIT( 0x1e, IP_ACTIVE_LOW, IPT_UNUSED )

	PORT_START("CHARGER")
	PORT_BIT( 0x01, IP_ACTIVE_HIGH, IPT_OTHER ) PORT_NAME("Charger connected") PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::charger_irq), 0)
INPUT_PORTS_END

static INPUT_PORTS_START( nse1_raw_bts )
	PORT_INCLUDE(noki5110)
	PORT_INCLUDE(dct3_lab_bts)
INPUT_PORTS_END

static INPUT_PORTS_START( nse1_lab )
	PORT_INCLUDE(nse1_raw_bts)
	PORT_INCLUDE(dct3_lab_call_defaults)
INPUT_PORTS_END

static INPUT_PORTS_START( nse2_raw_bts )
	PORT_INCLUDE(nse2r4v)
	PORT_INCLUDE(dct3_lab_bts)
INPUT_PORTS_END

static INPUT_PORTS_START( nsk1_raw_bts )
	PORT_INCLUDE(nsk1r4t)
	PORT_INCLUDE(dct3_lab_bts)
INPUT_PORTS_END

static INPUT_PORTS_START( nsk3_raw_bts )
	PORT_INCLUDE(nsk3r4t)
	PORT_INCLUDE(dct3_lab_bts)
INPUT_PORTS_END

static INPUT_PORTS_START( nsm1_raw_bts )
	PORT_INCLUDE(nsm1r4t)
	PORT_INCLUDE(dct3_lab_bts)
INPUT_PORTS_END

static INPUT_PORTS_START( nsb1_raw_bts )
	PORT_INCLUDE(nsb1r4t)
	PORT_INCLUDE(dct3_lab_bts)
INPUT_PORTS_END

static INPUT_PORTS_START( nsb3_raw_bts )
	PORT_INCLUDE(nsb3r4t)
	PORT_INCLUDE(dct3_lab_bts)
INPUT_PORTS_END

// The promoted normal machines boot with the laboratory card inserted and,
// where the lab gate sets it, a charged pack's ADC2 input (four bars).
static INPUT_PORTS_START( dct3_lab_sim_inserted )
	PORT_MODIFY("SIM_REMOVED")
	PORT_BIT(0x01, IP_ACTIVE_HIGH, IPT_OTHER) PORT_NAME("Remove SIM card") PORT_TOGGLE
	PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::sim_removed_changed), 0)
INPUT_PORTS_END

static INPUT_PORTS_START( dct3_lab_adc2_nominal )
	PORT_MODIFY("RESEARCH_ADC2")
	PORT_CONFNAME(0x03ff, ROM4_CHARGED_VBATT, "Research CCONT ADC2 source")
	PORT_CONFSETTING(0x03ff, "Saturated control (1023)")
	PORT_CONFSETTING(ROM4_CHARGED_VBATT, "Charged pack, 4.1 V (634)")
	PORT_CONFSETTING(554, "Rated 3.6 V, battery low (554)")
INPUT_PORTS_END

static INPUT_PORTS_START( nsk3_lab )
	PORT_INCLUDE(nsk3_raw_bts)
	PORT_INCLUDE(dct3_lab_call_defaults)
	PORT_INCLUDE(dct3_lab_sim_inserted)
	PORT_INCLUDE(dct3_lab_adc2_nominal)
INPUT_PORTS_END

static INPUT_PORTS_START( nsb3_lab )
	PORT_INCLUDE(nsb3_raw_bts)
	PORT_INCLUDE(dct3_lab_call_defaults)
	PORT_INCLUDE(dct3_lab_sim_inserted)
	PORT_INCLUDE(dct3_lab_adc2_nominal)
INPUT_PORTS_END

static INPUT_PORTS_START( nsb1_lab )
	PORT_INCLUDE(nsb1_raw_bts)
	PORT_INCLUDE(dct3_lab_call_defaults)
	PORT_INCLUDE(dct3_lab_sim_inserted)
INPUT_PORTS_END

static INPUT_PORTS_START( nse2_lab )
	PORT_INCLUDE(nse2_raw_bts)
	PORT_INCLUDE(dct3_lab_call_defaults)
	PORT_INCLUDE(dct3_lab_sim_inserted)
INPUT_PORTS_END

static INPUT_PORTS_START( nsk1_lab )
	PORT_INCLUDE(nsk1_raw_bts)
	PORT_INCLUDE(dct3_lab_call_defaults)
	PORT_INCLUDE(dct3_lab_sim_inserted)
	PORT_INCLUDE(dct3_lab_adc2_nominal)
INPUT_PORTS_END

static INPUT_PORTS_START( nsm1_lab )
	PORT_INCLUDE(nsm1_raw_bts)
	PORT_INCLUDE(dct3_lab_call_defaults)
	PORT_INCLUDE(dct3_lab_adc2_nominal)
INPUT_PORTS_END

static INPUT_PORTS_START( noki6110 )
	PORT_INCLUDE(dct3_network_config)

	// UE4 service-manual matrix. COL.n selects a documented column and each
	// bit is its row; the power key is exposed separately for MAD2's all-row
	// cold-start scan.
	PORT_START("COL.0")
	PORT_BIT( 0x01, IP_ACTIVE_LOW, IPT_OTHER ) PORT_NAME("Flip") PORT_TOGGLE PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x0e, IP_ACTIVE_LOW, IPT_UNUSED )
	PORT_BIT( 0x10, IP_ACTIVE_LOW, IPT_UNUSED )

	PORT_START("COL.1")
	PORT_BIT( 0x01, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Volume Down") PORT_CODE(KEYCODE_PGDN) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x02, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Left Softkey") PORT_CODE(KEYCODE_ENTER) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x04, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 1") PORT_CODE(KEYCODE_1) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x08, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 2") PORT_CODE(KEYCODE_2) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x10, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 3") PORT_CODE(KEYCODE_3) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)

	PORT_START("COL.2")
	PORT_BIT( 0x01, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Send") PORT_CODE(KEYCODE_S) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x02, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Up") PORT_CODE(KEYCODE_UP) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x04, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 4") PORT_CODE(KEYCODE_4) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x08, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 5") PORT_CODE(KEYCODE_5) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x10, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 6") PORT_CODE(KEYCODE_6) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)

	PORT_START("COL.3")
	PORT_BIT( 0x01, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("End / Mode") PORT_CODE(KEYCODE_E) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x02, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Down") PORT_CODE(KEYCODE_DOWN) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x04, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 7") PORT_CODE(KEYCODE_7) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x08, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 8") PORT_CODE(KEYCODE_8) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x10, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 9") PORT_CODE(KEYCODE_9) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)

	PORT_START("COL.4")
	PORT_BIT( 0x01, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Volume Up") PORT_CODE(KEYCODE_PGUP) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x02, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Right Softkey") PORT_CODE(KEYCODE_BACKSPACE) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x04, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad *") PORT_CODE(KEYCODE_ASTERISK) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x08, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 0") PORT_CODE(KEYCODE_0) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x10, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad #") PORT_CODE(KEYCODE_MINUS) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)

	PORT_START("PWR")
	PORT_BIT( 0x01, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Power") PORT_CODE(KEYCODE_SPACE) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::power_key_irq), 0)
	PORT_BIT( 0x1e, IP_ACTIVE_LOW, IPT_UNUSED )

	PORT_START("CHARGER")
	PORT_BIT( 0x01, IP_ACTIVE_HIGH, IPT_OTHER ) PORT_NAME("Charger connected") PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::charger_irq), 0)
INPUT_PORTS_END

static INPUT_PORTS_START( noki3410 )
	PORT_INCLUDE(dct3_network_config)

	// NHM-2 v5.46 keymap table at 0x4c5130, indexed as row * 5 + column
	// by the scanner at 0x3e496e.  The numeric block matches the 3310,
	// while the two softkeys, scroll keys and send/end keys occupy the
	// previously unused cells around it.
	PORT_START("COL.0")
	PORT_BIT( 0x1f, IP_ACTIVE_LOW, IPT_UNUSED )

	PORT_START("COL.1")
	PORT_BIT( 0x01, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Right Softkey") PORT_CODE(KEYCODE_BACKSPACE) PORT_CODE(KEYCODE_DEL) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x02, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("End") PORT_CODE(KEYCODE_E) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x0c, IP_ACTIVE_LOW, IPT_UNUSED )
	PORT_BIT( 0x10, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 3") PORT_CODE(KEYCODE_3) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)

	PORT_START("COL.2")
	PORT_BIT( 0x01, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 0") PORT_CODE(KEYCODE_0) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x02, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 1") PORT_CODE(KEYCODE_1) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x04, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 6") PORT_CODE(KEYCODE_6) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x08, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 9") PORT_CODE(KEYCODE_9) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x10, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad #") PORT_CODE(KEYCODE_MINUS) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)

	PORT_START("COL.3")
	PORT_BIT( 0x01, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Scroll Down") PORT_CODE(KEYCODE_DOWN) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x02, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 2") PORT_CODE(KEYCODE_2) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x04, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 5") PORT_CODE(KEYCODE_5) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x08, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 8") PORT_CODE(KEYCODE_8) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x10, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Scroll Up") PORT_CODE(KEYCODE_UP) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)

	PORT_START("COL.4")
	PORT_BIT( 0x01, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Left Softkey / Menu") PORT_CODE(KEYCODE_ENTER) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x02, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Send") PORT_CODE(KEYCODE_S) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x04, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 4") PORT_CODE(KEYCODE_4) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x08, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad 7") PORT_CODE(KEYCODE_7) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)
	PORT_BIT( 0x10, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Keypad *") PORT_CODE(KEYCODE_ASTERISK) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)

	PORT_START("PWR")
	PORT_BIT( 0x01, IP_ACTIVE_LOW, IPT_KEYPAD ) PORT_NAME("Power") PORT_CODE(KEYCODE_SPACE) PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::power_key_irq), 0)
	PORT_BIT( 0x1e, IP_ACTIVE_LOW, IPT_UNUSED )

	PORT_START("CHARGER")
	PORT_BIT( 0x01, IP_ACTIVE_HIGH, IPT_OTHER ) PORT_NAME("Charger connected") PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::charger_irq), 0)
INPUT_PORTS_END

static INPUT_PORTS_START( noki3350 )
	// Own NHM-9 table 45bd94 and scanner 3a3568 establish the same
	// logical contacts; this does not import NHM-2 board configuration.
	PORT_INCLUDE(noki3410)
	PORT_MODIFY("CHARGER")
	PORT_BIT( 0x01, IP_ACTIVE_HIGH, IPT_UNUSED )
INPUT_PORTS_END

static INPUT_PORTS_START( nmp5_raw_bts )
	PORT_INCLUDE(nmp5n6)
	PORT_INCLUDE(dct3_lab_bts)
INPUT_PORTS_END

static INPUT_PORTS_START( nsm5_raw_bts )
	PORT_INCLUDE(noki5210)
	PORT_INCLUDE(dct3_lab_bts)
INPUT_PORTS_END

static INPUT_PORTS_START( nhm2_raw_bts )
	PORT_INCLUDE(noki3410)
	PORT_INCLUDE(dct3_lab_bts)
INPUT_PORTS_END

static INPUT_PORTS_START( nsm4_raw_bts )
	PORT_INCLUDE(noki8210)
	PORT_INCLUDE(dct3_lab_bts)
INPUT_PORTS_END

static INPUT_PORTS_START( nsb7_raw_bts )
	PORT_INCLUDE(noki8290)
	PORT_INCLUDE(dct3_lab_bts)
INPUT_PORTS_END

static INPUT_PORTS_START( nhm5_raw_bts )
	PORT_INCLUDE(noki3310)
	PORT_INCLUDE(dct3_lab_bts)
INPUT_PORTS_END

static INPUT_PORTS_START( nhm9_raw_bts )
	PORT_INCLUDE(noki3350)
	PORT_INCLUDE(dct3_lab_bts)
INPUT_PORTS_END

static INPUT_PORTS_START( nsm3d_lab )
	PORT_INCLUDE(nsm3_raw_bts)
	PORT_INCLUDE(dct3_lab_cell_defaults)
INPUT_PORTS_END

static INPUT_PORTS_START( nhm9_lab )
	PORT_INCLUDE(nhm9_raw_bts)
	PORT_INCLUDE(dct3_lab_cell_defaults)
INPUT_PORTS_END

static INPUT_PORTS_START( nmp5_lab )
	PORT_INCLUDE(nmp5_raw_bts)
	PORT_INCLUDE(dct3_lab_cell_defaults)
INPUT_PORTS_END

static INPUT_PORTS_START( nsb7_lab )
	PORT_INCLUDE(nsb7_raw_bts)
	PORT_INCLUDE(dct3_lab_cell_defaults)
INPUT_PORTS_END

static INPUT_PORTS_START( nsm4_lab )
	PORT_INCLUDE(nsm4_raw_bts)
	PORT_INCLUDE(dct3_lab_cell_defaults)
INPUT_PORTS_END

static INPUT_PORTS_START( nsm2_lab )
	PORT_INCLUDE(nsm2_raw_bts)
	PORT_INCLUDE(dct3_lab_cell_defaults)
INPUT_PORTS_END

static INPUT_PORTS_START( nsb6_lab )
	PORT_INCLUDE(nsb6_raw_bts)
	PORT_INCLUDE(dct3_lab_cell_defaults)
INPUT_PORTS_END

static INPUT_PORTS_START( nhm3_lab )
	PORT_INCLUDE(nhm3_raw_bts)
	PORT_INCLUDE(dct3_lab_cell_defaults)
INPUT_PORTS_END

static INPUT_PORTS_START( nsm3_lab )
	PORT_INCLUDE(nsm3_raw_bts)
	PORT_INCLUDE(dct3_lab_cell_defaults)
INPUT_PORTS_END

static INPUT_PORTS_START( nhm2_lab )
	PORT_INCLUDE(nhm2_raw_bts)
	PORT_INCLUDE(dct3_lab_cell_defaults)
INPUT_PORTS_END

static INPUT_PORTS_START( nhm5_lab )
	PORT_INCLUDE(nhm5_raw_bts)
	PORT_INCLUDE(dct3_lab_cell_defaults)
INPUT_PORTS_END

static INPUT_PORTS_START( nhm6_lab )
	PORT_INCLUDE(nhm5_raw_bts)
	PORT_INCLUDE(dct3_lab_cell_defaults)
INPUT_PORTS_END

static INPUT_PORTS_START( nsm5_lab )
	PORT_INCLUDE(nsm5_raw_bts)
	PORT_INCLUDE(dct3_lab_cell_defaults)
INPUT_PORTS_END

static INPUT_PORTS_START( npe3_lab )
	PORT_INCLUDE(npe3_raw_bts)
	PORT_INCLUDE(dct3_lab_cell_defaults)
INPUT_PORTS_END

void nokia_dct3_state::configure_native_dsp_attachments(nokia_dsp_c54x_device &backend)
{
	backend.set_transport_tag("^dspif");
	backend.set_cobba_tag("^cobba");
	backend.set_program_rom_tag("^dsp_program");
	backend.set_data_rom_tag("^dsp_data");
}

void nokia_dct3_state::configure_staged_dsp_attachments(nokia_dsp_staged_device &backend)
{
	backend.set_transport_tag("^dspif");
	backend.set_cobba_tag("^cobba");
	backend.set_flash_tag("^flash");
}

void nokia_dct3_state::dct3_base(machine_config &config)
{
	/* basic machine hardware */
	ARM7_BE(config, m_maincpu, 26000000 / 2);  // MAD2-family 13 MHz ARM clock; sleep uses the 32.768 kHz domain
	m_maincpu->set_addrmap(AS_PROGRAM, &nokia_dct3_state::dct3_map);

	/* video hardware */
	screen_device &screen(SCREEN(config, "screen", SCREEN_TYPE_LCD, rgb_t::white()));
	screen.set_refresh_hz(60);
	screen.set_video_attributes(VIDEO_ALWAYS_UPDATE);
	screen.set_vblank_time(ATTOSECONDS_IN_USEC(2500) /* not accurate */);
	screen.set_size(84, 48);
	screen.set_visarea(0, 84-1, 0, 48-1);
	screen.set_screen_update("lcd", FUNC(pcd8544_device::screen_update));
	screen.set_palette("palette");

	PALETTE(config, "palette", palette_device::MONOCHROME_INVERTED);

	PCD8544(config, m_lcd);

	SPEAKER(config, "mono").front_center();
	BEEP(config, m_buzzer).add_route(ALL_OUTPUTS, "mono", 0.25);
	BEEP(config, m_dsp_tone1).add_route(ALL_OUTPUTS, "mono", 0.12);
	BEEP(config, m_dsp_tone2).add_route(ALL_OUTPUTS, "mono", 0.12);
	NOKIA_COBBA(config, m_cobba);

	INTEL_TE28F160(config, "flash");
	NOKIA_MAD2(config, m_mad2);
	NOKIA_MAD2_PCM(config, m_mad2_pcm);
	m_mad2_pcm->set_cobba_tag("^cobba");
	NOKIA_GSM_VOICE_PEER(config, "gsm_voice_peer");
	m_mad2->set_timer0_hz(33'055);
	m_mad2->set_timer1_hz(1'057);
	// FIQ8 is the on-demand centisecond source used by firmware soft timers.
	m_mad2->set_fiq8_hz(100);
	m_mad2->set_timer0_catchup(false);
	m_mad2->fiq_cb().set(FUNC(nokia_dct3_state::mad2_fiq_w));
	m_mad2->irq_cb().set(FUNC(nokia_dct3_state::mad2_irq_w));
	m_mad2->irq_ack_cb().set(FUNC(nokia_dct3_state::mad2_irq_ack_w));
	m_mad2->reset_cb().set(FUNC(nokia_dct3_state::mad2_reset_w));
	m_mad2->sleep_cb().set(FUNC(nokia_dct3_state::mad2_sleep_w));
	m_mad2->simi_clock_cb().set(m_simi, FUNC(nokia_simi_device::set_clock_enabled));
	m_mad2->dsp_reset_cb().set(FUNC(nokia_dct3_state::dsp_reset_w));
	NOKIA_KBGPIO(config, m_kbgpio);
	m_kbgpio->matrix_cb(0).set(FUNC(nokia_dct3_state::keypad_matrix_r<0>));
	m_kbgpio->matrix_cb(1).set(FUNC(nokia_dct3_state::keypad_matrix_r<1>));
	m_kbgpio->matrix_cb(2).set(FUNC(nokia_dct3_state::keypad_matrix_r<2>));
	m_kbgpio->matrix_cb(3).set(FUNC(nokia_dct3_state::keypad_matrix_r<3>));
	m_kbgpio->matrix_cb(4).set(FUNC(nokia_dct3_state::keypad_matrix_r<4>));
	m_kbgpio->power_cb().set_ioport("PWR");
	m_kbgpio->irq_cb().set(FUNC(nokia_dct3_state::kbgpio_irq_w));
	NOKIA_UIF(config, m_uif);
	NOKIA_MBUS(config, m_mbus);
	NOKIA_MBUS_TERMINAL(config, m_mbus_terminal);
	m_mbus_terminal->set_mbus_tag("^mbus");
	m_mbus->tx_cb().set(FUNC(nokia_dct3_state::mbus_tx_w));
	m_mbus->fiq2_cb().set(FUNC(nokia_dct3_state::mbus_fiq2_w));
	m_mbus->fiq3_cb().set(FUNC(nokia_dct3_state::mbus_fiq3_w));
	NOKIA_PUP(config, m_pup);
	m_pup->buzzer_clock_cb().set(FUNC(nokia_dct3_state::pup_buzzer_clock_w));
	m_pup->buzzer_enable_cb().set(FUNC(nokia_dct3_state::pup_buzzer_enable_w));
	m_pup->vibrator_enable_cb().set(FUNC(nokia_dct3_state::pup_vibrator_w));
	NOKIA_CCONT(config, m_ccont);
	// The low status bit is persistent CCONT reset state, not an IRQ source.
	// Clearing it provides the explicit missing/unready-CCONT fault fixture.
	m_ccont->set_ready(true);
	m_ccont->irq_cb().set(FUNC(nokia_dct3_state::ccont_irq_w));
	m_ccont->power_cb().set(FUNC(nokia_dct3_state::ccont_power_w));
	NOKIA_GENSIO(config, m_gensio);
	m_gensio->ccont_read_cb().set(m_ccont, FUNC(nokia_ccont_device::serial_r));
	m_gensio->ccont_write_cb().set(m_ccont, FUNC(nokia_ccont_device::serial_w));
	m_gensio->ccont_select_cb().set(m_ccont, FUNC(nokia_ccont_device::select_w));
	m_gensio->lcd_dc_cb().set(m_lcd, FUNC(pcd8544_device::dc_w));
	m_gensio->lcd_sdin_cb().set(m_lcd, FUNC(pcd8544_device::sdin_w));
	m_gensio->lcd_sclk_cb().set(m_lcd, FUNC(pcd8544_device::sclk_w));
	NOKIA_DSPIF(config, m_dspif);
	NOKIA_DSP_HLE(config, m_dsp_hle);
	m_dsp_hle->set_transport_tag("^dspif");
	m_dsp_hle->set_cobba_tag("^cobba");
	m_dsp_hle->set_staged_tag("^dsp_staged");
	m_dsp_hle->set_external_peer_tag("^external_service_peer");
	m_dsp_hle->set_radio_peer_tag("^radio_peer");
	m_dsp_hle->set_pcm_tag("^mad2_pcm");
	m_dsp_hle->tone_update_cb().set(FUNC(nokia_dct3_state::dsp_tone_update_w));
	NOKIA_EXTERNAL_SERVICE_PEER(config, m_external_service_peer);
	NOKIA_GSM_NETWORK(config, m_gsm_network);
	NOKIA_GSM_SESSION(config, m_gsm_session);
	NOKIA_GSM_CALL_ADAPTER(config, m_gsm_call_adapter);
	m_gsm_session->reset_cb().set(m_gsm_call_adapter,
			FUNC(nokia_gsm_call_adapter_device::session_reset_w));
	NOKIA_LAPDM_LINK(config, m_lapdm_link);
	NOKIA_RADIO_PEER(config, m_radio_peer);
	m_dspif->tx_commit_cb().set(FUNC(nokia_dct3_state::dsp_tx_commit_w));
	m_dspif->service_pending_cb().set(FUNC(nokia_dct3_state::dsp_service_pending_w));
	m_dspif->doorbell_cb().set(FUNC(nokia_dct3_state::dsp_doorbell_w));
	m_dspif->shared_002_write_cb().set(FUNC(nokia_dct3_state::dsp_shared_002_write_w));
	m_dspif->shared_006_write_cb().set(FUNC(nokia_dct3_state::dsp_shared_006_write_w));
	m_dspif->shared_0fe_read_cb().set(FUNC(nokia_dct3_state::dsp_shared_0fe_read_w));
	m_dspif->shared_0fe_write_cb().set(FUNC(nokia_dct3_state::dsp_shared_0fe_write_w));
	m_dspif->shared_100_read_cb().set(FUNC(nokia_dct3_state::dsp_shared_100_read_w));
	m_dspif->shared_100_write_cb().set(FUNC(nokia_dct3_state::dsp_shared_100_write_w));
	m_dspif->fiq0_cb().set(FUNC(nokia_dct3_state::dsp_fiq0_w));
	m_dspif->fiq1_cb().set(FUNC(nokia_dct3_state::dsp_fiq1_w));
	m_dspif->service_irq_cb().set(FUNC(nokia_dct3_state::dsp_service_irq_w));
	NOKIA_SIMI(config, m_simi);
	NOKIA_SIM_CARD(config, m_sim_card);
	m_simi->irq_cb().set(FUNC(nokia_dct3_state::sim_irq_w));
	m_simi->card_detect_cb().set(FUNC(nokia_dct3_state::sim_detect_w));
	m_simi->card_activate_cb().set(m_sim_card, FUNC(nokia_sim_card_device::activate_w));
	m_simi->card_tx_cb().set(m_sim_card, FUNC(nokia_sim_card_device::rx_w));
	m_sim_card->response_cb().set(m_simi, FUNC(nokia_simi_device::card_rx_w));
}

void nokia_dct3_state::noki3310(machine_config &config)
{
	dct3_base(config);
	// NHM-5/UB 4 V09 board topology terminates the internal receiver on
	// COBBA EARP/EARN and the built-in microphone on MIC2P/MIC2N. These
	// neutral host routes express connectivity only; product analogue gains
	// remain unset until independently recovered.
	m_cobba->add_route(nokia_cobba_device::ear, "mono", 1.0);
	MICROPHONE(config, "microphone", 1).front_center()
			.add_route(0, m_cobba, 1.0, nokia_cobba_device::mic2);
	apply_product_config(PRODUCT_3310);
}

void nokia_dct3_state::noki2100(machine_config &config)
{
	// NAM-2's normalized image fits a 16-Mbit flash and its static census
	// establishes the later MAD2 register surface. All promoted peripheral and
	// peer contracts below are independently evidenced on the v5.84 image.
	dct3_base(config);
	apply_product_config(PRODUCT_2100);
}

void nokia_dct3_state::dct3_32mbit_flash_base(machine_config &config)
{
	dct3_base(config);
	INTEL_TE28F320(config.replace(), "flash");
}

void nokia_dct3_state::noki3330(machine_config &config)
{
	dct3_32mbit_flash_base(config);
	// NHM-6's fitted microphone and receiver use the common N100 MIC2/EAR
	// chains.  These neutral host routes express connectivity only.
	m_cobba->add_route(nokia_cobba_device::ear, "mono", 1.0);
	MICROPHONE(config, "microphone", 1).front_center()
			.add_route(0, m_cobba, 1.0, nokia_cobba_device::mic2);
	apply_product_config(PRODUCT_3330);
}

void nokia_dct3_state::noki3350(machine_config &config)
{
	// Capacity-compatible flash; exact fitted identity remains unvalidated.
	dct3_32mbit_flash_base(config);
	m_maincpu->set_addrmap(AS_PROGRAM, &nokia_dct3_state::dct3_nhm9_map);
	apply_product_config(PRODUCT_3350);
}

void nokia_dct3_state::noki8855(machine_config &config)
{
	// Own Intel-style routines require the 580000..600000 writable tail.
	// Capacity/command-compatible research part, not a fitted-device claim.
	dct3_32mbit_flash_base(config);
	apply_product_config(PRODUCT_8855);
}

void nokia_dct3_state::noki3610(machine_config &config)
{
	// NAM-1's normalized MCU/PPM image requires the later 32-Mbit flash
	// decode. All peripheral contracts remain conservative until they are
	// established on this firmware rather than inherited from another handset.
	dct3_32mbit_flash_base(config);
	apply_product_config(PRODUCT_3610);
}

void nokia_dct3_state::noki3210(machine_config &config)
{
	dct3_base(config);
	I2C_24C128(config, m_eeprom);
	// AT24C128 page writes enter a self-timed cycle at STOP and NACK address
	// polling until completion. Use the documented 5 ms maximum until measured.
	m_eeprom->set_write_cycle_time(attotime::from_msec(5));
	m_pup->eeprom_sda_read_cb().set(m_eeprom, FUNC(i2cmem_device::read_sda));
	m_pup->eeprom_sda_write_cb().set(m_eeprom, FUNC(i2cmem_device::write_sda));
	m_pup->eeprom_scl_write_cb().set(m_eeprom, FUNC(i2cmem_device::write_scl));
	// NSE-8 board topology: the internal microphone is physically wired to
	// COBBA MIC2 and the receiver to its differential EAR output. Keep these
	// MAME sound routes out of the generic DCT3 base configuration.
	m_cobba->add_route(nokia_cobba_device::ear, "mono", 0.50);
	MICROPHONE(config, "microphone", 1).front_center()
			.add_route(0, m_cobba, 1.0, nokia_cobba_device::mic2);
	apply_product_config(PRODUCT_3210);

	// Both supported 3210 firmware revisions use this validated composition.
	// The 3310 has its own validated profile; other DCT3 products retain the
	// conservative base-device defaults until their contracts are exercised.
	// The paired ROMs prove that Timer 1 ticks eight times faster than Timer 0's
	// divided counter. Keep the measured inputs distinct until the exact CTSI
	// oscillator/divider tree is recovered; do not conflate both timer inputs.
	m_mad2->set_timer0_hz(33'055);
	m_mad2->set_timer1_hz(1'057);
	m_mad2->set_timer0_catchup(false);
}

void nokia_dct3_state::noki5210(machine_config &config)
{
	dct3_32mbit_flash_base(config);
	// NSM-5's fitted internal microphone and receiver terminate on COBBA
	// MIC2P/MIC2N and EARP/EARN respectively. Keep host routes product-local.
	m_cobba->add_route(nokia_cobba_device::ear, "mono", 1.0);
	MICROPHONE(config, "microphone", 1).front_center()
			.add_route(0, m_cobba, 1.0, nokia_cobba_device::mic2);
	apply_product_config(PRODUCT_5210);
}

void nokia_dct3_state::noki8xxx(machine_config &config)
{
	dct3_base(config);
	apply_product_config(PRODUCT_8XXX);
}

void nokia_dct3_state::noki8850(machine_config &config)
{
	dct3_base(config);
	apply_product_config(PRODUCT_8850);
}

void nokia_dct3_state::noki8290(machine_config &config)
{
	dct3_base(config);
	apply_product_config(PRODUCT_8290);
}

void nokia_dct3_state::noki8210(machine_config &config)
{
	dct3_base(config);
	apply_product_config(PRODUCT_8210);
}

void nokia_dct3_state::noki3410(machine_config &config)
{
	dct3_32mbit_flash_base(config);
	ST_M28W320ECT(config.replace(), "flash");
	// NHM-2's fitted microphone and receiver follow the common NHM-2/5/6
	// N100 MIC2/EAR chains.  Host routes remain product-local and neutral.
	m_cobba->add_route(nokia_cobba_device::ear, "mono", 1.0);
	MICROPHONE(config, "microphone", 1).front_center()
			.add_route(0, m_cobba, 1.0, nokia_cobba_device::mic2);
	apply_product_config(PRODUCT_3410);
}

void nokia_dct3_state::noki5110(machine_config &config)
{
	dct3_base(config);
	INTEL_28F800B3T(config.replace(), "flash");
	I2C_24C16(config, m_eeprom);
	m_eeprom->set_write_cycle_time(attotime::from_msec(5));
	m_pup->eeprom_sda_read_cb().set(m_eeprom, FUNC(i2cmem_device::read_sda));
	m_pup->eeprom_sda_write_cb().set(m_eeprom, FUNC(i2cmem_device::write_sda));
	m_pup->eeprom_scl_write_cb().set(m_eeprom, FUNC(i2cmem_device::write_scl));
	// Configure the base composition while its HLE finder is still valid.
	// A finder lookup after device_remove can refer to the deleted device.
	apply_product_config(PRODUCT_5110);
	config.device_remove("dsp_hle");
	// NSE-1 System Module 03/98, p. 3-33: the DSP multiplies the 13 MHz
	// system reference to 52 MHz; native co-simulation independently agrees.
	NOKIA_DSP_C54X(config, m_dsp_c54x, 52'000'000);
	subdevice<tms320c54x_device>("dsp_c54x:cpu")->reset_execution_pipeline();
	// ROM4 initializes SWWSR with STM 7728; the staged frontend uses its
	// standard wait-register contract rather than the legacy timing profile.
	subdevice<tms320c54x_device>("dsp_c54x:cpu")->set_standard_swwsr(true);
	configure_native_dsp_attachments(*m_dsp_c54x);
	m_dsp_c54x->tone_update_cb().set(FUNC(nokia_dct3_state::dsp_tone_update_w));
	// Resident ROM4 transmitter 9162 queues its FBUS discovery frames on the
	// accessory port (DSP I/O 34); nothing is attached to the connector.
	attach_accif_logger();
}

void nokia_dct3_state::noki5190(machine_config &config)
{
	dct3_base(config);
	m_maincpu->set_addrmap(AS_PROGRAM, &nokia_dct3_state::dct3_nsb1_map);
	// Capacity-compatible trial part; exact fitted identity is unproved.
	INTEL_28F800B3T(config.replace(), "flash");
	// Own ROM descriptor f4 declares two-byte addressing/32-byte pages/8 KiB.
	I2C_24C64(config, m_eeprom);
	m_eeprom->set_write_cycle_time(attotime::from_msec(5));
	m_pup->eeprom_sda_read_cb().set(m_eeprom, FUNC(i2cmem_device::read_sda));
	m_pup->eeprom_sda_write_cb().set(m_eeprom, FUNC(i2cmem_device::write_sda));
	m_pup->eeprom_scl_write_cb().set(m_eeprom, FUNC(i2cmem_device::write_scl));
	apply_product_config(PRODUCT_5190);
}

void nokia_dct3_state::noki5110i(machine_config &config)
{
	dct3_base(config);
	m_maincpu->set_addrmap(AS_PROGRAM, &nokia_dct3_state::dct3_nse2_map);
	// Base TE28F160 is a capacity-compatible trial, not fitted-part proof.
	I2C_24C64(config, m_eeprom); // Own descriptor f4, not NSE-1's 24C16.
	m_eeprom->set_write_cycle_time(attotime::from_msec(5));
	m_pup->eeprom_sda_read_cb().set(m_eeprom, FUNC(i2cmem_device::read_sda));
	m_pup->eeprom_sda_write_cb().set(m_eeprom, FUNC(i2cmem_device::write_sda));
	m_pup->eeprom_scl_write_cb().set(m_eeprom, FUNC(i2cmem_device::write_scl));
	apply_product_config(PRODUCT_5110I);
}

void nokia_dct3_state::noki6190(machine_config &config)
{
	// Shared hardware construction only: own header f4 declares 8 KiB EEPROM,
	// own flash extent is 1 MiB, and stack 10fbf4 fits the minimum RAM window.
	// Flash/EEPROM fitted identities and upper SRAM aliases remain unproved.
	noki5190(config);
	apply_product_config(PRODUCT_6190);
}

void nokia_dct3_state::noki6130(machine_config &config)
{
	dct3_base(config);
	// Bounded research decode covers own initial stack 10fa5c and 1-MiB
	// image. Fitted RAM capacity and flash-part identity remain unproved.
	m_maincpu->set_addrmap(AS_PROGRAM, &nokia_dct3_state::dct3_nse3_map);
	INTEL_28F800B3T(config.replace(), "flash");
	// Own f4 descriptor: two-byte address, 32-byte pages, 8 KiB.
	I2C_24C64(config, m_eeprom);
	m_eeprom->set_write_cycle_time(attotime::from_msec(5));
	m_pup->eeprom_sda_read_cb().set(m_eeprom, FUNC(i2cmem_device::read_sda));
	m_pup->eeprom_sda_write_cb().set(m_eeprom, FUNC(i2cmem_device::write_sda));
	m_pup->eeprom_scl_write_cb().set(m_eeprom, FUNC(i2cmem_device::write_scl));
	nokia_product_config research;
	research.pup_eeprom_scl_bit = 2;
	// Own 2aa788 scan grammar and 2ac6ea raw-84 power comparison.
	// Ordinary physical host key labels are not accepted yet.
	research.keypad_wiring = { 5, 0x10, 0x31, 0x30, 0x33, 0x2f };
	research.gensio_wiring = GENSIO_NSE1;
	research.simi_controller = true;
	apply_product_config(research);
	// The mandatory backend remains silent: default bootstrap/service
	// contracts are disabled, with neither completion nor a foreign mask.
}

void nokia_dct3_state::noki6110(machine_config &config)
{
	dct3_base(config);
	m_maincpu->set_addrmap(AS_PROGRAM, &nokia_dct3_state::dct3_nse3_map);
	INTEL_28F800B3T(config.replace(), "flash");
	I2C_24C64(config, m_eeprom);
	m_pup->eeprom_sda_read_cb().set(m_eeprom, FUNC(i2cmem_device::read_sda));
	m_pup->eeprom_sda_write_cb().set(m_eeprom, FUNC(i2cmem_device::write_sda));
	m_pup->eeprom_scl_write_cb().set(m_eeprom, FUNC(i2cmem_device::write_scl));
	// NSE-3's internal differential receiver and microphone terminate at
	// COBBA EAR and MIC2. Neutral routes declare wiring, not unproved gain.
	m_cobba->add_route(nokia_cobba_device::ear, "mono", 1.0);
	MICROPHONE(config, "microphone", 1).front_center()
			.add_route(0, m_cobba, 1.0, nokia_cobba_device::mic2);
	apply_product_config(PRODUCT_6110);
}

u8 nokia_dct3_state::nse5_roller_gpio_r(offs_t bank)
{
	// One closed pair, with released pins pulled high. A driven-low contact
	// pulls its connected mate low; do not synthesize a firmware phase byte.
	static constexpr u8 masks[3] = { 0x02, 0x01, 0x20 };
	bool low[3];
	for (unsigned pin = 0; pin < 3; ++pin)
		low[pin] = !(m_uif->read(0xb1 + pin) & masks[pin]) &&
				!(m_uif->read(0x31 + pin) & masks[pin]);
	const unsigned isolated = ioport("ROLLER")->read() % 3;
	const unsigned first = (isolated + 1) % 3;
	const unsigned second = (isolated + 2) % 3;
	low[first] = low[second] = low[first] || low[second];
	return bank >= 1 && bank <= 3 && !low[bank - 1] ? masks[bank - 1] : 0;
}

void nokia_dct3_state::noki7110(machine_config &config)
{
	dct3_32mbit_flash_base(config);
	apply_product_config(PRODUCT_7110);
	m_uif->input_cb().set(FUNC(nokia_dct3_state::nse5_roller_gpio_r));
	config.device_remove("lcd");
	SED1565(config, m_sed_lcd).set_panel_window(18, 96, 65);
	subdevice<screen_device>("screen")->set_screen_update("sed_lcd", FUNC(sed1565_device::screen_update));
	m_gensio->lcd_dc_cb().set(m_sed_lcd, FUNC(sed1565_device::dc_w));
	m_gensio->lcd_sdin_cb().set(m_sed_lcd, FUNC(sed1565_device::sdin_w));
	m_gensio->lcd_sclk_cb().set(m_sed_lcd, FUNC(sed1565_device::sclk_w));
}

void nokia_dct3_state::noki6210(machine_config &config)
{
	dct3_32mbit_flash_base(config);
	// NPE-3 System Module, issue 1 (09/00), table 8: internal MIC2
	// and differential EAR. These board routes do not select a codec mux,
	// establish analog gain or supply the still-unrecovered PCM profile.
	m_cobba->add_route(nokia_cobba_device::ear, "mono", 1.0);
	MICROPHONE(config, "microphone", 1).front_center()
			.add_route(0, m_cobba, 1.0, nokia_cobba_device::mic2);
	apply_product_config(PRODUCT_6210);
}

void nokia_dct3_state::noki6250(machine_config &config)
{
	dct3_32mbit_flash_base(config);
	apply_product_config(PRODUCT_6250);
}

// Shared later-MAD2 image set currently associated with these profiles. Its
// exact per-revision provenance still needs establishing; earlier ROM3/ROM4
// parts retain separate NO_DUMP declarations below.
#define DCT3_SHARED_MAD2_INTERNAL_ROMS \
	ROM_REGION16_BE(0x10000, "boot_rom", ROMREGION_ERASEFF )    \
	ROM_LOAD("mad2_mask_rom.bin", 0x00000, 0x10000, NO_DUMP)    \
																\
	ROM_REGION16_BE(0x20000, "dsp", ROMREGION_ERASE00 )         \
	ROM_LOAD("dsp_prom" , 0x00000, 0xc000, CRC(485d974c) SHA1(eac8c1e0dbb6e17b60b2e7ef6685880d3fd85521)) \
	ROM_LOAD("dsp_drom" , 0x0c000, 0x4000, CRC(690b37d3) SHA1(547372f1044a3442aa52fcd2b3546540aba59344)) \
	ROM_LOAD("dsp_pdrom", 0x10000, 0x1000, CRC(f154670a) SHA1(e0c66649d1434eca3435033a32634cb90cef0f31))

ROM_START( noki3210 )
	DCT3_SHARED_MAD2_INTERNAL_ROMS

	ROM_REGION16_BE(0x200000, "flash", ROMREGION_ERASEFF )
	ROM_SYSTEM_BIOS(0, "600", "v6.00")  // A 03-10-2000
	ROM_SYSTEM_BIOS(1, "501", "v5.01")  // NSE-8 08-12-2000
	ROMX_LOAD("3210f600a.fls", 0x000000, 0x200000, CRC(6a978478) SHA1(6bdec2ec76aca15bc12b621be4402e455562454b), ROM_BIOS(0))
	ROMX_LOAD("3210f501.fls", 0x000000, 0x200000, CRC(e8d904a6) SHA1(8ad137c6aba9eb27bef067458d23016843f7fad5), ROM_BIOS(1))

	ROM_REGION(0x04000, "eeprom", ROMREGION_ERASEFF)
	ROMX_LOAD("3210 v600 eeprom.bin", 0x00000, 0x04000, CRC(e236395f) SHA1(14f207b6b6e04945d26049df404723830bc765e7), ROM_BIOS(0))
	ROMX_LOAD("3210 v501 eeprom.bin", 0x00000, 0x04000, CRC(82dc441c) SHA1(4cbc156da79d49610dd0018d3eaf8f8cbcbc05bf), ROM_BIOS(1))
ROM_END

ROM_START( noki2100 )
	DCT3_SHARED_MAD2_INTERNAL_ROMS

	ROM_REGION16_BE(0x200000, "flash", ROMREGION_ERASEFF)
	ROM_SYSTEM_BIOS(0, "584e", "v5.84 PPM E candidate")
	ROM_SYSTEM_BIOS(1, "521sharp", "v5.21 complete Sharp-labelled image")
	ROMX_LOAD("2100f584e.fls", 0x000000, 0x1f0000,
			CRC(cfb2d95c) SHA1(10795e5b5a8186df5571e661833ed5887061c21f), ROM_BIOS(0))
	ROMX_LOAD("2100f521sharp.fls", 0x000000, 0x200000,
			CRC(2d3f027e) SHA1(b7e30deb4393a76d509f843d25ecf20881bc25bb), ROM_BIOS(1))
ROM_END

ROM_START( noki5110 )
	ROM_REGION16_BE(0x10000, "boot_rom", ROMREGION_ERASEFF)
	ROM_LOAD("nse1_rom4_boot.bin", 0x00000, 0x10000, NO_DUMP)

	// Private research inputs. The historical program export contains every
	// word except address ffff; leave that undumped cell at region erase zero.
	ROM_REGION16_BE(0x20000, "dsp_program", ROMREGION_ERASE00)
	ROM_LOAD("nse1_rom4_dsp_program.bin", 0x00000, 0x1fffe,
			CRC(886f35e4) SHA1(a05a1e96a8c36ec5a47e1ea059d15afa54ca5739))
	ROM_REGION16_BE(0x20000, "dsp_data", ROMREGION_ERASE00)
	ROM_LOAD("nse1_rom4_dsp_data.bin", 0x00000, 0x20000,
			CRC(c8111608) SHA1(024c7f970f4ef754d3e90471de48a167515f930d))

	ROM_REGION16_BE(0x100000, "flash", ROMREGION_ERASEFF)
	ROM_LOAD("5110f530.fls", 0x000000, 0x100000,
			CRC(2200580f) SHA1(5aa0692c57bb726187c6686dff5789b928f8a26a))

	// Laboratory default 24C16: the NokiX NSE-1 virgin repair image with
	// the synthetic DSP security, factory-identity and tuning records of
	// tools/make_5110_eeprom_profile.py (built by `make roms`), so the
	// machine registers on its laboratory cell out of the box.
	ROM_REGION(0x00800, "eeprom", ROMREGION_ERASEFF)
	ROM_LOAD("nse1_lab_eeprom.bin", 0x00000, 0x00800,
			CRC(2641b8cc) SHA1(87061d052e06e928eecd90202fac0a83e6a963ec))
ROM_END

ROM_START( nse1nc )
	ROM_REGION16_BE(0x10000, "boot_rom", ROMREGION_ERASEFF)
	ROM_LOAD("nse1_rom4_boot.bin", 0x00000, 0x10000, NO_DUMP)

	// Private research inputs. The historical program export contains every
	// word except address ffff; leave that undumped cell at region erase zero.
	ROM_REGION16_BE(0x20000, "dsp_program", ROMREGION_ERASE00)
	ROM_LOAD("nse1_rom4_dsp_program.bin", 0x00000, 0x1fffe,
			CRC(886f35e4) SHA1(a05a1e96a8c36ec5a47e1ea059d15afa54ca5739))
	ROM_REGION16_BE(0x20000, "dsp_data", ROMREGION_ERASE00)
	ROM_LOAD("nse1_rom4_dsp_data.bin", 0x00000, 0x20000,
			CRC(c8111608) SHA1(024c7f970f4ef754d3e90471de48a167515f930d))

	ROM_REGION16_BE(0x100000, "flash", ROMREGION_ERASEFF)
	ROM_LOAD("5110f530.fls", 0x000000, 0x100000,
			CRC(2200580f) SHA1(5aa0692c57bb726187c6686dff5789b928f8a26a))

	// NokiX NSE-1 virgin external-EEPROM repair image. This product uses a
	// board-level 24C16 rather than the later in-flash EEPROM partition.
	ROM_REGION(0x00800, "eeprom", ROMREGION_ERASEFF)
	ROM_LOAD("nse-1.bin", 0x00000, 0x00800,
			CRC(3afc0f61) SHA1(756bcf317d88aa6574b00ec93082d24053151711))
ROM_END

ROM_START( nse2mcu )
	ROM_REGION16_BE(0x10000, "boot_rom", ROMREGION_ERASEFF)
	ROM_LOAD("nse2_boot.bin", 0, 0x10000, NO_DUMP)
	ROM_REGION16_BE(0x20000, "dsp", ROMREGION_ERASE00)
	ROM_LOAD("nse2_dsp.bin", 0, 0x20000, NO_DUMP)
	ROM_REGION16_BE(0x200000, "flash", ROMREGION_ERASEFF)
	ROM_LOAD("5110i_5.53a.fls", 0, 0x200000,
			CRC(93f19614) SHA1(5e5dc373f03acf090ef1f33991b2c03dfc7c7e4b))
	ROM_REGION(0x2000, "eeprom", ROMREGION_ERASEFF)
	ROM_LOAD("nse2_eeprom.bin", 0, 0x2000, NO_DUMP)
ROM_END

ROM_START( nse2r4t )
	ROM_REGION16_BE(0x10000, "boot_rom", ROMREGION_ERASEFF)
	ROM_LOAD("nse2_boot.bin", 0, 0x10000, NO_DUMP)
	ROM_REGION16_BE(0x200000, "flash", ROMREGION_ERASEFF)
	ROM_LOAD("5110i_5.53a.fls", 0, 0x200000,
			CRC(93f19614) SHA1(5e5dc373f03acf090ef1f33991b2c03dfc7c7e4b))
	ROM_REGION(0x2000, "eeprom", ROMREGION_ERASEFF)
	ROM_LOAD("nse2_eeprom.bin", 0, 0x2000, NO_DUMP)
	// Acquired NSE-1 inputs retain their actual provenance and missing ffff word.
	ROM_REGION16_BE(0x20000, "dsp_program", ROMREGION_ERASE00)
	ROM_LOAD("nse1_rom4_dsp_program.bin", 0, 0x1fffe,
			CRC(886f35e4) SHA1(a05a1e96a8c36ec5a47e1ea059d15afa54ca5739))
	ROM_REGION16_BE(0x20000, "dsp_data", ROMREGION_ERASE00)
	ROM_LOAD("nse1_rom4_dsp_data.bin", 0, 0x20000,
			CRC(c8111608) SHA1(024c7f970f4ef754d3e90471de48a167515f930d))
ROM_END

ROM_START( noki5110i )
	ROM_REGION16_BE(0x10000, "boot_rom", ROMREGION_ERASEFF)
	ROM_LOAD("nse2_boot.bin", 0, 0x10000, NO_DUMP)
	ROM_REGION16_BE(0x200000, "flash", ROMREGION_ERASEFF)
	ROM_LOAD("5110i_5.53a.fls", 0, 0x200000,
			CRC(93f19614) SHA1(5e5dc373f03acf090ef1f33991b2c03dfc7c7e4b))
	ROM_REGION(0x2000, "eeprom", ROMREGION_ERASEFF)
	// Laboratory default: the nse2ap5 gate's provisioned EEPROM, built
	// by tools/make_rom4_lab_defaults.py.
	ROM_LOAD("nse2_lab_eeprom.bin", 0, 0x2000,
			CRC(8f901707) SHA1(7a05cbf221cd4dfb618501cb8798b46af98491ae))
	// Acquired NSE-1 inputs retain their actual provenance and missing ffff word.
	ROM_REGION16_BE(0x20000, "dsp_program", ROMREGION_ERASE00)
	ROM_LOAD("nse1_rom4_dsp_program.bin", 0, 0x1fffe,
			CRC(886f35e4) SHA1(a05a1e96a8c36ec5a47e1ea059d15afa54ca5739))
	ROM_REGION16_BE(0x20000, "dsp_data", ROMREGION_ERASE00)
	ROM_LOAD("nse1_rom4_dsp_data.bin", 0, 0x20000,
			CRC(c8111608) SHA1(024c7f970f4ef754d3e90471de48a167515f930d))
ROM_END

#define rom_nse2r4v rom_nse2r4t

ROM_START( nsb1mcu )
	ROM_SYSTEM_BIOS(0, "671a", "v6.71 PPM A (USA)")
	ROM_SYSTEM_BIOS(1, "671b", "v6.71 PPM B (USA T9)")
	ROM_REGION16_BE(0x10000, "boot_rom", ROMREGION_ERASEFF)
	ROM_LOAD("nsb1_boot.bin", 0, 0x10000, NO_DUMP)
	ROM_REGION16_BE(0x20000, "dsp", ROMREGION_ERASE00)
	ROM_LOAD("nsb1_dsp.bin", 0, 0x20000, NO_DUMP)
	ROM_REGION16_BE(0x100000, "flash", ROMREGION_ERASEFF)
	ROMX_LOAD("5190f671a.fls", 0, 0x100000,
			CRC(c8894273) SHA1(27b8f0cb8640e5b423960b206e9aee065f32d726), ROM_BIOS(0))
	ROMX_LOAD("5190f671b.fls", 0, 0x100000,
			CRC(55876b30) SHA1(49987333223932f13dd4fb8e71a9645497894f73), ROM_BIOS(1))
	ROM_REGION(0x2000, "eeprom", ROMREGION_ERASEFF)
	ROM_LOAD("nsb1_eeprom.bin", 0, 0x2000, NO_DUMP)
ROM_END

ROM_START( nsb3mcu )
	ROM_REGION16_BE(0x10000, "boot_rom", ROMREGION_ERASEFF)
	ROM_LOAD("nsb3_boot.bin", 0, 0x10000, NO_DUMP)
	ROM_REGION16_BE(0x20000, "dsp", ROMREGION_ERASE00)
	ROM_LOAD("nsb3_dsp.bin", 0, 0x20000, NO_DUMP)
	ROM_REGION16_BE(0x100000, "flash", ROMREGION_ERASEFF)
	ROM_LOAD("6190f613a.fls", 0, 0x100000,
			CRC(476d7f42) SHA1(a17d00b8a1d1468c196fe34ba70c14d9e86a3dfd))
	ROM_REGION(0x2000, "eeprom", ROMREGION_ERASEFF)
	ROM_LOAD("nsb3_eeprom.bin", 0, 0x2000, NO_DUMP)
ROM_END

ROM_START( nsb3r4t )
	ROM_REGION16_BE(0x10000, "boot_rom", ROMREGION_ERASEFF)
	ROM_LOAD("nsb3_boot.bin", 0, 0x10000, NO_DUMP)
	ROM_REGION16_BE(0x100000, "flash", ROMREGION_ERASEFF)
	ROM_LOAD("6190f613a.fls", 0, 0x100000,
			CRC(476d7f42) SHA1(a17d00b8a1d1468c196fe34ba70c14d9e86a3dfd))
	ROM_REGION(0x2000, "eeprom", ROMREGION_ERASEFF)
	ROM_LOAD("nsb3_eeprom.bin", 0, 0x2000, NO_DUMP)
	ROM_REGION16_BE(0x20000, "dsp_program", ROMREGION_ERASE00)
	ROM_LOAD("nse1_rom4_dsp_program.bin", 0, 0x1fffe,
			CRC(886f35e4) SHA1(a05a1e96a8c36ec5a47e1ea059d15afa54ca5739))
	ROM_REGION16_BE(0x20000, "dsp_data", ROMREGION_ERASE00)
	ROM_LOAD("nse1_rom4_dsp_data.bin", 0, 0x20000,
			CRC(c8111608) SHA1(024c7f970f4ef754d3e90471de48a167515f930d))
ROM_END

ROM_START( noki6190 )
	ROM_REGION16_BE(0x10000, "boot_rom", ROMREGION_ERASEFF)
	ROM_LOAD("nsb3_boot.bin", 0, 0x10000, NO_DUMP)
	ROM_REGION16_BE(0x100000, "flash", ROMREGION_ERASEFF)
	ROM_LOAD("6190f613a.fls", 0, 0x100000,
			CRC(476d7f42) SHA1(a17d00b8a1d1468c196fe34ba70c14d9e86a3dfd))
	ROM_REGION(0x2000, "eeprom", ROMREGION_ERASEFF)
	// Laboratory default: the nsb3ap5 gate's provisioned EEPROM, built
	// by tools/make_rom4_lab_defaults.py.
	ROM_LOAD("nsb3_lab_eeprom.bin", 0, 0x2000,
			CRC(7d551a03) SHA1(6e822fbbb95e7731dc395427fbfc1e074b3de351))
	ROM_REGION16_BE(0x20000, "dsp_program", ROMREGION_ERASE00)
	ROM_LOAD("nse1_rom4_dsp_program.bin", 0, 0x1fffe,
			CRC(886f35e4) SHA1(a05a1e96a8c36ec5a47e1ea059d15afa54ca5739))
	ROM_REGION16_BE(0x20000, "dsp_data", ROMREGION_ERASE00)
	ROM_LOAD("nse1_rom4_dsp_data.bin", 0, 0x20000,
			CRC(c8111608) SHA1(024c7f970f4ef754d3e90471de48a167515f930d))
ROM_END

ROM_START( nsb1r4t )
	ROM_SYSTEM_BIOS(0, "671a", "v6.71 PPM A (USA)")
	ROM_SYSTEM_BIOS(1, "671b", "v6.71 PPM B (USA T9)")
	// Own executable/erased external storage; no NSE-1 provisioning.
	ROM_REGION16_BE(0x10000, "boot_rom", ROMREGION_ERASEFF)
	ROM_LOAD("nsb1_boot.bin", 0, 0x10000, NO_DUMP)
	ROM_REGION16_BE(0x100000, "flash", ROMREGION_ERASEFF)
	ROMX_LOAD("5190f671a.fls", 0, 0x100000,
			CRC(c8894273) SHA1(27b8f0cb8640e5b423960b206e9aee065f32d726), ROM_BIOS(0))
	ROMX_LOAD("5190f671b.fls", 0, 0x100000,
			CRC(55876b30) SHA1(49987333223932f13dd4fb8e71a9645497894f73), ROM_BIOS(1))
	ROM_REGION(0x2000, "eeprom", ROMREGION_ERASEFF)
	ROM_LOAD("nsb1_eeprom.bin", 0, 0x2000, NO_DUMP)
	// Explicit NSE-1 compatibility inputs, not relabeled NSB-1 dumps.
	ROM_REGION16_BE(0x20000, "dsp_program", ROMREGION_ERASE00)
	ROM_LOAD("nse1_rom4_dsp_program.bin", 0, 0x1fffe,
			CRC(886f35e4) SHA1(a05a1e96a8c36ec5a47e1ea059d15afa54ca5739))
	ROM_REGION16_BE(0x20000, "dsp_data", ROMREGION_ERASE00)
	ROM_LOAD("nse1_rom4_dsp_data.bin", 0, 0x20000,
			CRC(c8111608) SHA1(024c7f970f4ef754d3e90471de48a167515f930d))
ROM_END

ROM_START( noki5190 )
	ROM_SYSTEM_BIOS(0, "671a", "v6.71 PPM A (USA)")
	ROM_SYSTEM_BIOS(1, "671b", "v6.71 PPM B (USA T9)")
	// Own executable/erased external storage; no NSE-1 provisioning.
	ROM_REGION16_BE(0x10000, "boot_rom", ROMREGION_ERASEFF)
	ROM_LOAD("nsb1_boot.bin", 0, 0x10000, NO_DUMP)
	ROM_REGION16_BE(0x100000, "flash", ROMREGION_ERASEFF)
	ROMX_LOAD("5190f671a.fls", 0, 0x100000,
			CRC(c8894273) SHA1(27b8f0cb8640e5b423960b206e9aee065f32d726), ROM_BIOS(0))
	ROMX_LOAD("5190f671b.fls", 0, 0x100000,
			CRC(55876b30) SHA1(49987333223932f13dd4fb8e71a9645497894f73), ROM_BIOS(1))
	ROM_REGION(0x2000, "eeprom", ROMREGION_ERASEFF)
	// Laboratory default: the nsb1ap5 gate's provisioned EEPROM, built
	// by tools/make_rom4_lab_defaults.py.
	ROM_LOAD("nsb1_lab_eeprom.bin", 0, 0x2000,
			CRC(c0d512dd) SHA1(c16deb9704cab68f49f8c3da0b84a9438e65c822))
	// Explicit NSE-1 compatibility inputs, not relabeled NSB-1 dumps.
	ROM_REGION16_BE(0x20000, "dsp_program", ROMREGION_ERASE00)
	ROM_LOAD("nse1_rom4_dsp_program.bin", 0, 0x1fffe,
			CRC(886f35e4) SHA1(a05a1e96a8c36ec5a47e1ea059d15afa54ca5739))
	ROM_REGION16_BE(0x20000, "dsp_data", ROMREGION_ERASE00)
	ROM_LOAD("nse1_rom4_dsp_data.bin", 0, 0x20000,
			CRC(c8111608) SHA1(024c7f970f4ef754d3e90471de48a167515f930d))
ROM_END

ROM_START( noki5130 )
	ROM_SYSTEM_BIOS(0, "561a", "v5.61 PPM A")
	ROM_SYSTEM_BIOS(1, "561a2915", "v5.61 PPM A (2915 filename family)")
	ROM_REGION16_BE(0x10000, "boot_rom", ROMREGION_ERASEFF)
	ROM_LOAD("nsk1_boot.bin", 0, 0x10000, NO_DUMP)
	ROM_REGION16_BE(0x100000, "flash", ROMREGION_ERASEFF)
	ROMX_LOAD("5130f561a.fls", 0, 0x100000,
			CRC(b7e976f7) SHA1(a2a99ec6c52104eebcbae281cf8e845bdc8ea1d9), ROM_BIOS(0))
	ROMX_LOAD("5130f561a-2915.fls", 0, 0x100000,
			CRC(7a6cb06a) SHA1(64068df6b7950b47f34ac141d0ef9c51dc666cca), ROM_BIOS(1))
	ROM_REGION(0x800, "eeprom", ROMREGION_ERASEFF)
	// Laboratory default: the nsk1ap5 gate's provisioned EEPROM, built
	// by tools/make_rom4_lab_defaults.py.
	ROM_LOAD("nsk1_lab_eeprom.bin", 0, 0x800,
			CRC(2422368b) SHA1(d48b9a2bdc8e2f70fa6b0884a85d175d064bf7f0))
	ROM_REGION16_BE(0x20000, "dsp_program", ROMREGION_ERASE00)
	ROM_LOAD("nse1_rom4_dsp_program.bin", 0, 0x1fffe,
			CRC(886f35e4) SHA1(a05a1e96a8c36ec5a47e1ea059d15afa54ca5739))
	ROM_REGION16_BE(0x20000, "dsp_data", ROMREGION_ERASE00)
	ROM_LOAD("nse1_rom4_dsp_data.bin", 0, 0x20000,
			CRC(c8111608) SHA1(024c7f970f4ef754d3e90471de48a167515f930d))
ROM_END

ROM_START( nsk1r4t )
	ROM_SYSTEM_BIOS(0, "561a", "v5.61 PPM A")
	ROM_SYSTEM_BIOS(1, "561a2915", "v5.61 PPM A (2915 filename family)")
	ROM_REGION16_BE(0x10000, "boot_rom", ROMREGION_ERASEFF)
	ROM_LOAD("nsk1_boot.bin", 0, 0x10000, NO_DUMP)
	ROM_REGION16_BE(0x100000, "flash", ROMREGION_ERASEFF)
	ROMX_LOAD("5130f561a.fls", 0, 0x100000,
			CRC(b7e976f7) SHA1(a2a99ec6c52104eebcbae281cf8e845bdc8ea1d9), ROM_BIOS(0))
	ROMX_LOAD("5130f561a-2915.fls", 0, 0x100000,
			CRC(7a6cb06a) SHA1(64068df6b7950b47f34ac141d0ef9c51dc666cca), ROM_BIOS(1))
	ROM_REGION(0x800, "eeprom", ROMREGION_ERASEFF)
	ROM_LOAD("nsk1_eeprom.bin", 0, 0x800, NO_DUMP)
	ROM_REGION16_BE(0x20000, "dsp_program", ROMREGION_ERASE00)
	ROM_LOAD("nse1_rom4_dsp_program.bin", 0, 0x1fffe,
			CRC(886f35e4) SHA1(a05a1e96a8c36ec5a47e1ea059d15afa54ca5739))
	ROM_REGION16_BE(0x20000, "dsp_data", ROMREGION_ERASE00)
	ROM_LOAD("nse1_rom4_dsp_data.bin", 0, 0x20000,
			CRC(c8111608) SHA1(024c7f970f4ef754d3e90471de48a167515f930d))
ROM_END

ROM_START( nsk3mcu )
	ROM_SYSTEM_BIOS(0, "561a4", "v05.61 PPM A (bootstrap identity 4)")
	ROM_SYSTEM_BIOS(1, "561a3", "v5.61 PPM A (bootstrap identity 3)")
	ROM_REGION16_BE(0x10000, "boot_rom", ROMREGION_ERASEFF)
	ROM_LOAD("nsk3_boot.bin", 0, 0x10000, NO_DUMP)
	ROM_REGION16_BE(0x100000, "flash", ROMREGION_ERASEFF)
	ROMX_LOAD("6130-v561-boot4-a.fls", 0, 0x100000,
			CRC(b1b871bc) SHA1(5469c8fe048036673124dd2aece4ef71da1cce22), ROM_BIOS(0))
	ROMX_LOAD("6130-v561-boot3-a.fls", 0, 0x100000,
			CRC(725d3a41) SHA1(bac9e599da510c97c59eca0412db987d7e0bf946), ROM_BIOS(1))
	ROM_REGION(0x2000, "eeprom", ROMREGION_ERASEFF)
	ROM_LOAD("nsk3_eeprom.bin", 0, 0x2000, NO_DUMP)
ROM_END

ROM_START( nsk3r4t )
	ROM_REGION16_BE(0x10000, "boot_rom", ROMREGION_ERASEFF)
	ROM_LOAD("nsk3_boot.bin", 0, 0x10000, NO_DUMP)
	ROM_REGION16_BE(0x100000, "flash", ROMREGION_ERASEFF)
	ROM_LOAD("6130-v561-boot4-a.fls", 0, 0x100000,
			CRC(b1b871bc) SHA1(5469c8fe048036673124dd2aece4ef71da1cce22))
	ROM_REGION(0x2000, "eeprom", ROMREGION_ERASEFF)
	ROM_LOAD("nsk3_eeprom.bin", 0, 0x2000, NO_DUMP)
	ROM_REGION16_BE(0x20000, "dsp_program", ROMREGION_ERASE00)
	ROM_LOAD("nse1_rom4_dsp_program.bin", 0, 0x1fffe,
			CRC(886f35e4) SHA1(a05a1e96a8c36ec5a47e1ea059d15afa54ca5739))
	ROM_REGION16_BE(0x20000, "dsp_data", ROMREGION_ERASE00)
	ROM_LOAD("nse1_rom4_dsp_data.bin", 0, 0x20000,
			CRC(c8111608) SHA1(024c7f970f4ef754d3e90471de48a167515f930d))
ROM_END

ROM_START( noki6130 )
	ROM_REGION16_BE(0x10000, "boot_rom", ROMREGION_ERASEFF)
	ROM_LOAD("nsk3_boot.bin", 0, 0x10000, NO_DUMP)
	ROM_REGION16_BE(0x100000, "flash", ROMREGION_ERASEFF)
	ROM_LOAD("6130-v561-boot4-a.fls", 0, 0x100000,
			CRC(b1b871bc) SHA1(5469c8fe048036673124dd2aece4ef71da1cce22))
	ROM_REGION(0x2000, "eeprom", ROMREGION_ERASEFF)
	// Laboratory default: the nsk3ap5 gate's provisioned EEPROM, built
	// by tools/make_rom4_lab_defaults.py.
	ROM_LOAD("nsk3_lab_eeprom.bin", 0, 0x2000,
			CRC(af43e64c) SHA1(d30d522a4a6d013a68362071d2eb8cb0608e0fce))
	ROM_REGION16_BE(0x20000, "dsp_program", ROMREGION_ERASE00)
	ROM_LOAD("nse1_rom4_dsp_program.bin", 0, 0x1fffe,
			CRC(886f35e4) SHA1(a05a1e96a8c36ec5a47e1ea059d15afa54ca5739))
	ROM_REGION16_BE(0x20000, "dsp_data", ROMREGION_ERASE00)
	ROM_LOAD("nse1_rom4_dsp_data.bin", 0, 0x20000,
			CRC(c8111608) SHA1(024c7f970f4ef754d3e90471de48a167515f930d))
ROM_END

ROM_START( noki6110 )
	ROM_SYSTEM_BIOS(0, "406", "v4.06 PPM B (ROM3 candidate)")
	ROM_SYSTEM_BIOS(1, "548", "v5.48 PPM B (ROM3)")
	ROM_SYSTEM_BIOS(2, "548r4", "v05.48 PPM B (ROM4)")

	// NSE-3 uses MAD2 ROM3 F711604. The later shared MAD2 dumps are not a
	// substitute.  The v5.48 package explicitly separates a ROM4 image family,
	// so keep its still-unidentified internal ROMs separately absent.
	ROM_REGION16_BE(0x10000, "boot_rom", ROMREGION_ERASE00)
	ROMX_LOAD("nse3_rom3_f711604_boot.bin", 0x00000, 0x10000, NO_DUMP, ROM_BIOS(0))
	ROMX_LOAD("nse3_rom3_f711604_boot.bin", 0x00000, 0x10000, NO_DUMP, ROM_BIOS(1))
	ROMX_LOAD("nse3_rom4_boot.bin", 0x00000, 0x10000, NO_DUMP, ROM_BIOS(2))

	ROM_REGION16_BE(0x20000, "dsp", ROMREGION_ERASE00)
	ROMX_LOAD("nse3_rom3_dsp_prom.bin", 0x00000, 0x0c000, NO_DUMP, ROM_BIOS(0))
	ROMX_LOAD("nse3_rom3_dsp_prom.bin", 0x00000, 0x0c000, NO_DUMP, ROM_BIOS(1))
	ROMX_LOAD("nse3_rom4_dsp_prom.bin", 0x00000, 0x0c000, NO_DUMP, ROM_BIOS(2))
	ROMX_LOAD("nse3_rom3_dsp_drom.bin", 0x0c000, 0x04000, NO_DUMP, ROM_BIOS(0))
	ROMX_LOAD("nse3_rom3_dsp_drom.bin", 0x0c000, 0x04000, NO_DUMP, ROM_BIOS(1))
	ROMX_LOAD("nse3_rom4_dsp_drom.bin", 0x0c000, 0x04000, NO_DUMP, ROM_BIOS(2))
	ROMX_LOAD("nse3_rom3_dsp_pdrom.bin", 0x10000, 0x01000, NO_DUMP, ROM_BIOS(0))
	ROMX_LOAD("nse3_rom3_dsp_pdrom.bin", 0x10000, 0x01000, NO_DUMP, ROM_BIOS(1))
	ROMX_LOAD("nse3_rom4_dsp_pdrom.bin", 0x10000, 0x01000, NO_DUMP, ROM_BIOS(2))

	ROM_REGION16_BE(0x100000, "flash", ROMREGION_ERASEFF)
	ROMX_LOAD("6110_nse3_v406_rom3_candidate.fls", 0x000000, 0x100000, CRC(78f6dce9) SHA1(5025a6ac3b4a13714211fde903f27f92cbb7c9b6), ROM_BIOS(0))
	ROMX_LOAD("6110_nse3_v548_rom3_ppmb.fls", 0x000000, 0x100000, CRC(451cde56) SHA1(5768841c9eb39c744f4fa04f0485e4f9ad4553b3), ROM_BIOS(1))
	ROMX_LOAD("6110_nse3_v548_rom4_ppmb.fls", 0x000000, 0x100000, CRC(83f67ad4) SHA1(3bcc5c93ec247c63490e134196aab98a4e60c184), ROM_BIOS(2))

	ROM_REGION(0x02000, "eeprom", ROMREGION_ERASEFF)
	ROM_LOAD("6110_nse3_eeprom.bin", 0x00000, 0x02000, NO_DUMP)
ROM_END

ROM_START( nhm5sdsp )
	DCT3_SHARED_MAD2_INTERNAL_ROMS

	ROM_REGION16_BE(0x200000, "flash", ROMREGION_ERASEFF )
	ROM_SYSTEM_BIOS(0, "607", "v6.07")  // C 17-06-2003
	ROM_SYSTEM_BIOS(1, "579", "v5.79")  // N 11-11-2002
	ROM_SYSTEM_BIOS(2, "513", "v5.13")  // C 11-01-2002
	ROM_SYSTEM_BIOS(3, "639", "v6.39 local spike")
	ROMX_LOAD("3310_607_ppm_c.fls", 0x000000, 0x200000, CRC(5743f6ba) SHA1(0e80b5f1698909c9850be770c1289566582aa77a), ROM_BIOS(0))
	ROMX_LOAD("3310 nr1 v5.79.fls", 0x000000, 0x200000, CRC(26b4f0df) SHA1(649de05ed88205a080693b918cd1295ac691dff1), ROM_BIOS(1))
	ROMX_LOAD("3310 v. 5.13 c.fls", 0x000000, 0x1d0000, CRC(0f66d256) SHA1(04d8dabe2c454d6a1161f352d85c69c409895000), ROM_BIOS(2))
	ROMX_LOAD("3310f639e.fls", 0x000000, 0x200000, CRC(13430c77) SHA1(d5da65f417595200314eb0115bf46ca1fbf53128), ROM_BIOS(3))
	ROMX_LOAD("3310 virgin eeprom 003d0000.fls", 0x1d0000, 0x030000, CRC(8393b1f7) SHA1(ab6c05bfa54ecd7c2acbd172009ffe6c7f130cb8), ROM_BIOS(0))
	ROMX_LOAD("3310 virgin eeprom 003d0000.fls", 0x1d0000, 0x030000, CRC(8393b1f7) SHA1(ab6c05bfa54ecd7c2acbd172009ffe6c7f130cb8), ROM_BIOS(1))
	ROMX_LOAD("3310 virgin eeprom 003d0000.fls", 0x1d0000, 0x030000, CRC(8393b1f7) SHA1(ab6c05bfa54ecd7c2acbd172009ffe6c7f130cb8), ROM_BIOS(2))
	ROMX_LOAD("3310 v2 pmm.bin", 0x1d0000, 0x030000, CRC(1027bcbf) SHA1(6bfb76a2055617e16016bf1b86efa621859efef6), ROM_BIOS(3))

ROM_END

ROM_START( nhm5n6 )
	ROM_REGION16_BE(0x10000, "boot_rom", ROMREGION_ERASEFF)
	ROM_LOAD("nhm5_rom6_boot.bin", 0, 0x10000, NO_DUMP)
	ROM_REGION16_BE(0x40000, "dsp_program", ROMREGION_ERASEFF)
	ROM_LOAD("nsm3_rom6_program.be16", 0, 0x20000,
		CRC(f90ba19a) SHA1(d6b1f40eaa4b2c8a9f7adcb6cb5864d9cc1354fc))
	ROM_LOAD("nsm3_rom6_program_page1.be16", 0x20000, 0x20000,
		CRC(2770e68f) SHA1(51178fc69b3662a8a05291149832f04a1a2c6032))
	ROM_REGION16_BE(0x20000, "dsp_data", ROMREGION_ERASE00)
	ROM_LOAD("nsm3_rom6_data.be16", 0, 0x20000,
		CRC(bdb0b876) SHA1(845133638256ed1f07e014437fdee3ececc4508f))
	ROM_REGION16_BE(0x200000, "flash", ROMREGION_ERASEFF)
	ROM_LOAD("3310f639e.fls", 0x000000, 0x200000, CRC(13430c77) SHA1(d5da65f417595200314eb0115bf46ca1fbf53128))
	ROM_LOAD("3310 v2 pmm.bin", 0x1d0000, 0x030000, CRC(1027bcbf) SHA1(6bfb76a2055617e16016bf1b86efa621859efef6))
ROM_END

ROM_START( nhm6sdsp )
	DCT3_SHARED_MAD2_INTERNAL_ROMS

	ROM_REGION16_BE(0x0400000, "flash", ROMREGION_ERASEFF )
	ROM_SYSTEM_BIOS(0, "450", "v4.50")  // C 12-10-2001
	ROM_SYSTEM_BIOS(1, "450e", "v4.50 PPM E")
	ROMX_LOAD("3330f450c.fls", 0x000000, 0x350000, CRC(259313e7) SHA1(88bcc39d9358fd8a8562fe3a0280f0ce82f5897f), ROM_BIOS(0))
	ROMX_LOAD("3330f450e.fls", 0x000000, 0x350000, CRC(9710f695) SHA1(7e88caa4963c57ebbd4d919023e38103ff8b528a), ROM_BIOS(1))
	ROM_LOAD("3330 virgin eeprom 005f0000.fls", 0x3f0000, 0x010000, CRC(23459c10) SHA1(68481effb39d90a1639e8f261009c66e97d3e668))
ROM_END

ROM_START( nhm6n6 )
	ROM_REGION16_BE(0x10000, "boot_rom", ROMREGION_ERASEFF)
	ROM_LOAD("nhm6_rom6_boot.bin", 0, 0x10000, NO_DUMP)
	ROM_REGION16_BE(0x40000, "dsp_program", ROMREGION_ERASEFF)
	ROM_LOAD("nsm3_rom6_program.be16", 0, 0x20000,
		CRC(f90ba19a) SHA1(d6b1f40eaa4b2c8a9f7adcb6cb5864d9cc1354fc))
	ROM_LOAD("nsm3_rom6_program_page1.be16", 0x20000, 0x20000,
		CRC(2770e68f) SHA1(51178fc69b3662a8a05291149832f04a1a2c6032))
	ROM_REGION16_BE(0x20000, "dsp_data", ROMREGION_ERASE00)
	ROM_LOAD("nsm3_rom6_data.be16", 0, 0x20000,
		CRC(bdb0b876) SHA1(845133638256ed1f07e014437fdee3ececc4508f))
	ROM_REGION16_BE(0x400000, "flash", ROMREGION_ERASEFF)
	ROM_LOAD("3330f450e.fls", 0x000000, 0x350000, CRC(9710f695) SHA1(7e88caa4963c57ebbd4d919023e38103ff8b528a))
	ROM_LOAD("3330 virgin eeprom 005f0000.fls", 0x3f0000, 0x010000, CRC(23459c10) SHA1(68481effb39d90a1639e8f261009c66e97d3e668))
ROM_END

ROM_START( nhm9mcu )
	// No fitted NHM-9 mask is acquired; sibling dumps are not a substitute.
	ROM_REGION16_BE(0x10000, "boot_rom", ROMREGION_ERASEFF)
	ROM_LOAD("nhm9_rom6_boot.bin", 0, 0x10000, NO_DUMP)
	ROM_REGION16_BE(0x20000, "dsp", ROMREGION_ERASE00)
	ROM_LOAD("nhm9_rom6_dsp_prom.bin", 0, 0xc000, NO_DUMP)
	ROM_LOAD("nhm9_rom6_dsp_drom.bin", 0xc000, 0x4000, NO_DUMP)
	ROM_LOAD("nhm9_rom6_dsp_pdrom.bin", 0x10000, 0x1000, NO_DUMP)
	ROM_REGION16_BE(0x400000, "flash", ROMREGION_ERASEFF)
	ROM_LOAD("3350f530a.fls", 0, 0x330000,
			CRC(e0002771) SHA1(3d0dce9c098bdd619c6f3684f739796f64b66169))
ROM_END

#define rom_nhm9stage rom_nhm9mcu

ROM_START( nhm9n6 )
	ROM_REGION16_BE(0x10000, "boot_rom", ROMREGION_ERASEFF)
	ROM_LOAD("nhm9_rom6_boot.bin", 0, 0x10000, NO_DUMP)
	ROM_REGION16_BE(0x40000, "dsp_program", ROMREGION_ERASEFF)
	ROM_LOAD("nsm3_rom6_program.be16", 0, 0x20000,
		CRC(f90ba19a) SHA1(d6b1f40eaa4b2c8a9f7adcb6cb5864d9cc1354fc))
	ROM_LOAD("nsm3_rom6_program_page1.be16", 0x20000, 0x20000,
		CRC(2770e68f) SHA1(51178fc69b3662a8a05291149832f04a1a2c6032))
	ROM_REGION16_BE(0x20000, "dsp_data", ROMREGION_ERASE00)
	ROM_LOAD("nsm3_rom6_data.be16", 0, 0x20000,
		CRC(bdb0b876) SHA1(845133638256ed1f07e014437fdee3ececc4508f))
	ROM_REGION16_BE(0x400000, "flash", ROMREGION_ERASEFF)
	ROM_LOAD("3350f530a.fls", 0, 0x330000,
			CRC(e0002771) SHA1(3d0dce9c098bdd619c6f3684f739796f64b66169))
	// Twister archive "virgin" journal sector, labelled 005F0000. Its base
	// record passes the v5.30 sums at 011c and 0256; factory provenance and
	// version match are unproved (roms/twister-dct3/manifest.json).
	ROM_LOAD("3350 virgin eeprom 005f0000.fls", 0x3f0000, 0x10000,
			CRC(c609e897) SHA1(44b14f396b2d8f42a5621cc4aea8ff8e7f92e834))
ROM_END

ROM_START( nsm4mcu )
	// NSM-4 service files supply neither resident mask nor PMM.
	ROM_REGION16_BE(0x10000, "boot_rom", ROMREGION_ERASEFF)
	ROM_LOAD("nsm4_boot.bin", 0, 0x10000, NO_DUMP)
	ROM_REGION16_BE(0x20000, "dsp", ROMREGION_ERASE00)
	ROM_LOAD("nsm4_dsp_prom.bin", 0, 0xc000, NO_DUMP)
	ROM_LOAD("nsm4_dsp_drom.bin", 0xc000, 0x4000, NO_DUMP)
	ROM_LOAD("nsm4_dsp_pdrom.bin", 0x10000, 0x1000, NO_DUMP)
	ROM_REGION16_BE(0x400000, "flash", ROMREGION_ERASEFF)
	ROM_LOAD("8855f518p.fls", 0, 0x380000,
			CRC(3c345a20) SHA1(8f740f901f51ea60dcca560de011891eb8026f8a))
ROM_END

#define rom_nsm4stage rom_nsm4mcu

ROM_START( nsm4n6 )
	ROM_REGION16_BE(0x10000, "boot_rom", ROMREGION_ERASEFF)
	ROM_LOAD("nsm4_boot.bin", 0, 0x10000, NO_DUMP)
	ROM_REGION16_BE(0x40000, "dsp_program", ROMREGION_ERASEFF)
	ROM_LOAD("nsm3_rom6_program.be16", 0, 0x20000,
		CRC(f90ba19a) SHA1(d6b1f40eaa4b2c8a9f7adcb6cb5864d9cc1354fc))
	ROM_LOAD("nsm3_rom6_program_page1.be16", 0x20000, 0x20000,
		CRC(2770e68f) SHA1(51178fc69b3662a8a05291149832f04a1a2c6032))
	ROM_REGION16_BE(0x20000, "dsp_data", ROMREGION_ERASE00)
	ROM_LOAD("nsm3_rom6_data.be16", 0, 0x20000,
		CRC(bdb0b876) SHA1(845133638256ed1f07e014437fdee3ececc4508f))
	ROM_REGION16_BE(0x400000, "flash", ROMREGION_ERASEFF)
	ROM_LOAD("8855f518p.fls", 0, 0x380000,
			CRC(3c345a20) SHA1(8f740f901f51ea60dcca560de011891eb8026f8a))
ROM_END

ROM_START( noki3610 )
	DCT3_SHARED_MAD2_INTERNAL_ROMS

	ROM_REGION16_BE(0x0400000, "flash", ROMREGION_ERASEFF)
	ROM_SYSTEM_BIOS(0, "511e", "v5.11 PPM E bring-up candidate")
	ROMX_LOAD("3610f511e.fls", 0x000000, 0x350000,
			CRC(e36e3a07) SHA1(429bc32afe0a554887ba7539cf9ba3c9a67e7043), ROM_BIOS(0))
ROM_END

ROM_START( nhm2sdsp )
	DCT3_SHARED_MAD2_INTERNAL_ROMS

	ROM_REGION16_BE(0x0400000, "flash", ROMREGION_ERASEFF )
	ROM_SYSTEM_BIOS(0, "546e", "v5.46 PPM E")
	ROM_SYSTEM_BIOS(1, "506", "v5.06")  // C 29-11-2002
	ROMX_LOAD("3410f546e.fls", 0x000000, 0x370000, CRC(f9f669cc) SHA1(e650b8a289b434f2c8260c68e44e70e84e41b4cc), ROM_BIOS(0))
	ROMX_LOAD("3410 virgin eeprom 005f0000.fls", 0x370000, 0x090000, CRC(c03a3b8b) SHA1(c1cb3a37efc11ea57b96969d2b01ca0f3b0f6bbe), ROM_BIOS(0))
	ROMX_LOAD("3410_5-06c.fls", 0x000000, 0x370000, CRC(1483e094) SHA1(ef26026297c779de7b01923a364ded822e720c38), ROM_BIOS(1))
ROM_END

ROM_START( nsm5n6 )
	ROM_REGION16_BE(0x10000, "boot_rom", ROMREGION_ERASEFF)
	ROM_LOAD("nsm5_rom6_boot.bin", 0, 0x10000, NO_DUMP)
	ROM_REGION16_BE(0x40000, "dsp_program", ROMREGION_ERASEFF)
	ROM_LOAD("nsm3_rom6_program.be16", 0, 0x20000,
		CRC(f90ba19a) SHA1(d6b1f40eaa4b2c8a9f7adcb6cb5864d9cc1354fc))
	ROM_LOAD("nsm3_rom6_program_page1.be16", 0x20000, 0x20000,
		CRC(2770e68f) SHA1(51178fc69b3662a8a05291149832f04a1a2c6032))
	ROM_REGION16_BE(0x20000, "dsp_data", ROMREGION_ERASE00)
	ROM_LOAD("nsm3_rom6_data.be16", 0, 0x20000,
		CRC(bdb0b876) SHA1(845133638256ed1f07e014437fdee3ececc4508f))
	ROM_REGION16_BE(0x400000, "flash", ROMREGION_ERASEFF)
	ROM_LOAD("5210_5.40_ppm_e.fls", 0x000000, 0x380000, CRC(0f17ef38) SHA1(f6c11cb013468c1d5e8550a2903f58ffa467a001))
	ROM_LOAD("5210 virgin eeprom 007f0000.fls", 0x3f0000, 0x010000, CRC(da4f00e7) SHA1(6c1ac58c2b7d80301beec1df4a43616cf381d5a5))
ROM_END

ROM_START( nhm2n6 )
	ROM_REGION16_BE(0x10000, "boot_rom", ROMREGION_ERASEFF)
	ROM_LOAD("nhm2_rom6_boot.bin", 0, 0x10000, NO_DUMP)
	ROM_REGION16_BE(0x40000, "dsp_program", ROMREGION_ERASEFF)
	ROM_LOAD("nsm3_rom6_program.be16", 0, 0x20000,
		CRC(f90ba19a) SHA1(d6b1f40eaa4b2c8a9f7adcb6cb5864d9cc1354fc))
	ROM_LOAD("nsm3_rom6_program_page1.be16", 0x20000, 0x20000,
		CRC(2770e68f) SHA1(51178fc69b3662a8a05291149832f04a1a2c6032))
	ROM_REGION16_BE(0x20000, "dsp_data", ROMREGION_ERASE00)
	ROM_LOAD("nsm3_rom6_data.be16", 0, 0x20000,
		CRC(bdb0b876) SHA1(845133638256ed1f07e014437fdee3ececc4508f))
	ROM_REGION16_BE(0x400000, "flash", ROMREGION_ERASEFF)
	ROM_LOAD("3410f546e.fls", 0x000000, 0x370000, CRC(f9f669cc) SHA1(e650b8a289b434f2c8260c68e44e70e84e41b4cc))
	ROM_LOAD("3410 virgin eeprom 005f0000.fls", 0x370000, 0x090000, CRC(c03a3b8b) SHA1(c1cb3a37efc11ea57b96969d2b01ca0f3b0f6bbe))
ROM_END

ROM_START( nsm5sdsp )
	DCT3_SHARED_MAD2_INTERNAL_ROMS

	ROM_REGION16_BE(0x0400000, "flash", ROMREGION_ERASEFF )
	ROM_SYSTEM_BIOS(0, "540", "v5.40")  // C 11-10-2003
	ROM_SYSTEM_BIOS(1, "525", "v5.25")  // C 26-02-2003
	ROM_SYSTEM_BIOS(2, "520", "v5.20")  // C 12-08-2002
	ROM_SYSTEM_BIOS(3, "540e", "v5.40 PPM E local spike")
	ROMX_LOAD("5210_5.40_ppm_c.fls", 0x000000, 0x380000, CRC(e37d5beb) SHA1(726f000780dd67750b7d2859687f846ce17a1bf7), ROM_BIOS(0))
	ROMX_LOAD("5210_5.25_ppm_c.fls", 0x000000, 0x380000, CRC(13bba458) SHA1(3b5244244743fba48f9061e158f95fc46b86446e), ROM_BIOS(1))
	ROMX_LOAD("5210_520_c.fls", 0x000000, 0x380000, CRC(38648cd3) SHA1(9210e15e6bd780f86c467bec33ef54d6393abe5a), ROM_BIOS(2))
	ROMX_LOAD("5210_5.40_ppm_e.fls", 0x000000, 0x380000, CRC(0f17ef38) SHA1(f6c11cb013468c1d5e8550a2903f58ffa467a001), ROM_BIOS(3))
	ROMX_LOAD("5210 virgin eeprom 007f0000.fls", 0x3f0000, 0x010000, CRC(da4f00e7) SHA1(6c1ac58c2b7d80301beec1df4a43616cf381d5a5), ROM_BIOS(3))
ROM_END

ROM_START( npe3sdsp )
	DCT3_SHARED_MAD2_INTERNAL_ROMS

	ROM_REGION16_BE(0x0400000, "flash", ROMREGION_ERASEFF )
	ROM_SYSTEM_BIOS(0, "556", "v5.56")  // C 25-01-2002
	ROMX_LOAD("6210_556c.fls", 0x000000, 0x3a0000, CRC(203fb962) SHA1(3d9ea319503e78ec69b60d72cda23e461e118ea9), ROM_BIOS(0))
	ROM_LOAD("6210 virgin eeprom 005fa000.fls", 0x3fa000, 0x006000, CRC(3c6d3437) SHA1(b3a527ede1be87bd715fb3741a81eef5bd422efa))
ROM_END

ROM_START( nmp5stage )
	// No fitted NPM-5 mask dump is acquired. The staged executor reads
	// only own flash uploads; do not require or imply the NSE-1 ROM4 dump.
	ROM_REGION16_BE(0x10000, "boot_rom", ROMREGION_ERASEFF )
	ROM_LOAD("npm5_mad2_mask.bin", 0, 0x10000, NO_DUMP)
	ROM_REGION16_BE(0x20000, "dsp", ROMREGION_ERASEFF )
	ROM_LOAD("npm5_dsp_mask.bin", 0, 0x20000, NO_DUMP)
	ROM_REGION16_BE(0x400000, "flash", ROMREGION_ERASEFF )
	ROM_LOAD("5510f353c.fls", 0, 0x350000,
		CRC(82bb9888) SHA1(1c0217fb2b2fe350c455b3b1d71b3f920eeed8ec))
ROM_END

ROM_START( nmp5hle )
	ROM_REGION16_BE(0x10000, "boot_rom", ROMREGION_ERASEFF )
	ROM_LOAD("npm5_mad2_mask.bin", 0, 0x10000, NO_DUMP)
	ROM_REGION16_BE(0x20000, "dsp", ROMREGION_ERASEFF )
	ROM_LOAD("npm5_dsp_mask.bin", 0, 0x20000, NO_DUMP)
	ROM_REGION16_BE(0x400000, "flash", ROMREGION_ERASEFF )
	ROM_LOAD("5510f353c.fls", 0, 0x350000,
		CRC(82bb9888) SHA1(1c0217fb2b2fe350c455b3b1d71b3f920eeed8ec))
ROM_END

ROM_START( nmp5n6 )
	ROM_REGION16_BE(0x10000, "boot_rom", ROMREGION_ERASEFF )
	ROM_LOAD("npm5_mad2_mask.bin", 0, 0x10000, NO_DUMP)
	ROM_REGION16_BE(0x40000, "dsp_program", ROMREGION_ERASEFF)
	ROM_LOAD("nsm3_rom6_program.be16", 0, 0x20000,
		CRC(f90ba19a) SHA1(d6b1f40eaa4b2c8a9f7adcb6cb5864d9cc1354fc))
	ROM_LOAD("nsm3_rom6_program_page1.be16", 0x20000, 0x20000,
		CRC(2770e68f) SHA1(51178fc69b3662a8a05291149832f04a1a2c6032))
	ROM_REGION16_BE(0x20000, "dsp_data", ROMREGION_ERASE00)
	ROM_LOAD("nsm3_rom6_data.be16", 0, 0x20000,
		CRC(bdb0b876) SHA1(845133638256ed1f07e014437fdee3ececc4508f))
	ROM_REGION16_BE(0x400000, "flash", ROMREGION_ERASEFF )
	ROM_LOAD("5510f353c.fls", 0, 0x350000,
		CRC(82bb9888) SHA1(1c0217fb2b2fe350c455b3b1d71b3f920eeed8ec))
	// No NPM-5 PMM is acquired. The Twister archive's 3350 journal sector is
	// a donor: the NPM-5 v3.53 version-3 journal at 3e0000 accepts its sums
	// and its 12345 code; it is not 5510 provisioning.
	ROM_LOAD("3350 virgin eeprom 005f0000.fls", 0x3e0000, 0x10000,
		CRC(c609e897) SHA1(44b14f396b2d8f42a5621cc4aea8ff8e7f92e834))
ROM_END

ROM_START( npe3stage )
	DCT3_SHARED_MAD2_INTERNAL_ROMS
	ROM_REGION16_BE(0x400000, "flash", ROMREGION_ERASEFF )
	ROM_LOAD("6210_556c.fls", 0, 0x3a0000,
		CRC(203fb962) SHA1(3d9ea319503e78ec69b60d72cda23e461e118ea9))
	ROM_LOAD("6210 virgin eeprom 005fa000.fls", 0x3fa000, 0x6000,
		CRC(3c6d3437) SHA1(b3a527ede1be87bd715fb3741a81eef5bd422efa))
ROM_END

ROM_START( npe3hle )
	DCT3_SHARED_MAD2_INTERNAL_ROMS
	ROM_REGION16_BE(0x400000, "flash", ROMREGION_ERASEFF )
	ROM_LOAD("6210_556c.fls", 0, 0x3a0000,
		CRC(203fb962) SHA1(3d9ea319503e78ec69b60d72cda23e461e118ea9))
	ROM_LOAD("6210 virgin eeprom 005fa000.fls", 0x3fa000, 0x6000,
		CRC(3c6d3437) SHA1(b3a527ede1be87bd715fb3741a81eef5bd422efa))
ROM_END

// Acquired NSM-3 mask candidate with NPE-3's own MCU/PMM and uploads.
// A compatibility experiment, not identification of the fitted NPE-3 mask.
ROM_START( npe3r6 )
	ROM_REGION16_BE(0x10000, "boot_rom", ROMREGION_ERASEFF)
	ROM_LOAD("mad2_mask_rom.bin", 0, 0x10000, NO_DUMP)
	ROM_REGION16_BE(0x40000, "dsp_program", ROMREGION_ERASEFF)
	ROM_LOAD("nsm3_rom6_program.be16", 0, 0x20000,
		CRC(f90ba19a) SHA1(d6b1f40eaa4b2c8a9f7adcb6cb5864d9cc1354fc))
	// Program page 1 (A[16]=1). The private input auditor zeroes its
	// 0080..1fff DARAM overlay window, which the capture read as RAM.
	ROM_LOAD("nsm3_rom6_program_page1.be16", 0x20000, 0x20000,
		CRC(2770e68f) SHA1(51178fc69b3662a8a05291149832f04a1a2c6032))
	ROM_REGION16_BE(0x20000, "dsp_data", ROMREGION_ERASE00)
	ROM_LOAD("nsm3_rom6_data.be16", 0, 0x20000,
		CRC(bdb0b876) SHA1(845133638256ed1f07e014437fdee3ececc4508f))
	ROM_REGION16_BE(0x400000, "flash", ROMREGION_ERASEFF)
	ROM_LOAD("6210_556c.fls", 0, 0x3a0000,
		CRC(203fb962) SHA1(3d9ea319503e78ec69b60d72cda23e461e118ea9))
	ROM_LOAD("6210 virgin eeprom 005fa000.fls", 0x3fa000, 0x6000,
		CRC(3c6d3437) SHA1(b3a527ede1be87bd715fb3741a81eef5bd422efa))
ROM_END

#define rom_npe3ref rom_npe3r6
#define rom_npe3afs rom_npe3r6
#define rom_npe3ad0 rom_npe3r6
#define rom_npe3cp9 rom_npe3r6
#define rom_npe3bp9 rom_npe3r6
#define rom_npe3sp9 rom_npe3r6
#define rom_npe3tp5 rom_npe3r6
#define rom_npe3ap5 rom_npe3r6
#define rom_npe3zp9 rom_npe3r6

// Same own flash/PMM inputs; only the unresolved MBUSTIM/sleep composition differs.
#define rom_npe3mbus rom_npe3hle

ROM_START( nhm3sdsp )
	DCT3_SHARED_MAD2_INTERNAL_ROMS

	ROM_REGION16_BE(0x0400000, "flash", ROMREGION_ERASEFF )
	ROM_SYSTEM_BIOS(0, "503", "v5.03")  // C 06-12-2001
	ROMX_LOAD("6250-503mcuppmc.fls", 0x000000, 0x3a0000, CRC(8dffb91b) SHA1(95607ce39c383bda75f1e6aeae67a214b787b0a1), ROM_BIOS(0))
	ROM_LOAD("6250 virgin eeprom 005fa000.fls", 0x3fa000, 0x006000, CRC(6087ce70) SHA1(57c29c8387caf864603d94a22bfb63ace427b7f9))
ROM_END

ROM_START( nhm3stage )
	DCT3_SHARED_MAD2_INTERNAL_ROMS
	ROM_REGION16_BE(0x400000, "flash", ROMREGION_ERASEFF)
	ROM_LOAD("6250-503mcuppmc.fls", 0, 0x3a0000,
		CRC(8dffb91b) SHA1(95607ce39c383bda75f1e6aeae67a214b787b0a1))
	ROM_LOAD("6250 virgin eeprom 005fa000.fls", 0x3fa000, 0x6000,
		CRC(6087ce70) SHA1(57c29c8387caf864603d94a22bfb63ace427b7f9))
ROM_END

ROM_START( nhm3hle )
	DCT3_SHARED_MAD2_INTERNAL_ROMS
	ROM_REGION16_BE(0x400000, "flash", ROMREGION_ERASEFF)
	ROM_LOAD("6250-503mcuppmc.fls", 0, 0x3a0000,
		CRC(8dffb91b) SHA1(95607ce39c383bda75f1e6aeae67a214b787b0a1))
	ROM_LOAD("6250 virgin eeprom 005fa000.fls", 0x3fa000, 0x6000,
		CRC(6087ce70) SHA1(57c29c8387caf864603d94a22bfb63ace427b7f9))
ROM_END

ROM_START( noki7110 )
	DCT3_SHARED_MAD2_INTERNAL_ROMS

	ROM_REGION16_BE(0x0400000, "flash", ROMREGION_ERASEFF )
	ROM_SYSTEM_BIOS(0, "501", "v5.01")  // C 08-12-2000
	ROMX_LOAD("7110f501_ppmc.fls", 0x000000, 0x390000, CRC(919ac753) SHA1(53af8324919f455ba8199d2c05f7a921cfb811d5), ROM_BIOS(0))
	ROM_LOAD("7110 virgin eeprom 005fa000.fls", 0x3fa000, 0x006000, CRC(78e7d8c1) SHA1(8b4dd782fc9d1306268ba63124ee463ac646912b))
ROM_END

// Explicit research composition: no donor EEPROM/PMM and no fabricated
// bootstrap reply. The ROM4 mask remains an unproved NSE-5 compatibility input.
ROM_START( noki6150 )
	// Own flash/EEPROM; NSE-1 resident DSP compatibility is unproved.
	// The undumped MCU reset exit uses the declared common boot HLE.
	ROM_REGION16_BE(0x10000, "boot_rom", ROMREGION_ERASEFF)
	ROM_LOAD("nsm1_boot.bin", 0, 0x10000, NO_DUMP)
	ROM_REGION16_BE(0x20000, "dsp_program", ROMREGION_ERASE00)
	ROM_LOAD("nse1_rom4_dsp_program.bin", 0, 0x1fffe,
		CRC(886f35e4) SHA1(a05a1e96a8c36ec5a47e1ea059d15afa54ca5739))
	ROM_REGION16_BE(0x20000, "dsp_data", ROMREGION_ERASE00)
	ROM_LOAD("nse1_rom4_dsp_data.bin", 0, 0x20000,
		CRC(c8111608) SHA1(024c7f970f4ef754d3e90471de48a167515f930d))
	ROM_REGION16_BE(0x200000, "flash", ROMREGION_ERASEFF)
	ROM_LOAD("6150-v523-ppm-c.fls", 0, 0x200000,
		CRC(d70630bd) SHA1(ea877d2ec204d0771b77fba414575407ccbc99ad))
	ROM_REGION(0x4000, "eeprom", 0)
	// Laboratory default: the nsm1ap5 gate's provisioned EEPROM, built
	// by tools/make_rom4_lab_defaults.py.
	ROM_LOAD("nsm1_lab_eeprom.bin", 0, 0x4000,
		CRC(fef9262d) SHA1(0e1e556e426762974361aab27b9c3ddae264e3f9))
ROM_END

ROM_START( nsm1r4t )
	// Own flash/EEPROM; NSE-1 resident DSP compatibility is unproved.
	// The undumped MCU reset exit uses the declared common boot HLE.
	ROM_REGION16_BE(0x10000, "boot_rom", ROMREGION_ERASEFF)
	ROM_LOAD("nsm1_boot.bin", 0, 0x10000, NO_DUMP)
	ROM_REGION16_BE(0x20000, "dsp_program", ROMREGION_ERASE00)
	ROM_LOAD("nse1_rom4_dsp_program.bin", 0, 0x1fffe,
		CRC(886f35e4) SHA1(a05a1e96a8c36ec5a47e1ea059d15afa54ca5739))
	ROM_REGION16_BE(0x20000, "dsp_data", ROMREGION_ERASE00)
	ROM_LOAD("nse1_rom4_dsp_data.bin", 0, 0x20000,
		CRC(c8111608) SHA1(024c7f970f4ef754d3e90471de48a167515f930d))
	ROM_REGION16_BE(0x200000, "flash", ROMREGION_ERASEFF)
	ROM_LOAD("6150-v523-ppm-c.fls", 0, 0x200000,
		CRC(d70630bd) SHA1(ea877d2ec204d0771b77fba414575407ccbc99ad))
	ROM_REGION(0x4000, "eeprom", 0)
	ROM_LOAD("nsm1-security-checksum-valid.bin", 0, 0x4000,
		CRC(de1c353e) SHA1(07335e492f72ba9da9c3436890c9eb4af67fd9a9))
ROM_END

ROM_START( nse6stage )
	ROM_REGION16_BE(0x10000, "boot_rom", ROMREGION_ERASEFF)
	ROM_LOAD("nse6_boot.bin", 0, 0x10000, NO_DUMP)
	ROM_REGION16_BE(0x200000, "flash", ROMREGION_ERASEFF)
	ROM_LOAD("8810-v602-ppm-a.fls", 0, 0x200000,
		CRC(4ebe88f4) SHA1(e3b548816fa027da906be3daf049ce6332a9f257))
	ROM_REGION(0x8000, "eeprom", ROMREGION_ERASEFF)
ROM_END

ROM_START( nse6r4t )
	ROM_REGION16_BE(0x10000, "boot_rom", ROMREGION_ERASEFF)
	ROM_LOAD("nse6_boot.bin", 0, 0x10000, NO_DUMP)
	ROM_REGION16_BE(0x20000, "dsp_program", ROMREGION_ERASE00)
	ROM_LOAD("nse1_rom4_dsp_program.bin", 0, 0x1fffe,
		CRC(886f35e4) SHA1(a05a1e96a8c36ec5a47e1ea059d15afa54ca5739))
	ROM_REGION16_BE(0x20000, "dsp_data", ROMREGION_ERASE00)
	ROM_LOAD("nse1_rom4_dsp_data.bin", 0, 0x20000,
		CRC(c8111608) SHA1(024c7f970f4ef754d3e90471de48a167515f930d))
	ROM_REGION16_BE(0x200000, "flash", ROMREGION_ERASEFF)
	ROM_LOAD("8810-v602-ppm-a.fls", 0, 0x200000,
		CRC(4ebe88f4) SHA1(e3b548816fa027da906be3daf049ce6332a9f257))
	ROM_REGION(0x8000, "eeprom", ROMREGION_ERASEFF)
ROM_END

ROM_START( nse5r4t )
	ROM_REGION16_BE(0x10000, "boot_rom", ROMREGION_ERASEFF)
	ROM_LOAD("nse5_boot.bin", 0, 0x10000, NO_DUMP)
	ROM_REGION16_BE(0x20000, "dsp_program", ROMREGION_ERASE00)
	ROM_LOAD("nse1_rom4_dsp_program.bin", 0, 0x1fffe,
			CRC(886f35e4) SHA1(a05a1e96a8c36ec5a47e1ea059d15afa54ca5739))
	ROM_REGION16_BE(0x20000, "dsp_data", ROMREGION_ERASE00)
	ROM_LOAD("nse1_rom4_dsp_data.bin", 0, 0x20000,
			CRC(c8111608) SHA1(024c7f970f4ef754d3e90471de48a167515f930d))
	ROM_REGION16_BE(0x400000, "flash", ROMREGION_ERASEFF)
	ROM_SYSTEM_BIOS(0, "501", "v5.01 PPM C (separate PMM input)")
	ROMX_LOAD("7110f501_ppmc.fls", 0, 0x390000,
			CRC(919ac753) SHA1(53af8324919f455ba8199d2c05f7a921cfb811d5), ROM_BIOS(0))
	ROMX_LOAD("7110 virgin eeprom 005fa000.fls", 0x3fa000, 0x6000,
			CRC(78e7d8c1) SHA1(8b4dd782fc9d1306268ba63124ee463ac646912b), ROM_BIOS(0))
	// Whole acquired backups: preserve each image's own code and all storage.
	// Public labels do not establish original chip pairing or fitted DSP mask.
	ROM_SYSTEM_BIOS(1, "501d-full", "v5.01 PPM D (whole backup)")
	ROMX_LOAD("7110f501d_full.fls", 0, 0x400000,
			CRC(db130e68) SHA1(82f8e1f5a924633f0778e5e1cf1176f89dd0c0a2), ROM_BIOS(1))
	ROM_SYSTEM_BIOS(2, "500-full", "v5.00 (whole backup)")
	ROMX_LOAD("7110f500_full.fls", 0, 0x400000,
			CRC(61990109) SHA1(29d60c369105db039a0a0d7311861e52f7ccf11a), ROM_BIOS(2))
ROM_END

ROM_START( nsm3sdsp )
	DCT3_SHARED_MAD2_INTERNAL_ROMS

	ROM_REGION16_BE(0x200000, "flash", ROMREGION_ERASEFF )
	ROM_SYSTEM_BIOS(0, "531", "v5.31")  // C 08-03-2002
	ROMX_LOAD("8210_5.31ppm_c.fls", 0x000000, 0x1d0000, CRC(927022b1) SHA1(c1a0fe95cedb89a92b19654208cc4855e1a4988e), ROM_BIOS(0))
	ROM_LOAD("8210 virgin eeprom 003d0000.fls", 0x1d0000, 0x030000, CRC(37fddeea) SHA1(1c01ad3948ff9919890498a84f31052369d93e1d))
ROM_END

ROM_START( nsm3stage )
	DCT3_SHARED_MAD2_INTERNAL_ROMS
	ROM_REGION16_BE(0x200000, "flash", ROMREGION_ERASEFF )
	ROM_LOAD("8210_5.31ppm_c.fls", 0, 0x1d0000, CRC(927022b1) SHA1(c1a0fe95cedb89a92b19654208cc4855e1a4988e))
	ROM_LOAD("8210 virgin eeprom 003d0000.fls", 0x1d0000, 0x030000, CRC(37fddeea) SHA1(1c01ad3948ff9919890498a84f31052369d93e1d))
ROM_END

ROM_START( nsm3r6 )
	ROM_REGION16_BE(0x10000, "boot_rom", ROMREGION_ERASEFF)
	ROM_LOAD("mad2_mask_rom.bin", 0, 0x10000, NO_DUMP)
	ROM_REGION16_BE(0x40000, "dsp_program", ROMREGION_ERASEFF)
	ROM_LOAD("nsm3_rom6_program.be16", 0, 0x20000,
		CRC(f90ba19a) SHA1(d6b1f40eaa4b2c8a9f7adcb6cb5864d9cc1354fc))
	// Program page 1 (A[16]=1). The private input auditor zeroes its
	// 0080..1fff DARAM overlay window, which the capture read as RAM.
	ROM_LOAD("nsm3_rom6_program_page1.be16", 0x20000, 0x20000,
		CRC(2770e68f) SHA1(51178fc69b3662a8a05291149832f04a1a2c6032))
	// Captured B000..FFFF data alias plus declared zero initialization,
	// not a cold-RAM dump. The private input auditor creates this region.
	ROM_REGION16_BE(0x20000, "dsp_data", ROMREGION_ERASE00)
	ROM_LOAD("nsm3_rom6_data.be16", 0, 0x20000,
		CRC(bdb0b876) SHA1(845133638256ed1f07e014437fdee3ececc4508f))
	ROM_REGION16_BE(0x200000, "flash", ROMREGION_ERASEFF)
	ROM_LOAD("8210_5.31ppm_c.fls", 0, 0x1d0000, CRC(927022b1) SHA1(c1a0fe95cedb89a92b19654208cc4855e1a4988e))
	ROM_LOAD("8210 virgin eeprom 003d0000.fls", 0x1d0000, 0x030000, CRC(37fddeea) SHA1(1c01ad3948ff9919890498a84f31052369d93e1d))
ROM_END

ROM_START( nsm3hle )
	DCT3_SHARED_MAD2_INTERNAL_ROMS
	ROM_REGION16_BE(0x200000, "flash", ROMREGION_ERASEFF )
	ROM_LOAD("8210_5.31ppm_c.fls", 0, 0x1d0000, CRC(927022b1) SHA1(c1a0fe95cedb89a92b19654208cc4855e1a4988e))
	ROM_LOAD("8210 virgin eeprom 003d0000.fls", 0x1d0000, 0x030000, CRC(37fddeea) SHA1(1c01ad3948ff9919890498a84f31052369d93e1d))
ROM_END

ROM_START( nsm3dmcu )
	DCT3_SHARED_MAD2_INTERNAL_ROMS

	ROM_REGION16_BE(0x200000, "flash", ROMREGION_ERASEFF )
	ROM_SYSTEM_BIOS(0, "502", "v5.02")  // K 28-01-2002
	ROMX_LOAD("8250-502mcuppmk.fls", 0x000000, 0x1d0000, CRC(2c58e48b) SHA1(f26c98ffcfffbbd5714889e10cfa41c5f6dd2529), ROM_BIOS(0))
	ROM_LOAD("8250 virgin eeprom 003d0000.fls", 0x1d0000, 0x030000, CRC(7ca585e0) SHA1(a974fb5fddcd0438ac4aaf32b431f1453e8d923c))
ROM_END

ROM_START( nsm3dr6 )
	DCT3_SHARED_MAD2_INTERNAL_ROMS
	ROM_REGION16_BE(0x200000, "flash", ROMREGION_ERASEFF )
	ROM_LOAD("8250-502mcuppmk.fls", 0, 0x1d0000, CRC(2c58e48b) SHA1(f26c98ffcfffbbd5714889e10cfa41c5f6dd2529))
	ROM_LOAD("8250 virgin eeprom 003d0000.fls", 0x1d0000, 0x030000, CRC(7ca585e0) SHA1(a974fb5fddcd0438ac4aaf32b431f1453e8d923c))
ROM_END

ROM_START( nsm3dhle )
	DCT3_SHARED_MAD2_INTERNAL_ROMS
	ROM_REGION16_BE(0x200000, "flash", ROMREGION_ERASEFF )
	ROM_LOAD("8250-502mcuppmk.fls", 0, 0x1d0000, CRC(2c58e48b) SHA1(f26c98ffcfffbbd5714889e10cfa41c5f6dd2529))
	ROM_LOAD("8250 virgin eeprom 003d0000.fls", 0x1d0000, 0x030000, CRC(7ca585e0) SHA1(a974fb5fddcd0438ac4aaf32b431f1453e8d923c))
ROM_END

ROM_START( nsm3dn6 )
	ROM_REGION16_BE(0x10000, "boot_rom", ROMREGION_ERASEFF)
	ROM_LOAD("mad2_mask_rom.bin", 0, 0x10000, NO_DUMP)
	ROM_REGION16_BE(0x40000, "dsp_program", ROMREGION_ERASEFF)
	ROM_LOAD("nsm3_rom6_program.be16", 0, 0x20000,
		CRC(f90ba19a) SHA1(d6b1f40eaa4b2c8a9f7adcb6cb5864d9cc1354fc))
	ROM_LOAD("nsm3_rom6_program_page1.be16", 0x20000, 0x20000,
		CRC(2770e68f) SHA1(51178fc69b3662a8a05291149832f04a1a2c6032))
	ROM_REGION16_BE(0x20000, "dsp_data", ROMREGION_ERASE00)
	ROM_LOAD("nsm3_rom6_data.be16", 0, 0x20000,
		CRC(bdb0b876) SHA1(845133638256ed1f07e014437fdee3ececc4508f))
	ROM_REGION16_BE(0x200000, "flash", ROMREGION_ERASEFF )
	ROM_LOAD("8250-502mcuppmk.fls", 0, 0x1d0000, CRC(2c58e48b) SHA1(f26c98ffcfffbbd5714889e10cfa41c5f6dd2529))
	ROM_LOAD("8250 virgin eeprom 003d0000.fls", 0x1d0000, 0x030000, CRC(7ca585e0) SHA1(a974fb5fddcd0438ac4aaf32b431f1453e8d923c))
ROM_END

// Promoted ROM6 normal machines: the laboratory composition of each `*ap5`
// machine on the acquired 8210 ROM6 DSP. The default flash is the lab gate's
// provisioned image (own MCU, product journal with synthetic low records),
// generated and pinned by tools/make_rom6_lab_defaults.py.
ROM_START( noki8250 )
	ROM_REGION16_BE(0x10000, "boot_rom", ROMREGION_ERASEFF)
	ROM_LOAD("mad2_mask_rom.bin", 0, 0x10000, NO_DUMP)
	ROM_REGION16_BE(0x40000, "dsp_program", ROMREGION_ERASEFF)
	ROM_LOAD("nsm3_rom6_program.be16", 0, 0x20000,
		CRC(f90ba19a) SHA1(d6b1f40eaa4b2c8a9f7adcb6cb5864d9cc1354fc))
	ROM_LOAD("nsm3_rom6_program_page1.be16", 0x20000, 0x20000,
		CRC(2770e68f) SHA1(51178fc69b3662a8a05291149832f04a1a2c6032))
	ROM_REGION16_BE(0x20000, "dsp_data", ROMREGION_ERASE00)
	ROM_LOAD("nsm3_rom6_data.be16", 0, 0x20000,
		CRC(bdb0b876) SHA1(845133638256ed1f07e014437fdee3ececc4508f))
	ROM_REGION16_BE(0x200000, "flash", ROMREGION_ERASEFF)
	ROM_LOAD("nsm3d_lab_flash.bin", 0, 0x200000,
		CRC(9f918058) SHA1(a46d887136cba439fb834fe7f4f7378ec435ccfb))
ROM_END

ROM_START( noki3350 )
	ROM_REGION16_BE(0x10000, "boot_rom", ROMREGION_ERASEFF)
	ROM_LOAD("nhm9_rom6_boot.bin", 0, 0x10000, NO_DUMP)
	ROM_REGION16_BE(0x40000, "dsp_program", ROMREGION_ERASEFF)
	ROM_LOAD("nsm3_rom6_program.be16", 0, 0x20000,
		CRC(f90ba19a) SHA1(d6b1f40eaa4b2c8a9f7adcb6cb5864d9cc1354fc))
	ROM_LOAD("nsm3_rom6_program_page1.be16", 0x20000, 0x20000,
		CRC(2770e68f) SHA1(51178fc69b3662a8a05291149832f04a1a2c6032))
	ROM_REGION16_BE(0x20000, "dsp_data", ROMREGION_ERASE00)
	ROM_LOAD("nsm3_rom6_data.be16", 0, 0x20000,
		CRC(bdb0b876) SHA1(845133638256ed1f07e014437fdee3ececc4508f))
	ROM_REGION16_BE(0x400000, "flash", ROMREGION_ERASEFF)
	ROM_LOAD("nhm9_lab_flash.bin", 0, 0x400000,
		CRC(35a4c387) SHA1(c79aa84664df6c68031aa7b30c701e8c0c9eefa1))
ROM_END

ROM_START( noki5510 )
	ROM_REGION16_BE(0x10000, "boot_rom", ROMREGION_ERASEFF)
	ROM_LOAD("npm5_mad2_mask.bin", 0, 0x10000, NO_DUMP)
	ROM_REGION16_BE(0x40000, "dsp_program", ROMREGION_ERASEFF)
	ROM_LOAD("nsm3_rom6_program.be16", 0, 0x20000,
		CRC(f90ba19a) SHA1(d6b1f40eaa4b2c8a9f7adcb6cb5864d9cc1354fc))
	ROM_LOAD("nsm3_rom6_program_page1.be16", 0x20000, 0x20000,
		CRC(2770e68f) SHA1(51178fc69b3662a8a05291149832f04a1a2c6032))
	ROM_REGION16_BE(0x20000, "dsp_data", ROMREGION_ERASE00)
	ROM_LOAD("nsm3_rom6_data.be16", 0, 0x20000,
		CRC(bdb0b876) SHA1(845133638256ed1f07e014437fdee3ececc4508f))
	ROM_REGION16_BE(0x400000, "flash", ROMREGION_ERASEFF)
	ROM_LOAD("nmp5_lab_flash.bin", 0, 0x400000,
		CRC(d5e8a73e) SHA1(f5364a22beb80da798fc00d19bfac0a1ab6bb2be))
ROM_END

ROM_START( noki8290 )
	ROM_REGION16_BE(0x10000, "boot_rom", ROMREGION_ERASEFF)
	ROM_LOAD("nsb7_boot.bin", 0, 0x10000, NO_DUMP)
	ROM_REGION16_BE(0x40000, "dsp_program", ROMREGION_ERASEFF)
	ROM_LOAD("nsm3_rom6_program.be16", 0, 0x20000,
		CRC(f90ba19a) SHA1(d6b1f40eaa4b2c8a9f7adcb6cb5864d9cc1354fc))
	ROM_LOAD("nsm3_rom6_program_page1.be16", 0x20000, 0x20000,
		CRC(2770e68f) SHA1(51178fc69b3662a8a05291149832f04a1a2c6032))
	ROM_REGION16_BE(0x20000, "dsp_data", ROMREGION_ERASE00)
	ROM_LOAD("nsm3_rom6_data.be16", 0, 0x20000,
		CRC(bdb0b876) SHA1(845133638256ed1f07e014437fdee3ececc4508f))
	ROM_REGION16_BE(0x200000, "flash", ROMREGION_ERASEFF)
	ROM_LOAD("nsb7_lab_flash.bin", 0, 0x200000,
		CRC(e0b17c84) SHA1(e93b6cc6eb475dcd37f5c78266156d0a6d3625ef))
ROM_END

ROM_START( noki8855 )
	ROM_REGION16_BE(0x10000, "boot_rom", ROMREGION_ERASEFF)
	ROM_LOAD("nsm4_boot.bin", 0, 0x10000, NO_DUMP)
	ROM_REGION16_BE(0x40000, "dsp_program", ROMREGION_ERASEFF)
	ROM_LOAD("nsm3_rom6_program.be16", 0, 0x20000,
		CRC(f90ba19a) SHA1(d6b1f40eaa4b2c8a9f7adcb6cb5864d9cc1354fc))
	ROM_LOAD("nsm3_rom6_program_page1.be16", 0x20000, 0x20000,
		CRC(2770e68f) SHA1(51178fc69b3662a8a05291149832f04a1a2c6032))
	ROM_REGION16_BE(0x20000, "dsp_data", ROMREGION_ERASE00)
	ROM_LOAD("nsm3_rom6_data.be16", 0, 0x20000,
		CRC(bdb0b876) SHA1(845133638256ed1f07e014437fdee3ececc4508f))
	ROM_REGION16_BE(0x400000, "flash", ROMREGION_ERASEFF)
	ROM_LOAD("nsm4_lab_flash.bin", 0, 0x400000,
		CRC(7b554208) SHA1(d6d5def30d837266cdabb74f485b3d9d71df06c8))
ROM_END

ROM_START( noki8850 )
	ROM_REGION16_BE(0x10000, "boot_rom", ROMREGION_ERASEFF)
	ROM_LOAD("mad2_mask_rom.bin", 0, 0x10000, NO_DUMP)
	ROM_REGION16_BE(0x40000, "dsp_program", ROMREGION_ERASEFF)
	ROM_LOAD("nsm3_rom6_program.be16", 0, 0x20000,
		CRC(f90ba19a) SHA1(d6b1f40eaa4b2c8a9f7adcb6cb5864d9cc1354fc))
	ROM_LOAD("nsm3_rom6_program_page1.be16", 0x20000, 0x20000,
		CRC(2770e68f) SHA1(51178fc69b3662a8a05291149832f04a1a2c6032))
	ROM_REGION16_BE(0x20000, "dsp_data", ROMREGION_ERASE00)
	ROM_LOAD("nsm3_rom6_data.be16", 0, 0x20000,
		CRC(bdb0b876) SHA1(845133638256ed1f07e014437fdee3ececc4508f))
	ROM_REGION16_BE(0x200000, "flash", ROMREGION_ERASEFF)
	ROM_LOAD("nsm2_lab_flash.bin", 0, 0x200000,
		CRC(57e45591) SHA1(95a566352d1901c6f6df31a72d73b96b9cde6aff))
ROM_END

ROM_START( noki8890 )
	ROM_REGION16_BE(0x10000, "boot_rom", ROMREGION_ERASEFF)
	ROM_LOAD("mad2_mask_rom.bin", 0, 0x10000, NO_DUMP)
	ROM_REGION16_BE(0x40000, "dsp_program", ROMREGION_ERASEFF)
	ROM_LOAD("nsm3_rom6_program.be16", 0, 0x20000,
		CRC(f90ba19a) SHA1(d6b1f40eaa4b2c8a9f7adcb6cb5864d9cc1354fc))
	ROM_LOAD("nsm3_rom6_program_page1.be16", 0x20000, 0x20000,
		CRC(2770e68f) SHA1(51178fc69b3662a8a05291149832f04a1a2c6032))
	ROM_REGION16_BE(0x20000, "dsp_data", ROMREGION_ERASE00)
	ROM_LOAD("nsm3_rom6_data.be16", 0, 0x20000,
		CRC(bdb0b876) SHA1(845133638256ed1f07e014437fdee3ececc4508f))
	ROM_REGION16_BE(0x200000, "flash", ROMREGION_ERASEFF)
	ROM_LOAD("nsb6_lab_flash.bin", 0, 0x200000,
		CRC(6dc51995) SHA1(fbf609d6498de4f6b87d8be58e817c8edbb4da7d))
ROM_END

ROM_START( noki6250 )
	ROM_REGION16_BE(0x10000, "boot_rom", ROMREGION_ERASEFF)
	ROM_LOAD("mad2_mask_rom.bin", 0, 0x10000, NO_DUMP)
	ROM_REGION16_BE(0x40000, "dsp_program", ROMREGION_ERASEFF)
	ROM_LOAD("nsm3_rom6_program.be16", 0, 0x20000,
		CRC(f90ba19a) SHA1(d6b1f40eaa4b2c8a9f7adcb6cb5864d9cc1354fc))
	ROM_LOAD("nsm3_rom6_program_page1.be16", 0x20000, 0x20000,
		CRC(2770e68f) SHA1(51178fc69b3662a8a05291149832f04a1a2c6032))
	ROM_REGION16_BE(0x20000, "dsp_data", ROMREGION_ERASE00)
	ROM_LOAD("nsm3_rom6_data.be16", 0, 0x20000,
		CRC(bdb0b876) SHA1(845133638256ed1f07e014437fdee3ececc4508f))
	ROM_REGION16_BE(0x400000, "flash", ROMREGION_ERASEFF)
	ROM_LOAD("nhm3_lab_flash.bin", 0, 0x400000,
		CRC(ca1c7fcf) SHA1(abbb9b893c7e0973d57589818856b729f18c2a1e))
ROM_END

ROM_START( noki8210 )
	ROM_REGION16_BE(0x10000, "boot_rom", ROMREGION_ERASEFF)
	ROM_LOAD("mad2_mask_rom.bin", 0, 0x10000, NO_DUMP)
	ROM_REGION16_BE(0x40000, "dsp_program", ROMREGION_ERASEFF)
	ROM_LOAD("nsm3_rom6_program.be16", 0, 0x20000,
		CRC(f90ba19a) SHA1(d6b1f40eaa4b2c8a9f7adcb6cb5864d9cc1354fc))
	ROM_LOAD("nsm3_rom6_program_page1.be16", 0x20000, 0x20000,
		CRC(2770e68f) SHA1(51178fc69b3662a8a05291149832f04a1a2c6032))
	ROM_REGION16_BE(0x20000, "dsp_data", ROMREGION_ERASE00)
	ROM_LOAD("nsm3_rom6_data.be16", 0, 0x20000,
		CRC(bdb0b876) SHA1(845133638256ed1f07e014437fdee3ececc4508f))
	ROM_REGION16_BE(0x200000, "flash", ROMREGION_ERASEFF)
	ROM_LOAD("nsm3_lab_flash.bin", 0, 0x200000,
		CRC(5fc9b868) SHA1(a356ceaabe943c4a5a0631e41385b027d9ed84d3))
ROM_END

ROM_START( noki3410 )
	ROM_REGION16_BE(0x10000, "boot_rom", ROMREGION_ERASEFF)
	ROM_LOAD("nhm2_rom6_boot.bin", 0, 0x10000, NO_DUMP)
	ROM_REGION16_BE(0x40000, "dsp_program", ROMREGION_ERASEFF)
	ROM_LOAD("nsm3_rom6_program.be16", 0, 0x20000,
		CRC(f90ba19a) SHA1(d6b1f40eaa4b2c8a9f7adcb6cb5864d9cc1354fc))
	ROM_LOAD("nsm3_rom6_program_page1.be16", 0x20000, 0x20000,
		CRC(2770e68f) SHA1(51178fc69b3662a8a05291149832f04a1a2c6032))
	ROM_REGION16_BE(0x20000, "dsp_data", ROMREGION_ERASE00)
	ROM_LOAD("nsm3_rom6_data.be16", 0, 0x20000,
		CRC(bdb0b876) SHA1(845133638256ed1f07e014437fdee3ececc4508f))
	ROM_REGION16_BE(0x400000, "flash", ROMREGION_ERASEFF)
	ROM_LOAD("nhm2_lab_flash.bin", 0, 0x400000,
		CRC(f33a6e11) SHA1(6b0d56fd1e83ea99979b62c40f0e36598ceda9bb))
ROM_END

ROM_START( noki3310 )
	ROM_REGION16_BE(0x10000, "boot_rom", ROMREGION_ERASEFF)
	ROM_LOAD("nhm5_rom6_boot.bin", 0, 0x10000, NO_DUMP)
	ROM_REGION16_BE(0x40000, "dsp_program", ROMREGION_ERASEFF)
	ROM_LOAD("nsm3_rom6_program.be16", 0, 0x20000,
		CRC(f90ba19a) SHA1(d6b1f40eaa4b2c8a9f7adcb6cb5864d9cc1354fc))
	ROM_LOAD("nsm3_rom6_program_page1.be16", 0x20000, 0x20000,
		CRC(2770e68f) SHA1(51178fc69b3662a8a05291149832f04a1a2c6032))
	ROM_REGION16_BE(0x20000, "dsp_data", ROMREGION_ERASE00)
	ROM_LOAD("nsm3_rom6_data.be16", 0, 0x20000,
		CRC(bdb0b876) SHA1(845133638256ed1f07e014437fdee3ececc4508f))
	ROM_REGION16_BE(0x200000, "flash", ROMREGION_ERASEFF)
	ROM_LOAD("nhm5_lab_flash.bin", 0, 0x200000,
		CRC(dc0797af) SHA1(c1e9d123673d442fb99a7cd5cf8e89f75953ea98))
ROM_END

ROM_START( noki3330 )
	ROM_REGION16_BE(0x10000, "boot_rom", ROMREGION_ERASEFF)
	ROM_LOAD("nhm6_rom6_boot.bin", 0, 0x10000, NO_DUMP)
	ROM_REGION16_BE(0x40000, "dsp_program", ROMREGION_ERASEFF)
	ROM_LOAD("nsm3_rom6_program.be16", 0, 0x20000,
		CRC(f90ba19a) SHA1(d6b1f40eaa4b2c8a9f7adcb6cb5864d9cc1354fc))
	ROM_LOAD("nsm3_rom6_program_page1.be16", 0x20000, 0x20000,
		CRC(2770e68f) SHA1(51178fc69b3662a8a05291149832f04a1a2c6032))
	ROM_REGION16_BE(0x20000, "dsp_data", ROMREGION_ERASE00)
	ROM_LOAD("nsm3_rom6_data.be16", 0, 0x20000,
		CRC(bdb0b876) SHA1(845133638256ed1f07e014437fdee3ececc4508f))
	ROM_REGION16_BE(0x400000, "flash", ROMREGION_ERASEFF)
	ROM_LOAD("nhm6_lab_flash.bin", 0, 0x400000,
		CRC(ac5b5c22) SHA1(5ef140f5280a11a230ca5301e0f272da8a98fc25))
ROM_END

ROM_START( noki5210 )
	ROM_REGION16_BE(0x10000, "boot_rom", ROMREGION_ERASEFF)
	ROM_LOAD("nsm5_rom6_boot.bin", 0, 0x10000, NO_DUMP)
	ROM_REGION16_BE(0x40000, "dsp_program", ROMREGION_ERASEFF)
	ROM_LOAD("nsm3_rom6_program.be16", 0, 0x20000,
		CRC(f90ba19a) SHA1(d6b1f40eaa4b2c8a9f7adcb6cb5864d9cc1354fc))
	ROM_LOAD("nsm3_rom6_program_page1.be16", 0x20000, 0x20000,
		CRC(2770e68f) SHA1(51178fc69b3662a8a05291149832f04a1a2c6032))
	ROM_REGION16_BE(0x20000, "dsp_data", ROMREGION_ERASE00)
	ROM_LOAD("nsm3_rom6_data.be16", 0, 0x20000,
		CRC(bdb0b876) SHA1(845133638256ed1f07e014437fdee3ececc4508f))
	ROM_REGION16_BE(0x400000, "flash", ROMREGION_ERASEFF)
	ROM_LOAD("nsm5_lab_flash.bin", 0, 0x400000,
		CRC(1baeeac3) SHA1(84f11479b564b7f67f18a2ff65ea4f7ed66876e1))
ROM_END

ROM_START( noki6210 )
	ROM_REGION16_BE(0x10000, "boot_rom", ROMREGION_ERASEFF)
	ROM_LOAD("mad2_mask_rom.bin", 0, 0x10000, NO_DUMP)
	ROM_REGION16_BE(0x40000, "dsp_program", ROMREGION_ERASEFF)
	ROM_LOAD("nsm3_rom6_program.be16", 0, 0x20000,
		CRC(f90ba19a) SHA1(d6b1f40eaa4b2c8a9f7adcb6cb5864d9cc1354fc))
	ROM_LOAD("nsm3_rom6_program_page1.be16", 0x20000, 0x20000,
		CRC(2770e68f) SHA1(51178fc69b3662a8a05291149832f04a1a2c6032))
	ROM_REGION16_BE(0x20000, "dsp_data", ROMREGION_ERASE00)
	ROM_LOAD("nsm3_rom6_data.be16", 0, 0x20000,
		CRC(bdb0b876) SHA1(845133638256ed1f07e014437fdee3ececc4508f))
	ROM_REGION16_BE(0x400000, "flash", ROMREGION_ERASEFF)
	ROM_LOAD("npe3_lab_flash.bin", 0, 0x400000,
		CRC(bc7093e6) SHA1(0d76652ca7e2864fca7394a2f398febee02624b2))
ROM_END

#define rom_nsm3dap5 rom_nsm3dn6
#define rom_nhm9ap5 rom_nhm9n6
#define rom_nhm5ap5 rom_nhm5n6
#define rom_nhm6ap5 rom_nhm6n6
#define rom_nhm2ap5 rom_nhm2n6
#define rom_nsm5ap5 rom_nsm5n6
#define rom_nsb7ap5 rom_nsb7n6
#define rom_nsm4ap5 rom_nsm4n6
#define rom_nmp5ap5 rom_nmp5n6

ROM_START( nsb7mcu )
	ROM_REGION16_BE(0x10000, "boot_rom", ROMREGION_ERASEFF)
	ROM_LOAD("nsb7_boot.bin", 0, 0x10000, NO_DUMP)
	ROM_REGION16_BE(0x20000, "dsp", ROMREGION_ERASE00)
	ROM_LOAD("nsb7_dsp_prom.bin", 0, 0xc000, NO_DUMP)
	ROM_LOAD("nsb7_dsp_drom.bin", 0xc000, 0x4000, NO_DUMP)
	ROM_LOAD("nsb7_dsp_pdrom.bin", 0x10000, 0x1000, NO_DUMP)
	ROM_REGION16_BE(0x200000, "flash", ROMREGION_ERASEFF)
	ROM_LOAD("8290f522a.fls", 0, 0x1d0000, CRC(607499b2) SHA1(4dacc50f57fe295168a53d3e5855a81acf35ab96))
ROM_END

#define rom_nsb7stage rom_nsb7mcu
#define rom_nsb7hle rom_nsb7mcu

ROM_START( nsb7n6 )
	ROM_REGION16_BE(0x10000, "boot_rom", ROMREGION_ERASEFF)
	ROM_LOAD("nsb7_boot.bin", 0, 0x10000, NO_DUMP)
	ROM_REGION16_BE(0x40000, "dsp_program", ROMREGION_ERASEFF)
	ROM_LOAD("nsm3_rom6_program.be16", 0, 0x20000,
		CRC(f90ba19a) SHA1(d6b1f40eaa4b2c8a9f7adcb6cb5864d9cc1354fc))
	ROM_LOAD("nsm3_rom6_program_page1.be16", 0x20000, 0x20000,
		CRC(2770e68f) SHA1(51178fc69b3662a8a05291149832f04a1a2c6032))
	ROM_REGION16_BE(0x20000, "dsp_data", ROMREGION_ERASE00)
	ROM_LOAD("nsm3_rom6_data.be16", 0, 0x20000,
		CRC(bdb0b876) SHA1(845133638256ed1f07e014437fdee3ececc4508f))
	ROM_REGION16_BE(0x200000, "flash", ROMREGION_ERASEFF)
	ROM_LOAD("8290f522a.fls", 0, 0x1d0000, CRC(607499b2) SHA1(4dacc50f57fe295168a53d3e5855a81acf35ab96))
ROM_END

ROM_START( nsm2sdsp )
	DCT3_SHARED_MAD2_INTERNAL_ROMS

	ROM_REGION16_BE(0x200000, "flash", ROMREGION_ERASEFF )
	ROM_SYSTEM_BIOS(0, "531", "v5.31")  // C 08-03-2002
	ROMX_LOAD("8850v531.fls", 0x000000, 0x1d0000, CRC(8864fcb3) SHA1(9f966787403b68a09530680ad911302403eb1521), ROM_BIOS(0))
	ROM_LOAD("8850 virgin eeprom 003d0000.fls", 0x1d0000, 0x030000, CRC(4823f27e) SHA1(b09455302d98fbedf35072c9ecfd7721a04924b0))
ROM_END

ROM_START( nsm2stage )
	DCT3_SHARED_MAD2_INTERNAL_ROMS
	ROM_REGION16_BE(0x200000, "flash", ROMREGION_ERASEFF )
	ROM_LOAD("8850v531.fls", 0, 0x1d0000, CRC(8864fcb3) SHA1(9f966787403b68a09530680ad911302403eb1521))
	ROM_LOAD("8850 virgin eeprom 003d0000.fls", 0x1d0000, 0x030000, CRC(4823f27e) SHA1(b09455302d98fbedf35072c9ecfd7721a04924b0))
ROM_END

// Acquired NSM-3 ROM6 candidate with NSM-2's own MCU/PMM and uploads.
// A compatibility experiment, not identification of the fitted NSM-2 mask.
ROM_START( nsm2r6 )
	ROM_REGION16_BE(0x10000, "boot_rom", ROMREGION_ERASEFF)
	ROM_LOAD("mad2_mask_rom.bin", 0, 0x10000, NO_DUMP)
	ROM_REGION16_BE(0x40000, "dsp_program", ROMREGION_ERASEFF)
	ROM_LOAD("nsm3_rom6_program.be16", 0, 0x20000,
		CRC(f90ba19a) SHA1(d6b1f40eaa4b2c8a9f7adcb6cb5864d9cc1354fc))
	ROM_LOAD("nsm3_rom6_program_page1.be16", 0x20000, 0x20000,
		CRC(2770e68f) SHA1(51178fc69b3662a8a05291149832f04a1a2c6032))
	ROM_REGION16_BE(0x20000, "dsp_data", ROMREGION_ERASE00)
	ROM_LOAD("nsm3_rom6_data.be16", 0, 0x20000,
		CRC(bdb0b876) SHA1(845133638256ed1f07e014437fdee3ececc4508f))
	ROM_REGION16_BE(0x200000, "flash", ROMREGION_ERASEFF)
	ROM_LOAD("8850v531.fls", 0, 0x1d0000, CRC(8864fcb3) SHA1(9f966787403b68a09530680ad911302403eb1521))
	ROM_LOAD("8850 virgin eeprom 003d0000.fls", 0x1d0000, 0x030000, CRC(4823f27e) SHA1(b09455302d98fbedf35072c9ecfd7721a04924b0))
ROM_END

#define rom_nsm2ap5 rom_nsm2r6

ROM_START( nsm2hle )
	DCT3_SHARED_MAD2_INTERNAL_ROMS
	ROM_REGION16_BE(0x200000, "flash", ROMREGION_ERASEFF )
	ROM_LOAD("8850v531.fls", 0, 0x1d0000, CRC(8864fcb3) SHA1(9f966787403b68a09530680ad911302403eb1521))
	ROM_LOAD("8850 virgin eeprom 003d0000.fls", 0x1d0000, 0x030000, CRC(4823f27e) SHA1(b09455302d98fbedf35072c9ecfd7721a04924b0))
ROM_END

ROM_START( nsb6sdsp )
	DCT3_SHARED_MAD2_INTERNAL_ROMS

	ROM_REGION16_BE(0x200000, "flash", ROMREGION_ERASEFF )
	ROM_SYSTEM_BIOS(0, "1220", "v12.20")    // C 19-03-2001
	ROMX_LOAD("8890_12.20_ppmc.fls", 0x000000, 0x1d0000, CRC(77206f78) SHA1(a214a0d69760ecd8eeca0b9d82f95c94bdfe70ed), ROM_BIOS(0))
	ROM_LOAD("8890 virgin eeprom 003d0000.fls", 0x1d0000, 0x030000, CRC(1d8ef3b5) SHA1(cc0924cfd4c0ce796fca157c640fc3183c2b5f2c))
ROM_END

ROM_START( nsb6stage )
	DCT3_SHARED_MAD2_INTERNAL_ROMS
	ROM_REGION16_BE(0x200000, "flash", ROMREGION_ERASEFF )
	ROM_LOAD("8890_12.20_ppmc.fls", 0, 0x1d0000, CRC(77206f78) SHA1(a214a0d69760ecd8eeca0b9d82f95c94bdfe70ed))
	ROM_LOAD("8890 virgin eeprom 003d0000.fls", 0x1d0000, 0x030000, CRC(1d8ef3b5) SHA1(cc0924cfd4c0ce796fca157c640fc3183c2b5f2c))
ROM_END

ROM_START( nsb6hle )
	DCT3_SHARED_MAD2_INTERNAL_ROMS
	ROM_REGION16_BE(0x200000, "flash", ROMREGION_ERASEFF )
	ROM_LOAD("8890_12.20_ppmc.fls", 0, 0x1d0000, CRC(77206f78) SHA1(a214a0d69760ecd8eeca0b9d82f95c94bdfe70ed))
	ROM_LOAD("8890 virgin eeprom 003d0000.fls", 0x1d0000, 0x030000, CRC(1d8ef3b5) SHA1(cc0924cfd4c0ce796fca157c640fc3183c2b5f2c))
ROM_END

ROM_START( nhm3r6 )
	ROM_REGION16_BE(0x10000, "boot_rom", ROMREGION_ERASEFF)
	ROM_LOAD("mad2_mask_rom.bin", 0, 0x10000, NO_DUMP)
	ROM_REGION16_BE(0x40000, "dsp_program", ROMREGION_ERASEFF)
	ROM_LOAD("nsm3_rom6_program.be16", 0, 0x20000,
		CRC(f90ba19a) SHA1(d6b1f40eaa4b2c8a9f7adcb6cb5864d9cc1354fc))
	ROM_LOAD("nsm3_rom6_program_page1.be16", 0x20000, 0x20000,
		CRC(2770e68f) SHA1(51178fc69b3662a8a05291149832f04a1a2c6032))
	ROM_REGION16_BE(0x20000, "dsp_data", ROMREGION_ERASE00)
	ROM_LOAD("nsm3_rom6_data.be16", 0, 0x20000,
		CRC(bdb0b876) SHA1(845133638256ed1f07e014437fdee3ececc4508f))
	ROM_REGION16_BE(0x400000, "flash", ROMREGION_ERASEFF)
	ROM_LOAD("6250-503mcuppmc.fls", 0, 0x3a0000,
		CRC(8dffb91b) SHA1(95607ce39c383bda75f1e6aeae67a214b787b0a1))
	ROM_LOAD("6250 virgin eeprom 005fa000.fls", 0x3fa000, 0x6000,
		CRC(6087ce70) SHA1(57c29c8387caf864603d94a22bfb63ace427b7f9))
ROM_END

#define rom_nhm3ap5 rom_nhm3r6

ROM_START( nsb6r6 )
	ROM_REGION16_BE(0x10000, "boot_rom", ROMREGION_ERASEFF)
	ROM_LOAD("mad2_mask_rom.bin", 0, 0x10000, NO_DUMP)
	ROM_REGION16_BE(0x40000, "dsp_program", ROMREGION_ERASEFF)
	ROM_LOAD("nsm3_rom6_program.be16", 0, 0x20000,
		CRC(f90ba19a) SHA1(d6b1f40eaa4b2c8a9f7adcb6cb5864d9cc1354fc))
	ROM_LOAD("nsm3_rom6_program_page1.be16", 0x20000, 0x20000,
		CRC(2770e68f) SHA1(51178fc69b3662a8a05291149832f04a1a2c6032))
	ROM_REGION16_BE(0x20000, "dsp_data", ROMREGION_ERASE00)
	ROM_LOAD("nsm3_rom6_data.be16", 0, 0x20000,
		CRC(bdb0b876) SHA1(845133638256ed1f07e014437fdee3ececc4508f))
	ROM_REGION16_BE(0x200000, "flash", ROMREGION_ERASEFF )
	ROM_LOAD("8890_12.20_ppmc.fls", 0, 0x1d0000, CRC(77206f78) SHA1(a214a0d69760ecd8eeca0b9d82f95c94bdfe70ed))
	ROM_LOAD("8890 virgin eeprom 003d0000.fls", 0x1d0000, 0x030000, CRC(1d8ef3b5) SHA1(cc0924cfd4c0ce796fca157c640fc3183c2b5f2c))
ROM_END

#define rom_nsb6ap5 rom_nsb6r6

#define rom_nse1pcm rom_nse1nc
#define rom_nse1obs rom_nse1nc
#define rom_nse1ad0 rom_nse1nc
#define rom_nse1adc rom_nse1nc
#define rom_nse1afs rom_nse1nc
#define rom_nse1cp9 rom_nse1nc
#define rom_nse1sp9 rom_nse1nc
#define rom_nse1tp5 rom_nse1nc
#define rom_nse1ap5 rom_nse1nc
#define rom_nse2ap5 rom_nse2r4t
#define rom_nsk1ap5 rom_nsk1r4t
#define rom_nsk3ap5 rom_nsk3r4t
#define rom_nsb3ap5 rom_nsb3r4t
#define rom_nsb1ap5 rom_nsb1r4t
#define rom_nsm1ap5 rom_nsm1r4t
#define rom_nsm1pcm rom_nsm1r4t
#define rom_nam2c3 rom_noki2100
#define rom_nse1bit rom_nse1nc
#define rom_nse1pin rom_nse1nc
#define rom_nse1pipe rom_nse1nc
#define rom_nse1plg rom_nse1nc

} // namespace nokia_dct3

using namespace nokia_dct3;

//    YEAR  NAME      PARENT  COMPAT  MACHINE   INPUT     CLASS           INIT        COMPANY  FULLNAME      FLAGS
SYST( 1999, noki3210, 0,      0,      noki3210, noki3210, nokia_dct3_state, empty_init, "Nokia", "Nokia 3210", 0 )
SYST( 2003, noki2100, 0,      0,      noki2100, noki2100, nokia_dct3_state, empty_init, "Nokia", "Nokia 2100 (NAM-2 candidate)", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2026, nam2c3, noki2100, 0, nam2c3, noki2100, nokia_dct3_state, empty_init, "Research", "NAM-2 Intel C3 flash configuration (fitted part unproved)", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 1998, noki5110, 0,      0,      nse1ap5, nse1_lab, dct3_rf_adc_fixture_state, empty_init, "Nokia", "Nokia 5110 (NSE-1, ROM4 DSP, laboratory cell)", MACHINE_NOT_WORKING )
SYST( 1998, nse1nc, noki5110, 0, noki5110, noki5110, nokia_dct3_state, empty_init, "Research", "NSE-1 ROM4 without a cell or laboratory records", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2001, noki5110i, 0, 0, nse2ap5, nse2_lab, dct3_rf_adc_fixture_state, empty_init, "Nokia", "Nokia 5110i (NSE-2 v5.53 on NSE-1 ROM4 DSP, laboratory cell)", MACHINE_NOT_WORKING )
SYST( 2001, nse2mcu, noki5110i, 0, noki5110i, noki5110, nokia_dct3_state, empty_init, "Research", "Nokia 5110i (NSE-2 v5.53 research)", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2001, nse2r4t, noki5110i, 0, nse2r4t, noki5110, nokia_dct3_state, empty_init, "Research", "NSE-2 with NSE-1 ROM4 compatibility input (unproved fitted mask)", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2001, nse2ap5, noki5110i, 0, nse2ap5, nse2_raw_bts, dct3_rf_adc_fixture_state, empty_init, "Research", "NSE-2 on NSE-1 ROM4 with the laboratory BTS (unproved fitted mask)", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2001, nse2r4v, noki5110i, 0, nse2r4v, nse2r4v, nokia_dct3_state, empty_init, "Research", "NSE-2 ROM4 nominal VBATT experiment (unmeasured board)", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 1998, noki5190, 0, 0, nsb1ap5, nsb1_lab, dct3_rf_adc_fixture_state, empty_init, "Nokia", "Nokia 5190 (NSB-1 v6.71 on NSE-1 ROM4 DSP, laboratory cell)", MACHINE_NOT_WORKING )
SYST( 1998, nsb1mcu, noki5190, 0, noki5190, noki5110, nokia_dct3_state, empty_init, "Research", "5190 own MCU research fixture (no DSP completion)", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 1998, noki6190, 0, 0, nsb3ap5, nsb3_lab, dct3_rf_adc_fixture_state, empty_init, "Nokia", "Nokia 6190 (NSB-3 v6.13 on NSE-1 ROM4 DSP, laboratory cell)", MACHINE_NOT_WORKING )
SYST( 1998, nsb3mcu, noki6190, 0, noki6190, noki5210, nokia_dct3_state, empty_init, "Research", "6190 MCU research fixture (no DSP completion)", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2026, nsb3r4t, noki6190, 0, nsb3r4t, nsb3r4t, nokia_dct3_state, empty_init, "Research", "NSB-3 with NSE-1 ROM4 compatibility input (unproved fitted mask)", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2026, nsb3ap5, noki6190, 0, nsb3ap5, nsb3_raw_bts, dct3_rf_adc_fixture_state, empty_init, "Research", "NSB-3 on NSE-1 ROM4 with the laboratory BTS (unproved fitted mask)", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 1998, nsb1r4t, noki5190, 0, nsb1r4t, nsb1r4t, nokia_dct3_state, empty_init, "Research", "NSB-1 with NSE-1 ROM4 compatibility input (unproved fitted mask)", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2026, nsb1ap5, noki5190, 0, nsb1ap5, nsb1_raw_bts, dct3_rf_adc_fixture_state, empty_init, "Research", "NSB-1 on NSE-1 ROM4 with the laboratory BTS (unproved fitted mask)", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 1998, noki5130, 0, 0, nsk1ap5, nsk1_lab, dct3_rf_adc_fixture_state, empty_init, "Nokia", "Nokia 5130 (NSK-1 v5.61 on NSE-1 ROM4 DSP, laboratory cell)", MACHINE_NOT_WORKING )
SYST( 1998, nsk1r4t, noki5130, 0, nsk1r4t, nsk1r4t, nokia_dct3_state, empty_init, "Research", "NSK-1 with NSE-1 ROM4 compatibility input (unproved fitted mask)", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 1998, nsk1ap5, noki5130, 0, nsk1ap5, nsk1_raw_bts, dct3_rf_adc_fixture_state, empty_init, "Research", "NSK-1 on NSE-1 ROM4 with the laboratory BTS (unproved fitted mask)", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 1998, noki6130, 0, 0, nsk3ap5, nsk3_lab, dct3_rf_adc_fixture_state, empty_init, "Nokia", "Nokia 6130 (NSK-3 v5.61 on NSE-1 ROM4 DSP, laboratory cell)", MACHINE_NOT_WORKING )
SYST( 1998, nsk3mcu, noki6130, 0, noki6130, noki5110, nokia_dct3_state, empty_init, "Research", "6130 own MCU research fixture (no DSP completion)", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 1998, nsk3r4t, noki6130, 0, nsk3r4t, nsk3r4t, nokia_dct3_state, empty_init, "Research", "NSK-3 with NSE-1 ROM4 compatibility input (unproved fitted mask)", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 1998, nsk3ap5, noki6130, 0, nsk3ap5, nsk3_raw_bts, dct3_rf_adc_fixture_state, empty_init, "Research", "NSK-3 on NSE-1 ROM4 with the laboratory BTS (unproved fitted mask)", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2026, nse1pcm, noki5110, 0, nse1pcm, nse1hs, dct3_pcm_fixture_state, empty_init, "Research", "NSE-1 external 8 kHz PCM frame fixture (not product clock wiring)", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2026, nse1obs, noki5110, 0, nse1obs, noki5110, dct3_pcm_fixture_state, empty_init, "Research", "NSE-1 production composition with passive execution observation", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2026, nse1ad0, noki5110, 0, nse1ad0, noki5110, dct3_rf_adc_fixture_state, empty_init, "Research", "NSE-1 ROM4 silent ADC/MFI lab transport control", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2026, nse1adc, noki5110, 0, nse1adc, noki5110, dct3_rf_adc_fixture_state, empty_init, "Research", "NSE-1 ROM4 continuous-tone ADC/MFI lab experiment", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2026, nse1afs, noki5110, 0, nse1afs, noki5110, dct3_rf_adc_fixture_state, empty_init, "Research", "NSE-1 ROM4 FCCH and coded SCH ADC experiment", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2026, nse1cp9, noki5110, 0, nse1cp9, noki5110, dct3_rf_adc_fixture_state, empty_init, "Research", "NSE-1 ROM4 FCCH/SCH ADC experiment with port-9 capture start", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2026, nse1sp9, noki5110, 0, nse1sp9, noki5110, dct3_rf_adc_fixture_state, empty_init, "Research", "NSE-1 ROM4 FCCH/SCH/full-SI ADC experiment with port-9 capture start", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2026, nse1tp5, noki5110, 0, nse1tp5, noki5110, dct3_rf_adc_fixture_state, empty_init, "Research", "NSE-1 ROM4 full-SI ADC experiment with port-5 transmit release", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2026, nse1ap5, noki5110, 0, nse1ap5, nse1_raw_bts, dct3_rf_adc_fixture_state, empty_init, "Research", "NSE-1 ROM4 raw AGCH candidate", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2026, nse1bit, noki5110, 0, nse1bit, nse1hs, dct3_pcm_fixture_state, empty_init, "Research", "NSE-1 external 1 MHz PCM wire fixture (not product clock wiring)", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2026, nse1pin, noki5110, 0, nse1pin, nse1hs, dct3_pcm_fixture_state, empty_init, "Research", "NSE-1 clocked boot-loopback fixture (not product clock wiring)", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2026, nse1pipe, noki5110, 0, nse1pipe, noki5110, nse1_pipeline_fixture_state, empty_init, "Research", "NSE-1 staged DSP frontend integration probe", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2026, nse1plg, noki5110, 0, nse1plg, noki5110, nse1_pipeline_fixture_state, empty_init, "Research", "NSE-1 staged DSP with legacy SWWSR comparison fixture", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 1997, noki6110, 0,      0,      noki6110, noki6110, nokia_dct3_state, empty_init, "Nokia", "Nokia 6110 (NSE-3)", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 1999, noki7110, 0,      0,      noki7110, noki7110, nokia_dct3_state, empty_init, "Nokia", "Nokia 7110", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 1998, noki6150, 0, 0, nsm1ap5, nsm1_lab, dct3_rf_adc_fixture_state, empty_init, "Nokia", "Nokia 6150 (NSM-1 v5.23 on NSE-1 ROM4 DSP, laboratory cell)", MACHINE_NOT_WORKING )
SYST( 1998, nsm1r4t, noki6150, 0, nsm1r4t, nsm1r4t, nokia_dct3_state, empty_init, "Research", "NSM-1 with NSE-1 ROM4 (compatibility fixture, not fitted mask)", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2026, nsm1ap5, noki6150, 0, nsm1ap5, nsm1_raw_bts, dct3_rf_adc_fixture_state, empty_init, "Research", "NSM-1 on NSE-1 ROM4 with the laboratory BTS (unproved fitted mask)", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2026, nsm1pcm, noki6150, 0, nsm1pcm, nsm1r4t, dct3_pcm_fixture_state, empty_init, "Research", "NSM-1 external 8 kHz PCM frame fixture (not product clock wiring)", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 1998, nse6stage, 0,       0,    nse6stage, nsm1r4t, nokia_dct3_state, empty_init, "Nokia", "8810 NSE-6 (erased EEPROM, disabled DSP exchange research fixture)", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 1998, nse6r4t, 0,         0,    nse6r4t, nsm1r4t, nokia_dct3_state, empty_init, "Nokia", "8810 NSE-6 with NSE-1 ROM4 (compatibility fixture, not fitted mask)", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 1999, nse5r4t,  noki7110, 0,    nse5r4t,  noki7110, nokia_dct3_state, empty_init, "Nokia", "NSE-5 with NSE-1 ROM4 (compatibility fixture, not fitted mask)", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 1999, noki8210, 0,      0,      nsm3ap5, nsm3_lab, dct3_rf_adc_fixture_state, empty_init, "Nokia", "Nokia 8210 (NSM-3 v5.31 on acquired 8210 ROM6 DSP, laboratory cell)", MACHINE_NOT_WORKING )
SYST( 1999, nsm3sdsp, noki8210, 0, noki8210, noki3310, nokia_dct3_state, empty_init, "Research", "8210 simulated-DSP research fixture (former normal composition)", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 1999, nsm3stage, noki8210, 0, nsm3stage, noki3310, nokia_dct3_state, empty_init, "Nokia", "8210 product-local staged DSP (research fixture)", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 1999, nsm3r6, noki8210, 0, nsm3r6, noki8210, nokia_dct3_state, empty_init, "Nokia", "8210 acquired ROM6 native DSP (research fixture)", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
#define rom_nsm3adc rom_nsm3r6
#define rom_nsm3ad0 rom_nsm3r6
#define rom_nsm3afb rom_nsm3r6
#define rom_nsm3afs rom_nsm3r6
#define rom_nsm3ap5 rom_nsm3r6
SYST( 1999, nsm3adc, noki8210, 0, nsm3adc, noki8210, dct3_rf_adc_fixture_state, empty_init, "Nokia", "8210 ROM6 ADC tone experiment", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 1999, nsm3ad0, noki8210, 0, nsm3ad0, noki8210, dct3_rf_adc_fixture_state, empty_init, "Nokia", "8210 ROM6 ADC silence experiment", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 1999, nsm3afb, noki8210, 0, nsm3afb, noki8210, dct3_rf_adc_fixture_state, empty_init, "Nokia", "8210 ROM6 finite FCCH ADC experiment", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 1999, nsm3afs, noki8210, 0, nsm3afs, noki8210, dct3_rf_adc_fixture_state, empty_init, "Nokia", "8210 ROM6 FCCH and coded SCH ADC experiment", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 1999, nsm3ap5, noki8210, 0, nsm3ap5, nsm3_raw_bts, dct3_rf_adc_fixture_state, empty_init, "Nokia", "8210 ROM6 raw AGCH candidate", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 1999, nsm3hle, noki8210, 0, nsm3hle, noki8210, nokia_dct3_state, empty_init, "Nokia", "8210 native uploads with runtime HLE (research fixture)", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2000, noki8290, 0,      0,      nsb7ap5, nsb7_lab, dct3_rf_adc_fixture_state, empty_init, "Nokia", "Nokia 8290 (NSB-7 v5.22 on 8210 ROM6 DSP, laboratory cell)", MACHINE_NOT_WORKING )
SYST( 2000, nsb7mcu, noki8290, 0, noki8290, noki8290, nokia_dct3_state, empty_init, "Research", "8290 MCU research fixture (no DSP completion)", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2000, nsb7stage, noki8290, 0, nsb7stage, noki8290, nokia_dct3_state, empty_init, "Research", "NSB-7 own identity-6 staged uploads (resident DSP undumped)", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2000, nsb7n6, noki8290, 0, nsb7n6, noki8290, nokia_dct3_state, empty_init, "Nokia", "8290 acquired ROM6 compatibility trial (research fixture)", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2000, nsb7ap5, noki8290, 0, nsb7ap5, nsb7_raw_bts, dct3_rf_adc_fixture_state, empty_init, "Nokia", "8290 acquired ROM6 raw AGCH candidate", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2000, nsb7hle, noki8290, 0, nsb7hle, noki8290, nokia_dct3_state, empty_init, "Research", "NSB-7 own uploads with runtime transport HLE", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 1999, noki8850, 0,      0,      nsm2ap5, nsm2_lab, dct3_rf_adc_fixture_state, empty_init, "Nokia", "Nokia 8850 (NSM-2 v5.31 on 8210 ROM6 DSP, laboratory cell)", MACHINE_NOT_WORKING )
SYST( 1999, nsm2sdsp, noki8850, 0, noki8850, noki8850, nokia_dct3_state, empty_init, "Research", "8850 simulated-DSP research fixture (former normal composition)", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 1999, nsm2stage, noki8850, 0, nsm2stage, noki8850, nokia_dct3_state, empty_init, "Nokia", "8850 product-local staged DSP (research fixture)", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 1999, nsm2r6, noki8850, 0, nsm2r6, noki8850, nokia_dct3_state, empty_init, "Nokia", "8850 acquired ROM6 compatibility trial (research fixture)", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 1999, nsm2ap5, noki8850, 0, nsm2ap5, nsm2_raw_bts, dct3_rf_adc_fixture_state, empty_init, "Nokia", "8850 acquired ROM6 raw AGCH candidate", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 1999, nsm2hle, noki8850, 0, nsm2hle, noki8850, nokia_dct3_state, empty_init, "Nokia", "8850 native uploads with runtime DSP HLE (research fixture)", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2000, noki3310, 0,      0,      nhm5ap5, nhm5_lab, dct3_rf_adc_fixture_state, empty_init, "Nokia", "Nokia 3310 (NHM-5 v6.39 on 8210 ROM6 DSP, laboratory cell)", MACHINE_NOT_WORKING )
SYST( 2000, nhm5sdsp, noki3310, 0, noki3310, noki3310, nokia_dct3_state, empty_init, "Research", "3310 simulated-DSP research fixture (former normal composition)", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2000, nhm5n6, noki3310, 0, nhm5n6, noki3310, nokia_dct3_state, empty_init, "Nokia", "3310 acquired ROM6 compatibility trial (research fixture)", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2000, nhm5ap5, noki3310, 0, nhm5ap5, nhm5_raw_bts, dct3_rf_adc_fixture_state, empty_init, "Nokia", "3310 acquired ROM6 raw AGCH candidate", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2002, noki3610, 0,      0,      noki3610, noki3310, nokia_dct3_state, empty_init, "Nokia", "Nokia 3610 (NAM-1 bring-up)", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2000, noki6210, 0,      0,      npe3ap5, npe3_lab, dct3_rf_adc_fixture_state, empty_init, "Nokia", "Nokia 6210 (NPE-3 v5.56 on 8210 ROM6 DSP at reference clock, laboratory cell)", MACHINE_NOT_WORKING )
SYST( 2000, npe3sdsp, noki6210, 0, noki6210, noki6210, nokia_dct3_state, empty_init, "Research", "6210 simulated-DSP research fixture (former normal composition)", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2000, npe3stage, noki6210, 0, npe3stage, noki6210, nokia_dct3_state, empty_init, "Nokia", "6210 product-local staged DSP (research fixture)", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2000, npe3r6, noki6210, 0, npe3r6, noki6210, nokia_dct3_state, empty_init, "Nokia", "6210 acquired ROM6 compatibility trial (research fixture)", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2000, npe3ref, noki6210, 0, npe3ref, noki6210, nokia_dct3_state, empty_init, "Nokia", "6210 acquired ROM6 at reference DSP clock (research experiment)", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2000, npe3afs, noki6210, 0, npe3afs, noki6210, dct3_rf_adc_fixture_state, empty_init, "Nokia", "6210 reference-clock FCCH/SCH ADC experiment", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2000, npe3ad0, noki6210, 0, npe3ad0, noki6210, dct3_rf_adc_fixture_state, empty_init, "Nokia", "6210 reference-clock silent ADC control", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2000, npe3cp9, noki6210, 0, npe3cp9, noki6210, dct3_rf_adc_fixture_state, empty_init, "Nokia", "6210 reference-clock P09-start coded ADC candidate", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2000, npe3zp9, noki6210, 0, npe3zp9, noki6210, dct3_rf_adc_fixture_state, empty_init, "Nokia", "6210 reference-clock P09-start zero ADC control", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2000, npe3bp9, noki6210, 0, npe3bp9, noki6210, dct3_rf_adc_fixture_state, empty_init, "Nokia", "6210 reference-clock P09-start raw BCCH candidate", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2000, npe3sp9, noki6210, 0, npe3sp9, noki6210, dct3_rf_adc_fixture_state, empty_init, "Nokia", "6210 reference-clock P09-start full SI broadcast candidate", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2000, npe3tp5, noki6210, 0, npe3tp5, noki6210, dct3_rf_adc_fixture_state, empty_init, "Nokia", "6210 reference-clock P05 transmit-release candidate", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2000, npe3ap5, noki6210, 0, npe3ap5, npe3_raw_bts, dct3_rf_adc_fixture_state, empty_init, "Nokia", "6210 reference-clock raw AGCH candidate", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2000, npe3hle, noki6210, 0, npe3hle, noki6210, nokia_dct3_state, empty_init, "Nokia", "6210 native uploads with runtime HLE (research fixture)", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2000, npe3mbus, noki6210, 0, npe3mbus, noki6210, nokia_dct3_state, empty_init, "Nokia", "6210 clocked MBUS and sleep (research fixture)", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2000, noki6250, 0,      0,      nhm3ap5, nhm3_lab, dct3_rf_adc_fixture_state, empty_init, "Nokia", "Nokia 6250 (NHM-3 v5.03 on 8210 ROM6 DSP, laboratory cell)", MACHINE_NOT_WORKING )
SYST( 2000, nhm3sdsp, noki6250, 0, noki6250, noki6250, nokia_dct3_state, empty_init, "Research", "6250 simulated-DSP research fixture (former normal composition)", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2000, nhm3stage, noki6250, 0, nhm3stage, noki6250, nokia_dct3_state, empty_init, "Nokia", "6250 product-local staged DSP (research fixture)", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2000, nhm3hle, noki6250, 0, nhm3hle, noki6250, nokia_dct3_state, empty_init, "Nokia", "6250 native uploads with runtime DSP HLE (research fixture)", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2000, nhm3r6, noki6250, 0, nhm3r6, noki6250, nokia_dct3_state, empty_init, "Nokia", "6250 acquired ROM6 compatibility trial (research fixture)", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2000, nhm3ap5, noki6250, 0, nhm3ap5, nhm3_raw_bts, dct3_rf_adc_fixture_state, empty_init, "Nokia", "6250 acquired ROM6 raw AGCH candidate", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2000, noki8250, 0,      0,      nsm3dap5, nsm3d_lab, dct3_rf_adc_fixture_state, empty_init, "Nokia", "Nokia 8250 (v5.02 on 8210 ROM6 DSP, laboratory cell)", MACHINE_NOT_WORKING )
SYST( 2000, nsm3dmcu, noki8250, 0,   noki8xxx, noki3310, nokia_dct3_state, empty_init, "Research", "8250 MCU research fixture (verifier boundary)", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2000, nsm3dr6, noki8250, 0,    nsm3dr6, noki3310, nokia_dct3_state, empty_init, "Nokia", "NSM-3D staged DSP with declared ROM6 input (research fixture)", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
// Own NSM-3D v5.02 decoder table 335a08 is the 8210's 33ee78 byte for byte.
SYST( 2000, nsm3dn6, noki8250, 0,    nsm3dn6, noki8210, nokia_dct3_state, empty_init, "Nokia", "8250 acquired ROM6 compatibility trial (research fixture)", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2000, nsm3dap5, noki8250, 0,   nsm3dap5, nsm3_raw_bts, dct3_rf_adc_fixture_state, empty_init, "Nokia", "8250 acquired ROM6 raw AGCH candidate", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2001, nhm9ap5, noki3350, 0,   nhm9ap5, nhm9_raw_bts, dct3_rf_adc_fixture_state, empty_init, "Nokia", "3350 acquired ROM6 raw AGCH candidate", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2000, nsm3dhle, noki8250, 0,   nsm3dhle, noki3310, nokia_dct3_state, empty_init, "Nokia", "NSM-3D native uploads with runtime DSP HLE (research fixture)", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2000, noki8890, 0,      0,      nsb6ap5, nsb6_lab, dct3_rf_adc_fixture_state, empty_init, "Nokia", "Nokia 8890 (NSB-6 v12.20 on 8210 ROM6 DSP, laboratory cell)", MACHINE_NOT_WORKING )
SYST( 2000, nsb6sdsp, noki8890, 0, noki8xxx, noki3310, nokia_dct3_state, empty_init, "Research", "8890 simulated-DSP research fixture (former normal composition)", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2000, nsb6stage, noki8890, 0, nsb6stage, noki3310, nokia_dct3_state, empty_init, "Nokia", "8890 native uploaded DSP research fixture", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2000, nsb6hle, noki8890, 0, nsb6hle, noki8890, nokia_dct3_state, empty_init, "Nokia", "8890 native uploads with runtime transport HLE (research fixture)", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2000, nsb6r6, noki8890, 0, nsb6r6, noki8890, nokia_dct3_state, empty_init, "Nokia", "8890 acquired ROM6 compatibility trial (research fixture)", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2000, nsb6ap5, noki8890, 0, nsb6ap5, nsb6_raw_bts, dct3_rf_adc_fixture_state, empty_init, "Nokia", "8890 acquired ROM6 raw AGCH candidate", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2001, noki3330, 0,      0,      nhm6ap5, nhm6_lab, dct3_rf_adc_fixture_state, empty_init, "Nokia", "Nokia 3330 (NHM-6 v4.50 on 8210 ROM6 DSP, laboratory cell)", MACHINE_NOT_WORKING )
SYST( 2001, nhm6sdsp, noki3330, 0, noki3330, noki3310, nokia_dct3_state, empty_init, "Research", "3330 simulated-DSP research fixture (former normal composition)", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2001, nhm6n6, noki3330, 0, nhm6n6, noki3310, nokia_dct3_state, empty_init, "Nokia", "3330 acquired ROM6 compatibility trial (research fixture)", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2001, nhm6ap5, noki3330, 0, nhm6ap5, nhm5_raw_bts, dct3_rf_adc_fixture_state, empty_init, "Nokia", "3330 acquired ROM6 raw AGCH candidate", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2001, noki3350, 0,      0,      nhm9ap5, nhm9_lab, dct3_rf_adc_fixture_state, empty_init, "Nokia", "Nokia 3350 (NHM-9 v5.30 on 8210 ROM6 DSP, laboratory cell)", MACHINE_NOT_WORKING )
SYST( 2001, nhm9mcu, noki3350, 0, noki3350, noki3350, nokia_dct3_state, empty_init, "Research", "3350 MCU research fixture (no DSP completion)", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2001, nhm9stage, noki3350, 0, nhm9stage, noki3350, nokia_dct3_state, empty_init, "Nokia", "3350 own uploaded DSP research fixture", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2001, nhm9n6, noki3350, 0, nhm9n6, noki3350, nokia_dct3_state, empty_init, "Nokia", "3350 acquired ROM6 compatibility trial (research fixture)", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
// Host positions match own logical table; 5210 physical legends are not NSM-4 evidence.
SYST( 2002, noki8855, 0, 0, nsm4ap5, nsm4_lab, dct3_rf_adc_fixture_state, empty_init, "Nokia", "Nokia 8855 (NSM-4 v5.18 on 8210 ROM6 DSP, laboratory cell)", MACHINE_NOT_WORKING )
SYST( 2002, nsm4mcu, noki8855, 0, noki8855, noki5210, nokia_dct3_state, empty_init, "Research", "8855 MCU research fixture (no DSP completion)", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2002, nsm4stage, noki8855, 0, nsm4stage, noki5210, nokia_dct3_state, empty_init, "Nokia", "8855 own uploaded DSP research fixture", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2002, nsm4n6, noki8855, 0, nsm4n6, noki8210, nokia_dct3_state, empty_init, "Nokia", "8855 acquired ROM6 compatibility trial (research fixture)", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2002, nsm4ap5, noki8855, 0, nsm4ap5, nsm4_raw_bts, dct3_rf_adc_fixture_state, empty_init, "Nokia", "8855 acquired ROM6 raw AGCH candidate", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2002, noki3410, 0,      0,      nhm2ap5, nhm2_lab, dct3_rf_adc_fixture_state, empty_init, "Nokia", "Nokia 3410 (NHM-2 v5.46E on 8210 ROM6 DSP, laboratory cell)", MACHINE_NOT_WORKING )
SYST( 2002, nhm2sdsp, noki3410, 0, noki3410, noki3410, nokia_dct3_state, empty_init, "Research", "3410 simulated-DSP research fixture (former normal composition)", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2002, nhm2n6, noki3410, 0, nhm2n6, noki3410, nokia_dct3_state, empty_init, "Nokia", "3410 acquired ROM6 compatibility trial (research fixture)", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2002, nhm2ap5, noki3410, 0, nhm2ap5, nhm2_raw_bts, dct3_rf_adc_fixture_state, empty_init, "Nokia", "3410 acquired ROM6 raw AGCH candidate", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2002, noki5210, 0,      0,      nsm5ap5, nsm5_lab, dct3_rf_adc_fixture_state, empty_init, "Nokia", "Nokia 5210 (NSM-5 v5.40 on 8210 ROM6 DSP, laboratory cell)", MACHINE_NOT_WORKING )
SYST( 2002, nsm5sdsp, noki5210, 0, noki5210, noki5210, nokia_dct3_state, empty_init, "Research", "5210 simulated-DSP research fixture (former normal composition)", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2002, nsm5n6, noki5210, 0, nsm5n6, noki5210, nokia_dct3_state, empty_init, "Nokia", "5210 acquired ROM6 compatibility trial (research fixture)", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2002, nsm5ap5, noki5210, 0, nsm5ap5, nsm5_raw_bts, dct3_rf_adc_fixture_state, empty_init, "Nokia", "5210 acquired ROM6 raw AGCH candidate", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2001, noki5510, 0, 0, nmp5ap5, nmp5_lab, dct3_rf_adc_fixture_state, empty_init, "Nokia", "Nokia 5510 (NPM-5 v3.53 on 8210 ROM6 DSP, laboratory cell)", MACHINE_NOT_WORKING )
SYST( 2001, nmp5stage, noki5510, 0, nmp5stage, nmp5stage, nokia_dct3_state, empty_init, "Nokia", "5510 own-upload bootstrap (research fixture)", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2001, nmp5hle, noki5510, 0, nmp5hle, nmp5stage, nokia_dct3_state, empty_init, "Nokia", "5510 native uploads with runtime HLE (research fixture)", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2001, nmp5n6, noki5510, 0, nmp5n6, nmp5n6, nokia_dct3_state, empty_init, "Nokia", "5510 acquired ROM6 compatibility trial (research fixture)", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
SYST( 2001, nmp5ap5, noki5510, 0, nmp5ap5, nmp5_raw_bts, dct3_rf_adc_fixture_state, empty_init, "Nokia", "5510 acquired ROM6 raw AGCH candidate", MACHINE_NO_SOUND | MACHINE_NOT_WORKING )
