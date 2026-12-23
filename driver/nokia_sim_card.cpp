// license:BSD-3-Clause
// copyright-holders:Sandro Ronco, Gaz

#include "emu.h"
#include "emuopts.h"
#include "nokia_sim_card.h"

#define LOG_SIM (1U << 0)
#define VERBOSE (LOG_SIM)
#include "logmacro.h"

#include <algorithm>

DEFINE_DEVICE_TYPE(NOKIA_SIM_CARD, nokia_sim_card_device, "nokia_sim_card", "Nokia DCT3 SIM card")

nokia_sim_card_device::nokia_sim_card_device(
		const machine_config &mconfig, const char *tag, device_t *owner, u32 clock) :
	device_t(mconfig, NOKIA_SIM_CARD, tag, owner, clock),
	device_nvram_interface(mconfig, *this),
	m_response_cb(*this)
{
}

void nokia_sim_card_device::device_start()
{
	m_trace = machine().options().verbose();
	m_toolkit_timer = timer_alloc(
			FUNC(nokia_sim_card_device::toolkit_command_ready), this);
	// MAME reports a failed load without resetting the device's NVRAM.
	nvram_default();
	save_item(NAME(m_cphs_aoc));
	save_item(NAME(m_cached_location));
	save_item(NAME(m_atr));
	save_item(NAME(m_atr_len));
	save_item(NAME(m_tx));
	save_item(NAME(m_tx_len));
	save_item(NAME(m_tx_expected));
	save_item(NAME(m_pts_pending));
	save_item(NAME(m_ins));
	save_item(NAME(m_p1));
	save_item(NAME(m_p2));
	save_item(NAME(m_p3));
	save_item(NAME(m_selected_file));
	save_item(NAME(m_selected_df));
	save_item(NAME(m_record_pointer));
	save_item(NAME(m_receiving_body));
	save_item(NAME(m_pending_response));
	save_item(NAME(m_pending_response_len));
	save_item(NAME(m_fcp_pending));
	save_item(NAME(m_terminal_profile_received));
	save_item(NAME(m_proactive_pending));
	save_item(NAME(m_proactive_fetched));
	save_item(NAME(m_proactive_command));
	save_item(NAME(m_proactive_command_number));
	save_item(NAME(m_menu_selection));
	save_item(NAME(m_adn));
	save_item(NAME(m_fdn));
	save_item(NAME(m_fdn_present));
	save_item(NAME(m_adn_valid));
	save_item(NAME(m_adn_access_when_invalid));
	save_item(NAME(m_imsi_valid));
	save_item(NAME(m_loci_valid));
	save_item(NAME(m_fdn_session_invalidated));
	save_item(NAME(m_extended_storage));
	save_item(NAME(m_loci));
	save_item(NAME(m_kc));
	save_item(NAME(m_bcch));
	save_item(NAME(m_sms));
	save_item(NAME(m_smsp));
	save_item(NAME(m_acm));
	save_item(NAME(m_acm_max));
	save_item(NAME(m_puct));
	save_item(NAME(m_preferred_plmn));
	save_item(NAME(m_forbidden_plmn));
	save_item(NAME(m_smss));
	save_item(NAME(m_chv));
	save_item(NAME(m_unblock_chv));
	save_item(NAME(m_chv_attempts));
	save_item(NAME(m_unblock_attempts));
	save_item(NAME(m_chv1_enabled));
	save_item(NAME(m_chv_verified));
}

void nokia_sim_card_device::reset_session_state()
{
	m_tx_len = m_tx_expected = 0;
	m_pts_pending = true;
	m_selected_file = 0x3f00;
	m_selected_df = 0x3f00;
	m_record_pointer = 0;
	m_receiving_body = false;
	m_pending_response_len = 0;
	// GSM 11.11 9.2.18 permits GET RESPONSE as the first command after
	// activation because MF is implicitly selected.
	m_fcp_pending = true;
	m_terminal_profile_received = false;
	m_proactive_pending = false;
	m_proactive_fetched = false;
	m_proactive_command = 0;
	m_proactive_command_number = 0;
	m_menu_selection = 0;
	if (m_toolkit_timer)
		m_toolkit_timer->adjust(attotime::never);
	m_chv_verified[0] = m_chv_verified[1] = false;
	m_imsi_valid = m_loci_valid = true;
	m_fdn_session_invalidated = false;
}

void nokia_sim_card_device::device_reset()
{
	reset_session_state();
	// Reset additionally discards the command header. Activation does not: a
	// card reactivated mid-command leaves the header for the transport to
	// finish reading, so this stays outside the shared helper.
	m_ins = 0;
	m_p1 = m_p2 = m_p3 = 0;
}

void nokia_sim_card_device::nvram_default()
{
	initialize_fdn_files();
	std::fill(std::begin(m_adn), std::end(m_adn), 0xff);
	std::fill(std::begin(m_kc), std::end(m_kc), 0xff);
	m_kc[8] = 0x07; // no valid ciphering key sequence
	std::fill(std::begin(m_loci), std::end(m_loci), 0xff);
	m_loci[10] = 0x01; // location not updated
	std::fill(std::begin(m_bcch), std::end(m_bcch), 0xff);
	initialize_sms_files();
	initialize_plmn_files();
	initialize_chv();
	std::fill(std::begin(m_smss), std::end(m_smss), 0xff);
	std::fill(std::begin(m_acm), std::end(m_acm), 0x00);
	// GSM 11.11: zero ACMmax means no subscriber call-charge limit.
	std::fill(std::begin(m_acm_max), std::end(m_acm_max), m_cphs_aoc ? 0x00 : 0xff);
	std::fill(std::begin(m_puct), std::end(m_puct), 0xff);
	if (m_cphs_aoc)
	{
		const u8 puct[] = { 'G', 'B', 'P', 0x00, 0x00 };
		std::copy(std::begin(puct), std::end(puct), m_puct);
	}
	if (m_cached_location)
	{
		std::copy(m_subscriber.home_location.plmn.begin(),
				m_subscriber.home_location.plmn.end(), m_loci + 4);
		m_loci[7] = m_subscriber.home_location.lac >> 8;
		m_loci[8] = m_subscriber.home_location.lac;
		m_loci[9] = 0x00;
		m_loci[10] = 0x01;
		std::fill(std::begin(m_bcch), std::end(m_bcch), 0x00);
		m_bcch[15] = 0x01;
	}
}

bool nokia_sim_card_device::nvram_read(util::read_stream &file)
{
	constexpr size_t files = sizeof(m_adn) + sizeof(m_loci) + sizeof(m_kc) + sizeof(m_bcch);
	constexpr size_t sms = files + sizeof(m_sms) + sizeof(m_smsp);
	constexpr size_t security = sms + sizeof(m_chv) + sizeof(m_unblock_chv) +
			sizeof(m_chv_attempts) + sizeof(m_unblock_attempts) + 1;
	constexpr size_t acm = security + sizeof(m_acm);
	constexpr size_t plmn = acm + sizeof(m_preferred_plmn) + sizeof(m_forbidden_plmn);
	constexpr size_t smss = plmn + sizeof(m_smss);
	constexpr size_t current = smss + sizeof(m_acm_max) + sizeof(m_puct);
	constexpr size_t extended = current + 8 + sizeof(m_fdn);
	std::array<u8, extended + 1> staged;
	auto const [err, actual] = util::read(file, staged.data(), staged.size());
	if (err || (actual != files && actual != sms && actual != security && actual != acm && actual != plmn && actual != smss && actual != current && actual != extended))
		return false;
	if (actual >= security && staged[security - 1] > 1)
		return false;
	if (actual == extended &&
			(staged[current] != 'F' || staged[current + 1] != 'D' ||
			 staged[current + 2] != 'N' || staged[current + 3] != 1 ||
			 staged[current + 4] > 1 || staged[current + 5] > 1 ||
			 staged[current + 6] > 1 || staged[current + 7] != 0))
		return false;
	// Complete supported records make the RAM-backed parser infallible; no
	// device fields are touched while validating lengths or retained flags.
	auto const input = util::ram_read(staged.data(), actual);
	return input && nvram_read_record(*input);
}

