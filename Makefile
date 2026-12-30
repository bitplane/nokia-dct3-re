SHELL := /bin/bash

# Pinned MAME — fetched from upstream, with the local Nokia driver source set overlaid.
MAME_REPO   ?= https://github.com/mamedev/mame.git
MAME_COMMIT ?= 58fca9a8a20f75ac2010980e1a2ec0465c595583
MAME_DIR    ?= mame
JOBS        ?= 4
DCT3_RESEARCH_TRACES ?= 1
DCT3_TEST_DRIVERS ?= 1

VENV   := .venv
SYSTEM_PYTHON ?= python3
# Tools need the venv's packages (capstone, numpy, Pillow); use it once
# `make venv` has created it, and the system interpreter before then.
PYTHON ?= $(if $(wildcard $(VENV)/bin/python),$(CURDIR)/$(VENV)/bin/python,$(SYSTEM_PYTHON))
# Shared native acceptance frontend; retain the earlier menu-only selector.
NSE1_MACHINE ?= $(if $(strip $(NSE1_MENU_MACHINE)),$(NSE1_MENU_MACHINE),nse1nc)
DRIVER := driver/nokia_dct3.cpp
MAME_PATCHES := patches/mame-nokia-dct3-driver-name.patch \
	patches/mame-arm7-pc-export.patch \
	patches/mame-intelfsh-geometry.patch \
	patches/mame-intelfsh-c3.patch \
	patches/mame-intelfsh-st.patch patches/mame-pcd8544-geometry.patch \
	patches/mame-sed1565.patch \
	patches/mame-nandflash-mu4.patch \
	patches/mame-i2cmem-write-cycle.patch \
	patches/mame-pulseaudio-input.patch \
	patches/mame-pulseaudio-exit.patch \
	patches/mame-sound-input-stride.patch \
	patches/mame-tms320c54x-build.patch \
	patches/mame-tms320c54x-test.patch \
	patches/mame-c54x-backend-bsp-test.patch \
	patches/mame-sed1565-test.patch \
	patches/mame-simi-test.patch \
	patches/mame-nokia-dspif-test.patch \
	patches/mame-intelfsh-c3-test.patch \
	patches/mame-nandflash-test.patch \
	patches/mame-nse5-rom4-compat.patch \
	patches/mame-nsm3d-runtime-hle.patch \
	patches/mame-nsm2-staged.patch \
	patches/mame-nsb6-staged.patch \
	patches/mame-nsm3-staged.patch \
	patches/mame-nsm3-native-rom6.patch \
	patches/mame-npe3-staged.patch \
	patches/mame-npe3-native-rom6.patch \
	patches/mame-nsm2-native-rom6.patch \
	patches/mame-nsm2-raw-agch.patch \
	patches/mame-npe3-reference-clock.patch \
	patches/mame-npe3-adc-fixtures.patch \
	patches/mame-npe3-compare-fixtures.patch \
	patches/mame-npe3-bcch-fixture.patch \
	patches/mame-npe3-broadcast-fixture.patch \
	patches/mame-npe3-transmit-candidate.patch \
	patches/mame-npe3-raw-agch.patch \
	patches/mame-libgsm-build.patch \
	patches/mame-nse1-external-pcm-fixture.patch \
	patches/mame-nse2-model.patch \
	patches/mame-nse2-native-model.patch \
	patches/mame-c54x-isa-test.patch \
	patches/mame-c54x-test-compositions.patch \
	patches/mame-c54x-firmware-registration.patch \
	patches/mame-c54x-serial-test.patch \
	patches/mame-nsm3-adc-fixtures.patch \
	patches/mame-nsm3-fcch-fixture.patch \
	patches/mame-nsm3-fcch-sch-fixture.patch \
	patches/mame-arm7-current-pc.patch \
	patches/mame-rom6-sibling-trials.patch \
	patches/mame-nsm3-raw-agch.patch \
	patches/mame-arm7-fetch.patch \
	patches/mame-intelfsh-plain-array.patch \
	patches/mame-nsm3d-native-rom6.patch \
	patches/mame-nmp5-native-rom6.patch \
	patches/mame-nhm9-native-rom6.patch \
	patches/mame-nhm9-lab.patch \
	patches/mame-nsm4-native-rom6.patch \
	patches/mame-nmp5-lab.patch \
	patches/mame-nhm5-native-rom6.patch \
	patches/mame-nhm5-lab.patch \
	patches/mame-nhm6-native-rom6.patch \
	patches/mame-nhm2-nsm5-native-rom6.patch \
	patches/mame-nsb7-native-rom6.patch \
	patches/mame-nsb7-lab.patch \
	patches/mame-nsb1-lab.patch \
	patches/mame-nsm1-lab.patch \
	patches/mame-nsm4-lab.patch \
	patches/mame-nse1-no-cell.patch \
	patches/mame-rom4-sibling-mcu.patch \
	patches/mame-rom4-sibling-normals.patch \
	patches/mame-rom6-lab-normals.patch \
	patches/mame-rom6-lab-normals-2.patch \
	patches/mame-rom6-lab-normals-3.patch \
	patches/mame-rom6-lab-normals-4.patch \
	patches/mame-rom6-lab-normals-5.patch \
	patches/mame-rom6-lab-normals-6.patch \
	patches/mame-textbuf-wrap-carry.patch \
	patches/mame-intelfsh-st-interleave.patch
LIB_COMPONENTS := lib/util/gsmfr.cpp lib/util/gsmfr.h
CPU_COMPONENTS := cpu/tms320c54x/tms320c54x.cpp \
	cpu/tms320c54x/tms320c54x.h cpu/tms320c54x/tms320c54x_decode.h cpu/tms320c54x/tms320c54x_gates.h \
	cpu/tms320c54x/tms320c54x_replay.h cpu/tms320c54x/tms320c54x_replay_impl.h cpu/tms320c54x/tms320c54x_serial.h \
	cpu/tms320c54x/tms320c54x_dasm.cpp cpu/tms320c54x/tms320c54x_dasm.h
DRIVER_COMPONENTS := $(filter-out driver/nokia_dct3_trace_config.h,$(wildcard driver/nokia_dct3*.h driver/nokia_dct3_research.cpp)) \
	driver/nokia_ccont.cpp driver/nokia_ccont.h \
	driver/nokia_cobba.cpp driver/nokia_cobba.h \
	driver/nokia_hagar.cpp driver/nokia_hagar.h driver/nokia_hagar_command_state.h \
	driver/nokia_mfi_rx.cpp driver/nokia_mfi_rx.h driver/nokia_mfi_rx_state.h \
	driver/nokia_rf_lab_signal.h \
	driver/nokia_rf_lab_tx.h driver/nokia_rf_lab_tch.h \
	driver/gsm_rach.h \
	driver/gsm_normal_p27.h \
	driver/nokia_rf_lab_bcch.h \
	driver/nokia_dsp_backend.h \
	driver/gsm_subscription_storage.h \
	driver/nokia_dsp_c54x.cpp driver/nokia_dsp_c54x.h \
	driver/nokia_dsp_control_state.h \
	driver/nokia_dsp_fire_state.h \
	driver/nokia_dsp_compare_clock.h \
	driver/tms320c54x_bsp_state.h \
	driver/nokia_dsp_hle.cpp driver/nokia_dsp_hle.h \
	driver/nokia_record_codec.h \
	driver/nokia_dsp_staged.cpp driver/nokia_dsp_staged.h \
	driver/nokia_dspif.cpp driver/nokia_dspif.h \
	driver/nokia_external_service.cpp driver/nokia_external_service.h \
	driver/nokia_gsm_call_adapter.cpp driver/nokia_gsm_call_adapter.h \
	driver/nokia_lab_call_host.cpp driver/nokia_lab_call_host.h \
	driver/nokia_gensio.cpp driver/nokia_gensio.h \
	driver/gsm_a3a8.cpp driver/gsm_a3a8.h \
	driver/gsm_a5.cpp driver/gsm_a5.h \
	driver/gsm_cell_broadcast.cpp driver/gsm_cell_broadcast.h \
	driver/gsm_ems.cpp driver/gsm_ems.h \
	driver/gsm_mobility.h \
	driver/gsm_mm_authentication.cpp driver/gsm_mm_authentication.h \
	driver/gsm_sms_transport.cpp driver/gsm_sms_transport.h \
	driver/gsm_supplementary.cpp driver/gsm_supplementary.h \
	driver/gsm_subscriber.h \
	driver/gsm_tch_f_l1.cpp driver/gsm_tch_f_l1.h \
	driver/gsm_xcch_l1.cpp driver/gsm_xcch_l1.h \
	driver/nokia_gsm_fr_codec.h \
	driver/nokia_gsm_network.cpp driver/nokia_gsm_network.h \
	driver/nokia_gsm_session.cpp driver/nokia_gsm_session.h \
	driver/nokia_gsm_voice_peer.cpp driver/nokia_gsm_voice_peer.h \
	driver/nokia_lapdm_link.cpp driver/nokia_lapdm_link.h \
	driver/nokia_kbgpio.cpp driver/nokia_kbgpio.h \
	driver/nokia_mad2.cpp driver/nokia_mad2.h \
	driver/nokia_mad2_pcm.cpp driver/nokia_mad2_pcm.h \
	driver/tms320c54x_dma.cpp driver/tms320c54x_dma.h \
	driver/tms320c54x_mcbsp.cpp driver/tms320c54x_mcbsp.h \
	driver/tlv320aic23.cpp driver/tlv320aic23.h \
	driver/nokia_mbus.cpp driver/nokia_mbus.h \
	driver/nokia_mbus_terminal.cpp driver/nokia_mbus_terminal.h \
	driver/nokia_pup.cpp driver/nokia_pup.h \
	driver/nokia_radio_peer.cpp driver/nokia_radio_peer.h driver/nokia_radio_timing.h \
	driver/nokia_simi.cpp driver/nokia_simi.h \
	driver/nokia_sim_card.cpp driver/nokia_sim_card.h \
	driver/nokia_uif.cpp driver/nokia_uif.h \
	driver/nokia_dct3_trace.inc
