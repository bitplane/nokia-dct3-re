from tools.dct3_products import composition_source
import pathlib
import unittest


ROOT = pathlib.Path(__file__).resolve().parents[1]


class SimDeviceSplitTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.card = (ROOT / "driver/nokia_sim_card.cpp").read_text()
        cls.card_header = (ROOT / "driver/nokia_sim_card.h").read_text()
        cls.subscriber = (ROOT / "driver/gsm_subscriber.h").read_text()
        cls.simi = (ROOT / "driver/nokia_simi.cpp").read_text()
        cls.simi_header = (ROOT / "driver/nokia_simi.h").read_text()
        cls.mad2 = (ROOT / "driver/nokia_mad2.cpp").read_text()
        cls.phone = composition_source()

    def test_card_has_no_mad2_controller_state(self):
        for token in (
            "m_iir", "m_rx_timer", "m_uart_tx_fifo", "tx_fifo_control_w",
            "rx_fifo_control_w", "irq_cb",
        ):
            self.assertNotIn(token, self.card + self.card_header)

    def test_simi_has_no_card_protocol_or_profile_state(self):
        for token in (
            "m_selected_file", "m_selected_df", "finish_header", "queue_fcp",
            "ef_byte", "m_cphs_aoc",
        ):
            self.assertNotIn(token, self.simi + self.simi_header)

    def test_phone_routes_registers_and_fiq_through_simi(self):
        self.assertIn("required_device<nokia_simi_device> m_simi", self.phone)
        self.assertIn("m_simi->irq_cb().set", self.phone)
        self.assertIn("m_sim_card->response_cb().set(m_simi", self.phone)
        self.assertIn("m_simi->card_activate_cb().set(m_sim_card", self.phone)
        self.assertIn("m_simi->card_tx_cb().set(m_sim_card", self.phone)
        self.assertNotIn("required_device<nokia_sim_card_device>", self.simi_header)
        self.assertNotIn("m_card->", self.simi)
        for method in (
            "rxd_r", "iir_r", "control_r", "rx_count_r", "tx_count_r",
            "txd_w", "iir_w", "control_w", "rx_fifo_control_w",
            "tx_fifo_control_w",
        ):
            self.assertIn(f"m_simi->{method}", self.phone)

    def test_controller_presence_is_separate_from_synthetic_card(self):
        self.assertIn("void set_card_present(bool present)", self.simi_header)
        self.assertIn("if (m_card_present)", self.simi)
        self.assertIn(
            "m_simi->set_enabled(m_product.simi_controller &&", self.phone
        )
        self.assertIn(
            "m_simi->set_card_present(m_product.synthetic_sim_card &&", self.phone
        )

    def test_hotplug_uses_the_mad2_fiq7_and_status_bit_contract(self):
        self.assertIn("auto card_detect_cb()", self.simi_header)
        self.assertIn("m_card_detect_cb(1)", self.simi)
        self.assertIn("m_card_detect_cb(0)", self.simi)
        self.assertIn("m_card_present ? 0x00 : 0x08", self.simi)
        self.assertIn("m_card_presence_initialized", self.simi + self.simi_header)
        self.assertIn("void sim_detect_w(int state)", self.phone)
        self.assertIn("m_mad2->assert_fiq(7)", self.phone)
        self.assertIn("m_simi->card_detect_cb().set", self.phone)

    def test_character_timing_matches_observed_default_pps(self):
        self.assertIn("TA1=0x05", self.simi)
        # Default PPS: 12 etu a character, 372 clocks an etu, 3.25 MHz card clock.
        self.assertIn("SIMI_CARD_CLOCK = 3'250'000", self.simi)
        self.assertIn("SIMI_CHARACTER_CLOCKS = 12 * 372", self.simi)
        self.assertNotIn("attotime::from_hz(960)", self.simi)
        self.assertNotIn("attotime::from_hz(15'360)", self.simi)
        self.assertIn("m_rx_ready && m_rx_count != 0 ? 1 : 0", self.simi)
        self.assertNotIn("from_usec(10)", self.simi + self.simi_header)
        self.assertNotIn("from_usec(100)", self.simi + self.simi_header)

    def test_mad2_clock_gate_freezes_transport_without_erasing_state(self):
        self.assertIn("void set_clock_enabled(int state)", self.simi_header)
        gate = self.simi.split("void nokia_simi_device::set_clock_enabled", 1)[1]
        gate = gate.split("u8 nokia_simi_device::control_r", 1)[0]
        self.assertIn("m_rx_timer->adjust(attotime::never)", gate)
        self.assertNotIn("m_rx_head =", gate)
        self.assertIn("m_mad2->simi_clock_cb().set(m_simi", self.phone)
        self.assertIn("m_simi_clock_cb(BIT(m_regs[offset], 5))", self.mad2)

    def test_simi_fault_causes_are_typed_inactive_ingress(self):
        for token in (
            "parity_or_framing",
            "work_waiting_timeout",
            "unclassified_80",
            "SIMI_INT_SERIAL_ERROR = 0x02",
            "SIMI_INT_WORK_WAITING_TIMEOUT = 0x20",
            "SIMI_INT_UNCLASSIFIED_80 = 0x80",
        ):
            self.assertIn(token, self.simi + self.simi_header)
        fault = self.simi.split(
            "void nokia_simi_device::signal_serial_fault", 1
        )[1].split(
            "void nokia_simi_device::schedule_card_bytes", 1
        )[0]
        self.assertIn(
            "if (!m_enabled || !m_clock_enabled || !BIT(m_control, 7))",
            fault,
        )
        self.assertIn("m_iir |= cause", fault)
        self.assertIn("m_irq_cb(1)", fault)
        self.assertIn("m_irq_cb(0)", fault)
        # Fault causes are an entrance for a future electrical/card backend;
        # ordinary byte transport must not fabricate them.
        self.assertEqual(
            2,
            (self.simi + self.simi_header).count("signal_serial_fault("),
        )
        self.assertIn("void iir_w(u8 data) { m_iir &= ~data; }", self.simi_header)

    def test_card_owns_persistent_linear_fixed_adn(self):
        self.assertIn("public device_nvram_interface", self.card_header)
        self.assertIn("{ 0x6f3a, 0x7f10, 50 * 32, 32, file_structure::linear_fixed, ac::chv1, ac::chv1 }", self.card)
        self.assertIn(
            "Services 1 (CHV1 disable), 2 (ADN) and 4 (SMS) are active",
            self.card,
        )
        self.assertIn("u8(file->update_condition())", self.card)
        self.assertIn("void nokia_sim_card_device::update_record()", self.card)
        self.assertIn("save_item(NAME(m_adn))", self.card)

    def test_registration_files_form_a_coherent_phase2_profile(self):
        self.assertIn("{ 0x6fad, 0x7f20, 4, 0", self.card)
        self.assertIn("administrative_data[] = { 0x00, 0xff, 0xff, 0x02 }", self.card)
        self.assertIn("preferred_plmn", self.subscriber)
        self.assertIn("{ 0x00, 0xf1, 0x10 }", self.subscriber)
        self.assertIn("{ 0x6f20, 0x7f20, 9, 0, file_structure::transparent, ac::chv1, ac::chv1 }", self.card)
        self.assertIn("{ 0x6f74, 0x7f20, 16, 0, file_structure::transparent, ac::chv1, ac::chv1 }", self.card)
        self.assertIn("{ 0x6f7e, 0x7f20, 11, 0, file_structure::transparent, ac::chv1, ac::chv1 }", self.card)
        self.assertIn("void nokia_sim_card_device::update_binary()", self.card)
        self.assertIn("save_item(NAME(m_loci))", self.card)
        self.assertIn("save_item(NAME(m_kc))", self.card)
        self.assertIn("save_item(NAME(m_bcch))", self.card)
        self.assertIn("m_loci[10] = 0x01", self.card)
        self.assertIn("if (m_cached_location)", self.card)

    def test_sms_files_are_declared_and_persistent(self):
        self.assertIn(
            "{ 0x6f3c, 0x7f10, sms_record_count * sms_record_length",
            self.card)
        self.assertIn(
            "{ 0x6f42, 0x7f10, smsp_record_count * smsp_record_length",
            self.card)
        self.assertIn("sms_record_length = 176", self.card_header)
        self.assertIn("2 (ADN) and 4 (SMS) are active", self.card)
        self.assertIn("Service 12: SMS parameters", self.card)
        self.assertIn("save_item(NAME(m_sms))", self.card)
        self.assertIn("save_item(NAME(m_smsp))", self.card)
        self.assertIn("case 0x6f3c: return m_sms", self.card)
        self.assertIn("case 0x6f42: return m_smsp", self.card)

    def test_chv_state_is_generic_persistent_and_session_scoped(self):
        for token in (
            "m_chv[2][8]", "m_unblock_chv[2][8]",
            "m_chv_attempts[2]", "m_unblock_attempts[2]",
            "m_chv1_enabled", "m_chv_verified[2]",
        ):
            self.assertIn(token, self.card_header)
        for token in (
            "save_item(NAME(m_chv))",
            "save_item(NAME(m_unblock_chv))",
            "save_item(NAME(m_chv_attempts))",
            "save_item(NAME(m_unblock_attempts))",
            "void nokia_sim_card_device::process_chv()",
            "m_chv_verified[0] = m_chv_verified[1] = false",
            "queue_status(0x98, 0x08)",
            "queue_status(0x98, 0x40)",
        ):
            self.assertIn(token, self.card)
        self.assertIn(
            "!m_chv1_enabled || m_chv_verified[0]", self.card
        )
        self.assertNotIn("noki6110", self.card + self.card_header)

    def test_acm_is_persistent_cyclic_and_uses_delayed_response(self):
        self.assertIn(
            "{ 0x6f39, 0x7f20, 3, 3, file_structure::cyclic, ac::chv1, ac::chv1 }",
            self.card,
        )
        for token in (
            "save_item(NAME(m_acm))",
            "case 0x6f39: return m_acm",
            "void nokia_sim_card_device::increase_record()",
            "m_pending_response_len = 6",
            "queue_status(0x9f, m_pending_response_len)",
            "queue_status(0x98, 0x50)",
            "void nokia_sim_card_device::queue_pending_response",
            "requested != m_pending_response_len",
            "m_fcp_pending = true",
        ):
            self.assertIn(token, self.card)
        self.assertIn("u8 m_acm[3]", self.card_header)
        self.assertIn("u8 m_pending_response[256]", self.card_header)
        self.assertIn("fcp[8] = 0x11", self.card)
        self.assertIn("fcp[9] = 0x10", self.card)

    def test_authentication_is_explicitly_profiled_and_not_nse3_special_cased(self):
        for token in (
            "authentication_profile::none",
            "void nokia_sim_card_device::run_gsm_algorithm()",
            "gsm::a3a8::aes_example(m_ki, rand)",
            "m_pending_response_len =",
            "queue_status(0x9f, m_pending_response_len)",
        ):
            self.assertIn(token, self.card + self.card_header)
        self.assertIn("set_subscriber_profile(product.subscriber)", self.phone)
        self.assertIn("authentication_algorithm::aes_example", self.subscriber)
        self.assertNotIn("noki6110", self.card + self.card_header)

    def test_toolkit_profile_is_card_owned_and_opt_in(self):
        for token in (
            "void set_toolkit_profile(toolkit_profile profile)",
            "m_toolkit_profile != toolkit_profile::none ? 0x03 : 0x02",
            "void nokia_sim_card_device::accept_terminal_profile()",
            "void nokia_sim_card_device::queue_proactive_command",
            "void nokia_sim_card_device::accept_terminal_response()",
            "m_toolkit_timer->adjust(attotime::from_seconds(8))",
            "response[length++] = 0x91",
            "0xd0, 0x14",
            "0x81, 0x03, 0x01, 0x21, 0x80",
        ):
            self.assertIn(token, self.card + self.card_header)
        self.assertIn("toolkit_profile::display_text_get_inkey", self.card)
        self.assertIn("toolkit_profile::display_text_get_inkey_get_input", self.card)
        self.assertIn("toolkit_profile::display_text_get_inkey_get_input_setup_menu", self.card)
        self.assertIn("0x81, 0x03, 0x03, 0x23, 0x00", self.card)
        self.assertIn('m_sim_toolkit_config(*this, "SATCFG")', self.phone)
        self.assertIn("m_sim_card->set_toolkit_profile", self.phone)
        self.assertNotIn("0x120c", self.card + self.card_header)

    def test_toolkit_rejects_unsupported_or_out_of_sequence_commands(self):
        proactive = self.card.split(
            "void nokia_sim_card_device::queue_proactive_command", 1
        )[1].split(
            "void nokia_sim_card_device::accept_terminal_response", 1
        )[0]
        terminal_response = self.card.split(
            "void nokia_sim_card_device::accept_terminal_response", 1
        )[1].split(
            "void nokia_sim_card_device::run_gsm_algorithm", 1
        )[0]
        self.assertIn("queue_status(0x93, 0x00)", proactive)
        self.assertIn("requested != command_length", proactive)
        self.assertIn("queue_status(0x6a, 0x80)", terminal_response)
        self.assertIn("!m_proactive_fetched", terminal_response)
        self.assertIn("void nokia_sim_card_device::accept_envelope()", self.card)
        self.assertIn("m_ins == 0xc2", self.card)
        self.assertIn("m_tx[0] == 0xd3", self.card)
        self.assertIn("queue_status(0x6a, 0x80)", self.card)
        self.assertIn("queue_status(0x6d, 0x00)", self.card)


if __name__ == "__main__":
    unittest.main()