bool nokia_sim_card_device::nvram_read_record(util::read_stream &file)
{
	initialize_fdn_files();
	// Legacy records omit the appended PLMN lists; keep profile-owned defaults.
	initialize_plmn_files();
	// Legacy cards start at TP-MR FF; the capacity-exceeded flag is unset.
	std::fill(std::begin(m_smss), std::end(m_smss), 0xff);
	auto const [err, actual] = util::read(file, m_adn, sizeof(m_adn));
	if (err || actual != sizeof(m_adn))
		return false;
	auto const [loci_err, loci_actual] = util::read(file, m_loci, sizeof(m_loci));
	auto const [kc_err, kc_actual] = util::read(file, m_kc, sizeof(m_kc));
	auto const [bcch_err, bcch_actual] = util::read(file, m_bcch, sizeof(m_bcch));
	if (loci_err || loci_actual != sizeof(m_loci) || kc_err || kc_actual != sizeof(m_kc) ||
			bcch_err || bcch_actual != sizeof(m_bcch))
		return false;
	auto const [sms_err, sms_actual] = util::read(file, m_sms, sizeof(m_sms));
	if (!sms_err && sms_actual == 0)
	{
		// Preserve compatibility with card NVRAM created before SMS storage was
		// admitted; initialize only the newly appended files.
		initialize_sms_files();
		initialize_chv();
		std::fill(std::begin(m_acm), std::end(m_acm), 0x00);
		return true;
	}
	if (sms_err || sms_actual != sizeof(m_sms))
		return false;
	auto const [smsp_err, smsp_actual] = util::read(
			file, m_smsp, sizeof(m_smsp));
	if (smsp_err || smsp_actual != sizeof(m_smsp))
		return false;
	auto const [chv_err, chv_actual] = util::read(file, m_chv, sizeof(m_chv));
	if (!chv_err && chv_actual == 0)
	{
		// Preserve cards created before persistent CHV state was admitted.
		initialize_chv();
		std::fill(std::begin(m_acm), std::end(m_acm), 0x00);
		return true;
	}
	if (chv_err || chv_actual != sizeof(m_chv))
		return false;
	auto const [unblock_err, unblock_actual] = util::read(
			file, m_unblock_chv, sizeof(m_unblock_chv));
	auto const [attempts_err, attempts_actual] = util::read(
			file, m_chv_attempts, sizeof(m_chv_attempts));
	auto const [unblock_attempts_err, unblock_attempts_actual] = util::read(
			file, m_unblock_attempts, sizeof(m_unblock_attempts));
	u8 enabled;
	auto const [enabled_err, enabled_actual] = util::read(file, &enabled, 1);
	if (unblock_err || unblock_actual != sizeof(m_unblock_chv) ||
			attempts_err || attempts_actual != sizeof(m_chv_attempts) ||
			unblock_attempts_err || unblock_attempts_actual != sizeof(m_unblock_attempts) ||
			enabled_err || enabled_actual != 1)
		return false;
	m_chv1_enabled = enabled != 0;
	auto const [acm_err, acm_actual] = util::read(file, m_acm, sizeof(m_acm));
	if (!acm_err && acm_actual == 0)
	{
		// Preserve cards created before persistent advice-of-charge state was
		// admitted; initialize only the append-only EF_ACM payload.
		std::fill(std::begin(m_acm), std::end(m_acm), 0x00);
		return true;
	}
	if (acm_err || acm_actual != sizeof(m_acm))
		return false;
	auto const [preferred_err, preferred_actual] = util::read(file, m_preferred_plmn, sizeof(m_preferred_plmn));
	if (!preferred_err && preferred_actual == 0)
		return true;
	if (preferred_err || preferred_actual != sizeof(m_preferred_plmn))
		return false;
	auto const [forbidden_err, forbidden_actual] = util::read(file, m_forbidden_plmn, sizeof(m_forbidden_plmn));
	if (forbidden_err || forbidden_actual != sizeof(m_forbidden_plmn))
		return false;
	auto const [smss_err, smss_actual] = util::read(file, m_smss, sizeof(m_smss));
	if (!smss_err && smss_actual == 0)
		return true;
	if (smss_err || smss_actual != sizeof(m_smss))
		return false;
	auto const [max_err, max_actual] = util::read(file, m_acm_max, sizeof(m_acm_max));
	if (!max_err && max_actual == 0)
		return true;
	auto const [puct_err, puct_actual] = util::read(file, m_puct, sizeof(m_puct));
	if (max_err || max_actual != sizeof(m_acm_max) || puct_err || puct_actual != sizeof(m_puct))
		return false;
	u8 extension[8];
	auto const [extension_err, extension_actual] = util::read(file, extension, sizeof(extension));
	if (!extension_err && extension_actual == 0)
		return true;
	if (extension_err || extension_actual != sizeof(extension))
		return false;
	m_extended_storage = true;
	m_fdn_present = extension[4] != 0;
	m_adn_valid = extension[5] != 0;
	m_adn_access_when_invalid = extension[6] != 0;
	auto const [fdn_err, fdn_actual] = util::read(file, m_fdn, sizeof(m_fdn));
	return !fdn_err && fdn_actual == sizeof(m_fdn);
}

bool nokia_sim_card_device::nvram_write(util::write_stream &file)
{
	auto const [err, actual] = util::write(file, m_adn, sizeof(m_adn));
	if (err || actual != sizeof(m_adn))
		return false;
	auto const [loci_err, loci_actual] = util::write(file, m_loci, sizeof(m_loci));
	auto const [kc_err, kc_actual] = util::write(file, m_kc, sizeof(m_kc));
	auto const [bcch_err, bcch_actual] = util::write(file, m_bcch, sizeof(m_bcch));
	auto const [sms_err, sms_actual] = util::write(file, m_sms, sizeof(m_sms));
	auto const [smsp_err, smsp_actual] = util::write(
			file, m_smsp, sizeof(m_smsp));
	auto const [chv_err, chv_actual] = util::write(file, m_chv, sizeof(m_chv));
	auto const [unblock_err, unblock_actual] = util::write(
			file, m_unblock_chv, sizeof(m_unblock_chv));
	auto const [attempts_err, attempts_actual] = util::write(
			file, m_chv_attempts, sizeof(m_chv_attempts));
	auto const [unblock_attempts_err, unblock_attempts_actual] = util::write(
			file, m_unblock_attempts, sizeof(m_unblock_attempts));
	const u8 enabled = m_chv1_enabled ? 1 : 0;
	auto const [enabled_err, enabled_actual] = util::write(file, &enabled, 1);
	auto const [acm_err, acm_actual] = util::write(file, m_acm, sizeof(m_acm));
	auto const [preferred_err, preferred_actual] = util::write(file, m_preferred_plmn, sizeof(m_preferred_plmn));
	auto const [forbidden_err, forbidden_actual] = util::write(file, m_forbidden_plmn, sizeof(m_forbidden_plmn));
	auto const [smss_err, smss_actual] = util::write(file, m_smss, sizeof(m_smss));
	auto const [max_err, max_actual] = util::write(file, m_acm_max, sizeof(m_acm_max));
	auto const [puct_err, puct_actual] = util::write(file, m_puct, sizeof(m_puct));
	if (m_extended_storage)
	{
		const u8 extension[] = { 'F', 'D', 'N', 1, u8(m_fdn_present), u8(m_adn_valid), u8(m_adn_access_when_invalid), 0 };
		auto const [extension_err, extension_actual] = util::write(file, extension, sizeof(extension));
		auto const [fdn_err, fdn_actual] = util::write(file, m_fdn, sizeof(m_fdn));
		if (extension_err || extension_actual != sizeof(extension) || fdn_err || fdn_actual != sizeof(m_fdn))
			return false;
	}
	return !loci_err && loci_actual == sizeof(m_loci) && !kc_err && kc_actual == sizeof(m_kc) &&
			!bcch_err && bcch_actual == sizeof(m_bcch) &&
			!sms_err && sms_actual == sizeof(m_sms) &&
			!smsp_err && smsp_actual == sizeof(m_smsp) &&
			!chv_err && chv_actual == sizeof(m_chv) &&
			!unblock_err && unblock_actual == sizeof(m_unblock_chv) &&
			!attempts_err && attempts_actual == sizeof(m_chv_attempts) &&
			!unblock_attempts_err && unblock_attempts_actual == sizeof(m_unblock_attempts) &&
			!enabled_err && enabled_actual == 1 &&
			!acm_err && acm_actual == sizeof(m_acm) &&
			!preferred_err && preferred_actual == sizeof(m_preferred_plmn) &&
			!forbidden_err && forbidden_actual == sizeof(m_forbidden_plmn) &&
			!smss_err && smss_actual == sizeof(m_smss) &&
			!max_err && max_actual == sizeof(m_acm_max) &&
			!puct_err && puct_actual == sizeof(m_puct);
}

void nokia_sim_card_device::initialize_fdn_files()
{
	std::fill(std::begin(m_fdn), std::end(m_fdn), 0xff);
	m_fdn_present = false;
	m_adn_valid = true;
	m_adn_access_when_invalid = false;
	m_extended_storage = false;
}

void nokia_sim_card_device::initialize_plmn_files()
{
	std::fill(std::begin(m_preferred_plmn), std::end(m_preferred_plmn), 0xff);
	std::copy(m_subscriber.preferred_plmn.begin(), m_subscriber.preferred_plmn.end(), m_preferred_plmn);
	std::fill(std::begin(m_forbidden_plmn), std::end(m_forbidden_plmn), 0xff);
	if (m_forbidden_test_plmn)
	{
		m_forbidden_plmn[0] = 0x13;
		m_forbidden_plmn[1] = 0x00;
		m_forbidden_plmn[2] = 0x62;
	}
}

void nokia_sim_card_device::initialize_sms_files()
{
	std::fill(std::begin(m_sms), std::end(m_sms), 0xff);
	for (unsigned record = 0; record < sms_record_count; ++record)
		m_sms[record * sms_record_length] = 0x00;

	std::fill(std::begin(m_smsp), std::end(m_smsp), 0xff);
	// GSM 11.11 EF_SMSP: only the service-centre address is present in record
	// one. Parameter indicators mark destination/PID/DCS/validity absent.
	m_smsp[16] = 0xfd;
	const u8 service_centre[] = {
		0x06, 0x91, 0x21, 0x43, 0x65, 0x87, 0x09
	};
	std::copy(std::begin(service_centre), std::end(service_centre),
			std::begin(m_smsp) + 29);
}

void nokia_sim_card_device::initialize_chv()
{
	static constexpr u8 chv1[8] = { '1', '2', '3', '4', 0xff, 0xff, 0xff, 0xff };
	static constexpr u8 chv2[8] = { '5', '6', '7', '8', 0xff, 0xff, 0xff, 0xff };
	static constexpr u8 unblock1[8] = { '1', '2', '3', '4', '5', '6', '7', '8' };
	static constexpr u8 unblock2[8] = { '8', '7', '6', '5', '4', '3', '2', '1' };
	std::copy(std::begin(chv1), std::end(chv1), std::begin(m_chv[0]));
	std::copy(std::begin(chv2), std::end(chv2), std::begin(m_chv[1]));
	std::copy(std::begin(unblock1), std::end(unblock1), std::begin(m_unblock_chv[0]));
	std::copy(std::begin(unblock2), std::end(unblock2), std::begin(m_unblock_chv[1]));
	m_chv_attempts[0] = m_chv_attempts[1] = 3;
	m_unblock_attempts[0] = m_unblock_attempts[1] = 10;
	m_chv1_enabled = false;
	m_chv_verified[0] = m_chv_verified[1] = false;
}

void nokia_sim_card_device::set_atr(const u8 *data, unsigned length)
{
	m_atr_len = std::min<unsigned>(length, std::size(m_atr));
	std::copy_n(data, m_atr_len, m_atr);
}

void nokia_sim_card_device::activate()
{
	reset_session_state();
	LOGMASKED(LOG_SIM, "SIM lifecycle event=activate verified=%u/%u\n",
			m_chv_verified[0], m_chv_verified[1]);
	emit_response(m_atr, m_atr_len);
}

void nokia_sim_card_device::deactivate()
{
	LOGMASKED(LOG_SIM, "SIM lifecycle event=deactivate verified_before=%u/%u\n",
			m_chv_verified[0], m_chv_verified[1]);
	reset_session_state();
	LOGMASKED(LOG_SIM, "SIM lifecycle event=inactive verified=%u/%u\n",
			m_chv_verified[0], m_chv_verified[1]);
}

const nokia_sim_card_device::file_descriptor *
nokia_sim_card_device::selected_file_for(access_shape shape)
{
	const file_descriptor *const file = find_file(m_selected_file);
	if (!file || file->structure == file_structure::directory)
	{
		queue_status(0x94, 0x00);
		return nullptr;
	}
	const bool matches = file && (
			shape == access_shape::transparent ?
				file->structure == file_structure::transparent :
			shape == access_shape::cyclic ?
				file->structure == file_structure::cyclic :
				(file->structure == file_structure::linear_fixed ||
					file->structure == file_structure::cyclic));
	if (!matches)
	{
		queue_status(0x94, 0x08);
		return nullptr;
	}
	return file;
}