C54X_TEST_COMPONENTS := $(wildcard tests/c54x/tms320c54x_test*.cpp tests/c54x/tms320c54x_test*.h tests/firmware/tms320c54x_test*.cpp tests/firmware/tms320c54x_test*.h)
C54X_SECTION ?= instruction_examples
empty :=
space := $(empty) $(empty)
comma := ,
TEST_DRIVER_COMPONENTS := $(C54X_TEST_COMPONENTS) $(wildcard tests/devices/*.cpp) tests/firmware/mu4_storage_test.cpp
PHONE ?= noki3210
BIOS ?=

LIBGSM_DIR := third_party/libgsm
LIBGSM_COMPONENTS := $(wildcard $(LIBGSM_DIR)/src/*.c $(LIBGSM_DIR)/inc/*.h) \
	$(LIBGSM_DIR)/COPYRIGHT $(LIBGSM_DIR)/README.md
# Standalone codec tests use the same bundled sources as the MAME project.
LIBGSM_ARCHIVE := scratchpad/libgsm/libgsm.a
LIBGSM_OBJECTS := $(patsubst $(LIBGSM_DIR)/src/%.c,scratchpad/libgsm/%.o,$(wildcard $(LIBGSM_DIR)/src/*.c))

# Bring-your-own firmware (see roms/README.md). Git-ignored.
ROM  ?= roms/3210f600a.fls
SWAP ?= roms/3210f600a_swap16.bin

RUN_DIR ?= run
SECONDS ?= 20
RUN_ENV ?=
RUN_VERBOSE ?= 0
RUN_EXTRA_ARGS ?=
RUN_NVRAM_DIR ?= $(abspath $(RUN_DIR))/nvram
# The isolated runner otherwise rebases relative MAME paths against MAME_DIR.
# Unlike make's abspath function, realpath treats a quoted space as path data.
RUN_NVRAM_ABSPATH = $(shell realpath -m -- "$(RUN_NVRAM_DIR)")
# Resolve lazily so target-specific PHONE/BIOS values are honored. Never clean
# a guessed namespace when a selection is invalid or its declaration unknown.
NVRAM_SYSTEM = $(or $(shell $(PYTHON) tools/dct3_products.py --nvram-system '$(PHONE)' --bios '$(BIOS)'),$(error Cannot resolve NVRAM namespace for $(PHONE) BIOS=$(BIOS)))
NVRAM_SYSTEM_5210 := nsm5sdsp_3
PRESERVE_NVRAM ?= 0
PROVISIONED_IMEI_PREFIX ?=
ERASED_IDENTITY_SECURITY_CODE ?=
EEPROM_BASENAME ?= $(if $(filter 501,$(BIOS)),3210 v501 eeprom.bin,3210 v600 eeprom.bin)
CENSUS_LOG ?=
CENSUS_MANIFESTS ?= tools/run_manifests/external-service.json tools/run_manifests/deep-gsm.json
FRONTIER_EVENT_INVENTORIES := \
	--inventory-status 0x0732 --inventory-status 0x03ab \
	--inventory-status 0x12b4 --inventory-status 0x32b4 --inventory-status 0x72b4 \
	--inventory-status 0x0bcc --inventory-status 0x13f8 --inventory-status 0x0348 \
	--inventory-status 0x012b --inventory-status 0x212b --inventory-status 0x612b

# Stable, git-ignored PNG of the latest LCD frame — promoted after every run so an
# external `watch chafa progress_latest_frame.png` updates live.
FRAME_PNG ?= progress_latest_frame.png

# Regression oracle: sha256 prefix of the promoted LCD frame from `make run`.
# A blank/un-provisioned 3210 deterministically reaches CONTACT SERVICE here.
ORACLE_MMI_MENU_STABLE_SHA ?= 305c12459700027431ef9c04132bcceb7e2157ef87debf2cdf1ae438b8bd8d3f
ORACLE_RADIO_OPERATOR_CROP_SHA ?= 59dd0d4f80f705c98be148c7f60f3171d2b66d7a434fba51feef7a0134ada9a8
ORACLE_STRUCT ?= oracles/noki3210-default.struct
ORACLE_FRONTIER_STRUCT ?= oracles/noki3210-frontier.struct
ORACLE_V501_STRUCT ?= oracles/noki3210-v501-smoke.struct
ORACLE_3310_IDLE_SHA ?= 24abe450bb26d0b04da4665ceb484a2f65207b07acdeb8150e60afee868c9c22
ORACLE_3310_MENU_SHA ?= e0890d021f0e11de1978f9ecbcfa0321191ac3741da1379f82337c715079851a
ORACLE_3310_PHONEBOOK_NAV_SHA ?= 346775d05d0e25b4c18d6c499faa2c25b2b4341b17c358b739b586d329a741bc
ORACLE_3310_ANSWERED_UI_SHA ?= a9330101aff6ef85f7bc8625794c707a3a7a45f9b426be0548b2af1a86dfb0f5
ORACLE_3330_IDLE_SHA ?= 04ee0e57cce0070de4651e58e7a8a4e3e6a559ee6496c47483d1fa2fcff00339
ORACLE_3330_MESSAGES_SHA ?= 61d28951699e81a78dbafa8b094cc2690b53f41ec2f61bbb5599e0bb61d569a0
ORACLE_3330_SECURITY_LEVEL_SHA ?= 534136e65c9684159088e4762302388de9fa9c778fcb63e0712a246ab836cdbb
ORACLE_3410_IDLE_SHA ?= f8301b6c4314a28056c16234e2561fa6d48eeb2d13e946353eb7d3ccbc28f767
ORACLE_3410_MESSAGES_SHA ?= d4500eddc39090d3604fd9c79a974242f484d16e8a490cb0d4cb0e91b2d4d89e
# Returning from Messages reaches a different centisecond animation phase from
# the unattended boot-idle capture. Keep the two lifecycle points explicit.
ORACLE_3410_RETURN_IDLE_SHA ?= 14c1f25e86f21ea7b52909b37fb624fcc9940668f9df19831a1f64b16913fd87
# The validated default profile completes Location Updating and displays the
# laboratory operator; the pre-radio Menu and Messages screens remain stable.
ORACLE_5210_IDLE_SHA ?= 08737c08772c99df2b41fc8560587820c2c209f5f74c12893a657bd6f623e555
ORACLE_5210_MENU_SHA ?= c74ae44fbfc72442195e3c981e9632508bde61da87a70b7c567a2a70d9a7aa53
ORACLE_5210_POWER_MENU_SHA ?= 7d9260d392b624fe14147a3964a7806e9aca50ccfdc18e04d0b791f98cc55ece
ORACLE_5210_MESSAGES_SHA ?= 494293702203e9523e1aeac70e2ee6ac31fff573165288d97ba71dc4402e1c62
ORACLE_5210_INCOMING_SMS_SHA ?= 7db0fa47c44874cdecbe87c66cb406ccf1def9d92c715d19d6fa82c718471fd1
ORACLE_5210_SMS_READ_SHA ?= 6a101291e5215012ec718748cca30958cf55e688c0075678c34bcd30c2c9eea3
# 'calling' blinks under the caller: text-off and text-on phases.
ORACLE_5210_RINGING_SHA ?= e718b473da96dd768aab2cc5f27277618810b2853273706314851d13100b950b,1617c0312a2bc1ed203df4e42874561ecbf1eca2c3e141b8faf6db2de8eee716
ORACLE_5210_ANSWERED_SHA ?= 075890c73db7970c3c322ebbe81951485b60e2382fdf8b161fa473ceb508b647
ORACLE_5210_PHONEBOOK_SHA ?= c8b104ab32fcb9b23b1053547433661ec4fab5bf1947df04ea8c851a41a762b0
ORACLE_5210_USSD_RAW_SHA ?= db9fb15970ea4c4a833c19c133030955305ade650c48f25c37ec0d2114773723
ORACLE_3330_DSP_MISSING_SHA ?= 7e3ade861af1e0e47c76100c7a7c7f8c7719c1c497e02d1024ab91c1e55c1f8e
ORACLE_3410_DSP_MISSING_SHA ?= dd5322bd6175d71dfea6d222d0572eab6fa787f3e2321f52fc6a7acd08600252
ORACLE_2100_POST_SERVICE_SHA ?= 28b1f0c642a34dfcf5206859ced058646b115c908d0b05b5ef6201f796180c21
ORACLE_2100_SECURITY_REJECT_SHA ?= 2b8b3e2b6cd7cfd8f6066bd98e8a996750aee9c056e40faeb8235a36df5d8f92
ORACLE_2100_LATE_PROMPT_SHA ?= 7f1a17407a947069c2c714767ef4068ad21dd030cba848d754239100728f3737
ORACLE_2100_LATE_DIGITS_SHA ?= b2c7b7615f8984081ec1aacd99f14291b99f82c9979abd3f3af0b0f35aee6e64
ORACLE_6210_LAB_SMS_READ_SHA ?= d48459d0da2edefcec2e62cb2020f5b4b1f44a3dc84c36805027a27eecabc6bf
ORACLE_6210_LAB_SMS_SENT_SHA ?= 46a227f1f0fc4425da78a731ecafa6943fa7cd5befcbe7e7ae2bea270beded26
ORACLE_3610_CONTACT_SERVICE_SHA ?= dd5322bd6175d71dfea6d222d0572eab6fa787f3e2321f52fc6a7acd08600252

# The acquired virgin NHM-6 PMM legitimately requests its stored 12345 phone
# code, then a time and date. These are physical keypad transactions through
# firmware editors; keeping the sequence named makes the lengthy first-boot
# precondition reviewable in every 3330 gate.
NOKI3330_FIRST_BOOT_KEYS := 1,2,3,4,5,enter,wait8000,1,2,0,0,enter,wait1200,0,1,0,1,2,0,0,2,wait600,enter
# Preserved RTC skips the time/date editors; acknowledge Code accepted before Menu.
NOKI3330_COLD_SETUP_KEYS := 1,2,3,4,5,enter,wait4000,enter
NOKI3330_SECURITY_SETTINGS_KEYS := $(NOKI3330_FIRST_BOOT_KEYS),wait4000,enter,wait700,6,wait700,3,wait700,5,wait700,enter,wait700,1,2,3,4,5,enter
NOKI3330_SMS_READ_KEYS := $(NOKI3330_COLD_SETUP_KEYS),wait1200,enter,wait800,down,wait800,enter,wait800,down,wait800,enter,wait800,enter
NOKI3330_SMS_DELETE_KEYS := $(NOKI3330_SMS_READ_KEYS),wait1000,enter,wait800,enter,wait800,enter
NOKI3330_SMART_SAVE_KEYS := $(NOKI3330_COLD_SETUP_KEYS),wait4000,enter,wait800,down,wait800,enter,wait1200,enter,wait1200,enter,wait1200,enter
NOKI3330_SMART_PLAY_KEYS := $(NOKI3330_COLD_SETUP_KEYS),wait4000,enter,wait800,5,wait800,4,wait1000,enter,wait1200,enter,wait1200,enter
NOKI3330_FIRST_BOOT_INPUT := NOKIA_DCT3_POST_READY_KEY_DELAY_MS=12000 \
	NOKIA_DCT3_POST_READY_KEY_DURATION_MS=220 NOKIA_DCT3_POST_READY_KEY_GAP_MS=280

# NHM-2 v5.46 radio gates share one product, the physical End action needed to
# dismiss virgin-PMM setup, and the independently evidenced COBBA-GJP digital
# bus geometry. Individual targets still own their fixture, duration and
# semantic checker.
NOKI3410_RADIO_INPUT := NOKIA_DCT3_POST_READY_KEYS=end \
	NOKIA_DCT3_POST_READY_KEY_DELAY_MS=16000 \
	NOKIA_DCT3_POST_READY_KEY_DURATION_MS=200
COBBA_GJP_PCM_CHECK_ARGS := --data-clock 1000000 --frame-clock 8000 \
	--frame-clocks 125 --sync-clocks 1 --word-clocks 16

# The validated 3210 device composition and calibrated boot values are product
# defaults in the machine configuration. Keep this alias while named research
# targets are normalized; it intentionally contributes no state-changing knobs.
FRONTIER_ENV :=

BOOT_ENV := NOKIA_DCT3_LUA_QUIET=1

# Explicit missing-hardware profile retained for the CONTACT SERVICE oracle.
# CCONT readiness is a reset-time device input; the peer devices are disabled
# at their ordinary boundaries. No firmware state is changed.
CONTACT_SERVICE_ARGS := -cfg_directory ../fixtures/contact_service
RADIO_PAGING_ARGS := -cfg_directory ../fixtures/radio_paging
RADIO_RESELECTION_SAME_LAC_ARGS := -cfg_directory ../fixtures/radio_reselection_same_lac
RADIO_RESELECTION_DIFFERENT_LAC_ARGS := -cfg_directory ../fixtures/radio_reselection_different_lac
RADIO_RESELECTION_LOSS_RECOVERY_ARGS := -cfg_directory ../fixtures/radio_reselection_loss_recovery
RADIO_RESELECTION_PAGING_ARGS := -cfg_directory ../fixtures/radio_reselection_paging
RADIO_AUTHENTICATION_ARGS := -cfg_directory ../fixtures/radio_authentication
RADIO_INCOMING_CALL_ARGS := -cfg_directory ../fixtures/radio_incoming_call
RADIO_INCOMING_CALL_ANSWERED_ARGS := -cfg_directory ../fixtures/radio_incoming_call_answered
RADIO_OUTGOING_CALL_ARGS := -cfg_directory ../fixtures/radio_outgoing_call
RADIO_OUTGOING_BUSY_ARGS := -cfg_directory ../fixtures/radio_outgoing_busy
RADIO_OUTGOING_NO_ANSWER_ARGS := -cfg_directory ../fixtures/radio_outgoing_no_answer
RADIO_OUTGOING_SERVICE_REJECT_ARGS := -cfg_directory ../fixtures/radio_outgoing_service_reject
RADIO_OUTGOING_DELAYED_BUSY_ARGS := -cfg_directory ../fixtures/radio_outgoing_delayed_busy
RADIO_OUTGOING_HOST_ADAPTER_ARGS := -cfg_directory ../fixtures/radio_outgoing_host_adapter
HOST_CALL_CONFIG_ARGS ?= $(RADIO_OUTGOING_HOST_ADAPTER_ARGS)
HOST_RELEASE_SECURITY_CHECK ?= :
HOST_TWO_CALL_SECURITY_CHECK ?= :
HOST_CALL_ADAPTER_PORT ?= 18080
HOST_CALL_ADAPTER_THROTTLE ?= -nothrottle
HOST_CALL_TERMINATION_PORT ?= 18081
HOST_CALL_ALERTING_TERMINATION_PORT ?= 18082
HOST_CALL_MEDIA_PORT ?= 18083
HOST_CALL_RECONNECT_PORT ?= 18084
HOST_CALL_TWO_CALLS_PORT ?= 18085
HOST_CALL_3410_PORT ?= 18086
HOST_CALL_3310_PORT ?= 18087
HOST_CALL_3330_PORT ?= 18088
HOST_CALL_PHYSICAL_MEDIA_PORT ?= 18089
HOST_CALL_INCOMING_PORT ?= 18090
HOST_CALL_BUSY_FORWARD_PORT ?= 18091
HOST_CALL_UNREACHABLE_FORWARD_PORT ?= 18092
HOST_SMS_PORT ?= 18093
HOST_USSD_PORT ?= 18094
HOST_USSD_RESTORE_PORT ?= 18095
HOST_INCOMING_USSD_PORT ?= 18096
HOST_INCOMING_USSD_TEXT ?= Host notice
SIP_PROJECT_DIR ?= $(abspath tmp/sip-build/pjproject-2.16)
SIP_PJSUA_BIN ?= $(abspath $(firstword $(wildcard $(SIP_PROJECT_DIR)/pjsip-apps/bin/pjsua-*)))
SIP_PYTHON_PATH ?= $(abspath $(SIP_PROJECT_DIR)/pjsip-apps/src/swig/python):$(abspath $(firstword $(wildcard $(SIP_PROJECT_DIR)/pjsip-apps/src/swig/python/build/lib.*)))
export SIP_PROJECT_DIR SIP_PJSUA_BIN SIP_PYTHON_PATH
SIP_HANDSET_RUNNER_ARGS ?=
SIP_HANDSET_KEYS ?= $(NOKI3210_OUTGOING_DIAL_KEYS)
SIP_HANDSET_CONFIG ?= ../fixtures/radio_outgoing_host_adapter
SIP_HANDSET_SECONDS ?= 45
SIP_HANDSET_SCRIPT ?= ../mame_nokia_dct3_input_exerciser.lua
SIP_HANDSET_SOUND ?= none
SIP_HANDSET_MACHINE ?= noki3210
SIP_HANDSET_BIOS ?=
SIP_HANDSET_NVRAM_DIR ?= $(abspath $(RUN_DIR))/nvram
SIP_HANDSET_PRESERVE_NVRAM ?= 0
SIP_3330_INCOMING_KEYS ?= 1,2,3,4,5,enter,wait500,c,wait500,c,waitalerting,wait500,enter
SIP_3330_INCOMING_RUNNER_ARGS ?= --incoming --product 3330
SIP_3330_INCOMING_SCRIPT ?= ../mame_nokia_dct3_input_exerciser.lua
SIP_3330_OUTGOING_RUNNER_ARGS ?= --product 3330
SIP_3330_OUTGOING_SCRIPT ?= ../mame_nokia_dct3_input_exerciser.lua
SIP_3410_INCOMING_KEYS ?= end,waitalerting,send
SIP_3410_INCOMING_RUNNER_ARGS ?= --incoming --product 3410
SIP_3410_INCOMING_SCRIPT ?= ../mame_nokia_dct3_input_exerciser.lua
SIP_HANDSET_KEY_DELAY_MS ?= 12000
SIP_HANDSET_KEY_DURATION_MS ?= 220
SIP_HANDSET_KEY_GAP_MS ?= 280
HOST_INCOMING_USSD_RESTORE_PORT ?= 18099
HOST_SMS_RESTORE_PORT ?= 18097
HOST_INCOMING_SMS_RESTORE_PORT ?= 18098
NOKI3210_UNLOCK_KEYS := 1,2,3,4,5,enter
NOKI3210_DIAL_KEYS := c,wait500,c,wait1000,5,5,5,1,2,3,4,enter
NOKI3210_INCOMING_READY_KEYS := $(NOKI3210_UNLOCK_KEYS),wait500,waitbuzzer
NOKI3210_OUTGOING_DIAL_KEYS := $(NOKI3210_UNLOCK_KEYS),wait1000,$(NOKI3210_DIAL_KEYS)
NOKI3210_OUTGOING_NO_ANSWER_KEYS := $(NOKI3210_OUTGOING_DIAL_KEYS),waitalerting,wait3000,enter

# Direct WebSocket runners do not enter through `make run`. Give them the same
# generated-artifact and NVRAM preparation contract without rebuilding MAME.
define prepare_host_run
$(MAKE) --no-print-directory prepare-run-files \
	PHONE=$(2) BIOS=$(3) RUN_DIR="$(1)" \
	RUN_NVRAM_DIR="$(if $(4),$(4),$(abspath $(1))/nvram)" PRESERVE_NVRAM=$(if $(5),$(5),0)
endef

RADIO_PCM_MISSING_ARGS := -cfg_directory ../fixtures/radio_pcm_missing
RADIO_INCOMING_CALL_DEGRADED_ARGS := -cfg_directory ../fixtures/radio_incoming_call_degraded
RADIO_INCOMING_SMS_ARGS := -cfg_directory ../fixtures/radio_incoming_sms
RADIO_INCOMING_EMS_ARGS := -cfg_directory ../fixtures/radio_incoming_ems
RADIO_INCOMING_SMART_MESSAGE_ARGS := -cfg_directory ../fixtures/radio_incoming_smart_message
DSP_SERVICE_MISSING_ARGS := -cfg_directory ../fixtures/dsp_service_missing
NSE8_SMS_UNLOCK_KEYS := $(NOKI3210_UNLOCK_KEYS)
NSE8_SMS_READ_KEYS := $(NSE8_SMS_UNLOCK_KEYS),wait9000,enter,wait1200,enter
NSE8_SMS_DELETE_PROMPT_KEYS := $(NSE8_SMS_READ_KEYS),wait1200,enter,wait1200,enter
NSE8_SMS_DELETE_KEYS := $(NSE8_SMS_DELETE_PROMPT_KEYS),wait1200,enter
NSE8_SMS_COLD_READ_KEYS := $(NSE8_SMS_UNLOCK_KEYS),wait5000,enter,wait800,down,wait800,enter,wait800,down,wait800,enter,wait1200,enter,wait1200,enter

MAME_ARGS := $(PHONE) -rompath roms -log -video none -sound none \
	-keyboardprovider none -mouseprovider none -lightgunprovider none \
	-joystickprovider none -midiprovider none -skip_gameinfo -nothrottle \
	-autoboot_script ../mame_nokia_dct3_input_exerciser.lua $(if $(BIOS),-bios $(BIOS)) \
	$(if $(filter 1,$(RUN_VERBOSE)),-verbose)
INTERACTIVE_MAME_ARGS := $(PHONE) -rompath roms -window -resolution 672x384 \
	-keepaspect -skip_gameinfo $(if $(BIOS),-bios $(BIOS))
INTERACTIVE_NVRAM_DIR ?= $(abspath run_interactive/nvram)
INTERACTIVE_EXTRA_ARGS ?=

.PHONY: help venv download-mame overlay eeprom-profile normalize-2100 normalize-3330 normalize-3410 normalize-5210 roms build swap16 census gates gate-parity controller-census ccont-static-census ccont-runtime-census mad2-census mad2-static-census board-io-static-census dsp-census census-docs evidence-check test-tools prepare-run-files prepare-run-nvram run run-prebuilt run-captured run-prebuilt-captured run-frontier run-interactive call-bridge smoke smoke-3310-639 smoke-3330e smoke-3210-v501 audit-roms audit-dsp-roms audit-dsp-rom4 check-dsp-rom4-cosim frame watch verify verify-ccont verify-ccont-watchdog verify-ccont-rtc verify-ccont-mask verify-alarm verify-power-lifecycle verify-power-lifecycle-v501 verify-charger-lifecycle verify-charger-wake verify-gensio verify-display verify-dsp-transport verify-dsp-memory-upload verify-dsp-speech-control-static verify-cell-broadcast-static verify-gsm-fr-codec verify-gsm-tch-f-l1 verify-gsm-a5 verify-gsm-xcch-l1 verify-gsm-mobility verify-gsm-sms-transport verify-radio-periodic-location-update verify-radio-a5-1-incoming-call verify-radio-a5-1-state verify-dsp-bootstrap-3310 verify-3310-radio-registration verify-3330-radio-registration-preserved verify-3330-radio-registration-state verify-3330-radio-unsuitable-cells verify-3310-radio-paging verify-3330-radio-paging verify-3330-radio-paging-preserved verify-3330-radio-paging-state verify-3330-radio-paging-negatives verify-3310-radio-incoming-call-boundary verify-3310-radio-incoming-call-ui verify-3310-radio-incoming-call-lifecycle verify-3310-radio-media-resilience verify-3310-radio-physical-duplex verify-3310-frontier verify-3310-menu verify-3310-navigation verify-3330-frontier verify-3330-navigation verify-3410-frontier verify-3410-menu verify-3410-navigation verify-dsp-tone verify-radio-registration verify-radio-paging verify-radio-incoming-call verify-radio-incoming-ringing verify-radio-incoming-call-answered verify-radio-incoming-call-lifecycle verify-radio-incoming-call-lifecycle-v501 verify-radio-call-state-roundtrip verify-radio-pcm-missing verify-radio-degraded-speech verify-radio-physical-uplink verify-radio-physical-uplink-one verify-radio-incoming-sms verify-radio-incoming-smart-message verify-radio-operator verify-mad2 verify-mad2-interrupts verify-mad2-clocks verify-mad2-sleep verify-mad2-timer1 verify-mad2-reset verify-mbus verify-2100-mbus verify-buzzer verify-3210-v501 verify-frontier verify-frontier-stability verify-mmi-menu verify-mmi-menu-501 verify-sim-phonebook verify-structure verify-structure-subset clean clean-build
.PHONY: verify-model-frontier-state verify-model-frontier-negative
.PHONY: check-c54x-core prepare-c54x-rom4-fixture check-c54x-rom4-execute check-c54x-rom4-cold-execute check-c54x-rom4-coherent check-c54x-rom4-rf-boundary check-c54x-observed-coverage check-c54x-cross-rom verify-5110-menu verify-5110-lab-registration verify-5110-out-of-box verify-rom4-out-of-box verify-5110i-lab-registration verify-6130-lab-registration verify-5130-lab-registration verify-6190-lab-registration verify-5190-lab-registration verify-6150-lab-registration verify-6150-lab-call verify-6130-lab-call verify-5130-lab-call verify-6190-lab-call verify-5190-lab-call verify-5110i-lab-incoming-call verify-5110i-lab-call verify-5110-lab-incoming-call verify-5110-lab-traffic-call verify-5110-lab-traffic-state verify-5110-lab-host-call verify-5110-lab-sip-call verify-5110-lab-host-outgoing-call verify-5110-lab-sip-outgoing-call verify-6210-lab-sip-call verify-6210-lab-sip-outgoing-call verify-6210-lab-sip-soak soak-lab soak-lab-all verify-6210-lab-sms verify-8850-native-menu verify-5110-save-state verify-5110-power-lifecycle verify-5110-late-input check-c54x-rom4-transform check-c54x-rom4-snapshot check-c54x-opcode-coverage
.PHONY: storage-static-census mad2-residual-census
.PHONY: verify-eeprom
.PHONY: smoke-5210e
.PHONY: verify-3330-radio-registration
.PHONY: verify-radio-periodic-location-update-state verify-3410-radio-periodic-location-update
.PHONY: verify-cobba-control verify-gsm-a3a8 verify-radio-authentication-boundary verify-3310-radio-authentication-boundary verify-6110-bootstrap-capture
.PHONY: verify-3330-radio-incoming-call-lifecycle
.PHONY: verify-3410-radio-incoming-call-lifecycle verify-3410-radio-a5-1-incoming-call verify-3410-radio-physical-duplex verify-3410-radio-outgoing-physical-duplex
.PHONY: verify-3330-radio-media-resilience verify-3330-radio-physical-duplex verify-3330-radio-outgoing-physical-duplex verify-5210-radio-media-resilience verify-5210-radio-physical-duplex verify-5210-radio-outgoing-physical-duplex
.PHONY: verify-3410-radio-registration verify-3410-radio-registration-preserved
.PHONY: verify-3410-radio-registration-state verify-3410-radio-unsuitable-cells
.PHONY: verify-3410-radio-paging verify-3410-radio-paging-preserved
.PHONY: verify-3410-radio-paging-state verify-3410-radio-paging-negatives
.PHONY: normalize-3610 smoke-3610 verify-3610-frontier verify-3610-dsp-service verify-3610-discovery verify-3610-service-control verify-3610-application verify-3610-mbus verify-3610-storage-boundary
.PHONY: smoke-2100
.PHONY: verify-2100-frontier verify-2100-interactive verify-2100-v521-bootstrap verify-2100-late-input
.PHONY: verify-radio-outgoing-call-lifecycle verify-radio-outgoing-call-state
.PHONY: verify-radio-a5-1-outgoing-call
.PHONY: verify-radio-a5-1-sdcch-state
.PHONY: verify-3310-radio-a5-1-incoming-call verify-3330-radio-a5-1-incoming-call
.PHONY: verify-3310-radio-a5-1-outgoing-call verify-3330-radio-a5-1-outgoing-call
.PHONY: verify-3410-radio-a5-1-outgoing-call
.PHONY: verify-radio-outgoing-call-busy verify-radio-outgoing-call-no-answer
.PHONY: verify-radio-outgoing-call-service-reject
.PHONY: verify-radio-outgoing-call-no-answer-state
.PHONY: verify-radio-outgoing-call-delayed-decision-state
.PHONY: verify-radio-outgoing-call-host-adapter
.PHONY: verify-radio-outgoing-call-host-hostile
.PHONY: verify-radio-outgoing-call-host-local-end
.PHONY: verify-radio-outgoing-call-host-termination
.PHONY: verify-radio-outgoing-call-host-alerting-termination
.PHONY: verify-radio-outgoing-call-host-media
.PHONY: verify-radio-outgoing-call-host-reconnect
.PHONY: verify-radio-outgoing-call-host-alerting-reconnect
.PHONY: verify-radio-outgoing-call-host-media-restore
.PHONY: verify-radio-outgoing-call-host-release-restore
.PHONY: verify-radio-outgoing-call-host-two-calls
.PHONY: verify-radio-a5-1-host-release-restore
.PHONY: verify-radio-a5-1-host-two-calls
.PHONY: verify-radio-outgoing-call-host-physical-media
.PHONY: verify-radio-incoming-smart-message-state verify-radio-smart-message-application verify-radio-smart-message-application-state verify-radio-smart-message-invalid-rtpl verify-radio-smart-message-parser-quirks verify-radio-smart-message-envelopes verify-radio-smart-message-persistence verify-radio-smart-message-persistence-state verify-radio-smart-message-persistence-negatives verify-3310-radio-smart-message-application verify-3310-radio-smart-message-persistence verify-3410-radio-smart-message-application verify-3410-radio-smart-message-persistence
.PHONY: verify-radio-sms-inbox verify-radio-sms-inbox-state verify-radio-sms-inbox-negatives verify-radio-sms-sequential
.PHONY: verify-radio-outgoing-sms
.PHONY: verify-3410-radio-sms-inbox
.PHONY: verify-3310-radio-sms-inbox
.PHONY: verify-3330-radio-sms-transport verify-3330-radio-sms-inbox
.PHONY: verify-3310-radio-incoming-smart-message
.PHONY: verify-3330-radio-incoming-smart-message verify-3330-radio-smart-message-persistence
.PHONY: verify-3410-radio-incoming-smart-message
.PHONY: verify-3310-radio-outgoing-call-host-termination
.PHONY: verify-3330-radio-outgoing-call-host-termination
.PHONY: verify-3410-radio-outgoing-call-host-termination
.PHONY: verify-3410-radio-outgoing-call-host-media
.PHONY: verify-3310-radio-outgoing-call-lifecycle
.PHONY: verify-3330-radio-outgoing-call-lifecycle
.PHONY: verify-3410-radio-outgoing-call-lifecycle

help:
	@echo "make check-tracefree exclude firmware-PC probes and reproduce both 3210 menu oracles"
	@echo "DCT3_RESEARCH_TRACES=0 disables the trace quarantine (repository default: 1)"
	@echo "make venv           create .venv from requirements.txt (for tools/)"
	@echo "make build          clone MAME at the pin, overlay $(DRIVER), build"
	@echo "make build-handsets build without synthetic test drivers or firmware probes"
	@echo "make build-conformance explicitly include the processor/device/firmware benches"
	@echo "make build-c54x-isa build the generic CPU-only instruction bench"
	@echo "make swap16         derive $(SWAP) from $(ROM) (16-bit byteswap, for the static tools)"
	@echo "make census         build the 3210 v6.00 message-topology JSON/report"
	@echo "make controller-census exhaustively verify the 3210 controller dispatcher"
	@echo "make mad2-static-census extract paired-ROM direct MAD2 MMIO accesses"
	@echo "make mad2-residual-census check unresolved CTSI surfaces across five ROMs"
	@echo "make dsp-census     refresh the paired-ROM DSP shared-memory and packet reports"
	@echo "make census-docs    refresh the committed report; refuses missing scoped runtime"
	@echo "make evidence-check validate reviewed evidence ledgers and runtime manifests"
	@echo "make test-tools     run the static-tool and EEPROM-profile unit tests"
	@echo "make check-c54x-rom4-codec-tone verify native boot serial and physical tone-control boundaries; retains isolated evidence under RUN_DIR"
	@echo "make check-c54x-rom4-tone-levels verify physical Off/three-level native tone controls (no audio claim)"
	@echo "make check-c54x-rom4-pcm-clock verify native key-tone words under explicit external frames (not product clock wiring)"
	@echo "make check-c54x-rom4-pcm-restore verify exact active native DTMF word/time replay with external frames"
	@echo "make check-c54x-rom4-pcm-wire verify native DTMF under explicit 1 MHz edges (assumed sync/fan-out)"
	@echo "make check-c54x-rom4-clocked-boot verify pin-clocked native boot loopback, DTMF and replay"
	@echo "make check-c54x-rom4-staged-codec validate staged laboratory codec clocks and replay"
	@echo "make check-c54x-rom4-staged verify the reset-free ten-second staged DSP checkpoint"
	@echo "make check-c54x-backend-bsp verify native BSP frames, serial pins and save/load (no handset clock/audio claim)"
	@echo "make check-c54x-backend-requests verify slot pending storage and save/load (no physical request-map claim)"
	@echo "make check-c54x-serial-compare verify raw compare callbacks, cancellation and exact restoration"
	@echo "make check-c54x-rom4-transfers verify native timed descriptor consumption (no physical RF timing claim)"
	@echo "make verify-gsm-a3a8 verify the explicitly profiled laboratory A3/A8 example"
	@echo "make verify-radio-authentication-boundary reproduce organic 3210 authenticated registration"
	@echo "make verify-3310-radio-authentication-boundary reproduce organic 3310 authenticated registration"
	@echo "make verify-6110-bootstrap-capture validate a physical NSE-3 trace (CAPTURE=... RAW_TRACE=...)"
	@echo "make run-manifest-* reproduce named default/deep-gsm/contact/3330 evidence runs"
	@echo "make eeprom-profile build the synthetic 3210 24C128 image used by the oracle"
	@echo "make normalize-2100 extract the hash-pinned NAM-2 v5.84 MCU/PPM-E candidate"
	@echo "make normalize-3610 extract the hash-pinned NAM-1 v5.11 MCU/PPM-E candidate"
	@echo "make normalize-3330 extract the local Wintesla MCU/PPM/PMM record streams"
	@echo "make normalize-3410 extract the local Wintesla MCU/PPM/PMM record streams"
	@echo "make normalize-5210 extract the local Wintesla MCU/PPM/PMM record streams"
	@echo "make run            run the selected phone/profile into RUN_DIR=$(RUN_DIR)"
	@echo "make run-interactive open the provisioned 3210 in a persistent MAME window"
	@echo "make call-bridge    answer and loop GSM-FR for a host-adapter MAME run"
	@echo "make smoke-3310-639 bounded local 3310 v6.39 portability spike"
	@echo "make smoke-2100 bounded local NAM-2 v5.84 PPM-E bring-up"
	@echo "make verify-3610-frontier reproduce the NAM-1 v5.11 CONTACT SERVICE boundary"
	@echo "make verify-3610-dsp-service verify NAM-1 bootstrap and IRQ4 completion"
	@echo "make verify-3610-discovery verify NAM-1 request-derived D0 discovery"
	@echo "make verify-3610-service-control verify NAM-1 compact service completion"
	@echo "make verify-3610-application verify NAM-1 service registration and channel map"
	@echo "make verify-3610-mbus verify NAM-1 physical terminal startup exchange"
	@echo "make verify-3610-storage-boundary verify no direct NAM-1 product-flash bus access"
	@echo "make smoke-5210e bounded local 5210 v5.40 PPM E portability spike"
	@echo "make verify-5210-frontier boot the 5210 v5.40 profile to standby"
	@echo "make verify-5210-menu exercise the 5210 physical Menu key"
	@echo "make verify-5210-messages enter Messages through physical keys"
	@echo "make verify-5210-navigation enter Messages and return to standby"
	@echo "make verify-5210-radio-registration validate NSM-5 Location Updating"
	@echo "make verify-5210-radio-authentication validate NSM-5 authenticated registration"
	@echo "make verify-5210-radio-paging validate NSM-5 IMSI paging and release"
	@echo "make verify-5210-radio-incoming-sms validate NSM-5 MT SMS storage and UI"
	@echo "make verify-5210-radio-incoming-sms-read physically read the stored SMS"
	@echo "make verify-5210-radio-incoming-call-ringing validate incoming-call presentation"
	@echo "make verify-5210-radio-incoming-call-answered validate physical Answer UI"
	@echo "make verify-5210-radio-incoming-call-lifecycle validate Answer-to-End control"
	@echo "make verify-5210-radio-outgoing-call-lifecycle validate physical dial-to-End control"
	@echo "make verify-5210-radio-outgoing-sms validate the physical composer and SMS-SUBMIT"
	@echo "make verify-5210-save-state restore registered idle and enter Messages"
	@echo "make verify         check the explicit missing-hardware semantic profile"
	@echo "make verify-ccont   check the organic GENSIO/CCONT transaction contract"
	@echo "make ccont-static-census check the five-ROM CCONT descriptor surface"
	@echo "make ccont-runtime-census regenerate five-ROM organic register coverage"
	@echo "make board-io-static-census classify five-ROM PUP/KBGPIO/UIF/SELECT use"
	@echo "make storage-static-census classify five-ROM permanent-storage access"
	@echo "make verify-eeprom  check 24C128 page wrap, busy polling and persistence"
	@echo "make verify-ccont-watchdog check enabled watchdog service beyond 49 seconds"
	@echo "make verify-ccont-rtc check CCONT alarm programming and MAD2 IRQ2 delivery"
	@echo "make verify-ccont-mask check masked-pending delivery on CCONT IRQ2"
	@echo "make verify-alarm    set and ring a user alarm through organic keypad input"
	@echo "make verify-power-lifecycle check short-press UI and long-press shutdown behavior"
	@echo "make verify-power-lifecycle-v501 repeat the power gate on NSE-8 v5.01"
	@echo "make verify-charger-lifecycle check charger-present startup and power-key policy"
	@echo "make verify-charger-wake check powered-off charger restart and reset cause"
	@echo "make verify-gensio  check two-ROM endpoint and SELECT-register contracts"
	@echo "make verify-display check display-profile provenance and LCD serial transport"
	@echo "make verify-dsp-transport check DSPIF rings, completion and peer layering"
	@echo "make verify-cobba-control check opaque DSP-to-COBBA control transport"
	@echo "make verify-dsp-memory-upload check paired-ROM DSP-addressed image application"
	@echo "make verify-dsp-speech-control-static verify paired-ROM speech/channel fields"
	@echo "make verify-cell-broadcast-static verify the NSE-8 CBS task-22 consumer"
	@echo "make verify-gsm-fr-codec check the standards-based 20 ms PCM/frame boundary"
	@echo "make verify-gsm-tch-f-l1 check GSM-FR channel coding/interleaving/bursts"
	@echo "make verify-dsp-bootstrap-3310 check the local v6.39 58-exchange bootstrap"
	@echo "make verify-3310-radio-registration check NHM-5 Location Updating and steady camp"
	@echo "make verify-3410-radio-registration check NHM-2 Location Updating and steady camp"
	@echo "make verify-3410-radio-registration-state check NHM-2 acquisition/SDCCH save-state replay"
	@echo "make verify-3410-radio-unsuitable-cells check NHM-2 cell and assignment rejection"
	@echo "make verify-3410-radio-paging check NHM-2 PCH access and Paging Response"
	@echo "make verify-3310-frontier boot local v6.39 to its deterministic idle frame"
	@echo "make verify-5110-menu boot ROM4/C54x and open the NSE-1 Phone book menu (staged CPU by default; NSE1_MACHINE overrides composition)"
	@echo "make probe-c54x-timer-boundary run the timer_irq_mask section (no exact latency claim)"
	@echo "make verify-5110-late-input open the NSE-1 menu after the later idle interval (staged CPU by default; NSE1_MACHINE overrides composition)"
	@echo "make verify-5110-out-of-box  the ordinary noki5110, with no provisioned NVRAM, registers and carries the lab call"
	@echo "make verify-rom6-out-of-box the ordinary 8250, 3350 and 5510 register and carry the lab call, and the 8290 and 8855 register, with no provisioned NVRAM"
	@echo "make verify-rom4-out-of-box the ordinary 6130, 6190, 5190, 5110i and 5130 register and carry the lab call, and the 6150 registers, with no provisioned NVRAM"
	@echo "make verify-lab-coverage every ordinary lab phone survives no signal, and answers a page after losing and regaining it"
	@echo "make verify-5110-lab-registration complete native ROM4 Location Updating on the nse1ap5 laboratory BTS and show the lab operator"
	@echo "make verify-5110-lab-incoming-call page the registered nse1ap5, answer and end a call on SDCCH (no traffic channel)"
	@echo "make verify-5110-lab-traffic-call the same call assigned to TCH/F timeslot 1, with FACCH/SACCH, speech both ways and clearing"
	@echo "make verify-5110-lab-traffic-state save, replay and reload that call while ringing, connected and clearing"
	@echo "make verify-5110-lab-degraded-call  impair the traffic call both ways; native RXQUAL rises and speech recovers"
	@echo "make verify-5110-lab-host-call a host-protocol remote places the traffic call, swaps GSM-FR speech and hangs up"
	@echo "make build-mame      clone, overlay and build without installing ROMs"
	@echo "make build-6210      build-mame plus the C54x core profiled on the 6210 call (needs only the 6210 inputs)"
	@echo "make sip-build       build PJSIP and its Python binding under tmp/sip-build"
	@echo "make build-pgo       build, then recompile the C54x core with profile-guided optimisation (real-time native calls)"
	@echo "make try-6210        check the 6210 inputs, build, and report whether this host can hold a live call"
	@echo "make bench-6210-call this host's speed for the native 6210 call, as a fraction of real time (1.0 keeps up; APPROXIMATE=1 for the DSP's faster timing)"
	@echo "make run-6210-sip   the native 6210 as a live SIP phone in a MAME window (SIP_DESTINATION=uri for dialled calls)"
	@echo "make check-c54x-approximate check the DSP's approximate timing against the pipeline model on two lab calls"
	@echo "make verify-5110-lab-sip-call a real PJSUA SIP call through dct3_sip_bridge.py to the native handset (needs make sip-build)"
	@echo "make verify-5110-lab-host-outgoing-call the handset dials 123; a host-protocol remote answers; the handset hangs up"
	@echo "make verify-5110-lab-sip-outgoing-call the same dialled call to a real PJSUA SIP remote through dct3_sip_bridge.py"
	@echo "make verify-6210-lab-sip-call       a PJSUA SIP remote calls the 6210 on the ROM6 lab cell; it answers on TCH/F"
	@echo "make verify-6210-lab-sip-outgoing-call the 6210 dials a PJSUA SIP remote, talks and hangs up with End"
	@echo "make verify-6210-lab-sip-soak       six SIP calls, alternating direction, in one lean 6210 session (about 4 min)"
	@echo "make soak-lab SOAK_MODEL=nsm3 SOAK_MINUTES=30 SIP calls on one native lab handset, with health checks"
	@echo "make soak-lab-all SOAK_MINUTES=30  soak-lab on every promoted lab-call model in turn"
	@echo "make stress-state SOAK_MODEL=nmp5   restore random saves of a lab call run; every later save must match byte for byte"
	@echo "make stress-state-all              stress-state on every promoted lab-call model in turn"
	@echo "make verify-6210-lab-sms            native SMS on the 6210 lab cell: receive \"hello\", send \"A\" (about 1 min)"
	@echo "make verify-6210-lab-traffic-state save, replay and reload the 6210's lab call while ringing, connected and clearing"
	@echo "make verify-6210-lab-degraded-call  impair the 6210's traffic call both ways; native RXQUAL rises and speech recovers"
	@echo "make verify-6210-lab-physical-duplex host audio into the native 6210's MIC2 and out of EAR on a lab call (PulseAudio, ffmpeg)"
	@echo "make verify-8850-native-menu      own 8850 uploads on the acquired ROM6 DSP; security code and Menu frames (bounded to 30 s)"
	@echo "make verify-N-lab-call            native 8850, 6250, 8210, 8890, 8250, 3350, 5510, 3310, 3330 or 5210 (N) registers, rings, talks on TCH/F and hangs up"
	@echo "make verify-8290-lab-registration native 8290 on ROM6 registers on the PCS1900 lab cell (calls wait on RX calibration)"
	@echo "make verify-8855-lab-registration native 8855 on its own fixtured storage registers on the ROM6 lab cell (late page answers)"
	@echo "make verify-N-lab-state           the same call saved, replayed and reloaded while ringing, connected and clearing"
	@echo "make verify-N-lab-sip-call        a PJSUA SIP remote calls N; verify-N-lab-sip-outgoing-call dials one (needs make sip-build)"
	@echo "make verify-5110i-lab-registration complete native ROM4 Location Updating on nse2ap5 with provisioned security records and no restart"
	@echo "make verify-6130-lab-registration / verify-5130-lab-registration / verify-6190-lab-registration / verify-5190-lab-registration / verify-6150-lab-registration the same on the DCS 1800 / PCS 1900 lab cell"
	@echo "make verify-6130-lab-call / verify-5130-lab-call / verify-6190-lab-call / verify-5190-lab-call / verify-6150-lab-call  enter the phone code, answer the lab page and talk on TCH/F"
	@echo "make verify-5110i-lab-incoming-call / verify-5110i-lab-call  the same on nse2ap5 (SDCCH call / TCH/F call), with 5110 tuning records"
	@echo "make verify-5110-power-lifecycle check short and sustained NSE-1 power presses (staged CPU by default; NSE1_MACHINE overrides composition)"
	@echo "make verify-5110-save-state restore ROM4/C54x idle then open the menu (staged CPU by default; NSE1_MACHINE overrides composition)"
	@echo "make verify-3310-menu drive the v6.39 keypad to its Phone book menu"
	@echo "make verify-3310-navigation navigate the v6.39 Phone book and return to idle"
	@echo "make verify-3330-frontier complete virgin-PMM setup and reach v4.50 idle"
	@echo "make verify-3330-security-profile validate the derived phone-code PMM record"
	@echo "make verify-3330-navigation navigate v4.50 to Messages and return to idle"
	@echo "make verify-3410-frontier compact the virgin PMM and wake the v5.46 idle UI"
	@echo "make verify-3410-menu open the v5.46 Messages menu through the physical keypad"
	@echo "make verify-3410-navigation open Messages and return to the exact idle UI"
	@echo "make verify-dsp-tone check the organic ROM-4 COBBA tone command"
	@echo "make verify-radio-registration check Location Updating, release and steady camp"
	@echo "make verify-radio-paging check PCH fill, one IMSI page and organic Paging Response"
	@echo "make verify-3310-radio-paging check NHM-5 SI scheduling and organic Paging Response"
	@echo "make verify-3310-radio-incoming-call-boundary check NHM-5 through incoming CC SETUP"
	@echo "make verify-3310-radio-incoming-call-ui check NHM-5 ringing and physical Answer UI"
	@echo "make verify-3330-radio-incoming-call-lifecycle check NHM-6 through physical Answer/End"
	@echo "make verify-3410-radio-incoming-call-lifecycle check NHM-2 through physical Answer/End"
	@echo "make verify-3330-radio-media-resilience check NHM-6 media, degradation and save-state replay"
	@echo "make verify-3330-radio-physical-duplex check isolated NHM-6 microphone and receiver paths"
	@echo "make verify-3330-radio-outgoing-physical-duplex check those paths during physical dialling"
	@echo "make verify-5210-radio-media-resilience check NSM-5 media, degradation and save-state replay"
	@echo "make verify-5210-radio-physical-duplex check isolated NSM-5 microphone and receiver paths"
	@echo "make verify-5210-radio-outgoing-physical-duplex check the same paths during physical dialling"
	@echo "make verify-3410-radio-physical-duplex check isolated NHM-2 microphone and receiver paths"
	@echo "make verify-3410-radio-outgoing-physical-duplex check those paths during physical dialling"
	@echo "make verify-radio-incoming-call check organic MT SETUP, Alerting and bounded clearing"
	@echo "make verify-radio-incoming-call-answered check physical Answer, ringing and post-answer DSP traffic"
	@echo "make verify-radio-incoming-call-lifecycle check physical Answer-to-End CC and DSP-control teardown"
	@echo "make verify-radio-second-outgoing-call check New call on the existing TCH and the complete two-call menu"
	@echo "make verify-radio-call-divert check organic GSM 04.80 *#21# interrogation"
	@echo "make verify-radio-call-divert-lifecycle check one coherent active/inactive cycle"
	@echo "make verify-radio-call-divert-incoming check active diversion before handset paging"
	@echo "make verify-radio-call-divert-busy check conditional diversion during an active call"
	@echo "make verify-radio-call-divert-unreachable check conditional diversion after cell loss"
	@echo "make verify-radio-call-divert-no-reply check organic timed diversion after alerting"
	@echo "make verify-radio-ussd check organic GSM 04.80 *123# request and display"
	@echo "make verify-radio-outgoing-call-lifecycle check physical dial-to-End MO call and media"
	@echo "make verify-radio-outgoing-sms send a physical 3210 SMS through CP/RP acknowledgement"
	@echo "make verify-radio-outgoing-call-state check exact active MO-call save-state replay"
	@echo "make verify-radio-outgoing-call-busy check remote-busy CC release without TCH"
	@echo "make verify-radio-outgoing-call-no-answer check local End before network Connect"
	@echo "make verify-radio-outgoing-call-no-answer-state check alerting save-state replay"
	@echo "make verify-radio-outgoing-call-service-reject check rejected CM service and RR release"
	@echo "make verify-radio-outgoing-call-delayed-decision-state check queued decision across save/load"
	@echo "make verify-radio-outgoing-call-host-adapter check WebSocket request/decision routing"
	@echo "make verify-radio-outgoing-call-host-media check correlated timestamped GSM-FR transport"
	@echo "make verify-radio-outgoing-call-host-reconnect check reconnect/restore epoch resynchronisation"
	@echo "make verify-radio-outgoing-call-host-media-restore check restored media cursors"
	@echo "make verify-radio-outgoing-call-host-release-restore check in-release deterministic replay"
	@echo "make verify-gsm-a5 verify-gsm-xcch-l1 check generic A5 and ciphered xCCH"
	@echo "make verify-radio-a5-1-incoming-call check organic encrypted MT call and media"
	@echo "make verify-radio-a5-1-host-{release-restore,two-calls} check host/cipher isolation"
	@echo "make verify-radio-outgoing-call-host-physical-media check non-silent physical host loopback"
	@echo "make verify-{3310,3330,3410}-radio-outgoing-call-lifecycle check product MO calls"
	@echo "make verify-radio-incoming-call-lifecycle-v501 check the cross-ROM MCU/DSP audio-control wire"
	@echo "make verify-radio-degraded-speech check burst errors, bad frames and media recovery"
	@echo "make verify-radio-physical-uplink check external microphone through timed Layer 1"
	@echo "make verify-radio-incoming-sms check organic segmented MT text delivery and SIM storage"
	@echo "make verify-radio-incoming-smart-message check part 1 of a queued long Nokia ringtone"
	@echo "make verify-radio-operator check registration plus firmware-rendered operator"
	@echo "make verify-mad2    check timer-0/FIQ and save-state restoration contracts"
	@echo "make verify-mad2-interrupts check simultaneous, masked-pending and extended-FIQ routing"
	@echo "make verify-mad2-clocks check reset/clock/watchdog boot contracts in both 3210 ROMs"
	@echo "make verify-mad2-sleep  check Timer-1 and physical-key wake from MAD2 clock stop"
	@echo "make verify-mad2-wake-gates  check local wake versus global interrupt delivery"
	@echo "make verify-mad2-timer1 check Timer-1 destination/FIQ5 at accelerated controller time"
	@echo "make verify-mad2-reset check software/MAD2/CCONT watchdog reset domains and retained state"
	@echo "make verify-mbus    check two-ROM MBUS init and external RX/FIQ2 contracts"
	@echo "make verify-2100-mbus check the organic NAM-2 terminal exchange"
	@echo "make run-frontier   run the current external-service/SIM research profile"
	@echo "make verify-frontier reproduce the current coherent frontier predicates"
	@echo "make verify-frontier-stability repeat the frontier and require semantic stability"
	@echo "make verify-mmi-menu reproduce the provisioned interactive Phone book menu"
	@echo "make verify-mmi-menu-501 reproduce the same menu under the v5.01 BIOS"
	@echo "make verify-sim-phonebook save and reload an organic persistent SIM contact"
	@echo "make verify-sim-pin verify organic PIN-required startup through SIMI"
	@echo "make verify-sim-pin-unblock exhaust retries and recover through the firmware PUK UI"
	@echo "make verify-sim-pin-state-roundtrip preserve a live retry across save/restore"
	@echo "make verify-sim-pin-removal clear verified state on physical card removal"
	@echo "make verify-sim-pin-toggle disable and re-enable CHV1 through the settings UI"
	@echo "make verify-sim-pin-change change CHV1 and verify it after reboot"
	@echo "make verify-sim-pin-change-reject preserve CHV1 after a wrong old PIN"
	@echo "make verify-sim-pin-v501 corroborate PIN-required startup under the v5.01 BIOS"
	@echo "make verify-buzzer exercise the MAD2 piezo gate/divider MMIO contract"
	@echo "make verify-vibrator exercise the MAD2 vibrator gate/control MMIO contract"
	@echo "make mad2-census MAD2_LOG=... summarize a bounded MAD2 ledger trace"
	@echo "PRESERVE_NVRAM=1    retain EEPROM writes between runs (default reseeds the fixture)"
	@echo "JOBS=4              bound MAME build parallelism (override for larger machines)"
	@echo "make verify-structure  compare semantic boot predicates with $(ORACLE_STRUCT)"
	@echo "make smoke PHONE=nhm6sdsp  bounded non-oracle boot for another local ROM set"
	@echo "make smoke-3330e     normalize and boot the local v4.50 PPM E service files"
	@echo "make audit-roms PHONE=nhm6sdsp  report missing/mismatched files for a local set"
	@echo "make audit-dsp-roms classify local DSP regions and expose placeholder fill files"
	@echo "make watch          live chafa preview of $(FRAME_PNG) (updated each run)"
	@echo "make gates          regenerate gates.mk from the gate matrix"
	@echo "make gate-parity     audit where sibling product gates assert different things"
	@echo "make clean          remove run state: gate output trees and stray MAME files"
	@echo "make clean-build    additionally remove the MAME object tree (forces a full rebuild)"
	@echo "Enable passive MAME log categories with RUN_VERBOSE=1; harness fixtures use RUN_ENV"

venv:
	$(SYSTEM_PYTHON) -m venv $(VENV)
	$(VENV)/bin/pip install -r requirements.txt

download-mame:
	@if [ ! -d $(MAME_DIR)/.git ]; then \
		git clone $(MAME_REPO) $(MAME_DIR) && git -C $(MAME_DIR) checkout $(MAME_COMMIT); \
	fi

# Overlay the local driver and component sources onto the upstream tree (MAME is not vendored).
overlay: download-mame
	$(PYTHON) tools/check_mame_patch_stack.py --apply --repo $(MAME_DIR) --commit $(MAME_COMMIT) $(MAME_PATCHES)
	@dst="$(MAME_DIR)/src/mame/nokia/nokia_dct3.cpp"; mkdir -p "$$(dirname "$$dst")"; cmp -s "$(DRIVER)" "$$dst" 2>/dev/null || cp -f "$(DRIVER)" "$$dst"
	@set -e; for src in $(DRIVER_COMPONENTS); do dst="$(MAME_DIR)/src/mame/nokia/$$(basename "$$src")"; mkdir -p "$$(dirname "$$dst")"; cmp -s "$$src" "$$dst" 2>/dev/null || cp -f "$$src" "$$dst"; done
	$(PYTHON) tools/dct3_trace_build.py configure driver/nokia_dct3_trace_config.h $(MAME_DIR)/src/mame/nokia/nokia_dct3_trace_config.h --enabled $(DCT3_RESEARCH_TRACES)
	@set -e; for src in $(TEST_DRIVER_COMPONENTS); do dst="$(MAME_DIR)/src/mame/nokia/$$(basename "$$src")"; mkdir -p "$$(dirname "$$dst")"; cmp -s "$$src" "$$dst" 2>/dev/null || cp -f "$$src" "$$dst"; done
	@set -e; for src in $(CPU_COMPONENTS); do dst="$(MAME_DIR)/src/devices/$$src"; mkdir -p "$$(dirname "$$dst")"; cmp -s "$$src" "$$dst" 2>/dev/null || cp -f "$$src" "$$dst"; done
	@set -e; for src in $(LIB_COMPONENTS); do dst="$(MAME_DIR)/src/$$src"; mkdir -p "$$(dirname "$$dst")"; cmp -s "$$src" "$$dst" 2>/dev/null || cp -f "$$src" "$$dst"; done
	@set -e; for src in $(LIBGSM_COMPONENTS); do dst="$(MAME_DIR)/3rdparty/$${src#third_party/}"; mkdir -p "$$(dirname "$$dst")"; cmp -s "$$src" "$$dst" 2>/dev/null || cp -f "$$src" "$$dst"; done
	# makedep discovers a .cpp beside an included header; remove the retired overlay source.
	rm -f $(MAME_DIR)/src/mame/nokia/nokia_gsm_fr_codec.cpp
	# The ordered C54x dispatcher and family modules replace this bench monolith.
	rm -f $(MAME_DIR)/src/mame/nokia/tms320c54x_test_cases.cpp
	# Native ST flash owns the retired Nokia adapter's command/protection state.
	rm -f $(MAME_DIR)/src/mame/nokia/nokia_b3_flash.cpp $(MAME_DIR)/src/mame/nokia/nokia_b3_flash.h

# Replay in a temporary Git index; leave the local MAME overlay untouched.
check-mame-patches: download-mame
	$(PYTHON) tools/check_mame_patch_stack.py --repo $(MAME_DIR) --commit $(MAME_COMMIT) $(MAME_PATCHES)

.PHONY: check-mame-patches

scratchpad/libgsm/%.o: $(LIBGSM_DIR)/src/%.c $(wildcard $(LIBGSM_DIR)/inc/*.h)
	mkdir -p $(@D)
	$(CC) -O2 -DSASR -I$(LIBGSM_DIR)/inc -c $< -o $@

$(LIBGSM_ARCHIVE): $(LIBGSM_OBJECTS)
	$(AR) rcs $@ $^


eeprom-profile:
	@test -f $(ROM) || { echo "Missing $(ROM) — bring your own dump (see roms/README.md)"; exit 1; }
	$(PYTHON) tools/make_eeprom_profile.py --flash $(ROM) --output "roms/noki3210/$(EEPROM_BASENAME)" \
		$(if $(PROVISIONED_IMEI_PREFIX),--provisioned-imei-prefix $(PROVISIONED_IMEI_PREFIX)) \
		$(if $(ERASED_IDENTITY_SECURITY_CODE),--erased-identity-security-code $(ERASED_IDENTITY_SECURITY_CODE))

normalize-3350:
	$(PYTHON) tools/nhm9_package_check.py roms/archive-dct3-packages/nhm9_05.30_install.EXE \
		--ppm A --output roms/noki3350/3350f530a.fls

.PHONY: normalize-3350

normalize-5190:
	$(PYTHON) tools/nsb1_package_check.py roms/archive-dct3-packages/5190e671.zip \
		--ppm A --output roms/noki5190/5190f671a.fls

.PHONY: normalize-5190

normalize-2100:
	@test "$$(sha256sum roms/2100-nam2-v584/NAM205.840 | cut -d' ' -f1)" = "6382beb1f8ba2d768f53ccc3111586657f26eff961900249c69061cb710db283"
	@test "$$(sha256sum roms/2100-nam2-v584/NAM205.84E | cut -d' ' -f1)" = "0e2f2d90d297946522934cfbefe180ce2b7727e331b04f972e48f5a1231502be"
	$(PYTHON) tools/extract_dct3_wintesla.py \
		--mcu roms/2100-nam2-v584/NAM205.840 \
		--ppm roms/2100-nam2-v584/NAM205.84E \
		--flash-output roms/noki2100/2100f584e.fls \
		--expect-flash-sha1 10795e5b5a8186df5571e661833ed5887061c21f
	@test "$$(sha256sum roms/2100-nam2-v584/2100sharp.pmm | cut -d' ' -f1)" = "4e30a95c44b2c3b7ca79a3e020ab38c24571e0de18a9572ce730c7f7173a3ece"
	$(PYTHON) tools/extract_dct3_wintesla.py \
		--full roms/2100-nam2-v584/2100sharp.pmm \
		--flash-output roms/noki2100/2100f521sharp.fls \
		--expect-flash-sha1 b7e30deb4393a76d509f843d25ecf20881bc25bb
	cp roms/noki3210/dsp_prom roms/noki3210/dsp_drom roms/noki3210/dsp_pdrom roms/noki2100/

normalize-3610:
	@test "$$(sha256sum roms/3610-nam1-v511/NAM105.110 | cut -d' ' -f1)" = "016b279283464a9f46d2790a292f84e420c9062d8025cdaca7321cfe5ada3caf"
	@test "$$(sha256sum roms/3610-nam1-v511/NAM105.11E | cut -d' ' -f1)" = "7304283589a7493f544279c3c78911679b3c21f7a97e7408926dd1911740d170"
	$(PYTHON) tools/extract_dct3_wintesla.py \
		--mcu roms/3610-nam1-v511/NAM105.110 \
		--ppm roms/3610-nam1-v511/NAM105.11E \
		--flash-output roms/noki3610/3610f511e.fls \
		--expect-flash-sha1 429bc32afe0a554887ba7539cf9ba3c9a67e7043
	cp roms/noki3210/dsp_prom roms/noki3210/dsp_drom roms/noki3210/dsp_pdrom roms/noki3610/

smoke-3610: normalize-3610
	@$(MAKE) --no-print-directory smoke PHONE=noki3610 BIOS=511e RUN_DIR=$(RUN_DIR) SECONDS=$(SECONDS)

verify-3610-frontier: normalize-3610 build
	@$(MAKE) --no-print-directory run-prebuilt PHONE=noki3610 BIOS=511e \
		RUN_DIR=$(RUN_DIR) SECONDS=3
	$(PYTHON) tools/check_model_frontier_summary.py $(RUN_DIR)/boot_summary.txt
	@f=$$(find $(RUN_DIR) -maxdepth 1 -name 'nokia_dct3_lcdmirror_*.pgm' | sort | tail -1); \
		test -n "$$f" || { echo "3610 frontier: no LCD frame"; exit 1; }; \
		$(PYTHON) tools/check_lcd_frame.py "$$f" --sha256 $(ORACLE_3610_CONTACT_SERVICE_SHA)
	@echo 'NAM-1 GENSIO/CCONT and 96x65 display frontier: PASS'

verify-3610-dsp-service: normalize-3610 build
	@$(MAKE) --no-print-directory run-prebuilt PHONE=noki3610 BIOS=511e \
		RUN_DIR=$(RUN_DIR) SECONDS=1 RUN_EXTRA_ARGS=-verbose
	@grep -q 'bootstrap completion exchanges=64 publications=3' $(RUN_DIR)/error.log
	@grep -q 'doorbell command=0004 pending=0002' $(RUN_DIR)/error.log
	@grep -q 'IRQ4 service-complete request=0000' $(RUN_DIR)/error.log
	@grep -q 'TX pending type=05 payload=10 data=1eff00d000030101e000' $(RUN_DIR)/error.log
	@echo 'NAM-1 64-exchange bootstrap, command-4 IRQ4 and D0 discovery: PASS'

verify-3610-discovery: normalize-3610 build
	@$(MAKE) --no-print-directory run-prebuilt PHONE=noki3610 BIOS=511e \
		RUN_DIR=$(RUN_DIR) SECONDS=1 RUN_EXTRA_ARGS=-verbose
	@grep -q 'TX pending type=05 payload=10 data=1eff00d000030101e000' $(RUN_DIR)/error.log
	@grep -q 'RX enqueue type=8e payload=10 .* data=1e0002d000030101e000' $(RUN_DIR)/error.log
	@grep -q 'RX enqueue type=8e payload=10 .* data=1e0002d000030401c100' $(RUN_DIR)/error.log
	@grep -q 'TX pending type=70 payload=2 data=0d00' $(RUN_DIR)/error.log
	@echo 'NAM-1 request-derived D0 discovery and compact control request: PASS'

verify-3610-service-control: normalize-3610 build
	@$(MAKE) --no-print-directory run-prebuilt PHONE=noki3610 BIOS=511e \
		RUN_DIR=$(RUN_DIR) SECONDS=2 RUN_EXTRA_ARGS=-verbose
	@grep -q 'TX pending type=70 payload=2 data=0d00' $(RUN_DIR)/error.log
	@grep -q 'RX enqueue type=74 payload=2 .* data=0d00' $(RUN_DIR)/error.log
	@test $$(grep -c 'TX pending type=0d payload=66' $(RUN_DIR)/error.log) -eq 8
	@grep -q 'TX pending type=70 payload=2 data=0a09' $(RUN_DIR)/error.log
	@echo 'NAM-1 compact completion, eight type-0d blocks and follow-up: PASS'

verify-3610-application: normalize-3610 build
	@$(MAKE) --no-print-directory run-prebuilt PHONE=noki3610 BIOS=511e \
		RUN_DIR=$(RUN_DIR) SECONDS=4 RUN_EXTRA_ARGS=-verbose
	@grep -q 'external_service: response command=64 result=01 sequence=42' $(RUN_DIR)/error.log
	@grep -q 'TX pending type=05 payload=20 data=1e020040000e01016403004f0d0101011b580142' $(RUN_DIR)/error.log
	@grep -q 'TX pending type=05 payload=12 data=1e0200400006010170010143' $(RUN_DIR)/error.log
	@grep -q 'TX pending type=05 payload=30 data=1e020000001701015f00006a010d4558495420414e59535441544501c400' $(RUN_DIR)/error.log
	@echo 'NAM-1 application registration, channel map and channel-5f use: PASS'

verify-3610-mbus: normalize-3610 build
	@$(MAKE) --no-print-directory run-prebuilt PHONE=noki3610 BIOS=511e \
		RUN_DIR=$(RUN_DIR) SECONDS=2 RUN_EXTRA_ARGS=-verbose
	$(PYTHON) tools/mbus_2100_terminal_trace_check.py $(RUN_DIR)/error.log
	@echo 'NAM-1 physical M2BUS terminal exchange: PASS'

verify-3610-storage-boundary: normalize-3610 build
	@$(MAKE) --no-print-directory run-prebuilt PHONE=noki3610 BIOS=511e \
		RUN_DIR=$(RUN_DIR) SECONDS=4 RUN_EXTRA_ARGS=-verbose
	$(PYTHON) tools/flash_persistent_trace_check.py $(RUN_DIR)/error.log
	@echo 'NAM-1 application frontier has no direct persistent-flash bus access: PASS'

normalize-3330:
	$(PYTHON) tools/extract_dct3_wintesla.py \
		--mcu roms/3330-nhm6-v450/NHM6NX04.500 \
		--ppm roms/3330-nhm6-v450/NHM6NX04.50E \
		--pmm "roms/3330-nhm6-v450/3330 virgin eeprom.pmm" \
		--flash-output roms/noki3330/3330f450e.fls \
		--eeprom-output "roms/noki3330/3330 virgin eeprom 005f0000.fls" \
		--expect-flash-sha1 7e88caa4963c57ebbd4d919023e38103ff8b528a \
		--expect-eeprom-sha1 68481effb39d90a1639e8f261009c66e97d3e668
	cp roms/noki3210/dsp_prom roms/noki3210/dsp_drom roms/noki3210/dsp_pdrom roms/noki3330/

normalize-3410:
	$(PYTHON) tools/extract_dct3_wintesla.py \
		--mcu roms/3410-nhm2-v546/NHM2NX05.460 \
		--ppm roms/3410-nhm2-v546/NHM2NX05.46E \
		--pmm "roms/3410-nhm2-v546/3410 virgin eeprom.pmm" \
		--flash-output roms/noki3410/3410f546e.fls \
		--eeprom-output "roms/noki3410/3410 virgin eeprom 005f0000.fls" \
		--expect-flash-sha1 e650b8a289b434f2c8260c68e44e70e84e41b4cc \
		--expect-eeprom-sha1 c1cb3a37efc11ea57b96969d2b01ca0f3b0f6bbe
	cp roms/noki3210/dsp_prom roms/noki3210/dsp_drom roms/noki3210/dsp_pdrom roms/noki3410/

.PHONY: normalize-8210
normalize-8210:
	$(PYTHON) tools/extract_dct3_wintesla.py \
		--mcu roms/8210-nsm3-v531/service-package/nsm3_5.310 \
		--ppm roms/8210-nsm3-v531/service-package/nsm3_5.31c \
		--flash-output roms/noki8210/8210_5.31ppm_c.fls \
		--expect-flash-sha1 c1a0fe95cedb89a92b19654208cc4855e1a4988e
	@test "$$(sha256sum 'roms/noki8210/8210 virgin eeprom 003d0000.fls' | cut -d' ' -f1)" = "31f51bcd69e183f23c39136574bd6a44864eb2ba1939417b9d848a3e0639ec59" || \
		{ echo 'Missing or mismatched canonical NSM-3 PMM image' >&2; exit 1; }
	cp roms/noki3210/dsp_prom roms/noki3210/dsp_drom \
		roms/noki3210/dsp_pdrom roms/noki8210/

normalize-5210:
	$(PYTHON) tools/extract_dct3_wintesla.py \
		--mcu roms/5210-nsm5-v540/nsm5_5.400 \
		--ppm roms/5210-nsm5-v540/nsm5_5.40e \
		--pmm "roms/5210-nsm5-v540/5210 virgin eeprom.pmm" \
		--flash-output roms/noki5210/5210_5.40_ppm_e.fls \
		--eeprom-output "roms/noki5210/5210 virgin eeprom 007f0000.fls" \
		--expect-flash-sha1 f6c11cb013468c1d5e8550a2903f58ffa467a001 \
		--expect-eeprom-sha1 6c1ac58c2b7d80301beec1df4a43616cf381d5a5
	cp roms/noki3210/boot_rom roms/noki3210/dsp_prom roms/noki3210/dsp_drom \
		roms/noki3210/dsp_pdrom roms/noki5210/

roms: $(if $(filter noki3210,$(PHONE)),eeprom-profile) $(if $(filter noki5110,$(PHONE)),rom4-dsp-inputs)
	@set -e; for src in roms/noki*/; do \
		[ -d "$$src" ] || continue; \
		dst="$(MAME_DIR)/roms/$$(basename "$$src")"; \
		mkdir -p "$$dst"; \
		cp -af "$$src". "$$dst"/; \
	done

.PHONY: rom4-dsp-inputs
rom4-dsp-inputs:
	@test -f roms/research/nse1-rom4/working/dsp_full.bin || { echo "Missing private NSE-1 ROM4 DSP program input"; exit 1; }
	@test -f roms/research/nse1-rom4/working/dsp_drom.txt || { echo "Missing private NSE-1 ROM4 DSP DROM input"; exit 1; }
	@mkdir -p roms/noki5110
	cp roms/research/nse1-rom4/working/dsp_full.bin roms/noki5110/nse1_rom4_dsp_program.bin
	$(PYTHON) tools/make_c54x_rom4_cold_data.py \
		roms/research/nse1-rom4/working/dsp_drom.txt \
		roms/noki5110/nse1_rom4_dsp_data.bin
	# The ordinary 5110 boots with the laboratory records (nse1nc keeps nse-1.bin).
	$(PYTHON) tools/make_5110_eeprom_profile.py --eeprom roms/noki5110/nse-1.bin \
		--flash roms/noki5110/5110f530.fls --output roms/noki5110/nse1_lab_eeprom.bin

HANDSET_MAME_SOURCES := src/mame/nokia/nokia_dct3.cpp,src/mame/nokia/nokia_dct3_research.cpp,src/mame/nokia/tms320c54x_dma.cpp,src/mame/nokia/tms320c54x_mcbsp.cpp,src/mame/nokia/tlv320aic23.cpp,src/mame/nokia/nokia_ccont.cpp,src/mame/nokia/nokia_cobba.cpp,src/mame/nokia/nokia_hagar.cpp,src/mame/nokia/nokia_mfi_rx.cpp,src/mame/nokia/nokia_dsp_c54x.cpp,src/mame/nokia/nokia_dsp_hle.cpp,src/mame/nokia/nokia_dsp_staged.cpp,src/mame/nokia/nokia_dspif.cpp,src/mame/nokia/nokia_external_service.cpp,src/mame/nokia/nokia_gensio.cpp,src/mame/nokia/gsm_a3a8.cpp,src/mame/nokia/gsm_a5.cpp,src/mame/nokia/gsm_cell_broadcast.cpp,src/mame/nokia/gsm_ems.cpp,src/mame/nokia/gsm_mm_authentication.cpp,src/mame/nokia/gsm_tch_f_l1.cpp,src/mame/nokia/gsm_xcch_l1.cpp,src/mame/nokia/nokia_gsm_network.cpp,src/mame/nokia/nokia_gsm_session.cpp,src/mame/nokia/nokia_gsm_voice_peer.cpp,src/mame/nokia/nokia_lapdm_link.cpp,src/mame/nokia/nokia_kbgpio.cpp,src/mame/nokia/nokia_mad2.cpp,src/mame/nokia/nokia_mad2_pcm.cpp,src/mame/nokia/nokia_mbus.cpp,src/mame/nokia/nokia_mbus_terminal.cpp,src/mame/nokia/nokia_pup.cpp,src/mame/nokia/nokia_radio_peer.cpp,src/mame/nokia/nokia_simi.cpp,src/mame/nokia/nokia_sim_card.cpp,src/mame/nokia/nokia_uif.cpp
CONFORMANCE_MAME_SOURCES := $(addprefix src/mame/nokia/,$(notdir $(filter %.cpp,$(TEST_DRIVER_COMPONENTS))))
CONFORMANCE_MAME_SOURCES := $(subst $(space),$(comma),$(CONFORMANCE_MAME_SOURCES))
BUILD_MAME_SOURCES := $(HANDSET_MAME_SOURCES)
ifeq ($(DCT3_TEST_DRIVERS),1)
BUILD_MAME_SOURCES := $(BUILD_MAME_SOURCES),$(CONFORMANCE_MAME_SOURCES)
else ifneq ($(DCT3_TEST_DRIVERS),0)
$(error DCT3_TEST_DRIVERS must be 0 or 1)
endif

build: overlay roms build-mame

# The same build without installing any ROMs, so it needs no 3210 image.
# The live 6210 tools read roms/ directly (docs/6210_sip_quickstart.md).
.PHONY: build-mame
build-mame: overlay
	$(MAKE) -C $(MAME_DIR) REGENIE=1 SOURCES=$(BUILD_MAME_SOURCES) USE_QTDEBUG=0 -j$(JOBS)

# The same build with the C54x core recompiled under profile-guided
# optimisation, trained on the native lab traffic call (about 25% less host
# time on native ROM4 calls; the emulation is unchanged).
.PHONY: build-pgo
build-pgo: build
	$(PYTHON) tools/build_pgo_core.py --mame-dir $(MAME_DIR)

# The same for the 6210 alone: trained on its own lab call, no 5110 inputs.
.PHONY: build-6210
build-6210: build-mame
	$(PYTHON) tools/build_pgo_core.py --mame-dir $(MAME_DIR) --train 6210

# PJSIP and its Python binding, built in tmp/sip-build with no system install.
# Upstream's object-directory creation races, so the build is serial.
SIP_ARCHIVE_SHA256 := 3af2e481d51aaa095897820fa2ee26c30e530590c6ca56d23e4133bbdad369eb
.PHONY: sip-build
sip-build:
	SIP_PROJECT_DIR="$(SIP_PROJECT_DIR)" SIP_ARCHIVE_SHA256=$(SIP_ARCHIVE_SHA256) \
		VENV="$(abspath $(VENV))" sh tools/build_pjsip.sh

# The connected 6210 call's speed on this host, without research observers
# or the debugger. Measures the binary as built: run after build-pgo.
# The native 6210 as a live SIP phone: no observers or debugger, throttled,
# with the handset in a MAME window. Not a gate; see tools/run_6210_sip.py.
SIP_DESTINATION ?=
.PHONY: run-6210-sip
run-6210-sip:
	$(VENV)/bin/python tools/run_6210_sip.py --mame $(MAME_DIR)/mame $(if $(APPROXIMATE),--approximate) \
		$(if $(SIP_DESTINATION),--destination "$(SIP_DESTINATION)") --pjsua2 "$(SIP_PYTHON_PATH)"

.PHONY: bench-6210-call
bench-6210-call:
	$(VENV)/bin/python tools/bench_6210_call.py --mame $(MAME_DIR)/mame $(if $(APPROXIMATE),--approximate)

# From a fresh clone with the 6210 inputs in roms/: check them before the long
# build, build, measure both timings and say whether this host can hold a call.
.PHONY: try-6210
try-6210: venv
	$(VENV)/bin/python tools/bench_6210_call.py --check-inputs
	$(MAKE) build-6210
	$(VENV)/bin/python tools/bench_6210_call.py --mame $(MAME_DIR)/mame --both

.PHONY: build-handsets build-conformance build-c54x-isa
build-c54x-isa:
	python3 tools/run_c54x_section.py $(C54X_SECTION) --build-only --jobs $(JOBS)

build-handsets:
	$(MAKE) --no-print-directory build DCT3_TEST_DRIVERS=0 DCT3_RESEARCH_TRACES=0

build-conformance:
	$(MAKE) --no-print-directory build DCT3_TEST_DRIVERS=1

.PHONY: build-tracefree check-tracefree
# These modes reuse one overlay/object tree. Never run builds/gates concurrently.
build-tracefree:
	$(MAKE) --no-print-directory build DCT3_RESEARCH_TRACES=0

check-tracefree:
	$(MAKE) --no-print-directory verify-mmi-menu RUN_DIR=$(RUN_DIR)_tracefree_v600 DCT3_RESEARCH_TRACES=0
	$(MAKE) --no-print-directory verify-mmi-menu-501 RUN_DIR=$(RUN_DIR)_tracefree_v501 DCT3_RESEARCH_TRACES=0
	$(PYTHON) tools/dct3_trace_build.py check $(MAME_DIR)/mame --enabled 0

swap16:
	@test -f $(ROM) || { echo "Missing $(ROM) — see roms/README.md"; exit 1; }
	@$(PYTHON) -c "d=open('$(ROM)','rb').read(); b=bytearray(d); b[0::2],b[1::2]=d[1::2],d[0::2]; open('$(SWAP)','wb').write(bytes(b)); print('wrote $(SWAP) (%d bytes)'%len(b))"

# Built-in games (Rotation, Snake, Memory) static and runtime mapping helpers.
# Generated artifacts live under the ignored $(GAMES_RUN_DIR); names live in
# ghidra/symbols/3210.csv and reviewed notes in docs/data/games_function_notes.json.
GAMES_RUN_DIR ?= run_games
GAMES_INNER ?= 0x240600-0x244000,0x2621c0-0x263500
GHIDRA_PROJECTS ?= $(HOME)/ghidra/projects
GHIDRA_PROJECT ?= nokia3210
GHIDRA_PROGRAM ?= 3210f600a_swap16.bin
KEYS ?= enter
KEY_DELAY_MS ?= 12000
KEY_DURATION_MS ?= 70
KEY_GAP_MS ?= 430
KEY_CAPTURE_MS ?= 2000

.PHONY: games-entries games-callgraph games-decomp games-doc games-worklist games-packet games-next run-keys

games-entries:
	@mkdir -p $(GAMES_RUN_DIR)
	$(PYTHON) tools/thumb_entries.py --image $(SWAP) --out $(GAMES_RUN_DIR)/entry_candidates.txt

games-callgraph: games-entries
	$(PYTHON) tools/call_closure.py --image $(SWAP) --entries $(GAMES_RUN_DIR)/entry_candidates.txt \
		--inner $(GAMES_INNER) --json $(GAMES_RUN_DIR)/callgraph.json

# Push the symbol map into the Ghidra project and re-export decompiled C for
# every function in the games closure (derived text, kept out of the tree).
games-decomp:
	@set -e; test -f $(GAMES_RUN_DIR)/callgraph.json || $(MAKE) --no-print-directory games-callgraph; \
	mkdir -p $(GAMES_RUN_DIR)/decomp; \
	addrs=$$($(PYTHON) -c "import json; g=json.load(open('$(GAMES_RUN_DIR)/callgraph.json')); print(' '.join('0x'+a for a in g['functions']))"); \
	analyzeHeadless $(GHIDRA_PROJECTS) $(GHIDRA_PROJECT) -process $(GHIDRA_PROGRAM) -noanalysis -scriptPath ghidra/scripts \
		-postScript ImportSymbolsCsv.java $(abspath ghidra/symbols/3210.csv) \
		-postScript ExportFunctionsByAddress.java $(abspath $(GAMES_RUN_DIR))/decomp/_all.c $$addrs 2>&1 | grep -E "ImportSymbolsCsv|ERROR" || true; \
	$(PYTHON) tools/split_decompile_export.py $(GAMES_RUN_DIR)/decomp/_all.c $(GAMES_RUN_DIR)/decomp

games-doc:
	$(PYTHON) tools/games_doc_tables.py

games-worklist:
	$(PYTHON) tools/naming_worklist.py $(WORKLIST_ARGS)

games-packet:
	@test -n "$(ADDR)" || { echo "usage: make games-packet ADDR=0x240d82"; exit 1; }
	$(PYTHON) tools/function_packet.py $(ADDR)

# One mapping tick: progress and worklist, then the packet for the top target.
games-next:
	@out=$$($(PYTHON) tools/naming_worklist.py $(WORKLIST_ARGS)); echo "$$out"; \
	target=$$(echo "$$out" | awk '/^NEXT/{print "0x"$$2}'); \
	test -z "$$target" || { echo; $(PYTHON) tools/function_packet.py $$target; }

# Headless 3210 run with a scripted key sequence; unmapped names such as "x"
# are harmless no-op slots (pauses). The UI accepts keys about 12 s after boot.
run-keys:
	@set -e; $(DCT3_EEPROM_GUARD) \
	$(MAKE) --no-print-directory run PHONE=noki3210 RUN_DIR=$(RUN_DIR) SECONDS=$(SECONDS) \
		PROVISIONED_IMEI_PREFIX=49015420323751 \
		RUN_ENV='NOKIA_DCT3_POST_READY_KEYS=$(KEYS) NOKIA_DCT3_POST_READY_KEY_DELAY_MS=$(KEY_DELAY_MS) NOKIA_DCT3_POST_READY_KEY_DURATION_MS=$(KEY_DURATION_MS) NOKIA_DCT3_POST_READY_KEY_GAP_MS=$(KEY_GAP_MS) NOKIA_DCT3_POST_READY_CAPTURE_DELAY_MS=$(KEY_CAPTURE_MS) $(RUN_ENV)' \
		RUN_EXTRA_ARGS='-window $(RUN_EXTRA_ARGS)'

census:
	@mkdir -p run_census
	$(PYTHON) tools/validate_evidence.py
	$(VENV)/bin/python tools/message_census.py --check \
		$(FRONTIER_EVENT_INVENTORIES) \
		$(foreach manifest,$(CENSUS_MANIFESTS),--runtime-manifest $(manifest)) \
		$(if $(CENSUS_LOG),--runtime-log $(CENSUS_LOG)) \
		--json run_census/noki3210_v600.json \
		--report run_census/noki3210_v600.md
	@echo "census: run_census/noki3210_v600.json and run_census/noki3210_v600.md"

# gates.json holds the authored gate records; gates.mk is generated from it and
# is what make executes. Regenerate after editing gates.json.
gates:
	$(PYTHON) tools/gate_generate.py --from-data
	$(PYTHON) tools/gate_render.py

# Reads the generated rules: requires gates.mk to round trip exactly, every
# structured gate to reproduce its commands from typed data, and gates.json to
# regenerate gates.mk. Then reports where sibling product gates differ. Needs
# no emulator and changes no gate.
gate-parity:
	@mkdir -p run_census
	$(PYTHON) tools/gate_matrix.py --check --json run_census/gate_matrix.json
	$(PYTHON) tools/gate_render.py
	$(PYTHON) tools/gate_generate.py --from-data --check
	$(PYTHON) tools/gate_parity_audit.py \
		--json run_census/gate_parity.json \
		--report docs/gate_parity_audit.md
	@echo "gate-parity: docs/gate_parity_audit.md"

controller-census:
	$(VENV)/bin/python tools/controller_dispatch_census.py --check

mad2-census:
	@test -n "$(MAD2_LOG)" || { echo "Set MAD2_LOG to a MAME error log captured with RUN_VERBOSE=1"; exit 1; }
	@mkdir -p run_census
	$(VENV)/bin/python tools/mad2_access_census.py --check "$(MAD2_LOG)" \
		--json run_census/mad2_accesses.json --report run_census/mad2_accesses.md

census-docs:
	@mkdir -p run_census
	$(PYTHON) tools/validate_evidence.py
	$(VENV)/bin/python tools/controller_dispatch_census.py --check
	$(VENV)/bin/python tools/message_census.py --check \
		$(FRONTIER_EVENT_INVENTORIES) \
		$(foreach manifest,$(CENSUS_MANIFESTS),--runtime-manifest $(manifest)) \
		--require-runtime-subsystem external_service \
		--require-runtime-subsystem generic_service \
		--json run_census/noki3210_v600.json \
		--report docs/message_topology_census.md
	@echo "census-docs: docs/message_topology_census.md"

evidence-check:
	$(PYTHON) tools/validate_evidence.py

test-tools:
	$(VENV)/bin/python -m unittest discover -s tools -p 'test_*.py'

verify-cell-broadcast-static:
	$(VENV)/bin/python tools/cell_broadcast_static_check.py roms/3210f600a_swap16.bin

ccont-static-census:
	$(VENV)/bin/python tools/ccont_static_census.py --check --json docs/data/ccont_static_census.json

ccont-runtime-census:
	@$(MAKE) --no-print-directory run PHONE=noki3210 RUN_DIR=$(RUN_DIR)_3210v6 SECONDS=2 RUN_VERBOSE=1
	test -f $(RUN_DIR)_3210v6/error.log
	@$(MAKE) --no-print-directory run PHONE=noki3210 BIOS=501 ROM=roms/nokia_3210_nse-8_v05_01_full_hu.fls RUN_DIR=$(RUN_DIR)_3210v5 SECONDS=2 RUN_VERBOSE=1
	test -f $(RUN_DIR)_3210v5/error.log
	@$(MAKE) --no-print-directory run PHONE=nhm5sdsp BIOS=639 RUN_DIR=$(RUN_DIR)_3310 SECONDS=2 RUN_VERBOSE=1
	test -f $(RUN_DIR)_3310/error.log
	@$(MAKE) --no-print-directory run PHONE=nhm6sdsp BIOS=450e RUN_DIR=$(RUN_DIR)_3330 SECONDS=2 RUN_VERBOSE=1
	test -f $(RUN_DIR)_3330/error.log
	@$(MAKE) --no-print-directory run PHONE=nhm2sdsp BIOS=546e RUN_DIR=$(RUN_DIR)_3410 SECONDS=2 RUN_VERBOSE=1
	test -f $(RUN_DIR)_3410/error.log
	$(VENV)/bin/python tools/ccont_runtime_census.py --check --json docs/data/ccont_runtime_census.json \
		--log 3210-v6.00 $(RUN_DIR)_3210v6/error.log --log 3210-v5.01 $(RUN_DIR)_3210v5/error.log \
		--log 3310-v6.39 $(RUN_DIR)_3310/error.log --log 3330-v4.50 $(RUN_DIR)_3330/error.log \
		--log 3410-v5.46 $(RUN_DIR)_3410/error.log

prepare-run-files:
	@mkdir -p "$(RUN_DIR)"
	@find "$(RUN_DIR)" -maxdepth 1 -name 'nokia_dct3_lcdmirror_*.pgm' -delete
	@truncate -s 0 "$(RUN_DIR)/error.log"
	@mkdir -p "$(RUN_NVRAM_DIR)/$(NVRAM_SYSTEM)"
	@if [ "$(PRESERVE_NVRAM)" != "1" ]; then \
		rm -f "$(RUN_NVRAM_DIR)/$(NVRAM_SYSTEM)/flash" \
			"$(RUN_NVRAM_DIR)/$(NVRAM_SYSTEM)/sim_card" \
			"$(RUN_NVRAM_DIR)/$(NVRAM_SYSTEM)/ccont" \
			"$(RUN_NVRAM_DIR)/$(NVRAM_SYSTEM)/gsm_network" \
			"$(RUN_NVRAM_DIR)/$(NVRAM_SYSTEM)/eeprom"; \
	fi
	@if [ "$(PHONE)" = "noki3210" ]; then \
		if [ "$(PRESERVE_NVRAM)" != "1" ] || [ ! -f "$(RUN_NVRAM_DIR)/$(NVRAM_SYSTEM)/eeprom" ]; then \
			cp "$(MAME_DIR)/roms/noki3210/$(EEPROM_BASENAME)" \
				"$(RUN_NVRAM_DIR)/$(NVRAM_SYSTEM)/eeprom"; \
		fi; \
	fi

prepare-run-nvram: build prepare-run-files

run: prepare-run-nvram
	env $(BOOT_ENV) $(RUN_ENV) NOKIA_DCT3_SNAPSHOT_DIR=$(abspath $(RUN_DIR)) \
		NOKIA_DCT3_BOOT_SUMMARY=$(abspath $(RUN_DIR))/boot_summary.txt \
		$(PYTHON) tools/run_mame_isolated.py --mame-dir $(MAME_DIR) --run-dir $(RUN_DIR) -- \
		$(MAME_ARGS) $(RUN_EXTRA_ARGS) -nvram_directory "$(RUN_NVRAM_ABSPATH)" -seconds_to_run $(SECONDS)
	@$(MAKE) --no-print-directory frame RUN_DIR=$(RUN_DIR)

run-prebuilt: prepare-run-files
	env $(BOOT_ENV) $(RUN_ENV) NOKIA_DCT3_SNAPSHOT_DIR=$(abspath $(RUN_DIR)) \
		NOKIA_DCT3_BOOT_SUMMARY=$(abspath $(RUN_DIR))/boot_summary.txt \
		$(PYTHON) tools/run_mame_isolated.py --mame-dir $(MAME_DIR) --run-dir $(RUN_DIR) -- \
		$(MAME_ARGS) $(RUN_EXTRA_ARGS) -nvram_directory "$(RUN_NVRAM_ABSPATH)" -seconds_to_run $(SECONDS)
	@$(MAKE) --no-print-directory frame RUN_DIR=$(RUN_DIR)

run-captured: run
	@test -f $(RUN_DIR)/error.log

run-prebuilt-captured: run-prebuilt
	@test -f $(RUN_DIR)/error.log

run-frontier:
	@$(MAKE) --no-print-directory run RUN_DIR=$(RUN_DIR) SECONDS=$(SECONDS) RUN_ENV='$(FRONTIER_ENV)'

run-interactive:
	@set -e; \
	restore_default() { \
		$(MAKE) --no-print-directory eeprom-profile BIOS=$(BIOS) ROM=$(ROM); \
		cp "roms/noki3210/$(EEPROM_BASENAME)" "$(MAME_DIR)/roms/noki3210/$(EEPROM_BASENAME)"; \
	}; \
	trap restore_default EXIT; \
	$(MAKE) --no-print-directory prepare-run-nvram PHONE=noki3210 BIOS=$(BIOS) ROM=$(ROM) \
		PROVISIONED_IMEI_PREFIX=49015420323751 PRESERVE_NVRAM=1 \
		RUN_NVRAM_DIR=$(INTERACTIVE_NVRAM_DIR); \
	env $(BOOT_ENV) $(FRONTIER_ENV) $(RUN_ENV) \
		$(PYTHON) tools/run_mame_isolated.py --mame-dir $(MAME_DIR) --run-dir $(RUN_DIR) -- \
		$(INTERACTIVE_MAME_ARGS) -nvram_directory $(INTERACTIVE_NVRAM_DIR) \
			$(INTERACTIVE_EXTRA_ARGS)

call-bridge:
	$(VENV)/bin/python tools/dct3_call_bridge.py $(CALL_BRIDGE_ARGS)

smoke: build prepare-run-files
	env $(BOOT_ENV) NOKIA_DCT3_SNAPSHOT_DIR=$(abspath $(RUN_DIR)) \
		$(PYTHON) tools/run_mame_isolated.py --mame-dir $(MAME_DIR) --run-dir $(RUN_DIR) -- \
		$(MAME_ARGS) -nvram_directory "$(RUN_NVRAM_ABSPATH)" -seconds_to_run $(SECONDS)

smoke-3310-639:
	@$(MAKE) --no-print-directory run PHONE=nhm5sdsp BIOS=639 RUN_DIR=$(RUN_DIR) SECONDS=$(SECONDS)

smoke-2100: normalize-2100
	@$(MAKE) --no-print-directory smoke PHONE=noki2100 BIOS=584e RUN_DIR=$(RUN_DIR) SECONDS=$(SECONDS)

verify-2100-frontier: normalize-2100
	@$(MAKE) --no-print-directory run PHONE=noki2100 BIOS=584e RUN_DIR=$(RUN_DIR) SECONDS=10
	$(PYTHON) tools/check_model_frontier_summary.py $(RUN_DIR)/boot_summary.txt --reject-fiq0
	@f=$$(find $(RUN_DIR) -maxdepth 1 -name 'nokia_dct3_lcdmirror_*.pgm' | sort | tail -1); \
		test -n "$$f" || { echo "2100 frontier: no LCD frame"; exit 1; }; \
		$(PYTHON) tools/check_lcd_frame.py "$$f" --sha256 $(ORACLE_2100_POST_SERVICE_SHA)

verify-2100-mbus: normalize-2100
	@$(MAKE) --no-print-directory run PHONE=noki2100 BIOS=584e \
		RUN_DIR=$(RUN_DIR) SECONDS=2 RUN_EXTRA_ARGS=-verbose
	$(PYTHON) tools/mbus_2100_terminal_trace_check.py $(RUN_DIR)/error.log

verify-2100-v521-bootstrap: normalize-2100 build
	@$(MAKE) --no-print-directory run PHONE=noki2100 BIOS=521sharp \
		RUN_DIR=$(RUN_DIR) SECONDS=2 RUN_EXTRA_ARGS=-verbose
	@grep -q 'bootstrap completion exchanges=992' $(RUN_DIR)/error.log
	@grep -q 'bootstrap publication offset=000 value=0001' $(RUN_DIR)/error.log
	@grep -q 'bootstrap publication offset=002 value=0001' $(RUN_DIR)/error.log
	@grep -q 'bootstrap publication offset=004 value=0001' $(RUN_DIR)/error.log
	@echo 'NAM-2 v5.21 DSP ping-pong bootstrap and verdict publication: PASS'

# Own NAM-2 v5.21 (nam2c3) keypad input at 20 s, after its idle loop has
# stopped the clock and declined to sleep: the set-time prompt shows 12.
verify-2100-late-input: normalize-2100 build
	@rm -rf "$(RUN_DIR)"; mkdir -p "$(RUN_DIR)/nvram/nam2c3_1"
	$(PYTHON) tools/make_2100_v521_profile.py roms/noki2100/2100f521sharp.fls "$(RUN_DIR)/nvram/nam2c3_1/flash"
	$(PYTHON) tools/run_mame_isolated.py --mame-dir $(MAME_DIR) --run-dir $(abspath $(RUN_DIR)) -- nam2c3 -bios 521sharp \
		-rompath $(abspath roms) -video none -sound none -nothrottle -seconds_to_run 23 -log \
		-autoboot_delay 0 -autoboot_script $(abspath tools/nam2_c3_late_input.lua)
	@echo "$(ORACLE_2100_LATE_PROMPT_SHA)  $(RUN_DIR)/snap/late_before.png" | sha256sum -c --quiet
	@echo "$(ORACLE_2100_LATE_DIGITS_SHA)  $(RUN_DIR)/snap/late_after.png" | sha256sum -c --quiet
	@echo 'NAM-2 v5.21 late input after clock stop: PASS'

verify-2100-interactive: normalize-2100 build
	@# Seed a fresh machine; the run must not reset the fixture again.
	@rm -f $(addprefix "$(RUN_NVRAM_DIR)/noki2100"/,flash sim_card gsm_network ccont eeprom)
	@mkdir -p "$(RUN_NVRAM_DIR)/noki2100"
	$(PYTHON) tools/make_2100_pmm_profile.py \
		roms/noki2100/2100f584e.fls roms/noki2100/2100f521sharp.fls \
		"$(RUN_NVRAM_DIR)/noki2100/flash"
	@rm -f "$(RUN_DIR)"/nokia_dct3_lcdmirror_*.pgm
	@$(MAKE) --no-print-directory run-prebuilt PHONE=noki2100 BIOS=584e \
		RUN_DIR=$(RUN_DIR) RUN_NVRAM_DIR=$(RUN_NVRAM_DIR) PRESERVE_NVRAM=1 SECONDS=15 \
		RUN_ENV='NOKIA_DCT3_POST_READY_KEYS=1,2,3,4,5,select NOKIA_DCT3_POST_READY_KEY_DELAY_MS=10000 NOKIA_DCT3_POST_READY_KEY_DURATION_MS=50 NOKIA_DCT3_POST_READY_KEY_GAP_MS=100'
	test -f $(RUN_DIR)/error.log
	@for key in 1 2 3 4 5 select; do grep -q "input-press: .* name=$$key" $(RUN_DIR)/error.log; done
	@f=$$(find $(RUN_DIR) -maxdepth 1 -name 'nokia_dct3_lcdmirror_*.pgm' | sort | tail -1); \
		test -n "$$f" || { echo "2100 interactive: no LCD frame"; exit 1; }; \
		$(PYTHON) tools/check_lcd_frame.py "$$f" --sha256 $(ORACLE_2100_SECURITY_REJECT_SHA)
	@echo 'NAM-2 v5.84 plus v5.21 PMM security rejection boundary: PASS'

smoke-3330e: normalize-3330
	@$(MAKE) --no-print-directory smoke PHONE=nhm6sdsp BIOS=450e RUN_DIR=$(RUN_DIR) SECONDS=$(SECONDS)

smoke-5210e: normalize-5210
	@$(MAKE) --no-print-directory smoke PHONE=nsm5sdsp BIOS=540e RUN_DIR=$(RUN_DIR) SECONDS=$(SECONDS)

smoke-3210-v501:
	@$(MAKE) --no-print-directory run PHONE=noki3210 BIOS=501 \
		ROM=roms/nokia_3210_nse-8_v05_01_full_hu.fls \
		RUN_DIR=$(RUN_DIR) SECONDS=$(SECONDS) RUN_ENV='$(FRONTIER_ENV)'


audit-roms: build
	cd $(MAME_DIR) && ./mame -rompath roms -verifyroms $(PHONE)

audit-dsp-roms:
	$(PYTHON) tools/dsp_rom_audit.py \
		roms/$(PHONE)/dsp_prom roms/$(PHONE)/dsp_drom roms/$(PHONE)/dsp_pdrom

audit-dsp-rom4:
	$(PYTHON) tools/dsp_rom4_candidate_check.py \
		roms/research/nse1-rom4/working/dsp_full.bin \
		roms/research/nse1-rom4/working/dsp_drom.txt

.PHONY: audit-dsp-rom6
audit-dsp-rom6:
	$(PYTHON) tools/dsp_rom6_candidate_check.py roms/research/nsm3-rom6

check-dsp-rom4-cosim:
	$(PYTHON) tools/dsp_rom4_cosim_check.py $(LOG)

.PHONY: check-mu4-nand
.PHONY: check-mu4-storage-original
# Native evidence can include large NAND images; never default to tmpfs.
NATIVE_SCRATCH_ROOT ?= $(abspath tmp/native-gates)
# Lua drives these headless CPU-acceptance gates; host device discovery is unnecessary.
NATIVE_HEADLESS_OPTIONS := -noreadconfig -midiprovider none -keyboardprovider none -mouseprovider none -lightgunprovider none -joystickprovider none
# The 1 ms/byte upload plus two complete readbacks at the evidenced reset
# divider exceed 1200 emulated seconds in the reset/retained fixture.
MU4_STORAGE_SECONDS ?= 1800
check-mu4-storage-original: build
	@set -eu; mkdir -p "$(NATIVE_SCRATCH_ROOT)"; \
		tmp="$(if $(MU4_STORAGE_RUN_DIR),$(abspath $(MU4_STORAGE_RUN_DIR)),$$(mktemp -d "$(NATIVE_SCRATCH_ROOT)/mu4-storage.XXXXXX"))"; \
		mkdir -p "$$tmp/roms/mu4nand"; \
		$(PYTHON) tools/noki5510_a00_inventory.py roms/5510-mu4-reference/InitData_R060.a00 \
			--extract-container --output "$$tmp/roms/mu4nand/mu4_initdata_container.bin"; \
		$(PYTHON) tools/noki5510_a00_inventory.py roms/5510-mu4-reference/InitData_R060.a00 \
			--segment aa55 --extract-section 0x20ae --output "$$tmp/roms/mu4nand/mu4_initdata_library.bin"; \
		$(PYTHON) tools/noki5510_a00_inventory.py roms/5510-mu4-reference/InitData_R060.a00 \
			--segment aa55 --extract-section 0x200 --output "$$tmp/roms/mu4nand/mu4_initdata_entry.bin"; \
		$(PYTHON) tools/noki5510_a00_inventory.py roms/5510-mu4-reference/InitData_R060.a00 \
			--segment aa55 --extract-section 0x2080 --output "$$tmp/roms/mu4nand/mu4_initdata_trampolines.bin"; \
		$(PYTHON) tools/noki5510_a00_inventory.py roms/5510-mu4-reference/InitData_R060.a00 \
			--segment aa55 --extract-section 0xf33 --output "$$tmp/roms/mu4nand/mu4_initdata_cinit.bin"; \
		$(PYTHON) tools/noki5510_a00_inventory.py roms/5510-mu4-reference/initdisk_R060.a00 \
			--extract-section 0x256d --output "$$tmp/roms/mu4nand/mu4_initdisk_library.bin"; \
		$(PYTHON) tools/noki5510_a00_inventory.py roms/5510-mu4-reference/initdisk_R060.a00 \
			--extract-section 0x2080 --output "$$tmp/roms/mu4nand/mu4_initdisk_cinit.bin"; \
		$(PYTHON) tools/noki5510_a00_inventory.py roms/5510-mu4-reference/initdisk_R060.a00 \
			--extract-section 0x4aa9 --output "$$tmp/roms/mu4nand/mu4_initdisk_helpers.bin"; \
		$(PYTHON) tools/noki5510_a00_inventory.py roms/5510-mu4-reference/initdisk_R060.a00 \
			--extract-section 0x80 --output "$$tmp/roms/mu4nand/mu4_initdisk_vectors.bin"; \
		cd "$$tmp"; $(abspath $(MAME_DIR)/mame) mu4nand -rompath "$$tmp/roms" \
			$(NATIVE_HEADLESS_OPTIONS) -video none -sound none -nothrottle -debugger none -log \
			$(if $(MU4_STORAGE_NVRAM_DIR),-nvram_directory "$(abspath $(MU4_STORAGE_NVRAM_DIR))" -nvram_save,-nonvram_save) \
			-bios $(or $(MU4_STORAGE_BIOS),setup) -seconds_to_run $(MU4_STORAGE_SECONDS) >output.log 2>&1 || { cat output.log; cat error.log; exit 1; }; \
		cat output.log; cat error.log; grep -q 'mu4_storage_original: PASS' error.log; \
		grep -q 'mu4_storage_flush: PASS' error.log; grep -q 'mu4_storage_mount: PASS' error.log; \
		grep -q 'mu4_storage_template: PASS' error.log; grep -q 'mu4_storage_format: PASS' error.log; \
		grep -q 'mu4_initdisk_marker: PASS' error.log; grep -q 'mu4_initdisk_scan: PASS' error.log; \
		grep -q 'mu4_initdisk_serial: PASS' error.log; grep -q 'mu4_initdisk_initialize: PASS' error.log; \
		grep -q 'mu4_initdisk_segment: PASS' error.log; grep -q 'mu4_initdisk_mount: PASS' error.log; \
		grep -q 'mu4_file_readback: PASS files=6' error.log; \
		grep -q 'mu4_dma_conformance: PASS' error.log; grep -q 'mu4_loader: PASS' error.log; \
		grep -q 'mu4_dma_source_inspection: PASS' error.log; \
		grep -q 'mu4_dma_read_ownership: PASS' error.log; \
		grep -q 'mu4_dma_write_ownership: PASS data_program=1 ordinary_write_excluded=1 channel=1 space=1 address=1 source_phase_excluded=1 canceled=1 restored=1' error.log; \
		grep -q 'mu4_dma_frame_pause: PASS' error.log; \
		grep -q 'mu4_native_entry: PASS' error.log; grep -q 'mu4_mcbsp_conformance: PASS' error.log; \
		grep -q 'mu4_mcbsp_overwrite: PASS widths=8,12,16 dxr_replaced=1 xsr_retained=1 ready_edges=1 physical_bits=1' error.log; \
		grep -q 'mu4_mcbsp_receive_sync: PASS cases=6 widths=8,12,16 replacement=1 ignore=1 drr_retained=1 sticky=1 software_clear=1 software_set=1 reset=1 error_irq=1' error.log; \
		grep -q 'mu4_mcbsp_receive_packing: PASS normal_cases=36 premature_cases=18 widths=8,12,16 delays=0,1,2 gaps=0,1 ignore=0,1 exact_words=1 ready_edges=1 no_false_error=1' error.log; \
		grep -q 'mu4_mcbsp_receive_packing_restore: PASS old_tail=1 pending_frame=1 exact_words=1 ready_edges=1 no_false_error=1' error.log; \
		grep -q 'mu4_mcbsp_transmit_packing: PASS cases=36 widths=8,12,16 delays=0,1,2 gaps=0,1 ignore=0,1 exact_words=1 physical_bits=1 ready_edges=1 no_false_error=1' error.log; \
		grep -q 'mu4_mcbsp_transmit_packing_restore: PASS old_tail=1 queued_dxr=1 pending_frame=1 physical_bits=1 ready_edges=1 no_false_error=1' error.log; \
		grep -q 'mu4_mcbsp_receive_sync_restore: PASS partial_word=1 sticky_error=1 irq_level=1 no_duplicate_irq=1 payload_replay=1 reset=1' error.log; \
		grep -q 'mu4_mcbsp_transmit_sync: PASS cases=6 widths=8,12,16 xsr_restart=1 dxr_retained=1 ignore=1 physical_bits=1 ready_edges=1 sticky=1 software_clear=1 software_set=1 reset=1 error_irq=1' error.log; \
		grep -q 'mu4_mcbsp_transmit_sync_restore: PASS partial_xsr=1 queued_dxr=1 sticky_error=1 irq_level=1 no_duplicate_irq=1 physical_bits=1' error.log; \
		grep -q 'mu4_mcbsp_underrun: PASS' error.log; grep -q 'mu4_mcbsp_underrun_restore: PASS' error.log; \
		grep -q 'mu4_mcbsp_overrun: PASS' error.log; grep -q 'mu4_mcbsp_overrun_restore: PASS' error.log; \
		grep -q 'mu4_dma_sync_conformance: PASS' error.log; \
		grep -q 'mu4_dma_sync_level: PASS' error.log; \
		grep -q 'mu4_mcbsp_external: PASS' error.log; \
		grep -q 'mu4_codec_clock: PASS' error.log; \
		grep -q 'mu4_codec_duplex: PASS' error.log; \
		grep -q 'mu4_mcbsp_receive: PASS' error.log; \
		grep -q 'mu4_mcbsp_receive_dma: PASS' error.log; \
		if grep -q 'Exceeded pending input line event queue' error.log; then \
			echo 'MU4 gate failed: synchronized CPU input queue overflow' >&2; exit 1; fi; \
		if grep -q 'NAND NVRAM write failed' error.log; then \
			echo 'MU4 gate failed: NAND persistence did not complete' >&2; exit 1; fi; \
		case "$(MU4_STORAGE_BIOS)" in stream|sustain|worker|settle|scan|startup|command|wire|wireack|pins|replay|reset) \
			grep -q 'mu4_native_stream: PASS' error.log; grep -q 'mu4_native_receive: PASS' error.log;; esac; \
		case "$(MU4_STORAGE_BIOS)" in sustain|worker|settle|scan|startup|command|wire|wireack|pins|replay) \
			grep -q 'mu4_native_sustained: PASS' error.log; grep -q 'mu4_native_interrupts: PASS' error.log;; esac; \
		case "$(MU4_STORAGE_BIOS)" in worker|settle|scan|startup|command|wire|wireack|pins|replay|reset) \
			grep -q 'mu4_native_worker_window: PASS' error.log; grep -q 'mu4_native_stream_binding: PASS' error.log;; esac; \
		case "$(MU4_STORAGE_BIOS)" in startup|command|wire|wireack|pins|replay|reset) grep -q 'mu4_native_worker_activation: PASS' error.log;; esac; \
		case "$(MU4_STORAGE_BIOS)" in \
			command) grep -q 'mu4_native_framed_request: PASS' error.log;; \
			wire) grep -q 'mu4_native_status_noack: PASS' error.log;; \
			wireack) grep -q 'mu4_native_status_transaction: PASS' error.log;; \
			pins) grep -q 'mu4_native_status_transaction: PASS' error.log; grep -q 'mu4_native_receive_pins: PASS' error.log;; \
			replay) grep -q 'mu4_native_status_transaction: PASS' error.log; grep -q 'mu4_native_receive_pins: PASS' error.log; grep -q 'mu4_native_replay: PASS' error.log;; \
			reset) grep -q 'mu4_native_reset_storage: PASS' error.log; \
				grep -q 'mu4_native_worker_activation: PASS' error.log; grep -q 'mu4_native_reset_request:' error.log; \
				grep -q 'mu4_native_reset_controller:' error.log; \
				grep -q 'mu4_native_status_transaction: PASS' error.log; grep -q 'mu4_native_receive_pins: PASS' error.log; \
				grep -q 'mu4_native_reset_frontier: control_restart=1 rx_words=11 tx_words=14 ' error.log;; \
			measure) grep -q 'mu4_native_measurement: PASS' error.log; grep -q 'mu4_native_measurement_result: PASS' error.log; grep -q 'mu4_native_tone: PASS' error.log; grep -q 'mu4_native_worker_activation: PASS' error.log;; esac

