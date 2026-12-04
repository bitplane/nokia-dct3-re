from tools.dct3_products import composition_source
import pathlib
import unittest


ROOT = pathlib.Path(__file__).resolve().parents[1]


class KeypadInputTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.driver = composition_source()
        cls.kbgpio = (ROOT / "driver/nokia_kbgpio.cpp").read_text()
        cls.harness = (ROOT / "mame_nokia_dct3_input_exerciser.lua").read_text()

    def test_handset_controls_have_mame_names(self):
        expected = {
            "Navi / Left Softkey": "KEYCODE_ENTER",
            "C / Right Softkey": "KEYCODE_BACKSPACE",
            "Scroll Up": "KEYCODE_UP",
            "Scroll Down": "KEYCODE_DOWN",
            "Keypad *": "KEYCODE_ASTERISK",
            "Keypad #": "KEYCODE_MINUS",
            "Power": "KEYCODE_SPACE",
        }
        for name, keycode in expected.items():
            self.assertIn(f'PORT_NAME("{name}")', self.driver)
            self.assertIn(keycode, self.driver)
        for digit in range(10):
            self.assertIn(f'PORT_NAME("Keypad {digit}")', self.driver)

    def test_harness_uses_semantic_aliases(self):
        for alias in ("navi", "select", "left", "soft1"):
            self.assertIn(f"key_fields.{alias} = key_fields.enter", self.harness)
        for alias in ("clear", "back", "right", "soft2"):
            self.assertIn(f"key_fields.{alias} = key_fields.c", self.harness)
        self.assertIn("key_fields.hash = key_fields.minus", self.harness)

    def test_nse1_research_aliases_inherit_their_declared_input_family(self):
        self.assertIn('machine.system.parent == "noki5110"', self.harness)
        for alias in ('nse1pipe', 'nse1plg'):
            self.assertRegex(self.driver, rf'SYST\([^\n]*\b{alias},\s*noki5110,')

    def test_scripted_sequences_support_emulation_time_waits(self):
        self.assertIn('string.match(name, "^wait(%d+)$")', self.harness)
        self.assertIn("wait_for(tonumber(wait_ms) / 1000)", self.harness)

    def test_harness_records_firmware_keypad_mask_changes(self):
        self.assertIn('if reg == 0x6b then', self.harness)
        self.assertIn('"kbgpio-mask-write: value=%02x', self.harness)

    def test_2100_gate_uses_a_bounded_profile_and_clean_snapshots(self):
        makefile = (ROOT / "Makefile").read_text()
        target = makefile.split("verify-2100-interactive:", 1)[1].split("\n\n", 1)[0]
        self.assertIn("tools/make_2100_pmm_profile.py", target)
        self.assertIn("2100f584e.fls", target)
        self.assertIn("2100f521sharp.fls", target)
        self.assertIn('rm -f "$(RUN_DIR)"/nokia_dct3_lcdmirror_*.pgm', target)
        self.assertIn("SECONDS=15", target)
        self.assertIn("ORACLE_2100_SECURITY_REJECT_SHA", target)
        self.assertIn("NOKIA_DCT3_POST_READY_KEYS=1,2,3,4,5,select", target)
        self.assertIn("NOKIA_DCT3_POST_READY_KEY_DELAY_MS=10000", target)
        self.assertIn("NOKIA_DCT3_POST_READY_KEY_DURATION_MS=50", target)
        self.assertIn("NOKIA_DCT3_POST_READY_KEY_GAP_MS=100", target)
        self.assertNotIn("space:write_", target)

    def test_2100_uses_its_rom_derived_key_matrix(self):
        driver = composition_source()
        ports = driver.split("static INPUT_PORTS_START( noki2100 )", 1)[1]
        ports = ports.split("INPUT_PORTS_END", 1)[0]
        self.assertIn('PORT_START("COL.0")', ports)
        self.assertIn('PORT_NAME("Left Softkey / Menu")', ports)
        self.assertIn('PORT_NAME("Keypad 1")', ports)
        self.assertIn('PORT_NAME("Keypad 0")', ports)
        self.assertIn("noki2100, noki2100, nokia_dct3_state", driver)

        branch = self.harness.split("elseif is_2100 then", 1)[1]
        branch = branch.split("elseif is_3410 then", 1)[0]
        self.assertIn('enter = field_by_mask("COL.1", 0x02)', branch)
        self.assertIn('["1"] = field_by_mask("COL.2", 0x02)', branch)
        self.assertIn('["0"] = field_by_mask("COL.3", 0x10)', branch)

    def test_sequence_can_wait_for_organic_buzzer_before_physical_answer(self):
        self.assertIn('name == "waitbuzzer"', self.harness)
        self.assertIn("space:read_u8(0x20015) & 0x20", self.harness)
        self.assertIn('machine:logerror("input-wait: buzzer timeout', self.harness)

    def test_sequence_can_wait_for_firmware_owned_call_alerting(self):
        self.assertIn('name == "waitalerting"', self.harness)
        waiter = self.harness.split('name == "waitalerting"', 1)[1]
        waiter = waiter.split("\n\t\t\t\telse", 1)[0]
        self.assertIn("call_alerting_output:get()", waiter)
        self.assertNotIn("space:write_", waiter)

    def test_shutdown_publishes_the_terminal_lcd_mirror(self):
        stop = self.harness.split("emu.add_machine_stop_notifier", 1)[1]
        self.assertIn("queue_lcd_dump()", stop)
        self.assertLess(stop.index("queue_lcd_dump()"), stop.index("write_lcd_dump()"))

    def test_periodic_oracle_captures_when_video_frames_stop(self):
        periodic = self.harness.split("emu.register_periodic", 1)[1]
        self.assertIn("if lcd_dirty then", periodic)
        self.assertLess(periodic.index("queue_lcd_dump()"), periodic.index("write_lcd_dump()"))

    def test_ram_probe_time_is_configurable_and_read_only(self):
        self.assertIn('os.getenv("NOKIA_DCT3_RAM_DUMP_AT") or "5"', self.harness)
        self.assertIn("emulation_seconds() >= ram_dump_at", self.harness)
        dump = self.harness.split("local function write_ram_dump()", 1)[1]
        dump = dump.split("local function field_by_mask", 1)[0]
        self.assertIn("space:read_u8(address)", dump)
        self.assertNotIn("space:write_", dump)

    def test_input_remains_physical_matrix_driven(self):
        self.assertIn("field:set_value(1)", self.harness)
        self.assertIn("PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(nokia_dct3_state::key_irq), 0)", self.driver)
        self.assertNotIn("debug_ram", self.harness)

    def test_matrix_drive_contract_uses_direction_and_active_low_signal(self):
        self.assertIn(
            "m_regs[m_wiring.row_direction] &",
            self.kbgpio,
        )
        self.assertIn("~m_regs[m_wiring.row_signal]", self.kbgpio)

    def test_3310_fixture_uses_boot_relative_timing(self):
        self.assertIn('machine.system.name == "noki3310"', self.harness)
        self.assertIn('machine.system.name == "noki3330"', self.harness)
        self.assertIn("or is_3410", self.harness)
        self.assertIn("if is_five_row_product then", self.harness)
        self.assertIn("startup_ready_time = emulation_seconds()", self.harness)

    def test_3410_uses_its_rom_derived_matrix(self):
        ports = self.driver.split("static INPUT_PORTS_START( noki3410 )", 1)[1]
        ports = ports.split("INPUT_PORTS_END", 1)[0]
        for name, keycode in (
            ("Left Softkey / Menu", "KEYCODE_ENTER"),
            ("Right Softkey", "KEYCODE_BACKSPACE"),
            ("Scroll Up", "KEYCODE_UP"),
            ("Scroll Down", "KEYCODE_DOWN"),
            ("Send", "KEYCODE_S"),
            ("End", "KEYCODE_E"),
        ):
            self.assertIn(f'PORT_NAME("{name}")', ports)
            self.assertIn(keycode, ports)
        self.assertIn(
            "SYST( 2002, noki3410, 0,      0,      noki3410, noki3410,",
            self.driver,
        )

        fixture = self.harness.split("if is_3410 then", 1)[1]
        fixture = fixture.split("elseif is_five_row_product then", 1)[0]
        self.assertIn('enter = field_by_mask("COL.4", 0x01)', fixture)
        self.assertIn('c = field_by_mask("COL.1", 0x01)', fixture)
        self.assertIn('up = field_by_mask("COL.3", 0x10)', fixture)
        self.assertIn('down = field_by_mask("COL.3", 0x01)', fixture)
        self.assertIn('send = field_by_mask("COL.4", 0x02)', fixture)
        self.assertIn('["end"] = field_by_mask("COL.1", 0x02)', fixture)

    def test_5210_uses_family_a_matrix_and_capture_orientation(self):
        ports = self.driver.split("INPUT_PORTS_START( noki5210 )", 1)[1]
        ports = ports.split("INPUT_PORTS_END", 1)[0]
        for name in (
            "Left Softkey / Menu", "Right Softkey / C", "Scroll Up",
            "Scroll Down", "Send", "End", "Volume Up", "Volume Down",
        ):
            self.assertIn(f'PORT_NAME("{name}")', ports)
        self.assertIn(
            "SYST( 2002, noki5210, 0,      0,      noki5210, noki5210,",
            self.driver,
        )
        self.assertIn(
            'local is_5210 = machine.system.name == "noki5210"',
            self.harness,
        )
        self.assertIn(
            "local lcd_x_mirror = is_2100 or is_3610 or is_5210",
            self.harness,
        )
        fixture = self.harness.split('elseif is_5210 or is_softkey_sibling or machine.system.name == "noki6210" then', 1)[1]
        fixture = fixture.split("elseif is_3410 then", 1)[0]
        self.assertIn('enter = field_by_mask("COL.1", 0x02)', fixture)
        self.assertIn('up = field_by_mask("COL.1", 0x04)', fixture)
        self.assertIn('down = field_by_mask("COL.1", 0x08)', fixture)
        self.assertIn('c = field_by_mask("COL.1", 0x10)', fixture)
        self.assertIn('send = field_by_mask("COL.0", 0x04)', fixture)
        self.assertIn('["end"] = field_by_mask("COL.0", 0x08)', fixture)

    def test_rom4_siblings_use_their_own_matrices_and_serial_lcd(self):
        # nsk3r4t/nsb3r4t ports are the 5210 Send/End matrix; nsk1r4t keeps
        # the 5110 Navi matrix. All three drive the early serial LCD ports.
        self.assertIn('local is_nsk1 = not is_own_mcu and (string.match(machine.system.name, "^nsk1") ~= nil', self.harness)
        self.assertIn('string.match(machine.system.name, "^nsk3") ~= nil or', self.harness)
        # The promoted normal machines take their lab compositions' matrices.
        self.assertIn('machine.system.name == "noki5190" or\n\t\tmachine.system.name == "noki5130")', self.harness)
        self.assertIn('machine.system.name == "noki6130" or machine.system.name == "noki6190" or\n'
                      '\t\tmachine.system.name == "noki6150")', self.harness)
        self.assertIn('string.match(machine.system.name, "^nsb3") ~= nil', self.harness)
        self.assertIn("local is_early_serial = is_5110 or is_5110i or is_nsk1 or is_softkey_sibling or", self.harness)
        self.assertIn("if is_5110 or is_5110i or is_nsk1 then", self.harness)

    def test_5110i_family_uses_the_5110_matrix_and_serial_lcd(self):
        # noki5110i and its nse2 research machines take the noki5110 ports.
        self.assertIn('local is_5110i = machine.system.name == "noki5110i" or '
                      'machine.system.parent == "noki5110i"', self.harness)
        driver = (ROOT / "driver/nokia_dct3.cpp").read_text()
        self.assertIn("SYST( 2001, nse2r4t, noki5110i, 0, nse2r4t, noki5110,", driver)

    def test_3310_navigation_gate_uses_only_physical_key_sequences(self):
        makefile = ((ROOT / "Makefile").read_text() + "\n"
                     + (ROOT / "gates.mk").read_text())
        target = makefile.split("verify-3310-navigation:", 1)[1].split("\n\n", 1)[0]
        self.assertIn("enter,wait1000,enter,wait700,enter,wait700,down", target)
        self.assertIn("down,wait700,c,wait700,c", target)
        self.assertIn("ORACLE_3310_PHONEBOOK_NAV_SHA", target)
        self.assertIn("ORACLE_3310_IDLE_SHA", target)
        self.assertNotIn("debug_ram", target)
        self.assertNotIn("TRACE_", target)

    def test_3330_gates_use_only_physical_first_boot_and_navigation_inputs(self):
        makefile = ((ROOT / "Makefile").read_text() + "\n"
                     + (ROOT / "gates.mk").read_text())
        self.assertIn("NOKI3330_FIRST_BOOT_KEYS := 1,2,3,4,5,enter", makefile)
        self.assertIn("0,1,0,1,2,0,0,2,wait600,enter", makefile)
        target = makefile.split("verify-3330-navigation:", 1)[1].split("\n\n", 1)[0]
        self.assertIn("wait4000,enter,wait900,down", target)
        self.assertIn("down,wait900,c", target)
        self.assertIn("ORACLE_3330_MESSAGES_SHA", target)
        self.assertIn("ORACLE_3330_IDLE_SHA", target)
        self.assertNotIn("debug_ram", target)
        self.assertNotIn("TRACE_", target)

    def test_3410_gates_reject_blank_frames_and_use_only_physical_keys(self):
        makefile = ((ROOT / "Makefile").read_text() + "\n"
                     + (ROOT / "gates.mk").read_text())
        self.assertIn("ORACLE_3410_IDLE_SHA ?= f8301b6c", makefile)
        self.assertIn("ORACLE_3410_MESSAGES_SHA ?= d4500edd", makefile)
        self.assertIn("ORACLE_3410_RETURN_IDLE_SHA ?= 14c1f25e", makefile)
        self.assertIn("! -name '*_z918_*' ! -name '*_ff918_*'", makefile)

        frontier = makefile.split("verify-3410-frontier:", 1)[1].split("\n\n", 1)[0]
        self.assertIn("POST_READY_KEYS=end", frontier)
        self.assertIn("ORACLE_3410_IDLE_SHA", frontier)

        target = makefile.split("verify-3410-navigation:", 1)[1].split("\n\n", 1)[0]
        self.assertIn("POST_READY_KEYS=enter", target)
        self.assertIn("enter,wait1000,end", target)
        self.assertIn("ORACLE_3410_MESSAGES_SHA", target)
        self.assertIn("ORACLE_3410_RETURN_IDLE_SHA", target)
        self.assertNotIn("debug_ram", target)
        self.assertNotIn("TRACE_", target)

    def test_harness_audits_the_physical_3210_sram_boundary(self):
        self.assertIn("install_read_tap(0x120000, 0x17ffff", self.harness)
        self.assertIn("install_write_tap(0x120000, 0x17ffff", self.harness)
        self.assertIn("upper_ram_reads", self.harness)
        self.assertIn("upper_ram_writes", self.harness)

    def test_buzzer_fixture_uses_only_mapped_mad2_registers(self):
        self.assertIn("NOKIA_DCT3_BUZZER_FIXTURE_AT", self.harness)
        for address in ("0x20015", "0x2001c", "0x2001d", "0x2001e"):
            self.assertIn(f"space:write_u8({address}", self.harness)

    def test_rtc_fixture_uses_ccont_gensio_transactions(self):
        fixture = self.harness.split("if rtc_fixture_at >= 0 then", 1)[1]
        fixture = fixture.split("if state_roundtrip_at >= 0 then", 1)[0]
        self.assertIn("space:write_u8(0x2002d", fixture)
        self.assertIn("space:write_u8(0x2002c", fixture)
        self.assertIn("ccont_write(0x0b, 1)", fixture)
        self.assertIn("ccont_write(0x0c, 12)", fixture)
        self.assertIn("ccont_write(0x0f, 0x50)", fixture)

    def test_mad2_reset_fixture_uses_only_the_mapped_controller_register(self):
        fixture = self.harness.split("if mad2_reset_fixture_at >= 0 then", 1)[1]
        fixture = fixture.split("if state_roundtrip_at >= 0 then", 1)[0]
        self.assertIn("space:write_u8(0x20001", fixture)
        self.assertNotIn("debug_ram", fixture)

    def test_mad2_watchdog_fixture_uses_only_the_mapped_controller_register(self):
        fixture = self.harness.split("if mad2_watchdog_fixture_at >= 0 then", 1)[1]
        fixture = fixture.split("if state_roundtrip_at >= 0 then", 1)[0]
        self.assertIn("space:write_u8(0x20003, 0x01)", fixture)
        self.assertNotIn("debug_ram", fixture)

    def test_interactive_target_uses_standard_mame_input(self):
        makefile = ((ROOT / "Makefile").read_text() + "\n"
                     + (ROOT / "gates.mk").read_text())
        target = makefile.split("run-interactive:", 1)[1].split("\n\n", 1)[0]
        self.assertIn("INTERACTIVE_MAME_ARGS", target)
        self.assertIn("PRESERVE_NVRAM=1", target)
        self.assertNotIn("autoboot_script", target)
        self.assertNotIn("POST_READY_KEYS", target)


if __name__ == "__main__":
    unittest.main()