bool nokia_sim_card_device::read_permitted(const file_descriptor &file)
{
	if (!file_valid(file.fid) && !(file.fid == 0x6f3a && m_adn_access_when_invalid))
	{
		queue_status(0x98, 0x10);
		return false;
	}
	if (condition_satisfied(file.read_condition()))
		return true;
	queue_status(0x98, 0x04);
	return false;
}

bool nokia_sim_card_device::write_permitted(const file_descriptor &file)
{
	if (!file_valid(file.fid) && !(file.fid == 0x6f3a && m_adn_access_when_invalid))
	{
		queue_status(0x98, 0x10);
		return false;
	}
	if (access_allowed(file))
		return true;
	queue_status(0x98, 0x04);
	return false;
}

u8 *nokia_sim_card_device::writable_body(const file_descriptor &file)
{
	u8 *const data = mutable_file_data(file.fid);
	if (!data)
		queue_status(0x98, 0x04);
	return data;
}

bool nokia_sim_card_device::resolve_record(
		const file_descriptor &file, unsigned &record)
{
	// GSM 11.11 8.5/8.6: only cyclic EFs wrap; P1=0/P2=4 means current.
	const unsigned records = file.size / file.record_length;
	const u8 mode = m_p2;
	const bool cyclic = file.structure == file_structure::cyclic;
	record = m_record_pointer;
	if (mode == 0x04)
		record = m_p1 ? m_p1 : record;
	else if (mode == 0x02)
		record = cyclic && record == records ? 1 : record + 1;
	else if (mode == 0x03)
		record = record == 0 || (cyclic && record == 1) ? records : record - 1;
	else
	{
		queue_status(0x6b, 0x00);
		return false;
	}
	if (record == 0 || record > records)
	{
		queue_status(0x94, 0x02);
		return false;
	}
	// The caller commits relative addressing only after the operation succeeds.
	// Absolute/current access must not replace the previous record pointer.
	return true;
}

bool nokia_sim_card_device::chv_ready(unsigned index)
{
	// A disabled CHV1 is reported as a condition-of-use failure rather than as
	// a mismatch, so it must be tested before the comparison and must not
	// consume a retry.
	if (index == 0 && !m_chv1_enabled)
	{
		queue_status(0x98, 0x08);
		return false;
	}
	if (!chv_matches(index, m_tx))
	{
		chv_failure(index);
		return false;
	}
	return true;
}

void nokia_sim_card_device::emit_response(const u8 *data, unsigned length)
{
	for (unsigned i = 0; i < length; i++)
		m_response_cb(data[i]);
}

void nokia_sim_card_device::rx_w(u8 data)
{

	if (m_tx_len < std::size(m_tx))
		m_tx[m_tx_len++] = data;

	if (m_receiving_body)
	{
		if (m_tx_len >= m_tx_expected)
			finish_body();
		return;
	}

	if (m_tx_len == 1)
	{
		if (data == 0xff && m_pts_pending)
			m_tx_expected = 0; // PTS0 supplies the optional-byte presence bits.
		else
		{
			m_pts_pending = false;
			m_tx_expected = 5;
		}
	}
	if (m_tx_len == 2 && m_tx[0] == 0xff && m_pts_pending)
		m_tx_expected = 3 + BIT(data, 4) + BIT(data, 5) + BIT(data, 6);
	if (m_tx_expected && m_tx_len >= m_tx_expected)
		finish_header();
}

void nokia_sim_card_device::finish_header()
{
	if (m_tx[0] == 0xff && m_pts_pending)
	{
		u8 checksum = 0;
		for (unsigned i = 0; i < m_tx_len; ++i)
			checksum ^= m_tx[i];
		// GSM 11.11 5.8.2/5.8.3: this card supports T=0/default speed.
		// Consume the complete PTS frame before replying. Invalid check bytes,
		// other protocols and reserved PTS2/3 fields get no successful echo.
		if (checksum == 0 && (m_tx[1] & 0xef) == 0)
		{
			if (BIT(m_tx[1], 4) && m_tx[2] == 0x11)
				emit_response(m_tx, m_tx_len);
			else
			{
				// Unsupported F/D values negotiate the default, never a baud
				// change that the controller cannot represent yet.
				static constexpr u8 defaults[] = { 0xff, 0x00, 0xff };
				emit_response(defaults, std::size(defaults));
			}
			m_pts_pending = false;
		}
		m_tx_len = m_tx_expected = 0;
		return;
	}

	m_ins = m_tx[1];
	m_p1 = m_tx[2];
	m_p2 = m_tx[3];
	m_p3 = m_tx[4];
	if (m_ins != 0xc0)
	{
		m_pending_response_len = 0;
		m_fcp_pending = false;
	}
	if (m_trace)
		LOGMASKED(LOG_SIM, "sim_device: header cla=%02x ins=%02x p1=%02x p2=%02x p3=%02x selected=%04x t=%.8f\n",
				m_tx[0], m_ins, m_p1, m_p2, m_p3, m_selected_file,
				machine().time().as_double());
	if (m_tx[0] != 0xa0)
	{
		m_pending_response_len = 0;
		m_fcp_pending = false;
		m_tx_len = m_tx_expected = 0;
		m_receiving_body = false;
		queue_status(0x6e, 0x00);
		return;
	}
	// SELECT, STATUS and GET RESPONSE reserve P1/P2; SELECT has a two-byte file ID.
	const bool fixed_parameters = m_ins == 0xa4 || m_ins == 0xf2 || m_ins == 0xc0;
	const bool bad_parameters = fixed_parameters && (m_p1 != 0 || m_p2 != 0);
	const bool bad_select_length = m_ins == 0xa4 && m_p3 != 2;
	if (bad_parameters || bad_select_length)
	{
		m_pending_response_len = 0;
		m_fcp_pending = false;
		m_tx_len = m_tx_expected = 0;
		m_receiving_body = false;
		queue_status(bad_parameters ? 0x6b : 0x67, 0x00);
		return;
	}
	if (m_ins == 0x10 || m_ins == 0x14 ||
			m_ins == 0xc2 ||
			m_ins == 0x20 || m_ins == 0x24 || m_ins == 0x26 ||
			m_ins == 0x28 || m_ins == 0x2c || m_ins == 0x88 || m_ins == 0xa4 || m_ins == 0xa2 ||
			m_ins == 0x32 || m_ins == 0xd6 || m_ins == 0xdc)
	{
		const u8 procedure = m_ins;
		m_tx_len = 0;
		// GSM T=0 reserves zero as 256 only for outgoing data, not incoming bodies.
		m_tx_expected = m_p3;
		m_receiving_body = true;
		if (!m_tx_expected)
		{
			finish_body();
			return;
		}
		emit_response(&procedure, 1);
		return;
	}

	if (m_ins == 0x04 || m_ins == 0x44)
		change_file_validity();
	else if (m_ins == 0x12)
		queue_proactive_command(m_p3 ? m_p3 : 256);
	else if (m_ins == 0xc0 && m_pending_response_len != 0)
		queue_pending_response(m_p3 ? m_p3 : 256);
	else if (m_ins == 0xc0 && m_fcp_pending)
	{
		queue_fcp(m_selected_file, m_p3 ? m_p3 : 256);
		m_fcp_pending = false;
	}
	else if (m_ins == 0xf2)
		queue_fcp(m_selected_file, m_p3 ? m_p3 : 256);
	else if (m_ins == 0xc0)
		queue_status(0x6f, 0x00); // Broken command/response adjacency (GSM 11.11 9.2.18).
	else if (m_ins == 0xb0)
		queue_read_binary(m_p3 ? m_p3 : 256);
	else if (m_ins == 0xb2)
		queue_read_record(m_p3 ? m_p3 : 256);
	else
		queue_status(0x6d, 0x00);
	m_tx_len = m_tx_expected = 0;
}

void nokia_sim_card_device::finish_body()
{
	const u16 requested_file = m_tx_len >= 2 ? u16(m_tx[0] << 8) | m_tx[1] : 0;
	const file_descriptor *requested = find_file(requested_file);
	const bool select_ok = m_ins != 0xa4 || (m_tx_len == 2 && is_known_file(requested_file) &&
		(requested_file == 0x3f00 || requested->parent == canonical_df(m_selected_df) ||
		 is_directory(requested_file)));
	if (m_ins == 0xa4 && select_ok)
	{
		// GSM 11.11 10.2.7: an enabled FDN card invalidates both identity
		// files once per session, no later than selection of either file.
		if (m_fdn_present && !m_adn_valid && !m_fdn_session_invalidated &&
				(requested_file == 0x6f07 || requested_file == 0x6f7e))
		{
			m_imsi_valid = m_loci_valid = false;
			m_fdn_session_invalidated = true;
		}
		m_selected_file = requested_file;
		if (is_directory(requested_file))
			m_selected_df = requested_file;
		m_record_pointer = requested && requested->structure == file_structure::cyclic ? 1 : 0;
	}
	if (m_trace)
	{
		if (m_ins == 0xa4)
			LOGMASKED(LOG_SIM, "sim_device: body ins=%02x length=%u requested=%04x selected=%04x result=%s t=%.8f\n",
					m_ins, m_tx_len, requested_file, m_selected_file, select_ok ? "ok" : "not-found",
					machine().time().as_double());
		else
			LOGMASKED(LOG_SIM, "sim_device: body ins=%02x length=%u selected=%04x t=%.8f\n",
					m_ins, m_tx_len, m_selected_file, machine().time().as_double());
		if (m_ins == 0x14)
		{
			LOGMASKED(LOG_SIM, "sim_device: terminal-response data=");
			for (unsigned index = 0; index < m_tx_len; ++index)
				LOGMASKED(LOG_SIM, "%02x", m_tx[index]);
			LOGMASKED(LOG_SIM, "\n");
		}
	}
	if (m_ins == 0xa2)
	{
		seek_record();
		m_tx_len = m_tx_expected = 0;
		m_receiving_body = false;
		return;
	}
	if (m_ins == 0xdc)
	{
		update_record();
		m_tx_len = m_tx_expected = 0;
		m_receiving_body = false;
		return;
	}
	if (m_ins == 0x10)
	{
		accept_terminal_profile();
		m_tx_len = m_tx_expected = 0;
		m_receiving_body = false;
		return;
	}
	if (m_ins == 0x14)
	{
		accept_terminal_response();
		m_tx_len = m_tx_expected = 0;
		m_receiving_body = false;
		return;
	}
	if (m_ins == 0xc2)
	{
		accept_envelope();
		m_tx_len = m_tx_expected = 0;
		m_receiving_body = false;
		return;
	}
	if (m_ins == 0x32)
	{
		increase_record();
		m_tx_len = m_tx_expected = 0;
		m_receiving_body = false;
		return;
	}
	if (m_ins == 0x88)
	{
		run_gsm_algorithm();
		m_tx_len = m_tx_expected = 0;
		m_receiving_body = false;
		return;
	}
	if (m_ins == 0x20 || m_ins == 0x24 || m_ins == 0x26 ||
			m_ins == 0x28 || m_ins == 0x2c)
	{
		process_chv();
		m_tx_len = m_tx_expected = 0;
		m_receiving_body = false;
		return;
	}
	if (m_ins == 0xd6)
	{
		update_binary();
		m_tx_len = m_tx_expected = 0;
		m_receiving_body = false;
		return;
	}
	m_tx_len = m_tx_expected = 0;
	m_receiving_body = false;
	if (m_ins == 0xa4)
	{
		if (!select_ok)
			queue_status(0x94, 0x04); // GSM 11.11: file ID not found
		else
		{
			const bool df = is_directory(m_selected_file);
			m_fcp_pending = true;
			queue_status(0x9f, df ? 22 : 15);
		}
	}
	else
		queue_status(0x90, 0x00);
}