.PHONY: check-mu4-retained-original
check-mu4-retained-original:
	# The complete 66 MiB NAND and its read-only copy exceed some /tmp quotas.
	@set -eu; mkdir -p "$(NATIVE_SCRATCH_ROOT)"; \
		tmp="$(if $(MU4_RETAINED_RUN_DIR),$(abspath $(MU4_RETAINED_RUN_DIR)),$$(mktemp -d "$(NATIVE_SCRATCH_ROOT)/mu4-retained.XXXXXX"))"; \
		$(MAKE) check-mu4-storage-original MU4_STORAGE_BIOS=reset \
			MU4_STORAGE_RUN_DIR="$$tmp/seed" MU4_STORAGE_NVRAM_DIR="$$tmp/nvram"; \
		mkdir -p "$$tmp/nvram/mu4nand_14" "$$tmp/retained"; \
		if ! test -f "$$tmp/nvram/mu4nand_13/nand" || \
			! test "$$(wc -c < "$$tmp/nvram/mu4nand_13/nand")" -eq 69206016; then \
			echo 'MU4 retained gate failed: missing or incomplete firmware-created NAND' >&2; exit 1; fi; \
		cp "$$tmp/nvram/mu4nand_13/nand" "$$tmp/nvram/mu4nand_14/nand"; \
		cmp "$$tmp/nvram/mu4nand_13/nand" "$$tmp/nvram/mu4nand_14/nand"; \
		cd "$$tmp/retained"; $(abspath $(MAME_DIR)/mame) mu4nand -bios retained \
			-rompath "$$tmp/seed/roms" -nvram_directory "$$tmp/nvram" \
			$(NATIVE_HEADLESS_OPTIONS) \
			-video none -sound none -nothrottle -debugger none -log -nonvram_save \
			-seconds_to_run 1200 >output.log 2>&1 || { cat output.log; cat error.log; exit 1; }; \
		cat output.log; cat error.log; \
		grep -q 'mu4_file_readback: PASS files=6' error.log; \
		grep -q 'mu4_loader: PASS' error.log; grep -q 'mu4_native_entry: PASS' error.log; \
		grep -q 'mu4_native_retained_storage: PASS' error.log; \
		grep -q 'mu4_native_sustained: PASS' error.log; grep -q 'mu4_native_interrupts: PASS' error.log; \
		grep -q 'mu4_native_worker_activation: PASS' error.log; \
		grep -q 'mu4_native_status_transaction: PASS' error.log; \
		grep -q 'mu4_native_receive_pins: PASS' error.log; \
		grep -q 'mu4_native_retained_control: active=1 rx_words=11 tx_words=14 tail_ms=20000 ' error.log; \
		grep -Eq 'mu4_native_runtime_word: leg=2 access=read address=374d value=0001 pc=[0-9a-f]+ owner=0290e8' "$$tmp/seed/error.log"; \
		grep -Eq 'mu4_native_runtime_word: leg=0 access=read address=374d value=0000 pc=[0-9a-f]+ owner=0290e8' error.log; \
		grep -Eq 'mu4_native_runtime_word: leg=0 access=write address=374d value=0001 pc=[0-9a-f]+ owner=0290ec' error.log; \
		for snapshot in "$$tmp/seed/mu4_ram_loaded_leg0.bin" "$$tmp/seed/mu4_ram_loaded_leg2.bin" \
			"$$tmp/seed/mu4_ram_settled_leg2.bin" "$$tmp/retained/mu4_ram_loaded_leg0.bin" \
			"$$tmp/retained/mu4_ram_settled_leg0.bin"; do \
			test -f "$$snapshot" && test "$$(wc -c < "$$snapshot")" -eq 130816 || \
				{ echo "MU4 retained gate failed: incomplete RAM observation $$snapshot" >&2; exit 1; }; \
		done; \
		cmp "$$tmp/nvram/mu4nand_13/nand" "$$tmp/nvram/mu4nand_14/nand"

.PHONY: check-mu4-recorder-persistence
# Fresh original provisioning, native metadata save, then a separate process
# reopening that exact NAND. This is not playback or MA4 handset acceptance.
check-mu4-recorder-persistence: build
	@set -eu; mkdir -p "$(NATIVE_SCRATCH_ROOT)"; \
		run=$$(mktemp -d "$(NATIVE_SCRATCH_ROOT)/mu4-recorder-persistence.XXXXXX"); \
		run=$$(cd "$$run" && pwd); echo "MU4 recorder persistence evidence: $$run"; \
		$(MAKE) -o build check-mu4-retained-original MU4_RETAINED_RUN_DIR="$$run/source"; \
		$(MAKE) -o build check-mu4-bootstrap-original \
			MU4_BOOTSTRAP_SOURCE_RUN="$$run/source" MU4_BOOTSTRAP_RUN_DIR="$$run/save" \
			MU4_BOOTSTRAP_INPUT_NAND="$$run/source/nvram/mu4nand_13/nand" \
			MU4_BOOTSTRAP_BIOS=bootrecmeta; \
		$(MAKE) -o build check-mu4-bootstrap-original \
			MU4_BOOTSTRAP_SOURCE_RUN="$$run/source" MU4_BOOTSTRAP_RUN_DIR="$$run/reopen" \
			MU4_BOOTSTRAP_INPUT_NAND="$$run/save/mu4_recorder_endpoint.nand" \
			MU4_BOOTSTRAP_BIOS=bootopenstage; \
		echo "MU4 native recorder persistence: PASS (metadata/catalogue only; no playback claim)"