void nokia_sim_card_device::accept_terminal_profile()
{
	if (m_toolkit_profile == toolkit_profile::none || m_p1 != 0 || m_p2 != 0 || m_tx_len == 0)
	{
		queue_status(0x6d, 0x00);
		return;
	}

	// REFRESH qualifier 00 makes this firmware download a new terminal profile
	// before returning the command's TERMINAL RESPONSE. That re-profiling does
	// not cancel the command which caused it, so preserve the outstanding
	// details until its delayed completion arrives.
	const bool refresh_completion_pending =
			m_proactive_fetched && m_proactive_command == 0x01;
	m_terminal_profile_received = true;
	if (!refresh_completion_pending)
	{
		m_proactive_pending = false;
		m_proactive_fetched = false;
		m_proactive_command = 0x21;
		m_proactive_command_number = 1;
	}
	// This laboratory SIM application issues its one command after startup,
	// rather than racing the handset's boot-time UI construction. Application
	// policy owns this delay; the ME still discovers it only through a later
	// GSM 11.14 status word on the ordinary SIM transport.
	if (!refresh_completion_pending)
		m_toolkit_timer->adjust(attotime::from_seconds(8));
	// TERMINAL PROFILE itself completes normally. Once the ME has accepted
	// that completion and armed its SAT latch, a subsequent command response
	// advertises the pending proactive command with 91xx.
	queue_status(0x90, 0x00);
}

TIMER_CALLBACK_MEMBER(nokia_sim_card_device::toolkit_command_ready)
{
	if (m_toolkit_profile == toolkit_profile::none || !m_terminal_profile_received ||
			m_proactive_fetched)
		return;
	// REFRESH completion clears the old command. Publish a complete new
	// application command before advertising its length in 91xx.
	m_proactive_command = 0x21;
	m_proactive_command_number = 1;
	m_proactive_pending = true;
	LOGMASKED(LOG_SIM, "sim_device: proactive DISPLAY TEXT ready t=%.8f\n",
			machine().time().as_double());
}

void nokia_sim_card_device::queue_proactive_command(unsigned requested)
{
	// GSM 11.14 proactive DISPLAY TEXT: command details, SIM-to-display
	// identities, then an 8-bit text string. Qualifier bit 7 asks the ME to
	// wait for user clearance, making dismissal observable through its normal
	// keypad and TERMINAL RESPONSE paths.
	static constexpr u8 display_text[] = {
		0xd0, 0x14,
		0x81, 0x03, 0x01, 0x21, 0x80,
		0x82, 0x02, 0x81, 0x02,
		0x8d, 0x09, 0x04, 'D', 'C', 'T', '3', ' ', 'S', 'A', 'T'
	};
	static constexpr u8 get_inkey[] = {
		0xd0, 0x13,
		0x81, 0x03, 0x02, 0x22, 0x00,
		0x82, 0x02, 0x81, 0x82,
		0x8d, 0x08, 0x04, 'P', 'r', 'e', 's', 's', ' ', '5'
	};
	static constexpr u8 get_input[] = {
		0xd0, 0x18,
		0x81, 0x03, 0x03, 0x23, 0x00,
		0x82, 0x02, 0x81, 0x82,
		0x8d, 0x09, 0x04, 'E', 'n', 't', 'e', 'r', ' ', '4', '2',
		0x91, 0x02, 0x01, 0x02
	};
	static constexpr u8 setup_menu[] = {
		0xd0, 0x26,
		0x81, 0x03, 0x04, 0x25, 0x00,
		0x82, 0x02, 0x81, 0x82,
		0x85, 0x09, 'D', 'C', 'T', '3', ' ', 'm', 'e', 'n', 'u',
		0x8f, 0x09, 0x01, 'C', 'o', 'n', 't', 'i', 'n', 'u', 'e',
		0x8f, 0x05, 0x02, 'E', 'x', 'i', 't'
	};
	static constexpr u8 send_sms[] = {
		0xd0, 0x22,
		0x81, 0x03, 0x05, 0x13, 0x00,
		0x82, 0x02, 0x81, 0x83,
		0x85, 0x07, 'S', 'A', 'T', ' ', 'S', 'M', 'S',
		0x8b, 0x0e,
		0x01, 0x00, 0x07, 0x81, 0x55, 0x15, 0x32, 0xf4,
		0x00, 0x04, 0x03, 'S', 'A', 'T'
	};
	static constexpr u8 setup_call[] = {
		0xd0, 0x1a,
		0x81, 0x03, 0x06, 0x10, 0x00,
		0x82, 0x02, 0x81, 0x83,
		0x85, 0x08, 'S', 'A', 'T', ' ', 'c', 'a', 'l', 'l',
		0x86, 0x05, 0x81, 0x55, 0x15, 0x32, 0xf4
	};
	static constexpr u8 select_item[] = {
		0xd0, 0x20,
		0x81, 0x03, 0x07, 0x24, 0x00,
		0x82, 0x02, 0x81, 0x82,
		0x85, 0x06, 'C', 'h', 'o', 'o', 's', 'e',
		0x8f, 0x06, 0x01, 'A', 'l', 'p', 'h', 'a',
		0x8f, 0x05, 0x02, 'B', 'e', 't', 'a'
	};
	static constexpr u8 setup_event_list[] = {
		0xd0, 0x0d,
		0x81, 0x03, 0x08, 0x05, 0x00,
		0x82, 0x02, 0x81, 0x82,
		0x99, 0x02, 0x04, 0x05
	};
	static constexpr u8 refresh[] = {
		0xd0, 0x09,
		0x81, 0x03, 0x09, 0x01, 0x00,
		0x82, 0x02, 0x81, 0x82
	};
	static constexpr u8 poll_interval[] = {
		0xd0, 0x0d,
		0x81, 0x03, 0x0a, 0x03, 0x00,
		0x82, 0x02, 0x81, 0x82,
		0x84, 0x02, 0x01, 0x05
	};
	static constexpr u8 polling_off[] = {
		0xd0, 0x09,
		0x81, 0x03, 0x0b, 0x04, 0x00,
		0x82, 0x02, 0x81, 0x82
	};
	static constexpr u8 play_tone[] = {
		0xd0, 0x1a,
		0x81, 0x03, 0x0c, 0x20, 0x00,
		0x82, 0x02, 0x81, 0x03,
		0x85, 0x08, 'S', 'A', 'T', ' ', 't', 'o', 'n', 'e',
		0x8e, 0x01, 0x10,
		0x84, 0x02, 0x01, 0x02
	};
	static constexpr u8 send_dtmf[] = {
		0xd0, 0x0d,
		0x81, 0x03, 0x0d, 0x14, 0x00,
		0x82, 0x02, 0x81, 0x83,
		0xac, 0x02, 0x21, 0xfb
	};
	static constexpr u8 launch_browser[] = {
		0xd0, 0x1b,
		0x81, 0x03, 0x0e, 0x15, 0x00,
		0x82, 0x02, 0x81, 0x82,
		0x85, 0x08, 'D', 'C', 'T', '3', ' ', 'w', 'e', 'b',
		0xb1, 0x06, 'h', 't', 't', 'p', ':', '/'
	};
	static constexpr u8 timer_management[] = {
		0xd0, 0x11,
		0x81, 0x03, 0x0f, 0x27, 0x00,
		0x82, 0x02, 0x81, 0x82,
		0xa4, 0x01, 0x01,
		0xa5, 0x03, 0x00, 0x00, 0x05
	};
	static constexpr u8 malformed_tlv[] = {
		0xd0, 0x12,
		0x81, 0x03, 0x10, 0x21, 0x80,
		0x82, 0x02, 0x81, 0x02,
		0x8d, 0x04, 0x04, 'B', 'a', 'd',
		0xfe, 0x01, 0x00
	};
	const u8 *command = nullptr;
	unsigned command_length = 0;
	if (m_proactive_command == 0x21 && m_proactive_command_number == 16)
	{
		command = malformed_tlv;
		command_length = std::size(malformed_tlv);
	}
	else if (m_proactive_command == 0x21)
	{
		command = display_text;
		command_length = std::size(display_text);
	}
	else if (m_proactive_command == 0x22)
	{
		command = get_inkey;
		command_length = std::size(get_inkey);
	}
	else if (m_proactive_command == 0x23)
	{
		command = get_input;
		command_length = std::size(get_input);
	}
	else if (m_proactive_command == 0x25)
	{
		command = setup_menu;
		command_length = std::size(setup_menu);
	}
	else if (m_proactive_command == 0x13)
	{
		command = send_sms;
		command_length = std::size(send_sms);
	}
	else if (m_proactive_command == 0x10)
	{
		command = setup_call;
		command_length = std::size(setup_call);
	}
	else if (m_proactive_command == 0x24)
	{
		command = select_item;
		command_length = std::size(select_item);
	}
	else if (m_proactive_command == 0x05)
	{
		command = setup_event_list;
		command_length = std::size(setup_event_list);
	}
	else if (m_proactive_command == 0x01)
	{
		command = refresh;
		command_length = std::size(refresh);
	}
	else if (m_proactive_command == 0x03)
	{
		command = poll_interval;
		command_length = std::size(poll_interval);
	}
	else if (m_proactive_command == 0x04)
	{
		command = polling_off;
		command_length = std::size(polling_off);
	}
	else if (m_proactive_command == 0x20)
	{
		command = play_tone;
		command_length = std::size(play_tone);
	}
	else if (m_proactive_command == 0x14)
	{
		command = send_dtmf;
		command_length = std::size(send_dtmf);
	}
	else if (m_proactive_command == 0x15)
	{
		command = launch_browser;
		command_length = std::size(launch_browser);
	}
	else if (m_proactive_command == 0x27)
	{
		command = timer_management;
		command_length = std::size(timer_management);
	}
	if (m_toolkit_profile == toolkit_profile::none || !m_terminal_profile_received ||
			!m_proactive_pending || requested != command_length)
	{
		queue_status(0x93, 0x00);
		return;
	}

	u8 response[260];
	response[0] = m_ins;
	std::copy_n(command, command_length, response + 1);
	response[5] = m_proactive_command_number;
	response[command_length + 1] = 0x90;
	response[command_length + 2] = 0x00;
	m_proactive_pending = false;
	m_proactive_fetched = true;
	emit_response(response, command_length + 3);
}