.PHONY: check-mu4-bootstrap-original
check-mu4-bootstrap-original: build
	@set -eu; source="$(abspath $(MU4_BOOTSTRAP_SOURCE_RUN))"; \
		if test -z "$(MU4_BOOTSTRAP_SOURCE_RUN)" || ! test -f "$$source/nvram/mu4nand_13/nand"; then \
			echo 'Set MU4_BOOTSTRAP_SOURCE_RUN to a completed check-mu4-retained-original run directory' >&2; exit 1; fi; \
		test "$$(wc -c < "$$source/nvram/mu4nand_13/nand")" -eq 69206016; \
		input="$(if $(MU4_BOOTSTRAP_INPUT_NAND),$(abspath $(MU4_BOOTSTRAP_INPUT_NAND)),$$source/nvram/mu4nand_13/nand)"; \
		test -f "$$input" && test "$$(wc -c < "$$input")" -eq 69206016 || \
			{ echo 'MU4 bootstrap input must be one complete 69,206,016-byte NAND image' >&2; exit 1; }; \
		bios="$(or $(MU4_BOOTSTRAP_BIOS),bootstrap)"; \
		case "$$bios" in bootstrap) nvtag=mu4nand_15;; bootstatus) nvtag=mu4nand_16;; bootreset) nvtag=mu4nand_17;; bootreplay) nvtag=mu4nand_18;; bootmeasure) nvtag=mu4nand_19;; bootrecord) nvtag=mu4nand_20;; bootrecordram) nvtag=mu4nand_21;; bootreccontrol) nvtag=mu4nand_22;; bootrecpoll) nvtag=mu4nand_23;; bootrecsave) nvtag=mu4nand_24;; bootrecstage) nvtag=mu4nand_25;; bootrecmeta) nvtag=mu4nand_26;; bootopenstage) nvtag=mu4nand_27;; bootplaystage) nvtag=mu4nand_28;; bootrecac) nvtag=mu4nand_29;; \
			*) echo 'Unsupported MU4 bootstrap diagnostic BIOS' >&2; exit 1;; esac; \
		mkdir -p "$(NATIVE_SCRATCH_ROOT)"; \
		tmp="$(if $(MU4_BOOTSTRAP_RUN_DIR),$(abspath $(MU4_BOOTSTRAP_RUN_DIR)),$$(mktemp -d "$(NATIVE_SCRATCH_ROOT)/mu4-bootstrap.XXXXXX"))"; \
		mkdir -p "$$tmp/nvram/$$nvtag"; \
		cp "$$input" "$$tmp/nvram/$$nvtag/nand"; \
		cd "$$tmp"; $(abspath $(MAME_DIR)/mame) mu4nand -bios "$$bios" \
			-rompath "$$source/seed/roms" -nvram_directory "$$tmp/nvram" \
			$(NATIVE_HEADLESS_OPTIONS) \
			-video none -sound none -nothrottle -debugger none -log -nonvram_save \
			-seconds_to_run 60 >output.log 2>&1 || { cat output.log; cat error.log; exit 1; }; \
		cat output.log; cat error.log; \
		grep -q 'mu4_original_bootstrap_upload: records=7 words=10760 program_only=1 ' error.log; \
		if test "$$bios" = bootrecstage || test "$$bios" = bootrecmeta || test "$$bios" = bootopenstage || test "$$bios" = bootrecac; then \
			$(if $(findstring /,$(PYTHON)),$(abspath $(PYTHON)),$(PYTHON)) $(abspath tools/noki5510_bootstrap_check.py) --resident-memory error.log; \
		elif test "$$bios" = bootreset; then \
			grep -q 'mu4_original_bootstrap_frontier: entry_count=2 resident_count=2 ' error.log; \
			grep -q 'mu4_original_bootstrap_reset: PASS' error.log; \
		elif test "$$bios" = bootrecord || test "$$bios" = bootrecpoll || test "$$bios" = bootrecsave; then \
			grep -q 'mu4_original_bootstrap_frontier: entry_count=1 resident_count=2 ' error.log; \
		else grep -q 'mu4_original_bootstrap_frontier: entry_count=1 resident_count=1 ' error.log; fi; \
		grep -q 'mu4_original_bootstrap_gate_init: value=0000 pc=0008f8' error.log; \
		grep -q 'mu4_original_bootstrap_gate_init: value=0001 pc=0290ef' error.log; \
		grep -q 'mu4_original_bootstrap_path: address=3538 ' error.log; \
		grep -q 'mu4_original_bootstrap_loader: name=004d,0043,0055,0053,0049,0031,0036,0020 ext=0042,0049,004e length=0001,e1e8 ' error.log; \
		if test "$$bios" = bootmeasure; then \
			grep -q 'mu4_native_measurement: PASS' error.log; grep -q 'mu4_native_tone: PASS' error.log; \
			grep -q 'mu4_native_measurement_result: PASS' error.log; \
			grep -q 'mu4_native_codec_continuous: PASS' error.log; \
			grep -q 'mu4_native_tone_dma: PASS' error.log; \
		elif test "$$bios" = bootrecord || test "$$bios" = bootrecordram || test "$$bios" = bootreccontrol || test "$$bios" = bootrecpoll || test "$$bios" = bootrecsave || test "$$bios" = bootrecstage || test "$$bios" = bootrecmeta || test "$$bios" = bootrecac; then \
			grep -q 'mu4_native_recorder_dispatch: PASS' error.log; \
			grep -q 'mu4_native_recorder_overlay: PASS' error.log; \
			if test "$$bios" = bootrecordram || test "$$bios" = bootreccontrol || test "$$bios" = bootrecpoll || test "$$bios" = bootrecsave || test "$$bios" = bootrecstage || test "$$bios" = bootrecmeta || test "$$bios" = bootrecac; then \
				grep -Eq '^\[:\] mu4_native_recorder_startup: pc=0073f8 opcode=[0-9a-f]{4} pmst=[0-9a-f]{4} identity=execute_entry$$' error.log; \
				grep -q 'mu4_native_recorder_response: index=0 selector=5e words=11 token=80 class=1' error.log; \
				grep -q 'mu4_native_recorder_response: index=1 selector=02 words=16 token=01 class=0' error.log; fi; \
			if test "$$bios" = bootreccontrol; then \
				grep -q 'mu4_native_recorder_control_receive: PASS packet_received=1 native_ack=1 recording_complete=0 firmware_state_forcing=0' error.log; fi; \
			if test "$$bios" = bootrecpoll || test "$$bios" = bootrecsave || test "$$bios" = bootrecstage || test "$$bios" = bootrecmeta || test "$$bios" = bootrecac; then \
				if test "$$bios" = bootrecpoll; then grep -q 'mu4_native_recorder_polled_control: PASS' error.log; \
				elif test "$$bios" = bootrecmeta || test "$$bios" = bootrecac; then grep -q 'mu4_native_recorder_metadata: PASS native_reply=1 success=1 playback=0 firmware_state_forcing=0' error.log; \
				else grep -q 'mu4_native_recorder_metadata: PASS native_reply=1 success=0 playback=0 firmware_state_forcing=0' error.log; fi; \
				$(if $(findstring /,$(PYTHON)),$(abspath $(PYTHON)),$(PYTHON)) $(abspath tools/mu4_recorder_media_inventory.py) \
					"$$input" mu4_recorder_endpoint.nand >media_inventory.json; \
				cat media_inventory.json; fi; \
			grep -q 'mu4_native_recorder_request_ack: words=007f,0001,0055' error.log; \
			if test "$$bios" != bootrecstage && test "$$bios" != bootrecmeta && test "$$bios" != bootrecac; then \
				grep -Eq 'mu4_original_bootstrap_loader: name=0052,0045,0052,0053,0049,0031,0036,0020 ext=0042,0049,004e length=0002,aca2 .* index=1' error.log; fi; \
		elif test "$$bios" != bootstrap; then \
			grep -q 'mu4_native_status_transaction: PASS' error.log; grep -q 'mu4_native_receive_pins: PASS' error.log; fi; \
		if test "$$bios" = bootreplay; then grep -q 'mu4_native_replay: PASS' error.log; fi; \
		if test "$$bios" = bootopenstage; then grep -q 'mu4_native_recorder_reopen: PASS tracks=1 title=MAME packed_title=1 original_scanner=1 original_id3_reader=1 pin_status=1 playback=0 firmware_state_forcing=0' error.log; fi; \
		if test "$$bios" = bootrecac; then $(if $(findstring /,$(PYTHON)),$(abspath $(PYTHON)),$(PYTHON)) $(abspath tools/noki5510_bootstrap_check.py) --recorder-input error.log; fi; \
		cmp "$$input" "$$tmp/nvram/$$nvtag/nand"

check-mu4-nand: build
	# Controller conformance uses an in-memory save; do not emit 99 MiB of test NVRAM.
	@set -eu; mkdir -p "$(NATIVE_SCRATCH_ROOT)"; tmp="$$(mktemp -d "$(NATIVE_SCRATCH_ROOT)/mu4-nand.XXXXXX")"; \
		cd "$$tmp"; $(abspath $(MAME_DIR)/mame) nandtest -video none -sound none \
		-nothrottle -debugger none -log -nonvram_save -seconds_to_run 1 >output.log 2>&1; \
		cat output.log; cat error.log; grep -q 'nandflash_conformance: PASS' error.log

.PHONY: check-c54x-backend-bsp
check-c54x-backend-bsp: build
	$(PYTHON) tools/run_c54x_backend_bsp.py --mame $(MAME_DIR)/mame --output-root tmp

.PHONY: check-c54x-backend-requests
check-c54x-backend-requests: build
	$(PYTHON) tools/run_c54x_backend_bsp.py --mame $(MAME_DIR)/mame --output-root tmp --host-requests

.PHONY: check-c54x-serial-compare
check-c54x-serial-compare: build
	$(PYTHON) tools/run_c54x_serial_compare.py --mame $(MAME_DIR)/mame --output-root tmp

.PHONY: check-c54x-rom4-transfers
check-c54x-rom4-transfers: build
	$(PYTHON) -m tools.run_c54x_rom4_transfer --mame $(MAME_DIR)/mame --rompath $(MAME_DIR)/roms --output-root tmp

.PHONY: check-dspif-save
check-dspif-save: build
	@set -eu; mkdir -p "$(NATIVE_SCRATCH_ROOT)"; tmp="$$(mktemp -d "$(NATIVE_SCRATCH_ROOT)/dspif-save.XXXXXX")"; \
		cd "$$tmp"; status=0; $(abspath $(MAME_DIR)/mame) dspiftst -video none -sound none \
		-nothrottle -noreadconfig -debugger none -seconds_to_run 1 >output.log 2>&1 || status=$$?; \
		cat output.log; test "$$status" -eq 3; \
		test "$$(grep -Fxc 'Nokia DSPIF state: PASS ram_words=2048 queued_packets=2 registers=1 save_replay=1 cpu=0 firmware=0' output.log)" -eq 1; \
		grep -Fxq 'Fatal error: Nokia DSPIF state fixture complete' output.log

check-c54x-core:
	$(PYTHON) tools/run_c54x_section.py all --jobs $(JOBS)

# Differential oracle for pipeline-model restructuring: every clock of the
# native lab traffic call must hash identically to the banked reference.
.PHONY: check-c54x-state-trace
check-c54x-state-trace: build
	$(VENV)/bin/python tools/c54x_state_trace.py

.PHONY: check-c54x-acs
check-c54x-acs: build
	$(VENV)/bin/python tools/check_c54x_acs.py --mame $(MAME_DIR)/mame

# Recorded-span replay against the model: every chain of the 6210 and 5110
# calls, and a loop whose program words change after it was recorded.
.PHONY: check-c54x-replay
check-c54x-replay: build
	$(VENV)/bin/python tools/check_c54x_replay.py --mame $(MAME_DIR)/mame

.PHONY: check-c54x-approximate
check-c54x-approximate: build
	$(VENV)/bin/python tools/check_c54x_approximate.py --mame $(MAME_DIR)/mame

.PHONY: check-c54x-rom4-context
check-c54x-rom4-context: build
	$(PYTHON) tools/run_c54x_core.py --mame $(MAME_DIR)/mame --rompath $(MAME_DIR)/roms --profile rom4-context

.PHONY: check-c54x-rom4-crc-helper
check-c54x-rom4-crc-helper: build prepare-c54x-rom4-fixture
	$(PYTHON) tools/run_c54x_rom4_crc.py --mame $(MAME_DIR)/mame --rompath $(MAME_DIR)/roms

.PHONY: check-c54x-rom4-crc-packed
check-c54x-rom4-crc-packed: build prepare-c54x-rom4-fixture
	$(PYTHON) tools/run_c54x_rom4_crc.py --mame $(MAME_DIR)/mame --rompath $(MAME_DIR)/roms --packed

.PHONY: check-c54x-rom4-fr-packing
.PHONY: check-c54x-rom4-efr-crc
check-c54x-rom4-efr-crc: build prepare-c54x-rom4-fixture
	$(PYTHON) tools/run_c54x_rom4_crc.py --mame $(MAME_DIR)/mame --rompath $(MAME_DIR)/roms --efr-crc

.PHONY: check-c54x-rom4-efr-packing
ETSI_EFR_ARCHIVE ?= roms/research/etsi-efr/original/ts_146053v080000p0.zip
.PHONY: check-c54x-rom4-efr-decoder
check-c54x-rom4-efr-decoder: build prepare-c54x-rom4-fixture
	$(PYTHON) tools/verify_etsi_efr_reference.py $(ETSI_EFR_ARCHIVE) --fixture-dir $(MAME_DIR)/roms/tms54rom4
	$(PYTHON) tools/run_c54x_rom4_crc.py --mame $(MAME_DIR)/mame --rompath $(MAME_DIR)/roms --efr-decoder

.PHONY: check-c54x-rom4-efr-decoder-staged
check-c54x-rom4-efr-decoder-staged: check-c54x-rom4-efr-decoder

.PHONY: check-c54x-rom4-efr-encoder
check-c54x-rom4-efr-encoder: build prepare-c54x-rom4-fixture
	$(PYTHON) tools/verify_etsi_efr_reference.py $(ETSI_EFR_ARCHIVE) --fixture-dir $(MAME_DIR)/roms/tms54rom4
	$(PYTHON) tools/run_c54x_rom4_crc.py --mame $(MAME_DIR)/mame --rompath $(MAME_DIR)/roms --efr-encoder

.PHONY: check-c54x-rom4-efr-encoder-staged
check-c54x-rom4-efr-encoder-staged: check-c54x-rom4-efr-encoder

.PHONY: check-c54x-rom4-efr-dtx-decoder
.PHONY: check-c54x-rom4-efr-erasure-decoder
.PHONY: check-c54x-rom4-efr-homing-decoder
.PHONY: check-c54x-rom4-efr-homing-encoder
check-c54x-rom4-efr-homing-encoder: build prepare-c54x-rom4-fixture
	$(PYTHON) tools/verify_etsi_efr_reference.py $(ETSI_EFR_ARCHIVE) --encoder-homing-fixture --fixture-dir $(MAME_DIR)/roms/tms54rom4
	$(PYTHON) tools/run_c54x_rom4_crc.py --mame $(MAME_DIR)/mame --rompath $(MAME_DIR)/roms --efr-homing-encoder

.PHONY: check-c54x-rom4-efr-homing-encoder-staged
check-c54x-rom4-efr-homing-encoder-staged: check-c54x-rom4-efr-homing-encoder

check-c54x-rom4-efr-homing-decoder: build prepare-c54x-rom4-fixture
	$(PYTHON) tools/verify_etsi_efr_reference.py $(ETSI_EFR_ARCHIVE) --homing-fixture --fixture-dir $(MAME_DIR)/roms/tms54rom4
	$(PYTHON) tools/run_c54x_rom4_crc.py --mame $(MAME_DIR)/mame --rompath $(MAME_DIR)/roms --efr-homing-decoder

.PHONY: check-c54x-rom4-efr-homing-decoder-staged
check-c54x-rom4-efr-homing-decoder-staged: check-c54x-rom4-efr-homing-decoder

check-c54x-rom4-efr-erasure-decoder: build prepare-c54x-rom4-fixture
	$(PYTHON) tools/verify_etsi_efr_reference.py $(ETSI_EFR_ARCHIVE) --erasure-fixture --fixture-dir $(MAME_DIR)/roms/tms54rom4
	$(PYTHON) tools/run_c54x_rom4_crc.py --mame $(MAME_DIR)/mame --rompath $(MAME_DIR)/roms --efr-erasure-decoder

.PHONY: check-c54x-rom4-efr-erasure-decoder-staged
check-c54x-rom4-efr-erasure-decoder-staged: check-c54x-rom4-efr-erasure-decoder

.PHONY: observe-c54x-rom4-efr-loss
observe-c54x-rom4-efr-loss: build prepare-c54x-rom4-fixture
	$(PYTHON) tools/verify_etsi_efr_reference.py $(ETSI_EFR_ARCHIVE) --erasure-fixture --fixture-dir $(MAME_DIR)/roms/tms54rom4
	$(PYTHON) tools/run_c54x_rom4_crc.py --mame $(MAME_DIR)/mame --rompath $(MAME_DIR)/roms --efr-erasure-observe

.PHONY: observe-c54x-rom4-efr-loss-staged
observe-c54x-rom4-efr-loss-staged: build prepare-c54x-rom4-fixture
	$(PYTHON) tools/verify_etsi_efr_reference.py $(ETSI_EFR_ARCHIVE) --erasure-fixture --fixture-dir $(MAME_DIR)/roms/tms54rom4
	$(PYTHON) tools/run_c54x_rom4_crc.py --mame $(MAME_DIR)/mame --rompath $(MAME_DIR)/roms --efr-erasure-observe

.PHONY: check-c54x-rom4-efr-invalid-sid
check-c54x-rom4-efr-invalid-sid: build prepare-c54x-rom4-fixture
	$(PYTHON) tools/verify_etsi_efr_reference.py $(ETSI_EFR_ARCHIVE) --invalid-sid-fixture --fixture-dir $(MAME_DIR)/roms/tms54rom4
	$(PYTHON) tools/run_c54x_rom4_crc.py --mame $(MAME_DIR)/mame --rompath $(MAME_DIR)/roms --efr-invalid-sid

.PHONY: check-c54x-rom4-efr-invalid-sid-staged
check-c54x-rom4-efr-invalid-sid-staged: check-c54x-rom4-efr-invalid-sid

.PHONY: check-c54x-rom4-rf-bitmap check-c54x-rom4-rf-bitmap-staged
check-c54x-rom4-rf-bitmap: build prepare-c54x-rom4-fixture
	$(PYTHON) tools/run_c54x_rom4_crc.py --mame $(MAME_DIR)/mame --rompath $(MAME_DIR)/roms --rf-bitmap

check-c54x-rom4-rf-bitmap-staged: check-c54x-rom4-rf-bitmap

.PHONY: check-c54x-rom4-efr-homing-errors
check-c54x-rom4-efr-homing-errors: build prepare-c54x-rom4-fixture
	$(PYTHON) tools/verify_etsi_efr_reference.py $(ETSI_EFR_ARCHIVE) --homing-error-fixture --fixture-dir $(MAME_DIR)/roms/tms54rom4
	$(PYTHON) tools/run_c54x_rom4_crc.py --mame $(MAME_DIR)/mame --rompath $(MAME_DIR)/roms --efr-homing-errors

.PHONY: observe-c54x-rom4-efr-homing-errors
observe-c54x-rom4-efr-homing-errors: build prepare-c54x-rom4-fixture
	$(PYTHON) tools/verify_etsi_efr_reference.py $(ETSI_EFR_ARCHIVE) --homing-error-fixture --fixture-dir $(MAME_DIR)/roms/tms54rom4
	$(PYTHON) tools/run_c54x_rom4_crc.py --mame $(MAME_DIR)/mame --rompath $(MAME_DIR)/roms --efr-homing-errors --observe-homing-errors

.PHONY: observe-c54x-rom4-efr-homing-errors-staged check-c54x-rom4-efr-homing-errors-staged
observe-c54x-rom4-efr-homing-errors-staged: build prepare-c54x-rom4-fixture
	$(PYTHON) tools/verify_etsi_efr_reference.py $(ETSI_EFR_ARCHIVE) --homing-error-fixture --fixture-dir $(MAME_DIR)/roms/tms54rom4
	$(PYTHON) tools/run_c54x_rom4_crc.py --mame $(MAME_DIR)/mame --rompath $(MAME_DIR)/roms --efr-homing-errors --observe-homing-errors

check-c54x-rom4-efr-homing-errors-staged: check-c54x-rom4-efr-homing-errors

check-c54x-rom4-efr-dtx-decoder: build prepare-c54x-rom4-fixture
	$(PYTHON) tools/verify_etsi_efr_reference.py $(ETSI_EFR_ARCHIVE) --dtx-fixture --fixture-dir $(MAME_DIR)/roms/tms54rom4
	$(PYTHON) tools/run_c54x_rom4_crc.py --mame $(MAME_DIR)/mame --rompath $(MAME_DIR)/roms --efr-dtx-decoder

.PHONY: check-c54x-rom4-efr-dtx-decoder-staged
check-c54x-rom4-efr-dtx-decoder-staged: check-c54x-rom4-efr-dtx-decoder

.PHONY: check-c54x-rom4-efr-dtx-encoder
check-c54x-rom4-efr-dtx-encoder: build prepare-c54x-rom4-fixture
	$(PYTHON) tools/verify_etsi_efr_reference.py $(ETSI_EFR_ARCHIVE) --dtx-fixture --fixture-dir $(MAME_DIR)/roms/tms54rom4
	$(PYTHON) tools/run_c54x_rom4_crc.py --mame $(MAME_DIR)/mame --rompath $(MAME_DIR)/roms --efr-dtx-encoder

.PHONY: check-c54x-rom4-efr-dtx-encoder-staged
check-c54x-rom4-efr-dtx-encoder-staged: check-c54x-rom4-efr-dtx-encoder

check-c54x-rom4-efr-packing: build prepare-c54x-rom4-fixture
	$(PYTHON) tools/c54x_rom4_efr_tables.py $(MAME_DIR)/roms/tms54rom4/dsp_cold_data.bin
	$(PYTHON) tools/run_c54x_rom4_crc.py --mame $(MAME_DIR)/mame --rompath $(MAME_DIR)/roms --efr-packing

check-c54x-rom4-fr-packing: build prepare-c54x-rom4-fixture
	$(PYTHON) tools/run_c54x_rom4_crc.py --mame $(MAME_DIR)/mame --rompath $(MAME_DIR)/roms --fr-packing

.PHONY: check-c54x-rom4-fr-decoder
check-c54x-rom4-fr-decoder: build prepare-c54x-rom4-fixture
	$(PYTHON) tools/run_c54x_rom4_crc.py --mame $(MAME_DIR)/mame --rompath $(MAME_DIR)/roms --fr-decoder

.PHONY: check-c54x-rom4-fr-decoder-staged
check-c54x-rom4-fr-decoder-staged: check-c54x-rom4-fr-decoder

.PHONY: check-c54x-rom4-fr-encoder
check-c54x-rom4-fr-encoder: build prepare-c54x-rom4-fixture
	$(PYTHON) tools/run_c54x_rom4_crc.py --mame $(MAME_DIR)/mame --rompath $(MAME_DIR)/roms --fr-encoder

.PHONY: check-c54x-rom4-fr-encoder-staged
check-c54x-rom4-fr-encoder-staged: check-c54x-rom4-fr-encoder

# The retired tms54test timer profile became the timer_irq_mask section: a real
# short-period IRQ3 and masked foreground marker, without an exact latency claim.
.PHONY: probe-c54x-timer-boundary
probe-c54x-timer-boundary:
	$(PYTHON) tools/run_c54x_section.py timer_irq_mask

# Assert TRB/PSC register behavior before the short-period interrupt
# observation. This is deliberately not an interrupt-latency gate.
.PHONY: check-c54x-timer-registers
check-c54x-timer-registers:
	$(PYTHON) tools/run_c54x_section.py stopped_timer_reload
	$(PYTHON) tools/run_c54x_section.py timer_prescaler
	$(MAKE) --no-print-directory probe-c54x-timer-boundary

.PHONY: check-c54x-rom4-rf-filter-mixed
check-c54x-rom4-rf-filter-mixed: build
	$(PYTHON) tools/run_c54x_rom4_rf_impulse.py --mame $(MAME_DIR)/mame \
		--rompath $(MAME_DIR)/roms --mixed --output-root $(abspath tmp)

prepare-c54x-rom4-fixture:
	@test -f roms/research/nse1-rom4/working/transform_entry_prog.bin
	@test -f roms/research/nse1-rom4/working/transform_entry_data.bin
	mkdir -p $(MAME_DIR)/roms/tms54rom4
	cp roms/research/nse1-rom4/working/transform_entry_prog.bin \
		$(MAME_DIR)/roms/tms54rom4/transform_entry_prog.bin
	cp roms/research/nse1-rom4/working/transform_entry_data.bin \
		$(MAME_DIR)/roms/tms54rom4/transform_entry_data.bin
	mkdir -p $(MAME_DIR)/roms/tms54rom4
	cp roms/research/nse1-rom4/working/dsp_full.bin \
		$(MAME_DIR)/roms/tms54rom4/dsp_full.bin
	$(PYTHON) tools/make_c54x_rom4_cold_data.py \
		roms/research/nse1-rom4/working/dsp_drom.txt \
		$(MAME_DIR)/roms/tms54rom4/dsp_cold_data.bin

check-c54x-rom4-execute: build prepare-c54x-rom4-fixture
	@set -eu; mkdir -p "$(NATIVE_SCRATCH_ROOT)"; tmp="$$(mktemp -d "$(NATIVE_SCRATCH_ROOT)/rom4-execute.XXXXXX")"; \
		cd "$$tmp"; $(abspath $(MAME_DIR)/mame) tms54rom4 -rompath $(abspath $(MAME_DIR)/roms) -video none -sound none \
			$(NATIVE_HEADLESS_OPTIONS) -nothrottle -seconds_to_run 1 >output.log 2>&1 || { status=$$?; test "$$status" -eq 3; }; \
		cat output.log; grep -q "TMS320C54x ROM4 execution frontier: pc=7eca" output.log; \
		grep -q "TMS320C54x ROM4 frontier complete" output.log

check-c54x-rom4-cold-execute: build prepare-c54x-rom4-fixture
	@set -eu; mkdir -p "$(NATIVE_SCRATCH_ROOT)"; tmp="$$(mktemp -d "$(NATIVE_SCRATCH_ROOT)/rom4-cold-execute.XXXXXX")"; \
		cd "$$tmp"; $(abspath $(MAME_DIR)/mame) tms54rom4 -bios cold -rompath $(abspath $(MAME_DIR)/roms) -video none -sound none \
			$(NATIVE_HEADLESS_OPTIONS) -nothrottle -seconds_to_run 1 >output.log 2>&1 || { status=$$?; test "$$status" -eq 3; }; \
		cat output.log; grep -q "TMS320C54x ROM4 staged cold frontier: fetch=000f00 pc=0f01 sp=0000 pmst=ffa8 cycles=12" output.log; \
		grep -q "TMS320C54x ROM4 staged cold frontier complete" output.log

.PHONY: check-c54x-rom4-counter-observe
check-c54x-rom4-counter-observe: build
	@set -eu; mkdir -p "$(NATIVE_SCRATCH_ROOT)"; tmp="$$(mktemp -d "$(NATIVE_SCRATCH_ROOT)/noki5110-counter.XXXXXX")"; \
		trap 'rm -rf "$$tmp"' EXIT; \
		mkdir -p "$$tmp/nvram/nse1nc"; \
		$(PYTHON) $(abspath tools/make_5110_eeprom_profile.py) \
			--eeprom $(abspath roms/noki5110/nse-1.bin) \
			--flash $(abspath roms/noki5110/5110f530.fls) \
			--output "$$tmp/nvram/nse1nc/eeprom"; \
		cd "$$tmp"; \
		$(abspath $(MAME_DIR))/mame nse1nc -rompath $(abspath $(MAME_DIR))/roms \
			-nvram_directory "$$tmp/nvram" -video none -sound none -log -verbose \
			-skip_gameinfo -nothrottle -seconds_to_run 4 \
			-autoboot_script $(abspath tools/c54x_rom4_counter_observe.lua) >output.log 2>&1; \
		cat output.log; \
		grep -q '^ROM4 observed counter clock: PASS ' output.log; \
		$(PYTHON) $(abspath tools/c54x_rom4_timer_trace_check.py) error.log

.PHONY: check-c54x-rom4-compare
check-c54x-rom4-compare: build
	@set -eu; mkdir -p "$(NATIVE_SCRATCH_ROOT)"; tmp="$$(mktemp -d "$(NATIVE_SCRATCH_ROOT)/noki5110-compare.XXXXXX")"; \
		trap 'rm -rf "$$tmp"' EXIT; \
		mkdir -p "$$tmp/nvram/nse1nc"; \
		$(PYTHON) $(abspath tools/make_5110_eeprom_profile.py) \
			--eeprom $(abspath roms/noki5110/nse-1.bin) \
			--flash $(abspath roms/noki5110/5110f530.fls) \
			--output "$$tmp/nvram/nse1nc/eeprom"; \
		cd "$$tmp"; \
		$(abspath $(MAME_DIR))/mame nse1nc -rompath $(abspath $(MAME_DIR))/roms \
			-nvram_directory "$$tmp/nvram" -video none -sound none -log \
			-skip_gameinfo -nothrottle -seconds_to_run 1 \
			-state_directory "$$tmp/state" \
			-autoboot_script $(abspath tools/c54x_rom4_compare_fixture.lua) >output.log 2>&1; \
		cat output.log; \
		grep -q '^ROM4 compare model conformance: PASS ' output.log

.PHONY: check-c54x-rom4-codec-tone
.PHONY: check-c54x-rom4-tone-levels
check-c54x-rom4-tone-levels: build
	$(VENV)/bin/python tools/run_c54x_rom4_tone_levels.py --mame $(MAME_DIR)/mame --rompath $(MAME_DIR)/roms --output-root $(RUN_DIR)

.PHONY: check-c54x-rom4-pcm-clock
check-c54x-rom4-pcm-clock: build
	$(VENV)/bin/python -m tools.run_c54x_rom4_pcm_clock --mame $(MAME_DIR)/mame --rompath $(MAME_DIR)/roms --output-root tmp

.PHONY: check-c54x-rom4-pcm-restore
check-c54x-rom4-pcm-restore: build
	$(VENV)/bin/python -m tools.run_c54x_rom4_pcm_clock --mame $(MAME_DIR)/mame --rompath $(MAME_DIR)/roms --output-root tmp --restore

.PHONY: check-c54x-rom4-pcm-wire
check-c54x-rom4-pcm-wire: build
	$(VENV)/bin/python -m tools.run_c54x_rom4_pcm_clock --mame $(MAME_DIR)/mame --rompath $(MAME_DIR)/roms --output-root tmp --wire --restore

.PHONY: check-c54x-rom4-clocked-boot
check-c54x-rom4-clocked-boot: build
	$(VENV)/bin/python -m tools.run_c54x_rom4_pcm_clock --mame $(MAME_DIR)/mame --rompath $(MAME_DIR)/roms --output-root tmp --wire --restore --clocked-loopback --coverage

.PHONY: check-c54x-rom4-staged
.PHONY: check-c54x-rom4-staged-codec
check-c54x-rom4-staged-codec: check-c54x-rom4-clocked-boot