// General result of the TERMINAL RESPONSE in the command buffer, or -1.
int nokia_sim_card_device::terminal_result() const
{
	for (unsigned at = 0; at + 2 < m_tx_len; at += 2 + m_tx[at + 1])
		if ((m_tx[at] & 0x7f) == 0x03)
			return m_tx[at + 1] ? m_tx[at + 2] : -1;
	return -1;
}

void nokia_sim_card_device::accept_terminal_response()
{
	// Command-details TLV must identify the command fetched above. The ME owns
	// the result and any optional TLVs; accepting them without interpreting UI
	// policy keeps that policy out of the card model.
	if (m_toolkit_profile == toolkit_profile::none || !m_terminal_profile_received ||
			!m_proactive_fetched || m_p1 != 0 || m_p2 != 0 ||
			m_tx_len < 5 || (m_tx[0] & 0x7f) != 0x01 ||
			m_tx[1] != 0x03 || m_tx[2] != m_proactive_command_number ||
			m_tx[3] != m_proactive_command)
	{
		queue_status(0x6a, 0x80);
		return;
	}
	m_proactive_fetched = false;
	if (m_proactive_command == 0x21 && m_proactive_command_number == 1 &&
			terminal_result() == 0x20)
	{
		// GSM 11.14 12.12: results 2x report a temporary problem and invite the
		// application to try again. An ME still loading the card or showing an
		// editor answers "currently unable", so offer the opening text later.
		m_proactive_command = 0;
		m_proactive_command_number = 0;
		m_toolkit_timer->adjust(attotime::from_seconds(8));
	}
	else if (m_proactive_command == 0x21 &&
			m_proactive_command_number != 16 &&
			m_toolkit_profile >= toolkit_profile::display_text_get_inkey)
	{
		m_proactive_command = 0x22;
		m_proactive_command_number = 2;
		m_proactive_pending = true;
		LOGMASKED(LOG_SIM, "sim_device: proactive GET INKEY ready t=%.8f\n",
				machine().time().as_double());
	}
	else if (m_proactive_command == 0x22 &&
			m_toolkit_profile >= toolkit_profile::display_text_get_inkey_get_input)
	{
		m_proactive_command = 0x23;
		m_proactive_command_number = 3;
		m_proactive_pending = true;
		LOGMASKED(LOG_SIM, "sim_device: proactive GET INPUT ready t=%.8f\n",
				machine().time().as_double());
	}
	else if (m_proactive_command == 0x23 &&
			m_toolkit_profile >= toolkit_profile::display_text_get_inkey_get_input_setup_menu)
	{
		m_proactive_command = 0x25;
		m_proactive_command_number = 4;
		m_proactive_pending = true;
		LOGMASKED(LOG_SIM, "sim_device: proactive SET UP MENU ready t=%.8f\n",
				machine().time().as_double());
	}
	else if (m_proactive_command == 0x01)
	{
		m_proactive_command = 0;
		m_proactive_command_number = 0;
		// Re-profiling above completed a new application session. Start it only
		// after REFRESH itself is closed so the two proactive transactions cannot
		// overlap.
		m_toolkit_timer->adjust(attotime::from_seconds(8));
	}
	else if (m_proactive_command == 0x03 &&
			m_toolkit_profile == toolkit_profile::interactive_menu_polling)
	{
		m_proactive_command = 0x04;
		m_proactive_command_number = 11;
		m_proactive_pending = true;
		LOGMASKED(LOG_SIM, "sim_device: proactive POLLING OFF ready t=%.8f\n",
				machine().time().as_double());
	}
	else if (m_proactive_command == 0x10 &&
			m_toolkit_profile == toolkit_profile::interactive_menu_call_dtmf)
	{
		m_proactive_command = 0x14;
		m_proactive_command_number = 13;
		m_proactive_pending = true;
		LOGMASKED(LOG_SIM, "sim_device: proactive SEND DTMF ready t=%.8f\n",
				machine().time().as_double());
	}
	else
	{
		m_proactive_command = 0;
		m_proactive_command_number = 0;
	}
	queue_status(0x90, 0x00);
}

u8 nokia_sim_card_device::proactive_command_length() const
{
	switch (m_proactive_command)
	{
	case 0x21: return m_proactive_command_number == 16 ? 20 : 22;
	case 0x22: return 21;
	case 0x23: return 26;
	case 0x25: return 40;
	case 0x13: return 36;
	case 0x10: return 28;
	case 0x24: return 34;
	case 0x05: return 15;
	case 0x01: return 11;
	case 0x03: return 15;
	case 0x04: return 11;
	case 0x20: return 28;
	case 0x14: return 15;
	case 0x15: return 29;
	case 0x27: return 19;
	default: return 0;
	}
}

void nokia_sim_card_device::accept_envelope()
{
	LOGMASKED(LOG_SIM, "sim_device: envelope data=");
	for (unsigned index = 0; index < m_tx_len; ++index)
		LOGMASKED(LOG_SIM, "%02x", m_tx[index]);
	LOGMASKED(LOG_SIM, "\n");
	// GSM 11.14 menu-selection envelope generated by the handset for the
	// SET UP MENU above: BER-TLV, ME-to-SIM identities, item identifier.
	const bool valid = m_toolkit_profile >=
			toolkit_profile::display_text_get_inkey_get_input_setup_menu &&
			m_proactive_command == 0 && m_tx_len == 9 &&
			m_tx[0] == 0xd3 && m_tx[1] == 0x07 &&
			(m_tx[2] & 0x7f) == 0x02 && m_tx[3] == 0x02 &&
			m_tx[4] == 0x01 && m_tx[5] == 0x81 &&
			(m_tx[6] & 0x7f) == 0x10 && m_tx[7] == 0x01 &&
			(m_tx[8] == 0x01 || m_tx[8] == 0x02);
	if (!valid)
	{
		queue_status(0x6a, 0x80);
		return;
	}
	m_menu_selection = m_tx[8];
	LOGMASKED(LOG_SIM, "sim_device: menu selection item=%u accepted\n",
			m_menu_selection);
	if (m_toolkit_profile == toolkit_profile::interactive_menu_send_sms &&
			m_menu_selection == 1)
	{
		m_proactive_command = 0x13;
		m_proactive_command_number = 5;
		m_proactive_pending = true;
		LOGMASKED(LOG_SIM, "sim_device: proactive SEND SHORT MESSAGE ready t=%.8f\n",
				machine().time().as_double());
	}
	else if ((m_toolkit_profile == toolkit_profile::interactive_menu_setup_call ||
			m_toolkit_profile == toolkit_profile::interactive_menu_call_dtmf) &&
			m_menu_selection == 1)
	{
		m_proactive_command = 0x10;
		m_proactive_command_number = 6;
		m_proactive_pending = true;
		LOGMASKED(LOG_SIM, "sim_device: proactive SET UP CALL ready t=%.8f\n",
				machine().time().as_double());
	}
	else if (m_toolkit_profile == toolkit_profile::interactive_menu_select_item &&
			m_menu_selection == 1)
	{
		m_proactive_command = 0x24;
		m_proactive_command_number = 7;
		m_proactive_pending = true;
		LOGMASKED(LOG_SIM, "sim_device: proactive SELECT ITEM ready t=%.8f\n",
				machine().time().as_double());
	}
	else if (m_toolkit_profile == toolkit_profile::interactive_menu_event_list &&
			m_menu_selection == 1)
	{
		m_proactive_command = 0x05;
		m_proactive_command_number = 8;
		m_proactive_pending = true;
		LOGMASKED(LOG_SIM, "sim_device: proactive SET UP EVENT LIST ready t=%.8f\n",
				machine().time().as_double());
	}
	else if (m_toolkit_profile == toolkit_profile::interactive_menu_refresh &&
			m_menu_selection == 1)
	{
		m_proactive_command = 0x01;
		m_proactive_command_number = 9;
		m_proactive_pending = true;
		LOGMASKED(LOG_SIM, "sim_device: proactive REFRESH ready t=%.8f\n",
				machine().time().as_double());
	}
	else if (m_toolkit_profile == toolkit_profile::interactive_menu_polling &&
			m_menu_selection == 1)
	{
		m_proactive_command = 0x03;
		m_proactive_command_number = 10;
		m_proactive_pending = true;
		LOGMASKED(LOG_SIM, "sim_device: proactive POLL INTERVAL ready t=%.8f\n",
				machine().time().as_double());
	}
	else if (m_toolkit_profile == toolkit_profile::interactive_menu_play_tone &&
			m_menu_selection == 1)
	{
		m_proactive_command = 0x20;
		m_proactive_command_number = 12;
		m_proactive_pending = true;
		LOGMASKED(LOG_SIM, "sim_device: proactive PLAY TONE ready t=%.8f\n",
				machine().time().as_double());
	}
	else if (m_toolkit_profile == toolkit_profile::interactive_menu_launch_browser &&
			m_menu_selection == 1)
	{
		m_proactive_command = 0x15;
		m_proactive_command_number = 14;
		m_proactive_pending = true;
		LOGMASKED(LOG_SIM, "sim_device: proactive LAUNCH BROWSER ready t=%.8f\n",
				machine().time().as_double());
	}
	else if (m_toolkit_profile == toolkit_profile::interactive_menu_timer_management &&
			m_menu_selection == 1)
	{
		m_proactive_command = 0x27;
		m_proactive_command_number = 15;
		m_proactive_pending = true;
		LOGMASKED(LOG_SIM, "sim_device: proactive TIMER MANAGEMENT ready t=%.8f\n",
				machine().time().as_double());
	}
	else if (m_toolkit_profile == toolkit_profile::interactive_menu_malformed_tlv &&
			m_menu_selection == 1)
	{
		m_proactive_command = 0x21;
		m_proactive_command_number = 16;
		m_proactive_pending = true;
		LOGMASKED(LOG_SIM, "sim_device: proactive UNKNOWN REQUIRED TLV ready t=%.8f\n",
				machine().time().as_double());
	}
	queue_status(0x90, 0x00);
}

void nokia_sim_card_device::run_gsm_algorithm()
{
	// GSM 11.11 9.2.16: P1/P2 are zero and the command body is the 16-byte
	// RAND.  A successful card returns SRES || Kc through GET RESPONSE.
	if (m_authentication_profile == authentication_profile::none)
	{
		queue_status(0x6d, 0x00);
		return;
	}
	if (m_p1 != 0 || m_p2 != 0)
	{
		queue_status(0x6b, 0x00);
		return;
	}
	if (m_tx_len != 16)
	{
		queue_status(0x67, 0x00);
		return;
	}
	// GSM 11.11 8.16: authentication belongs to DFGSM and requires CHV1.
	if (canonical_df(m_selected_df) != 0x7f20)
	{
		queue_status(0x94, 0x08);
		return;
	}
	if (!chv1_authorized())
	{
		queue_status(0x98, 0x04);
		return;
	}

	gsm::a3a8::block rand;
	std::copy_n(m_tx, rand.size(), rand.begin());
	const gsm::a3a8::result authentication =
			gsm::a3a8::aes_example(m_ki, rand);
	std::copy(authentication.sres.begin(), authentication.sres.end(),
			m_pending_response);
	std::copy(authentication.kc.begin(), authentication.kc.end(),
			m_pending_response + authentication.sres.size());
	m_pending_response_len =
			authentication.sres.size() + authentication.kc.size();
	queue_status(0x9f, m_pending_response_len);
}

bool nokia_sim_card_device::chv_matches(unsigned index, const u8 *value) const
{
	return std::equal(std::begin(m_chv[index]), std::end(m_chv[index]), value);
}

void nokia_sim_card_device::chv_failure(unsigned index)
{
	m_chv_verified[index] = false;
	if (m_chv_attempts[index] != 0)
		--m_chv_attempts[index];
	queue_status(0x98, m_chv_attempts[index] != 0 ? 0x04 : 0x40);
}

void nokia_sim_card_device::unblock_failure(unsigned index)
{
	if (m_unblock_attempts[index] != 0)
		--m_unblock_attempts[index];
	queue_status(0x98, m_unblock_attempts[index] != 0 ? 0x04 : 0x40);
}

void nokia_sim_card_device::process_chv()
{
	if (m_p1 != 0)
	{
		queue_status(0x6b, 0x00);
		return;
	}

	const bool unblock = m_ins == 0x2c;
	unsigned index;
	if (unblock)
	{
		if (m_p2 != 0x00 && m_p2 != 0x02)
		{
			queue_status(0x6b, 0x00);
			return;
		}
		index = m_p2 == 0x00 ? 0 : 1;
	}
	else
	{
		if (m_p2 != 0x01 && m_p2 != 0x02)
		{
			queue_status(0x6b, 0x00);
			return;
		}
		index = m_p2 - 1;
	}

	const unsigned expected = (m_ins == 0x24 || unblock) ? 16 : 8;
	if (m_p3 != expected || m_tx_len != expected)
	{
		queue_status(0x67, 0x00);
		return;
	}

	if (unblock)
	{
		if (m_unblock_attempts[index] == 0)
		{
			queue_status(0x98, 0x40);
			return;
		}
		if (!std::equal(std::begin(m_unblock_chv[index]),
				std::end(m_unblock_chv[index]), m_tx))
		{
			unblock_failure(index);
			return;
		}
		std::copy_n(m_tx + 8, 8, std::begin(m_chv[index]));
		m_unblock_attempts[index] = 10;
		m_chv_attempts[index] = 3;
		m_chv_verified[index] = true;
		if (index == 0)
			m_chv1_enabled = true;
		queue_status(0x90, 0x00);
		return;
	}

	if (m_chv_attempts[index] == 0)
	{
		queue_status(0x98, 0x40);
		return;
	}

	if (m_ins == 0x20)
	{
		if (!chv_ready(index))
			return;
		m_chv_attempts[index] = 3;
		m_chv_verified[index] = true;
		queue_status(0x90, 0x00);
		return;
	}

	if (m_ins == 0x24)
	{
		if (!chv_ready(index))
			return;
		std::copy_n(m_tx + 8, 8, std::begin(m_chv[index]));
		m_chv_attempts[index] = 3;
		m_chv_verified[index] = true;
		queue_status(0x90, 0x00);
		return;
	}

	// ENABLE/DISABLE apply only to CHV1.
	if (index != 0)
	{
		queue_status(0x6b, 0x00);
		return;
	}
	const bool enabling = m_ins == 0x28;
	if (enabling == m_chv1_enabled)
	{
		queue_status(0x98, 0x08);
		return;
	}
	if (!chv_matches(0, m_tx))
	{
		chv_failure(0);
		return;
	}
	m_chv_attempts[0] = 3;
	m_chv1_enabled = enabling;
	m_chv_verified[0] = !enabling;
	queue_status(0x90, 0x00);
}

void nokia_sim_card_device::queue_status(u8 sw1, u8 sw2)
{
	if (sw1 == 0x90 && sw2 == 0x00 && m_toolkit_profile != toolkit_profile::none &&
			m_terminal_profile_received && m_proactive_pending &&
			m_ins != 0x10 && m_ins != 0x12)
	{
		sw1 = 0x91;
		sw2 = proactive_command_length();
	}
	LOGMASKED(LOG_SIM, "SIM status ins=%02x sw=%02x%02x chv=%u/%u puk=%u/%u enabled=%u\n",
			m_ins, sw1, sw2, m_chv_attempts[0], m_chv_attempts[1],
			m_unblock_attempts[0], m_unblock_attempts[1], m_chv1_enabled);
	const u8 response[] = { sw1, sw2 };
	emit_response(response, std::size(response));
}

void nokia_sim_card_device::append_completion_status(
		u8 *response, unsigned &length)
{
	if (m_toolkit_profile != toolkit_profile::none && m_terminal_profile_received &&
			m_proactive_pending && m_ins != 0x10)
	{
		response[length++] = 0x91;
		response[length++] = proactive_command_length();
	}
	else
	{
		response[length++] = 0x90;
		response[length++] = 0x00;
	}
	LOGMASKED(LOG_SIM, "SIM completion ins=%02x sw=%02x%02x\n",
			m_ins, response[length - 2], response[length - 1]);
}

bool nokia_sim_card_device::file_valid(u16 fid) const
{
	switch (fid)
	{
	case 0x6f3a: return m_adn_valid;
	case 0x6f07: return m_imsi_valid;
	case 0x6f7e: return m_loci_valid;
	default: return true;
	}
}

void nokia_sim_card_device::change_file_validity()
{
	if (m_p1 != 0 || m_p2 != 0 || m_p3 != 0)
	{
		queue_status(m_p1 || m_p2 ? 0x6b : 0x67, 0);
		return;
	}
	const file_descriptor *file = find_file(m_selected_file);
	if (!file || file->structure == file_structure::directory)
	{
		queue_status(0x94, 0);
		return;
	}
	const bool identity_rehabilitation = m_ins == 0x44 && (file->fid == 0x6f07 || file->fid == 0x6f7e);
	const access_condition condition = file->fid == 0x6f3a ? access_condition::chv2 :
			identity_rehabilitation ? access_condition::chv1 : access_condition::adm;
	if (!condition_satisfied(condition))
	{
		queue_status(0x98, 4);
		return;
	}
	const bool valid = m_ins == 0x44;
	if (file_valid(file->fid) == valid)
	{
		queue_status(0x98, 0x10);
		return;
	}
	if (file->fid == 0x6f3a)
	{
		m_adn_valid = valid;
		m_extended_storage = true;
	}
	else if (file->fid == 0x6f07) m_imsi_valid = valid;
	else if (file->fid == 0x6f7e) m_loci_valid = valid;
	queue_status(0x90, 0);
}

void nokia_sim_card_device::queue_fcp(u16 fid, unsigned requested)
{
	u8 response[26] = { 0 };
	unsigned n = 0;
	response[n++] = m_ins;
	const bool df = is_directory(fid);
	if (requested != 0)
	{
		if (df || m_ins == 0xf2)
		{
			const u16 response_fid = m_ins == 0xf2 ? m_selected_df : fid;
			u8 fcp[22] = { 0 };
			fcp[4] = response_fid >> 8; fcp[5] = response_fid;
			fcp[6] = response_fid == 0x3f00 ? 0x01 : 0x02;
			// GSM 11.11 directory status, bytes 13 onward: length of the
			// GSM-specific data, file characteristics, child counts, code
			// count, RFU, then CHV1/PUK1/CHV2/PUK2 status. The firmware
			// requests the 22-byte prefix and parses these positions directly.
			fcp[12] = 0x15;
			fcp[13] = 0x01 | (m_chv1_enabled ? 0x00 : 0x80);
			fcp[14] = response_fid == 0x3f00 ? 0x02 : 0x00;
			fcp[15] = response_fid == 0x3f00 ? 0x02 : 0x16;
			fcp[16] = 0x03;
			fcp[18] = 0x80 | m_chv_attempts[0];
			fcp[19] = 0x80 | m_unblock_attempts[0];
			fcp[20] = 0x80 | m_chv_attempts[1];
			fcp[21] = 0x80 | m_unblock_attempts[1];
			const unsigned count = std::min<unsigned>(requested, std::size(fcp));
			std::copy_n(fcp, count, response + n); n += count;
		}
		else
		{
			const file_descriptor *file = find_file(fid);
			if (!file)
			{
				queue_status(0x94, 0x04);
				return;
			}
			const unsigned size = file->size;
			u8 fcp[15] = { 0, 0, u8(size >> 8), u8(size), u8(fid >> 8), u8(fid),
				0x04, 0, 0, 0, 0, 0x01, 0x02, 0x00, 0x00 };
			fcp[8] = (u8(file->read_condition()) << 4) | u8(file->update_condition());
			if (fid == 0x6f3a)
			{
				fcp[10] = 0x22; // INVALIDATE/REHABILITATE both require CHV2.
				fcp[11] = (m_adn_valid ? 1 : 0) | (m_adn_access_when_invalid ? 4 : 0);
			}
			if (fid == 0x6f3b)
				fcp[10] = 0x44; // ADM is deliberately unavailable.
			if (fid == 0x6f07 || fid == 0x6f7e)
			{
				fcp[10] = 0x41; // ADM invalidation, CHV1 rehabilitation.
				fcp[11] = file_valid(fid) ? 1 : 0;
			}
			if (file->fid == 0x6f39)
			{
				// EF_ACM is READ/UPDATE/INCREASE under CHV1. Access-condition
				// nibbles occupy READ|UPDATE in byte 8 and INCREASE|RFU in 9.
				fcp[8] = 0x11;
				fcp[9] = 0x10;
			}
			fcp[13] = file->structure == file_structure::linear_fixed ? 0x01 :
				file->structure == file_structure::cyclic ? 0x03 : 0x00;
			fcp[14] = file->record_length;
			const unsigned count = std::min<unsigned>(requested, std::size(fcp));
			std::copy_n(fcp, count, response + n); n += count;
		}
	}
	append_completion_status(response, n);
	emit_response(response, n);
}