check-c54x-rom4-staged: build
	@set -eu; mkdir -p "$(NATIVE_SCRATCH_ROOT)"; \
		tmp="$$(mktemp -d "$(NATIVE_SCRATCH_ROOT)/noki5110-staged.XXXXXX")"; \
		trap 'status=$$?; if test "$$status" -eq 0; then rm -rf "$$tmp"; else printf "Staged checkpoint failed; evidence retained: %s\n" "$$tmp" >&2; fi' EXIT; \
		mkdir -p "$$tmp/nvram/nse1pipe"; \
		$(PYTHON) $(abspath tools/make_5110_eeprom_profile.py) \
			--eeprom $(abspath roms/noki5110/nse-1.bin) \
			--flash $(abspath roms/noki5110/5110f530.fls) \
			--output "$$tmp/nvram/nse1pipe/eeprom"; \
		cd "$$tmp"; \
		$(abspath $(MAME_DIR))/mame nse1pipe \
			-rompath $(abspath $(MAME_DIR))/roms -nvram_directory "$$tmp/nvram" \
			-video none -sound none -log -verbose -noreadconfig -skip_gameinfo -nothrottle \
			-autoboot_delay 0 -seconds_to_run 10 \
			-autoboot_script $(abspath tools/c54x_rom4_staged_observe.lua) >output.log 2>&1; \
		$(PYTHON) $(abspath tools/c54x_rom4_staged_check.py) error.log \
			$(abspath roms/noki5110/5110f530.fls); \
		echo 'NSE-1 reset-free staged DSP checkpoint: PASS (no RF acquisition or speech claim)'

check-c54x-rom4-codec-tone: build
	@set -eu; mkdir -p "$(abspath $(RUN_DIR))"; \
		tmp="$$(mktemp -d "$(abspath $(RUN_DIR))/rom4-codec-tone.XXXXXX")"; \
		echo "Native codec evidence: $$tmp"; \
		mkdir -p "$$tmp/nvram/nse1nc" "$$tmp/snap"; \
		$(PYTHON) $(abspath tools/make_5110_eeprom_profile.py) \
			--eeprom $(abspath roms/noki5110/nse-1.bin) \
			--flash $(abspath roms/noki5110/5110f530.fls) \
			--output "$$tmp/nvram/nse1nc/eeprom"; \
		cd "$$tmp"; \
		NOKIA_DCT3_POST_READY_KEYS=1 \
		NOKIA_DCT3_POST_READY_KEY_DELAY_MS=8000 \
		NOKIA_DCT3_POST_READY_KEY_DURATION_MS=220 \
		NOKIA_DCT3_POST_READY_CAPTURE_DELAY_MS=1500 \
		NOKIA_DCT3_SNAPSHOT_DIR="$$tmp/snap" \
		$(abspath $(MAME_DIR))/mame nse1nc \
			-rompath $(abspath $(MAME_DIR))/roms -nvram_directory "$$tmp/nvram" \
			-video none -sound none -log -verbose -skip_gameinfo -nothrottle \
			-seconds_to_run 11 \
			-autoboot_script $(abspath tools/c54x_rom4_tone_observe.lua) >output.log 2>&1; \
		$(PYTHON) $(abspath tools/c54x_rom4_codec_contract.py) \
			$(abspath $(MAME_DIR)/roms/noki5110/nse1_rom4_dsp_program.bin) \
			--tone-log error.log; \
		if grep -Eq 'rom4_reset_request|TMS320C54x.*illegal|unsupported.*staged|staged.*unsupported|unimplemented.*C54x' error.log; then \
			echo 'FAIL - native tone boot reset or DSP fault' >&2; exit 1; fi; \
		if grep -Eiq 'lua.*error|error.*lua' output.log; then \
			echo 'FAIL - native tone Lua error' >&2; exit 1; fi; \
		echo 'NSE-1 native serial and physical tone-control boundary: PASS (no operational audio claim)'

check-c54x-rom4-coherent: build
	@set -eu; mkdir -p "$(NATIVE_SCRATCH_ROOT)"; tmp="$$(mktemp -d "$(NATIVE_SCRATCH_ROOT)/noki5110-c54x-coherent.XXXXXX")"; \
		trap 'status=$$?; if test "$$status" -eq 0; then rm -rf "$$tmp"; else printf "Native coherent boot failed; evidence retained: %s\n" "$$tmp" >&2; fi' EXIT; \
		mkdir -p "$$tmp/nvram/nse1nc"; \
		$(PYTHON) $(abspath tools/make_5110_eeprom_profile.py) \
			--eeprom $(abspath roms/noki5110/nse-1.bin) \
			--flash $(abspath roms/noki5110/5110f530.fls) \
			--output "$$tmp/nvram/nse1nc/eeprom"; \
		cd "$$tmp"; \
		$(abspath $(MAME_DIR))/mame nse1nc -rompath $(abspath $(MAME_DIR))/roms \
			-nvram_directory "$$tmp/nvram" -video none -sound none -log -verbose \
			-skip_gameinfo -nothrottle -seconds_to_run 4 \
			-autoboot_script $(abspath mame_noki5110_c54x_check.lua) >output.log 2>&1; \
		grep -q "rom4_validator: event=continue r6=00000001" error.log; \
		grep -q "rom4_port_write: port=21" error.log; \
		grep -q "rom4_port_write: port=2c" error.log; \
		$(PYTHON) $(abspath tools/c54x_rom4_codec_contract.py) \
			$(abspath $(MAME_DIR)/roms/noki5110/nse1_rom4_dsp_program.bin) \
			--trace error.log; \
		$(PYTHON) $(abspath tools/c54x_rom4_rf_boundary_check.py) error.log --minimum-frames 800; \
		if grep -Eq 'rom4_reset_request|TMS320C54x.*illegal|unsupported.*staged|staged.*unsupported|unimplemented.*C54x' error.log; then \
			echo 'FAIL - native coherent boot reset or DSP fault' >&2; exit 1; fi; \
		grep -q "ROM4 DSP coherent execution: PASS completion=1074" output.log

.PHONY: check-c54x-rom4-processing
check-c54x-rom4-processing: build
	@set -eu; mkdir -p "$(abspath tmp)"; \
		tmp="$$(mktemp -d "$(abspath tmp)/noki5110-c54x-processing.XXXXXX")"; \
		trap 'status=$$?; if test "$$status" -eq 0 && test "$(KEEP_NATIVE_EVIDENCE)" != 1; then rm -rf "$$tmp"; else printf "Native processing evidence retained: %s\n" "$$tmp" >&2; fi' EXIT; \
		mkdir -p "$$tmp/nvram/nse1nc"; \
		$(PYTHON) $(abspath tools/make_5110_eeprom_profile.py) \
			--eeprom $(abspath roms/noki5110/nse-1.bin) \
			--flash $(abspath roms/noki5110/5110f530.fls) \
			--output "$$tmp/nvram/nse1nc/eeprom"; \
		cd "$$tmp"; \
		$(abspath $(MAME_DIR))/mame nse1nc -rompath $(abspath $(MAME_DIR))/roms \
			-nvram_directory "$$tmp/nvram" -video none -sound none -log \
			-skip_gameinfo -nothrottle -seconds_to_run 30 -debug -debugger none \
			-autoboot_script $(abspath tools/c54x_rom4_processing_acceptance.lua) >console.log 2>&1; \
		$(PYTHON) $(abspath tools/c54x_rom4_processing_check.py) error.log --scan-30s; \
		$(PYTHON) $(abspath tools/c54x_rom4_rf_consumers_check.py) \
			--program $(abspath $(MAME_DIR))/roms/noki5110/nse1_rom4_dsp_program.bin \
			--log error.log --output rf_consumers.json

check-c54x-rom4-rf-boundary: build
	@set -eu; mkdir -p "$(abspath tmp)"; \
		tmp="$$(mktemp -d "$(abspath tmp)/noki5110-c54x-rf.XXXXXX")"; \
		trap 'status=$$?; if test "$$status" -eq 0; then rm -rf "$$tmp"; else printf "Native RF evidence retained: %s\n" "$$tmp" >&2; fi' EXIT; \
		mkdir -p "$$tmp/nvram/nse1nc"; \
		$(PYTHON) $(abspath tools/make_5110_eeprom_profile.py) \
			--eeprom $(abspath roms/noki5110/nse-1.bin) \
			--flash $(abspath roms/noki5110/5110f530.fls) \
			--output "$$tmp/nvram/nse1nc/eeprom"; \
		cd "$$tmp"; \
		$(abspath $(MAME_DIR))/mame nse1nc -rompath $(abspath $(MAME_DIR))/roms \
			-nvram_directory "$$tmp/nvram" -video none -sound none -log \
			-verbose -skip_gameinfo -nothrottle -seconds_to_run 30 \
			-autoboot_script $(abspath tools/c54x_rom4_codec_observe.lua) >/dev/null; \
		$(PYTHON) $(abspath tools/c54x_rom4_rf_boundary_check.py) error.log --scan-30s