void nokia_sim_card_device::queue_pending_response(unsigned requested)
{
	if (m_p1 != 0 || m_p2 != 0 || requested != m_pending_response_len)
	{
		m_pending_response_len = 0;
		queue_status(0x67, 0x00);
		return;
	}

	u8 response[260];
	unsigned n = 0;
	response[n++] = m_ins;
	std::copy_n(m_pending_response, m_pending_response_len, response + n);
	n += m_pending_response_len;
	append_completion_status(response, n);
	if (m_trace)
		LOGMASKED(LOG_SIM,
				"sim_device: pending response ins=%02x length=%u status=9000 t=%.8f\n",
				m_ins, m_pending_response_len, machine().time().as_double());
	m_pending_response_len = 0;
	emit_response(response, n);
}

void nokia_sim_card_device::queue_read_binary(unsigned requested)
{
	const file_descriptor *const file =
			selected_file_for(access_shape::transparent);
	if (!file)
		return;
	if (!read_permitted(*file))
		return;
	const unsigned start = (unsigned(m_p1) << 8) | m_p2;
	if (start + requested > file->size)
	{
		queue_status(0x94, 0x02);
		return;
	}
	u8 response[260];
	unsigned n = 0;
	response[n++] = m_ins;
	for (unsigned offset = 0; offset < requested && n < std::size(response) - 2; offset++)
		response[n++] = ef_byte(m_selected_file, start + offset);
	if (m_trace)
		LOGMASKED(LOG_SIM,
				"sim_device: read-binary fid=%04x offset=%u length=%u first=%02x t=%.8f\n",
				m_selected_file, start, requested,
				requested ? response[1] : 0, machine().time().as_double());
	append_completion_status(response, n);
	emit_response(response, n);
}

void nokia_sim_card_device::queue_read_record(unsigned requested)
{
	const file_descriptor *const file =
			selected_file_for(access_shape::record);
	if (!file)
		return;
	if (!read_permitted(*file))
		return;
	if (requested != file->record_length)
	{
		queue_status(0x67, 0x00);
		return;
	}
	unsigned record;
	if (!resolve_record(*file, record))
		return;
	if (m_p2 == 0x02 || m_p2 == 0x03)
		m_record_pointer = record;
	u8 response[260];
	unsigned n = 0;
	response[n++] = m_ins;
	const unsigned start = (record - 1) * file->record_length;
	for (unsigned offset = 0; offset < file->record_length; offset++)
		response[n++] = ef_byte(m_selected_file, start + offset);
	append_completion_status(response, n);
	emit_response(response, n);
}

void nokia_sim_card_device::update_binary()
{
	const file_descriptor *const file =
			selected_file_for(access_shape::transparent);
	if (!file)
		return;
	if (!write_permitted(*file))
		return;
	const unsigned start = (unsigned(m_p1) << 8) | m_p2;
	if (start + m_tx_len > file->size)
	{
		queue_status(0x94, 0x02);
		return;
	}
	u8 *const data = writable_body(*file);
	if (!data)
		return;
	std::copy_n(m_tx, m_tx_len, data + start);
	if (m_trace)
		LOGMASKED(LOG_SIM, "sim_device: update-binary fid=%04x offset=%u length=%u t=%.8f\n",
				file->fid, start, m_tx_len, machine().time().as_double());
	queue_status(0x90, 0x00);
}

void nokia_sim_card_device::update_record()
{
	const file_descriptor *const file =
			selected_file_for(access_shape::record);
	if (!file)
		return;
	if (!write_permitted(*file))
		return;
	if (m_tx_len != file->record_length)
	{
		queue_status(0x67, 0x00);
		return;
	}
	// GSM 11.11 8.6 permits only PREVIOUS for cyclic updates.
	if (file->structure == file_structure::cyclic && m_p2 != 0x03)
	{
		queue_status(0x6b, 0x00);
		return;
	}
	unsigned record;
	if (!resolve_record(*file, record))
		return;
	u8 *const data = writable_body(*file);
	if (!data)
		return;
	std::copy_n(m_tx, file->record_length, data + (record - 1) * file->record_length);
	if (m_p2 == 0x02 || m_p2 == 0x03)
		m_record_pointer = record;
	if (m_trace)
		LOGMASKED(LOG_SIM, "sim_device: update fid=%04x record=%u length=%u t=%.8f\n",
				file->fid, record, file->record_length, machine().time().as_double());
	queue_status(0x90, 0x00);
}

void nokia_sim_card_device::seek_record()
{
	const file_descriptor *const file = selected_file_for(access_shape::record);
	if (!file)
		return;
	if (file->structure != file_structure::linear_fixed)
	{
		queue_status(0x94, 0x08);
		return;
	}
	if (!read_permitted(*file))
		return;
	if (m_p1 != 0 || (m_p2 & 0xec))
	{
		queue_status(0x6b, 0x00);
		return;
	}
	if (m_tx_len == 0 || m_tx_len > 16 || m_tx_len > file->record_length)
	{
		queue_status(0x67, 0x00);
		return;
	}
	// GSM 11.11 8.7: linear prefix search, no wrap, and an undefined
	// pointer starts at the appropriate end for either relative direction.
	const int records = file->size / file->record_length;
	const unsigned mode = m_p2 & 3;
	const int step = mode & 1 ? -1 : 1;
	int record = mode == 0 ? 1 : mode == 1 ? records : mode == 2 ?
		int(m_record_pointer) + 1 : m_record_pointer ? int(m_record_pointer) - 1 : records;
	for (; record >= 1 && record <= records; record += step)
	{
		const unsigned start = (record - 1) * file->record_length;
		unsigned offset = 0;
		while (offset < m_tx_len && ef_byte(file->fid, start + offset) == m_tx[offset])
			++offset;
		if (offset != m_tx_len)
			continue;
		m_record_pointer = record;
		if (BIT(m_p2, 4))
		{
			m_pending_response[0] = record;
			m_pending_response_len = 1;
			queue_status(0x9f, 1);
		}
		else
			queue_status(0x90, 0x00);
		return;
	}
	queue_status(0x94, 0x04);
}

void nokia_sim_card_device::increase_record()
{
	const file_descriptor *const file =
			selected_file_for(access_shape::cyclic);
	if (!file)
		return;
	if (m_p1 != 0 || m_p2 != 0)
	{
		queue_status(0x6b, 0x00);
		return;
	}
	if (m_tx_len != 3 || file->record_length != 3)
	{
		queue_status(0x67, 0x00);
		return;
	}
	if (!write_permitted(*file))
		return;
	u8 *const data = writable_body(*file);
	if (!data)
		return;

	const u32 current = (u32(data[0]) << 16) | (u32(data[1]) << 8) | data[2];
	const u32 addend = (u32(m_tx[0]) << 16) | (u32(m_tx[1]) << 8) | m_tx[2];
	const u32 increased = current + addend;
	if (increased > 0x00ffffff)
	{
		queue_status(0x98, 0x50);
		return;
	}

	data[0] = increased >> 16;
	data[1] = increased >> 8;
	data[2] = increased;
	m_record_pointer = 1;
	std::copy_n(data, 3, m_pending_response);
	std::copy_n(m_tx, 3, m_pending_response + 3);
	m_pending_response_len = 6;
	if (m_trace)
		LOGMASKED(LOG_SIM, "sim_device: increase fid=%04x value=%06x result=%06x t=%.8f\n",
				file->fid, addend, increased, machine().time().as_double());
	queue_status(0x9f, m_pending_response_len);
}