verify-5110-menu: build
	@set -eu; mkdir -p "$(NATIVE_SCRATCH_ROOT)"; tmp="$$(mktemp -d "$(NATIVE_SCRATCH_ROOT)/noki5110-menu.XXXXXX")"; \
		trap 'status=$$?; if test "$$status" -eq 0; then rm -rf "$$tmp"; else printf "Native menu failed; evidence retained: %s\n" "$$tmp" >&2; fi' EXIT; \
		mkdir -p "$$tmp/nvram/$(NSE1_MACHINE)" "$$tmp/snap"; \
		$(PYTHON) $(abspath tools/make_5110_eeprom_profile.py) \
			--eeprom $(abspath roms/noki5110/nse-1.bin) \
			--flash $(abspath roms/noki5110/5110f530.fls) \
			--output "$$tmp/nvram/$(NSE1_MACHINE)/eeprom"; \
		script="$(abspath mame_nokia_dct3_input_exerciser.lua)"; \
		if [ "$(NSE1_MACHINE)" = nse1pipe ] || [ "$(NSE1_MACHINE)" = nse1nc ]; then script="$(abspath tools/c54x_rom4_staged_menu.lua)"; fi; \
		cd "$$tmp"; \
		NOKIA_DCT3_POST_READY_KEYS=menu \
		NOKIA_DCT3_POST_READY_KEY_DELAY_MS=8000 \
		NOKIA_DCT3_POST_READY_KEY_DURATION_MS=220 \
		NOKIA_DCT3_POST_READY_CAPTURE_DELAY_MS=1500 \
		NOKIA_DCT3_SNAPSHOT_DIR="$$tmp/snap" \
		$(abspath $(MAME_DIR))/mame $(NSE1_MACHINE) \
			-rompath $(abspath $(MAME_DIR))/roms -nvram_directory "$$tmp/nvram" \
			-video none -sound none -log -verbose -skip_gameinfo -nothrottle \
			-seconds_to_run 11 \
			$(NATIVE_HEADLESS_OPTIONS) -autoboot_script "$$script" >/dev/null; \
		grep -q 'input-press: .* name=menu' error.log; \
		grep -q 'input-release: .* name=menu' error.log; \
		if grep -Eq 'rom4_reset_request|TMS320C54x.*illegal|unsupported.*staged|staged.*unsupported|unimplemented.*C54x' error.log; then \
			echo 'FAIL - native menu boot reset or DSP fault' >&2; exit 1; fi; \
		if [ "$(NSE1_MACHINE)" = nse1pipe ] || [ "$(NSE1_MACHINE)" = nse1nc ]; then grep -q 'rom4_staged_end: .*illegal=0' error.log; fi; \
		sha256sum snap/*.pgm | grep -q \
			d82cc6891fcf4efb0bd11ded583508f40826f58aa69463708a46897b76fdffb5; \
		echo 'NSE-1 ROM4 $(NSE1_MACHINE) unassisted Phone book menu: PASS'

verify-5110-late-input: build
	@set -eu; mkdir -p "$(NATIVE_SCRATCH_ROOT)"; tmp="$$(mktemp -d "$(NATIVE_SCRATCH_ROOT)/noki5110-late-input.XXXXXX")"; \
		trap 'status=$$?; if test "$$status" -eq 0; then rm -rf "$$tmp"; else printf "Native late input failed; evidence retained: %s\n" "$$tmp" >&2; fi' EXIT; \
		mkdir -p "$$tmp/nvram/$(NSE1_MACHINE)" "$$tmp/snap"; \
		$(PYTHON) $(abspath tools/make_5110_eeprom_profile.py) \
			--eeprom $(abspath roms/noki5110/nse-1.bin) \
			--flash $(abspath roms/noki5110/5110f530.fls) \
			--output "$$tmp/nvram/$(NSE1_MACHINE)/eeprom"; \
		script="$(abspath mame_nokia_dct3_input_exerciser.lua)"; \
		if [ "$(NSE1_MACHINE)" = nse1pipe ] || [ "$(NSE1_MACHINE)" = nse1nc ]; then script="$(abspath tools/c54x_rom4_staged_menu.lua)"; fi; \
		cd "$$tmp"; \
		NOKIA_DCT3_POST_READY_KEYS=menu \
		NOKIA_DCT3_POST_READY_KEY_DELAY_MS=12000 \
		NOKIA_DCT3_POST_READY_KEY_DURATION_MS=220 \
		NOKIA_DCT3_POST_READY_CAPTURE_DELAY_MS=1500 \
		NOKIA_DCT3_SNAPSHOT_DIR="$$tmp/snap" \
		$(abspath $(MAME_DIR))/mame $(NSE1_MACHINE) \
			-rompath $(abspath $(MAME_DIR))/roms -nvram_directory "$$tmp/nvram" \
			-video none -sound none -log -verbose -skip_gameinfo -nothrottle \
			-seconds_to_run 16 \
			$(NATIVE_HEADLESS_OPTIONS) -autoboot_script "$$script" >/dev/null; \
		$(PYTHON) $(abspath tools/rom4_idle_input_trace_check.py) error.log; \
		if [ "$(NSE1_MACHINE)" = nse1pipe ] || [ "$(NSE1_MACHINE)" = nse1nc ]; then grep -q 'rom4_staged_end: .*illegal=0' error.log; fi; \
		sha256sum snap/*.pgm | grep -q \
			d82cc6891fcf4efb0bd11ded583508f40826f58aa69463708a46897b76fdffb5; \
		echo 'NSE-1 ROM4 $(NSE1_MACHINE) late physical Menu input: PASS'

# Laboratory registration: the native ROM4 DSP completes Location Updating
# against the raw-AGCH lab BTS (5110: and the MCU presents the lab operator;
# 5110i: with provisioned security records, and without its reason-68 reset).
verify-5110-lab-registration: build
	$(PYTHON) tools/run_rom4_lab_registration.py nse1ap5

# The ordinary noki5110 out of the box: no provisioned NVRAM or configuration;
# it registers on its laboratory cell and carries the traffic-channel call like
# nse1ap5 on its default call options (dct3_lab_call_defaults).
verify-5110-out-of-box: build
	$(PYTHON) tools/run_rom4_lab_registration.py noki5110
	$(PYTHON) tools/run_rom4_lab_registration.py noki5110 --traffic-channel

# The promoted ROM4 siblings' default laboratory EEPROMs, from their lab
# gates' own prepare steps (pinned), with the borrowed NSE-1 DSP inputs.
.PHONY: rom4-lab-defaults
rom4-lab-defaults: build-mame
	$(PYTHON) tools/make_rom4_lab_defaults.py --mame-roms $(MAME_DIR)/roms

# The ordinary 6130, 6190, 5190, 5110i and 5130 out of the box: no
# provisioned NVRAM or configuration; each registers and carries its lab
# traffic call on its default call options (dct3_lab_call_defaults). The 6150
# registers on its untuned cell (calls are a boundary).
verify-rom4-out-of-box: build rom4-lab-defaults
	@set -e; for machine in noki6130 noki6190 noki5190 noki5110i noki5130 noki6150; do \
		$(PYTHON) tools/run_rom4_lab_registration.py $$machine; \
		$(PYTHON) tools/run_rom4_lab_registration.py $$machine --traffic-channel; \
	done

# Every ordinary lab phone with no signal for 130 s, then with the signal lost
# for 100 s, regained and paged: none may reset, and each must answer. Then with
# the signal lost during a call, for a moment and for good.
.PHONY: verify-lab-coverage
verify-lab-coverage: build rom4-lab-defaults rom6-lab-defaults
	$(PYTHON) tools/run_lab_coverage.py none
	$(PYTHON) tools/run_lab_coverage.py return
	$(PYTHON) tools/run_lab_coverage.py gap
	$(PYTHON) tools/run_lab_coverage.py drop

# The 6250's live SIP call with the signal lost for good, then regained in time
# for call re-establishment.
.PHONY: verify-6250-lab-coverage-sip
verify-6250-lab-coverage-sip: build
	$(VENV)/bin/python tools/run_lab_coverage_sip.py lost --mame $(MAME_DIR)/mame --pjsua "$(SIP_PJSUA_BIN)" --pjsua2 "$(SIP_PYTHON_PATH)"
	$(VENV)/bin/python tools/run_lab_coverage_sip.py back --mame $(MAME_DIR)/mame --pjsua "$(SIP_PJSUA_BIN)" --pjsua2 "$(SIP_PYTHON_PATH)"

# The ROM6 normals' default flash: each lab gate's provisioned image (own MCU
# with the product journal and synthetic records), pinned, plus the 8210 ROM6.
.PHONY: rom6-lab-defaults verify-rom6-out-of-box
rom6-lab-defaults: build-mame
	$(PYTHON) tools/make_rom6_lab_defaults.py --mame-roms $(MAME_DIR)/roms

# The ordinary 8250, 3350, 5510, 8850, 8890, 6250, 8210, 3310, 3330, 5210,
# 3410, 6210, 8290 and 8855 out of the box: no provisioned NVRAM or configuration
# (dct3_lab_cell_defaults is the gates' cell); each registers and carries its
# lab traffic call.
verify-rom6-out-of-box: build rom6-lab-defaults
	@set -e; for model in nsm3d nhm9 nmp5 nsm2 nsb6 nhm3 nsm3 nhm2 nhm5 nhm6 nsm5 npe3 nsb7 nsm4; do \
		$(VENV)/bin/python tools/run_rom6_lab_call.py $$model --scenario registration --out-of-box --mame $(MAME_DIR)/mame; \
		$(VENV)/bin/python tools/run_rom6_lab_call.py $$model --out-of-box --mame $(MAME_DIR)/mame; \
	done

verify-5110i-lab-registration: build
	$(PYTHON) tools/run_rom4_lab_registration.py nse2ap5

# The 6130/5130 (DCS 1800) and 6190 (PCS 1900) on a cell in their own band: the
# lab tunes on the synthesizer word the DSP's transfer compare shifts out (their
# queued TX word differs from the receive word), with provisioned records.
verify-6130-lab-registration: build
	$(PYTHON) tools/run_rom4_lab_registration.py nsk3ap5

verify-6190-lab-registration: build
	$(PYTHON) tools/run_rom4_lab_registration.py nsb3ap5

verify-5130-lab-registration: build
	$(PYTHON) tools/run_rom4_lab_registration.py nsk1ap5

verify-5190-lab-registration: build
	$(PYTHON) tools/run_rom4_lab_registration.py nsb1ap5

# The 6150 on the untuned GSM900 cell (docs/6150_bringup.md). It registers
# near 41 s, so its call's page falls at 48 s; it answers and ends with its own
# Send and End keys.
verify-6150-lab-registration: build
	$(PYTHON) tools/run_rom4_lab_registration.py nsm1ap5

verify-6150-lab-call: build
	$(PYTHON) tools/run_rom4_lab_registration.py nsm1ap5 --traffic-channel

# The 5110's traffic-channel call on each sibling's own cell: the phone code is
# entered at its Security code prompt, then the page is answered, both tones
# cross TCH/F on timeslot 1, and the handset's End clears the call.
verify-6130-lab-call: build
	$(PYTHON) tools/run_rom4_lab_registration.py nsk3ap5 --traffic-channel

verify-5130-lab-call: build
	$(PYTHON) tools/run_rom4_lab_registration.py nsk1ap5 --traffic-channel

verify-6190-lab-call: build
	$(PYTHON) tools/run_rom4_lab_registration.py nsb3ap5 --traffic-channel

verify-5190-lab-call: build
	$(PYTHON) tools/run_rom4_lab_registration.py nsb1ap5 --traffic-channel

# The 5110i with the 5110 profile's tuning records in its own layout: phone
# code, then the SDCCH call, and the same call on TCH/F with both tones.
verify-5110i-lab-incoming-call: build
	$(PYTHON) tools/run_rom4_lab_registration.py nse2ap5 --incoming-call

verify-5110i-lab-call: build
	$(PYTHON) tools/run_rom4_lab_registration.py nse2ap5 --traffic-channel

# After registration the lab BTS pages the 5110; it rings, is answered and
# ended through the physical softkey, and clears on SDCCH (no traffic channel).
verify-5110-lab-incoming-call: build
	$(PYTHON) tools/run_rom4_lab_registration.py nse1ap5 --incoming-call

# The same call assigned to TCH/F on timeslot 1: FACCH signalling, SACCH
# measurement reports and clearing on the traffic channel.
verify-5110-lab-traffic-call: build
	$(PYTHON) tools/run_rom4_lab_registration.py nse1ap5 --traffic-channel

verify-5110-lab-degraded-call: build
	$(PYTHON) tools/run_rom4_lab_registration.py nse1ap5 --degraded-frames

verify-5110-lab-traffic-state: build
	@set -e; for at in 22.0 24.5 27.46; do \
		$(PYTHON) tools/run_rom4_lab_registration.py nse1ap5 --state-roundtrip $$at; \
	done

# The traffic call placed, fed and cleared over MAME's host call endpoint
# (/nokia/dct3/calls), as the SIP bridge does, by a synthetic remote party.
LAB_HOST_CALL_PORT ?= 18110
LAB_SIP_HTTP_PORT ?= 18111
LAB_SIP_PORT ?= 25180
verify-5110-lab-host-call: build
	$(VENV)/bin/python tools/run_rom4_lab_registration.py nse1ap5 --host-call $(LAB_HOST_CALL_PORT)

# A real SIP call: PJSUA calls the DCT3 SIP bridge, the handset rings and
# answers, speech crosses RTP and the native DSP, and the remote hangs up.
verify-5110-lab-sip-call: build
	$(VENV)/bin/python tools/run_rom4_lab_sip_call.py --http-port $(LAB_SIP_HTTP_PORT) --sip-port $(LAB_SIP_PORT) \
		--pjsua "$(SIP_PJSUA_BIN)" --pjsua2 "$(SIP_PYTHON_PATH)"

# Calls the handset dials: CM service, SETUP to the host as outgoing_call,
# ALERTING after assignment, CONNECT on the host's decision, and clearing
# started by the handset's End.
verify-5110-lab-host-outgoing-call: build
	$(VENV)/bin/python tools/run_rom4_lab_registration.py nse1ap5 --host-outgoing-call $(LAB_HOST_CALL_PORT)

verify-5110-lab-sip-outgoing-call: build
	$(VENV)/bin/python tools/run_rom4_lab_sip_call.py --outgoing --http-port $(LAB_SIP_HTTP_PORT) --sip-port $(LAB_SIP_PORT) \
		--pjsua "$(SIP_PJSUA_BIN)" --pjsua2 "$(SIP_PYTHON_PATH)"

# The same SIP calls on the 6210 (ROM6 lab cell): PJSUA places a call that the
# handset answers on its early-assigned TCH/F, or answers the call it dials
# and the handset's End clears.
NPE3_LAB_SIP = $(VENV)/bin/python tools/run_npe3_native.py --reference-clock --adc-source fcch-sch-broadcast \
	--capture-start p09 --tx-release p05 --raw-agch --provision-records --cell-power-policy handset33 --sacch \
	--traffic-assignment --host-call $(LAB_SIP_HTTP_PORT) --sip-port $(LAB_SIP_PORT) \
	--sip-pjsua "$(SIP_PJSUA_BIN)" --sip-pjsua2 "$(SIP_PYTHON_PATH)"
verify-6210-lab-sip-call: build
	$(NPE3_LAB_SIP) --seconds 36 --incoming-call --ack-call-control --answer-call

verify-6210-lab-sip-outgoing-call: build
	$(NPE3_LAB_SIP) --seconds 44 --scenario outgoing --accept-outgoing-service --proceed-outgoing-call --end-call-at 40

verify-6210-lab-sms: build
	$(VENV)/bin/python tools/run_6210_lab_sms.py incoming --screen-sha256 $(ORACLE_6210_LAB_SMS_READ_SHA) --mame $(MAME_DIR)/mame
	$(VENV)/bin/python tools/run_6210_lab_sms.py outgoing --screen-sha256 $(ORACLE_6210_LAB_SMS_SENT_SHA) --mame $(MAME_DIR)/mame

verify-6210-lab-sip-soak: build
	$(VENV)/bin/python tools/run_lab_sip_soak.py npe3 --calls 6 --mame $(MAME_DIR)/mame --pjsua "$(SIP_PJSUA_BIN)" --pjsua2 "$(SIP_PYTHON_PATH)"

# Stability soaks: a long session of alternating SIP calls on one native lab
# handset (tools/run_lab_sip_soak.py). SOAK_MODEL is a ROM6 lab key (npe3 is
# the 6210) or a ROM4 normal machine. Evidence and summary.json stay under
# tmp/native-gates on failure, or always with SOAK_ARGS=--keep.
SOAK_MODEL ?= npe3
SOAK_MINUTES ?= 30
SOAK_MODELS ?= npe3 nsm3 nsm2 nsb6 nhm3 nsm3d nhm9 nmp5 nhm2 nhm5 nhm6 nsm5 nsb7 nsm4 \
	noki5110 noki6130 noki6190 noki5190 noki5110i noki5130 noki6150
soak-lab: build
	$(VENV)/bin/python tools/run_lab_sip_soak.py $(SOAK_MODEL) --minutes $(SOAK_MINUTES) --mame $(MAME_DIR)/mame \
		--pjsua "$(SIP_PJSUA_BIN)" --pjsua2 "$(SIP_PYTHON_PATH)" $(SOAK_ARGS)

# Save-state stress: forks restored from random saves must reproduce the
# reference run's saves byte for byte (docs/stability_soak.md).
.PHONY: stress-state stress-state-all
stress-state: build
	$(VENV)/bin/python tools/run_state_stress.py $(SOAK_MODEL) --mame $(MAME_DIR)/mame $(STRESS_ARGS)

stress-state-all: build
	@failed=""; for model in $(SOAK_MODELS); do \
		echo "== state stress $$model"; \
		$(MAKE) --no-print-directory stress-state -o build SOAK_MODEL=$$model || failed="$$failed $$model"; \
	done; \
	if [ -n "$$failed" ]; then echo "state stress failures:$$failed"; exit 1; fi; echo "all state stress runs passed"

soak-lab-all: build
	@failed=""; for model in $(SOAK_MODELS); do \
		echo "== soak $$model ($(SOAK_MINUTES) min)"; \
		$(MAKE) --no-print-directory soak-lab -o build SOAK_MODEL=$$model SOAK_MINUTES=$(SOAK_MINUTES) || failed="$$failed $$model"; \
	done; \
	if [ -n "$$failed" ]; then echo "soak failures:$$failed"; exit 1; fi; echo "all soaks passed"

verify-6210-lab-traffic-state: build
	@set -e; for at in 19.0 24.5 30.5; do \
		$(VENV)/bin/python tools/run_npe3_call_roundtrip.py $$at --mame $(MAME_DIR)/mame; \
	done

verify-6210-lab-degraded-call: build
	$(VENV)/bin/python tools/run_npe3_native.py --reference-clock --seconds 36 --adc-source fcch-sch-broadcast \
		--capture-start p09 --tx-release p05 --raw-agch --provision-records --page-at 18 \
		--cell-power-policy handset33 --incoming-call --ack-call-control --sacch --answer-call \
		--traffic-assignment --speech --end-call-at 30 --impair-traffic

verify-6210-lab-physical-duplex: build
	$(VENV)/bin/python tools/run_npe3_physical_duplex.py $(RUN_DIR)

# The ROM6 product calls: lab tones, the same call saved and reloaded while
# ringing, connected and clearing, real SIP calls both ways, and native SMS
# both ways (receive and read "hello", send "A").
define rom6_lab_call_targets
.PHONY: verify-$(1)-lab-call verify-$(1)-lab-state verify-$(1)-lab-sip-call verify-$(1)-lab-sip-outgoing-call verify-$(1)-lab-sms
verify-$(1)-lab-call: build
	$$(VENV)/bin/python tools/run_rom6_lab_call.py $(2) --mame $$(MAME_DIR)/mame
verify-$(1)-lab-state: build
	@set -e; for at in ringing connected clearing; do \
		$$(VENV)/bin/python tools/run_rom6_lab_call.py $(2) --roundtrip-at $$$$at --mame $$(MAME_DIR)/mame; done
verify-$(1)-lab-sip-call: build
	$$(VENV)/bin/python tools/run_rom6_lab_call.py $(2) --scenario sip-incoming --mame $$(MAME_DIR)/mame
verify-$(1)-lab-sip-outgoing-call: build
	$$(VENV)/bin/python tools/run_rom6_lab_call.py $(2) --scenario sip-outgoing --mame $$(MAME_DIR)/mame
verify-$(1)-lab-sms: build
	$$(VENV)/bin/python tools/run_rom6_lab_call.py $(2) --scenario sms-incoming --mame $$(MAME_DIR)/mame
	$$(VENV)/bin/python tools/run_rom6_lab_call.py $(2) --scenario sms-outgoing --mame $$(MAME_DIR)/mame
endef
.PHONY: verify-8290-lab-registration
# The 8290 registers natively on ROM6 (its calls are the rom6_lab_call_targets).
verify-8290-lab-registration: build
	$(VENV)/bin/python tools/run_rom6_lab_call.py nsb7 --scenario registration --mame $(MAME_DIR)/mame

.PHONY: verify-8855-lab-registration
# The 8855 on its own fixtured storage registers natively on ROM6.
verify-8855-lab-registration: build
	$(VENV)/bin/python tools/run_rom6_lab_call.py nsm4 --scenario registration --mame $(MAME_DIR)/mame

$(foreach product,8850:nsm2 6250:nhm3 8210:nsm3 8890:nsb6 8250:nsm3d 3350:nhm9 5510:nmp5 3410:nhm2 3310:nhm5 3330:nhm6 5210:nsm5 8290:nsb7 8855:nsm4,$(eval $(call rom6_lab_call_targets,$(word 1,$(subst :, ,$(product))),$(word 2,$(subst :, ,$(product))))))

verify-8850-native-menu: build
	$(VENV)/bin/python tools/run_nsm2_native.py

verify-5110-power-lifecycle: build
	@set -eu; mkdir -p "$(NATIVE_SCRATCH_ROOT)"; tmp=""; \
		trap 'status=$$?; if test "$$status" -ne 0; then printf "Native power lifecycle failed; evidence retained: %s\n" "$$tmp" >&2; fi' EXIT; \
		for kind in short long; do \
		tmp="$$(mktemp -d "$(NATIVE_SCRATCH_ROOT)/noki5110-power.XXXXXX")"; \
		mkdir -p "$$tmp/nvram/$(NSE1_MACHINE)"; \
		$(PYTHON) $(abspath tools/make_5110_eeprom_profile.py) \
			--eeprom $(abspath roms/noki5110/nse-1.bin) \
			--flash $(abspath roms/noki5110/5110f530.fls) \
			--output "$$tmp/nvram/$(NSE1_MACHINE)/eeprom"; \
		script="$(abspath mame_nokia_dct3_input_exerciser.lua)"; \
		if [ "$(NSE1_MACHINE)" = nse1pipe ] || [ "$(NSE1_MACHINE)" = nse1nc ]; then script="$(abspath tools/c54x_rom4_staged_menu.lua)"; fi; \
		if test "$$kind" = short; then duration=220; seconds=11; else duration=4000; seconds=14; fi; \
		(cd "$$tmp"; \
			NOKIA_DCT3_POST_READY_KEYS=power \
			NOKIA_DCT3_POST_READY_KEY_DELAY_MS=8000 \
			NOKIA_DCT3_POST_READY_KEY_DURATION_MS="$$duration" \
			$(abspath $(MAME_DIR))/mame $(NSE1_MACHINE) \
				-rompath $(abspath $(MAME_DIR))/roms -nvram_directory "$$tmp/nvram" \
				-video none -sound none -log -verbose -skip_gameinfo -nothrottle \
				-seconds_to_run "$$seconds" \
				$(NATIVE_HEADLESS_OPTIONS) -autoboot_script "$$script" >/dev/null); \
		$(PYTHON) tools/power_5110_trace_check.py "$$kind" "$$tmp/error.log"; \
		if [ "$(NSE1_MACHINE)" = nse1pipe ] || [ "$(NSE1_MACHINE)" = nse1nc ]; then grep -q 'rom4_staged_end: .*illegal=0' "$$tmp/error.log"; fi; \
		rm -rf "$$tmp"; \
	done

verify-5110-save-state: build
	@set -eu; mkdir -p "$(NATIVE_SCRATCH_ROOT)"; tmp="$$(mktemp -d "$(NATIVE_SCRATCH_ROOT)/noki5110-state.XXXXXX")"; \
		trap 'status=$$?; if test "$$status" -eq 0; then rm -rf "$$tmp"; else printf "Native save-state failed; evidence retained: %s\n" "$$tmp" >&2; fi' EXIT; \
		mkdir -p "$$tmp/nvram/$(NSE1_MACHINE)" "$$tmp/snap"; \
		$(PYTHON) $(abspath tools/make_5110_eeprom_profile.py) \
			--eeprom $(abspath roms/noki5110/nse-1.bin) \
			--flash $(abspath roms/noki5110/5110f530.fls) \
			--output "$$tmp/nvram/$(NSE1_MACHINE)/eeprom"; \
		cd "$$tmp"; \
		NOKIA_DCT3_STATE_ROUNDTRIP_AT=7 \
		NOKIA_DCT3_STATE_ROUNDTRIP_REPLAY_MS=200 \
		NOKIA_DCT3_STATE_ROUNDTRIP_KEYS=menu \
		NOKIA_DCT3_STATE_ROUNDTRIP_KEY_DELAY_MS=1000 \
		NOKIA_DCT3_POST_READY_KEY_DURATION_MS=220 \
		NOKIA_DCT3_POST_READY_CAPTURE_DELAY_MS=1500 \
		NOKIA_DCT3_SNAPSHOT_DIR="$$tmp/snap" \
		$(abspath $(MAME_DIR))/mame $(NSE1_MACHINE) \
			-rompath $(abspath $(MAME_DIR))/roms -nvram_directory "$$tmp/nvram" \
			-video none -sound none -log -verbose -skip_gameinfo -nothrottle \
			-seconds_to_run 11 \
			$(NATIVE_HEADLESS_OPTIONS) -autoboot_script $(abspath tools/c54x_rom4_codec_restore.lua) >/dev/null; \
		$(PYTHON) $(abspath tools/c54x_rom4_codec_contract.py) \
			$(abspath $(MAME_DIR)/roms/noki5110/nse1_rom4_dsp_program.bin) \
			--restore-log error.log --require-restore-replay; \
		grep -q 'state_roundtrip: result=pass' error.log; \
		grep -q 'input-press: .* name=menu' error.log; \
		if grep -Eq 'rom4_reset_request|TMS320C54x.*illegal|unsupported.*staged|staged.*unsupported|unimplemented.*C54x' error.log; then \
			echo 'FAIL - native restoration boot reset or DSP fault' >&2; exit 1; fi; \
		sha256sum snap/*.pgm | grep -q \
			d82cc6891fcf4efb0bd11ded583508f40826f58aa69463708a46897b76fdffb5; \
		echo 'NSE-1 ROM4 $(NSE1_MACHINE) C54x save-state round trip: PASS'

check-c54x-rom4-transform:
	$(PYTHON) tools/c54x_rom4_transform_check.py $(TRACE) $(DATA_MEMORY)

check-c54x-rom4-snapshot:
	$(PYTHON) tools/c54x_rom4_snapshot_check.py $(PREFIX)

check-c54x-opcode-coverage:
	$(PYTHON) tools/c54x_opcode_coverage.py $(LOG) $(if $(ROM4_IDLE),--require-rom4-idle) $(if $(FIXTURE_LOG),--fixture-log $(FIXTURE_LOG)) $(if $(DECODE_SOURCE),--decoder-source $(DECODE_SOURCE)) $(if $(GROUPS),--group-report) $(if $(VARIANTS),--variant-report) $(if $(ALL_GAPS),--all-gaps)

check-c54x-observed-coverage: build
	@set -eu; mkdir -p "$(NATIVE_SCRATCH_ROOT)"; tmp="$$(mktemp -d "$(NATIVE_SCRATCH_ROOT)/noki5110-c54x-coverage.XXXXXX")"; \
		trap 'status=$$?; if test "$$status" -eq 0; then rm -rf "$$tmp"; else printf "Native coverage failed; evidence retained: %s\n" "$$tmp" >&2; fi' EXIT; \
		mkdir -p "$$tmp/core" "$$tmp/rom4/nvram/nse1nc" "$$tmp/menu/nvram/nse1nc" "$$tmp/power/nvram/nse1nc"; \
		status=0; \
		(cd "$$tmp/core"; $(abspath $(MAME_DIR))/mame tms54test -bios rom4-context \
			-rompath $(abspath $(MAME_DIR))/roms -video none -sound none -joystickprovider none -midiprovider none \
			-log -verbose -noreadconfig -nothrottle -seconds_to_run 5 >output.log 2>&1) || status=$$?; \
		$(PYTHON) -c 'from pathlib import Path; import sys; from tools.run_c54x_core import check_result; check_result(Path(sys.argv[1]).read_text(), int(sys.argv[2]), verbose_teardown=True)' \
			"$$tmp/core/output.log" "$$status"; \
		$(PYTHON) $(abspath tools/make_5110_eeprom_profile.py) \
			--eeprom $(abspath roms/noki5110/nse-1.bin) \
			--flash $(abspath roms/noki5110/5110f530.fls) \
			--output "$$tmp/rom4/nvram/nse1nc/eeprom"; \
		cp "$$tmp/rom4/nvram/nse1nc/eeprom" "$$tmp/menu/nvram/nse1nc/eeprom"; \
		cp "$$tmp/rom4/nvram/nse1nc/eeprom" "$$tmp/power/nvram/nse1nc/eeprom"; \
		(cd "$$tmp/rom4"; $(abspath $(MAME_DIR))/mame nse1nc \
			-rompath $(abspath $(MAME_DIR))/roms \
			-nvram_directory "$$tmp/rom4/nvram" -video none -sound none -joystickprovider none -midiprovider none \
			-log -verbose -skip_gameinfo -nothrottle -seconds_to_run 30 >/dev/null 2>&1); \
		(cd "$$tmp/menu"; NOKIA_DCT3_POST_READY_KEYS=menu \
			NOKIA_DCT3_POST_READY_KEY_DELAY_MS=8000 \
			NOKIA_DCT3_POST_READY_KEY_DURATION_MS=220 \
			$(abspath $(MAME_DIR))/mame nse1nc \
			-rompath $(abspath $(MAME_DIR))/roms \
			-nvram_directory "$$tmp/menu/nvram" -video none -sound none -joystickprovider none -midiprovider none \
			-log -verbose -skip_gameinfo -nothrottle -seconds_to_run 30 \
			-autoboot_script $(abspath mame_nokia_dct3_input_exerciser.lua) >/dev/null 2>&1); \
		grep -q 'input-press: .* name=menu' "$$tmp/menu/error.log"; \
		grep -q 'input-release: .* name=menu' "$$tmp/menu/error.log"; \
		(cd "$$tmp/power"; NOKIA_DCT3_POST_READY_KEYS=power \
			NOKIA_DCT3_POST_READY_KEY_DELAY_MS=8000 \
			NOKIA_DCT3_POST_READY_KEY_DURATION_MS=4000 \
			$(abspath $(MAME_DIR))/mame nse1nc \
			-rompath $(abspath $(MAME_DIR))/roms \
			-nvram_directory "$$tmp/power/nvram" -video none -sound none -joystickprovider none -midiprovider none \
			-log -verbose -skip_gameinfo -nothrottle -seconds_to_run 14 \
			-autoboot_script $(abspath mame_nokia_dct3_input_exerciser.lua) >/dev/null 2>&1); \
		$(PYTHON) $(abspath tools/power_5110_trace_check.py) long "$$tmp/power/error.log"; \
		$(PYTHON) $(abspath tools/c54x_opcode_coverage.py) \
			"$$tmp/rom4/error.log" --require-rom4-idle \
			--additional-log "$$tmp/menu/error.log" \
			--additional-log "$$tmp/power/error.log" \
			--fixture-log "$$tmp/core/error.log" \
			--decoder-source $(abspath cpu/tms320c54x/tms320c54x.cpp) \
			--variant-report \
			--frontend-report \
			--extension-report \
			--require-extension-decoded \
			--observed-group f4 \
			--observed-group f0 \
			--require-all-asserted

check-c54x-cross-rom:
	$(MAKE) --no-print-directory check-c54x-core check-c54x-rom4-rf-boundary check-c54x-rom4-processing check-c54x-observed-coverage verify-frontier verify-5110-menu verify-3310-frontier verify-3330-frontier verify-3410-frontier


# Promote the latest informative LCD frame, falling back to the latest capture
# so the progress preview never silently remains stale.
frame:
	@f=$$(find $(RUN_DIR) -maxdepth 1 -name 'nokia_dct3_lcdmirror_*.pgm' \
		! -name '*_z504_*' ! -name '*_ff504_*' ! -name '*_z918_*' ! -name '*_ff918_*' \
		| sort | tail -1); \
	fallback=0; \
	if [ -z "$$f" ]; then \
		f=$$(find $(RUN_DIR) -maxdepth 1 -name 'nokia_dct3_lcdmirror_*.pgm' | sort | tail -1); \
		fallback=1; \
	fi; \
	if [ -z "$$f" ]; then echo "frame: no LCD frame in $(RUN_DIR) yet"; else \
		( magick "$$f" $(FRAME_PNG) 2>/dev/null || convert "$$f" $(FRAME_PNG) 2>/dev/null || pnmtopng "$$f" > $(FRAME_PNG) ) \
		&& { if [ $$fallback -eq 1 ]; then suffix=" (latest-capture fallback)"; fi; \
			echo "frame: $(FRAME_PNG) <- $$f$$suffix"; }; fi

# Live preview in this terminal (Ctrl-C to stop). External equivalent:
#   watch -n0.5 chafa --size=84x48 progress_latest_frame.png
watch:
	@command -v chafa >/dev/null || { echo "chafa not installed"; exit 1; }
	@while :; do clear; chafa --size=84x48 $(FRAME_PNG) 2>/dev/null || echo "no $(FRAME_PNG) yet"; sleep 0.5; done


.PHONY: verify-radio-reselection-same-lac verify-radio-reselection-different-lac \
	verify-radio-reselection-state verify-radio-loss-recovery \
	verify-radio-reselection-preserved \
	verify-radio-loss-recovery-state verify-radio-all-cell-loss \
	verify-radio-reselection-paging \
	verify-3310-radio-reselection-same-lac \
	verify-3310-radio-reselection-different-lac \
	verify-3310-radio-reselection-state \
	verify-3310-radio-reselection-preserved \
	verify-3310-radio-reselection-paging \
	verify-3330-radio-reselection-same-lac \
	verify-3330-radio-reselection-different-lac \
	verify-3330-radio-reselection-state \
	verify-3330-radio-reselection-preserved \
	verify-3330-radio-reselection-paging \
	verify-3410-radio-reselection-same-lac \
	verify-3410-radio-reselection-different-lac \
	verify-3410-radio-reselection-state \
	verify-3410-radio-reselection-preserved \
	verify-3410-radio-reselection-paging \
	verify-3410-radio-loss-recovery verify-3410-radio-loss-recovery-state \
	verify-3410-radio-all-cell-loss \
	verify-radio-reselection-unsuitable-neighbours


define verify_3210_outgoing_outcome
	@set -e; \
	restore_default() { \
		$(MAKE) --no-print-directory eeprom-profile; \
		cp "roms/noki3210/$(EEPROM_BASENAME)" \
			"$(MAME_DIR)/roms/noki3210/$(EEPROM_BASENAME)"; \
	}; \
	trap restore_default EXIT; \
	$(MAKE) --no-print-directory run RUN_DIR=$(RUN_DIR) SECONDS=$(1) \
		ERASED_IDENTITY_SECURITY_CODE=12345 RUN_VERBOSE=1 \
		RUN_EXTRA_ARGS='$(2)' \
		RUN_ENV='NOKIA_DCT3_POST_READY_KEYS=$(3) NOKIA_DCT3_POST_READY_KEY_DELAY_MS=12000 NOKIA_DCT3_POST_READY_KEY_DURATION_MS=220 NOKIA_DCT3_POST_READY_KEY_GAP_MS=280'; \
	test -f $(RUN_DIR)/error.log; \
	$(PYTHON) tools/radio_outgoing_call_outcome_trace_check.py \
		$(RUN_DIR)/error.log --outcome $(4)
endef


dsp-census:
	@$(MAKE) --no-print-directory run RUN_DIR=run_dsp_census_v600 SECONDS=20 \
		RUN_VERBOSE=1
	test -f run_dsp_census_v600/error.log
	@$(MAKE) --no-print-directory run RUN_DIR=run_dsp_census_v501 SECONDS=20 BIOS=501 \
		ROM=roms/nokia_3210_nse-8_v05_01_full_hu.fls \
		RUN_VERBOSE=1
	test -f run_dsp_census_v501/error.log
	$(VENV)/bin/python tools/dsp_shared_read_census.py \
		v600=run_dsp_census_v600/error.log v501=run_dsp_census_v501/error.log \
		--json evidence/runtime/dsp_shared_reads.json --report docs/dsp_shared_memory_inventory.md --check
	$(VENV)/bin/python tools/dsp_shared_transition_census.py \
		v600=run_dsp_census_v600/error.log v501=run_dsp_census_v501/error.log \
		--json evidence/runtime/dsp_shared_transitions.json --report docs/dsp_shared_memory_transitions.md --check
	$(VENV)/bin/python tools/dsp_packet_semantics_census.py \
		v600=run_dsp_census_v600/error.log v501=run_dsp_census_v501/error.log \
		--json evidence/runtime/dsp_packets.json --report docs/dsp_packet_semantics.md --check


FRONTIER_STABILITY_RUNS ?= 3
FRONTIER_STABILITY_STRICT ?= 0


# Run state is anything a gate regenerates: the per-gate output trees plus the
# files MAME writes beside them when it is started from the repository root.
# Both separators are covered; ad-hoc run directories have used either.
CLEAN_RUN_STATE := $(sort $(RUN_DIR) run run_* run-* \
	error.log progress_latest_frame.* nokia_dct3_lcdmirror_*.pgm \
	cfg nvram snap)

verify-eeprom:
	@$(MAKE) --no-print-directory run PHONE=noki3210 RUN_DIR=$(RUN_DIR)_eeprom SECONDS=4 \
		PRESERVE_NVRAM=0 \
		RUN_ENV='NOKIA_DCT3_EEPROM_FIXTURE_AT=2.5 NOKIA_DCT3_EEPROM_FIXTURE_MODE=write'
	cp $(RUN_DIR)_eeprom/error.log $(RUN_DIR)_eeprom/write.log
	$(PYTHON) tools/eeprom_trace_check.py $(RUN_DIR)_eeprom/write.log --mode write
	@$(MAKE) --no-print-directory run PHONE=noki3210 RUN_DIR=$(RUN_DIR)_eeprom SECONDS=4 \
		PRESERVE_NVRAM=1 \
		RUN_ENV='NOKIA_DCT3_EEPROM_FIXTURE_AT=2.5 NOKIA_DCT3_EEPROM_FIXTURE_MODE=read'
	cp $(RUN_DIR)_eeprom/error.log $(RUN_DIR)_eeprom/read.log
	$(PYTHON) tools/eeprom_trace_check.py $(RUN_DIR)_eeprom/read.log --mode read
	@echo "OK — 24C128 page wrap, busy ACK polling and cross-process persistence reproduced"

clean:
	rm -rf $(CLEAN_RUN_STATE)

# Removing the object tree forces a full MAME rebuild, so keep it out of the
# ordinary run-state clean.
clean-build:
	rm -rf $(MAME_DIR)/obj

mad2-static-census:
	@mkdir -p run_census
	$(VENV)/bin/python tools/mad2_static_census.py --check \
		--json run_census/mad2_static_access.json --markdown docs/mad2_static_access.md

mad2-runtime-census:
	@$(MAKE) --no-print-directory run PHONE=noki3210 RUN_DIR=$(RUN_DIR)_3210v6 SECONDS=2 RUN_VERBOSE=1
	test -f $(RUN_DIR)_3210v6/error.log
	@$(MAKE) --no-print-directory run PHONE=noki3210 BIOS=501 ROM=roms/nokia_3210_nse-8_v05_01_full_hu.fls RUN_DIR=$(RUN_DIR)_3210v5 SECONDS=2 RUN_VERBOSE=1
	test -f $(RUN_DIR)_3210v5/error.log
	@$(MAKE) --no-print-directory run PHONE=nhm5sdsp BIOS=639 RUN_DIR=$(RUN_DIR)_3310 SECONDS=2 RUN_VERBOSE=1
	test -f $(RUN_DIR)_3310/error.log
	@$(MAKE) --no-print-directory run PHONE=nhm6sdsp BIOS=450e RUN_DIR=$(RUN_DIR)_3330 SECONDS=2 RUN_VERBOSE=1
	test -f $(RUN_DIR)_3330/error.log
	@$(MAKE) --no-print-directory run PHONE=nhm2sdsp BIOS=546e RUN_DIR=$(RUN_DIR)_3410 SECONDS=2 RUN_VERBOSE=1
	test -f $(RUN_DIR)_3410/error.log
	$(VENV)/bin/python tools/mad2_runtime_census.py --check --json docs/data/mad2_runtime_census.json \
		--log 3210-v6.00 $(RUN_DIR)_3210v6/error.log --log 3210-v5.01 $(RUN_DIR)_3210v5/error.log \
		--log 3310-v6.39 $(RUN_DIR)_3310/error.log --log 3330-v4.50 $(RUN_DIR)_3330/error.log \
		--log 3410-v5.46 $(RUN_DIR)_3410/error.log

mad2-residual-census:
	$(VENV)/bin/python tools/mad2_residual_census.py --check \
		--json docs/data/mad2_residual_census.json \
		--markdown docs/mad2_residual_census.md

board-io-static-census:
	$(VENV)/bin/python tools/board_io_static_census.py --check \
		--json docs/data/board_io_static_census.json \
		--markdown docs/board_io_static_census.md

storage-static-census:
	$(VENV)/bin/python tools/storage_static_census.py --check \
		--json docs/data/storage_static_census.json \
		--markdown docs/storage_static_census.md

storage-runtime-census:
	@$(MAKE) --no-print-directory run PHONE=noki3210 RUN_DIR=$(RUN_DIR)_3210v6 SECONDS=2
	@$(MAKE) --no-print-directory run PHONE=noki3210 BIOS=501 ROM=roms/nokia_3210_nse-8_v05_01_full_hu.fls RUN_DIR=$(RUN_DIR)_3210v5 SECONDS=2
	@$(MAKE) --no-print-directory run PHONE=nhm5sdsp BIOS=639 RUN_DIR=$(RUN_DIR)_3310 SECONDS=2
	@$(MAKE) --no-print-directory run PHONE=nhm6sdsp BIOS=450e RUN_DIR=$(RUN_DIR)_3330 SECONDS=2
	@$(MAKE) --no-print-directory run PHONE=nhm2sdsp BIOS=546e RUN_DIR=$(RUN_DIR)_3410 SECONDS=2
	$(VENV)/bin/python tools/storage_runtime_census.py --check \
		--json docs/data/storage_runtime_census.json \
		--summary 3210-v6.00 $(RUN_DIR)_3210v6/boot_summary.txt \
		--summary 3210-v5.01 $(RUN_DIR)_3210v5/boot_summary.txt \
		--summary 3310-v6.39 $(RUN_DIR)_3310/boot_summary.txt \
		--summary 3330-v4.50 $(RUN_DIR)_3330/boot_summary.txt \
		--summary 3410-v5.46 $(RUN_DIR)_3410/boot_summary.txt

# Acceptance gates are generated from gates.json; see tools/gate_generate.py.
# The rule below lets make rebuild gates.mk and restart when it is missing or
# stale. `-include` is required for that: a mandatory `include` fails during
# parsing, before any rule could run.
gates.mk: gates.json tools/gate_generate.py tools/gate_render.py tools/gate_matrix.py
	$(PYTHON) tools/gate_generate.py --from-data

-include gates.mk