const nokia_sim_card_device::file_descriptor *nokia_sim_card_device::find_file(u16 fid)
{
	using ac = access_condition;
	static constexpr file_descriptor files[] = {
		{ 0x3f00, 0x0000, 0, 0, file_structure::directory, ac::never },
		{ 0x7f10, 0x3f00, 0, 0, file_structure::directory, ac::never },
		{ 0x7f20, 0x3f00, 0, 0, file_structure::directory, ac::never },
		{ 0x7f21, 0x3f00, 0, 0, file_structure::directory, ac::never },
		{ 0x7f40, 0x3f00, 0, 0, file_structure::directory, ac::never },
		{ 0x2fe2, 0x3f00, 10, 0, file_structure::transparent, ac::never },
		{ 0x2fe6, 0x3f00, 4, 0, file_structure::transparent, ac::never },
		{ 0x6f3a, 0x7f10, 50 * 32, 32, file_structure::linear_fixed, ac::chv1, ac::chv1 },
		{ 0x6f3b, 0x7f10, fdn_record_count * 32, 32, file_structure::linear_fixed, ac::chv2, ac::chv1 },
		{ 0x6f3c, 0x7f10, sms_record_count * sms_record_length,
				sms_record_length, file_structure::linear_fixed, ac::chv1, ac::chv1 },
		{ 0x6f42, 0x7f10, smsp_record_count * smsp_record_length,
				smsp_record_length, file_structure::linear_fixed, ac::chv1, ac::chv1 },
		{ 0x6f05, 0x7f20, 4, 0, file_structure::transparent, ac::never },
		{ 0x6fb7, 0x7f20, 15, 0, file_structure::transparent, ac::never },
		{ 0x6fad, 0x7f20, 4, 0, file_structure::transparent, ac::never },
		{ 0x6f07, 0x7f20, 9, 0, file_structure::transparent, ac::adm, ac::chv1 },
		{ 0x6f38, 0x7f20, 15, 0, file_structure::transparent, ac::adm, ac::chv1 },
		{ 0x6f74, 0x7f20, 16, 0, file_structure::transparent, ac::chv1, ac::chv1 },
		{ 0x6f78, 0x7f20, 2, 0, file_structure::transparent, ac::adm, ac::chv1 },
		{ 0x6f7e, 0x7f20, 11, 0, file_structure::transparent, ac::chv1, ac::chv1 },
		{ 0x6f20, 0x7f20, 9, 0, file_structure::transparent, ac::chv1, ac::chv1 },
		{ 0x6f30, 0x7f20, 24, 0, file_structure::transparent, ac::chv1, ac::chv1 },
		{ 0x6f7b, 0x7f20, 12, 0, file_structure::transparent, ac::chv1, ac::chv1 },
		{ 0x6fae, 0x7f20, 1, 0, file_structure::transparent, ac::never },
		{ 0x6f31, 0x7f20, 1, 0, file_structure::transparent, ac::adm, ac::chv1 },
		// GSM 11.11 10.2.6/10.2.12: this laboratory profile fixes UPDATE
		// to CHV1 during administration, as for its existing EF_ACM.
		{ 0x6f37, 0x7f20, 3, 0, file_structure::transparent, ac::chv1, ac::chv1 },
		{ 0x6f39, 0x7f20, 3, 3, file_structure::cyclic, ac::chv1, ac::chv1 },
		{ 0x6f41, 0x7f20, 5, 0, file_structure::transparent, ac::chv1, ac::chv1 },
		{ 0x6f43, 0x7f10, 2, 0, file_structure::transparent, ac::chv1, ac::chv1 },
		{ 0x6f46, 0x7f20, 17, 0, file_structure::transparent, ac::never },
		{ 0x6f13, 0x7f20, 1, 0, file_structure::transparent, ac::never },
		{ 0x6f98, 0x7f40, 22, 0, file_structure::transparent, ac::never },
		{ 0x6f9b, 0x7f40, 37, 0, file_structure::transparent, ac::never },
		{ 0x6f91, 0x7f40, 1, 0, file_structure::transparent, ac::never },
		{ 0x6f93, 0x7f40, 1, 0, file_structure::transparent, ac::never },
		{ 0x6f95, 0x7f40, 29, 0, file_structure::transparent, ac::never },
		{ 0x6f96, 0x7f40, 29, 0, file_structure::transparent, ac::never },
		{ 0x6f9f, 0x7f40, 1, 0, file_structure::transparent, ac::never },
		{ 0x6f92, 0x7f40, 1, 0, file_structure::transparent, ac::never },
		{ 0x6f16, 0x7f20, 3, 0, file_structure::transparent, ac::never },
		{ 0x6f15, 0x7f20, 18, 0, file_structure::transparent, ac::never },
		{ 0xea00, 0x7f20, 18, 0, file_structure::transparent, ac::never },
		{ 0xea03, 0x7f20, 11, 0, file_structure::transparent, ac::never }
	};
	for (const auto &file : files)
		if (file.fid == fid)
			return &file;
	return nullptr;
}

bool nokia_sim_card_device::is_directory(u16 fid)
{
	const file_descriptor *file = find_file(fid);
	return file && file->structure == file_structure::directory;
}

bool nokia_sim_card_device::is_known_file(u16 fid) const
{
	if (is_directory(fid))
		return true;
	const file_descriptor *file = find_file(fid);
	if (!file)
		return false;
	if (fid == 0x6f3b && !m_fdn_present)
		return false;
	if ((fid == 0x6f15 || fid == 0x6f16) && !m_cphs_aoc)
		return false;
	return true;
}

u8 nokia_sim_card_device::ef_byte(u16 fid, unsigned offset) const
{
	static constexpr u8 ecc[] = { 0x11, 0xf2, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
		0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff };
	static constexpr u8 language_preference[] = { 0x01, 0xff, 0xff, 0xff };
	// GSM 11.11 EF_ACC: allocate one ordinary subscriber class (class 0).
	// Erased bytes would allocate every class and set reserved byte-1 bit 3.
	// The base card advertises only services backed by this profile.  The
	// opt-in CPHS AoC profile additionally advertises GSM 11.11 service 5,
	// keeping EF_CSP and EF_SST consistent and causing the ME to read ACM,
	// ACMmax and PUCT normally.
	static constexpr u8 service_table[15] = {
		0xcf, // Services 1 (CHV1 disable), 2 (ADN) and 4 (SMS) are active.
		0x30, // Service 7: PLMN selector allocated and activated.
		0xc0  // Service 12: SMS parameters allocated and activated.
	};
	// GSM 11.11 EF_AD: normal operation, with no additional administrative
	// information in this phase-2 profile.  Erased 0xff bytes select no valid
	// operation mode and make the subscriber profile internally inconsistent.
	static constexpr u8 administrative_data[] = { 0x00, 0xff, 0xff, 0x02 };
	// CPHS phase 2 with only the Customer Service Profile allocated and
	// activated.  The CSP contains its mandatory nine group entries and makes
	// only Advice of Charge (group 03, bit 6) customer-accessible.
	static constexpr u8 cphs_info[] = { 0x02, 0x03, 0x00 };
	static constexpr u8 cphs_aoc[] = {
		0x01, 0x00, 0x02, 0x00, 0x03, 0x20,
		0x04, 0x00, 0x05, 0x00, 0x06, 0x00,
		0x07, 0x00, 0x08, 0x00, 0x09, 0x00
	};
	if (fid == 0x2fe2 && offset < m_subscriber.iccid.size()) return m_subscriber.iccid[offset];
	if (fid == 0x6f3a && offset < sizeof(m_adn)) return m_adn[offset];
	if (fid == 0x6f3b && offset < sizeof(m_fdn)) return m_fdn[offset];
	if (fid == 0x6f3c && offset < sizeof(m_sms)) return m_sms[offset];
	if (fid == 0x6f42 && offset < sizeof(m_smsp)) return m_smsp[offset];
	if (fid == 0x6f05 && offset < std::size(language_preference)) return language_preference[offset];
	if (fid == 0x6f38 && offset < std::size(service_table))
	{
		if (offset == 0 && m_fdn_present)
			return service_table[0] | 0x30;
		if (m_cphs_aoc && offset == 1)
			return 0x03;
		// Service 17 (SPN) occupies bits 0-1 of byte five.
		if (offset == 4)
			return 0x03;
		return service_table[offset];
	}
	if (fid == 0x6fb7 && offset < std::size(ecc)) return ecc[offset];
	if (fid == 0x6fad && offset < std::size(administrative_data)) return administrative_data[offset];
	if (fid == 0x6f07 && offset < m_subscriber.imsi.size()) return m_subscriber.imsi[offset];
	if (fid == 0x6f20 && offset < std::size(m_kc)) return m_kc[offset];
	if (fid == 0x6f30 && offset < std::size(m_preferred_plmn)) return m_preferred_plmn[offset];
	if (fid == 0x6f46 && offset < m_subscriber.service_provider_name.size()) return m_subscriber.service_provider_name[offset];
	if (fid == 0x6f78 && offset < m_subscriber.access_control_class.size()) return m_subscriber.access_control_class[offset];
	if (fid == 0x6f7b && offset < std::size(m_forbidden_plmn)) return m_forbidden_plmn[offset];
	if (fid == 0x6f43 && offset < std::size(m_smss)) return m_smss[offset];
	if (m_cphs_aoc && fid == 0x6f16 && offset < std::size(cphs_info)) return cphs_info[offset];
	if (m_cphs_aoc && fid == 0x6f15 && offset < std::size(cphs_aoc)) return cphs_aoc[offset];
	if (fid == 0x6f37 && offset < std::size(m_acm_max)) return m_acm_max[offset];
	if (fid == 0x6f39 && offset < std::size(m_acm)) return m_acm[offset];
	if (fid == 0x6f41 && offset < std::size(m_puct)) return m_puct[offset];
	if (fid == 0x6f7e)
		return m_loci[offset];
	if (fid == 0x6f74)
		return m_bcch[offset];
	// GSM 11.11 EF_HPLMN is measured in six-minute units.  Five is an ordinary
	// finite search period; erased 0xff is reserved and not a neutral profile.
	if (fid == 0x6f31) return 0x05;
	if (fid == 0x6fae) return m_toolkit_profile != toolkit_profile::none ? 0x03 : 0x02;
	return 0xff;
}

u8 *nokia_sim_card_device::mutable_file_data(u16 fid)
{
	switch (fid)
	{
	case 0x6f3a: return m_adn;
	case 0x6f3b: return m_fdn;
	case 0x6f3c: return m_sms;
	case 0x6f42: return m_smsp;
	case 0x6f7e: return m_loci;
	case 0x6f20: return m_kc;
	case 0x6f74: return m_bcch;
	case 0x6f43: return m_smss;
	case 0x6f39: return m_acm;
	case 0x6f37: return m_acm_max;
	case 0x6f41: return m_puct;
	case 0x6f30: return m_preferred_plmn;
	case 0x6f7b: return m_forbidden_plmn;
	default: return nullptr;
	}
}

const u8 *nokia_sim_card_device::mutable_file_data(u16 fid) const
{
	return const_cast<nokia_sim_card_device *>(this)->mutable_file_data(fid);
}

bool nokia_sim_card_device::access_allowed(const file_descriptor &file) const
{
	// FCP and execution share the same declared update policy. ADM remains
	// unavailable in the laboratory profile; no credential is synthesized.
	return condition_satisfied(file.update_condition());
}

bool nokia_sim_card_device::condition_satisfied(access_condition condition) const
{
	switch (condition)
	{
	case access_condition::always: return true;
	case access_condition::chv1: return chv1_authorized();
	case access_condition::chv2: return m_chv_attempts[1] != 0 && m_chv_verified[1];
	case access_condition::adm:
	case access_condition::never: return false;
	}
	return false;
}

bool nokia_sim_card_device::chv1_authorized() const
{
	// GSM 11.11 8.12: failed ENABLE can block a still-disabled CHV1.
	// Disabled authorization does not override the persistent blocked state.
	return m_chv_attempts[0] != 0 && (!m_chv1_enabled || m_chv_verified[0]);
}
