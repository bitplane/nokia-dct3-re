// license:BSD-3-Clause
// copyright-holders:Sandro Ronco, Gaz

#ifndef MAME_NOKIA_NOKIA_DCT3_RESEARCH_H
#define MAME_NOKIA_NOKIA_DCT3_RESEARCH_H

#include "nokia_dct3_state.h"
#include "nokia_rf_lab_tx.h"
#include "nokia_rf_lab_tch.h"
#include "nokia_cobba.h"
#include "nokia_hagar.h"
#include "nokia_gsm_fr_codec.h"
#include "nokia_lab_call_host.h"

namespace nokia_dct3 {

// Explicit CPU execution probe. The ordinary MCU uploads through DSPIF;
// The staged frontend and standard SWWSR model are explicit research choices,
// not a claim that the fitted Lead external-bus dialect has been identified.
class nse1_pipeline_fixture_state : public nokia_dct3_state
{
public:
	using nokia_dct3_state::nokia_dct3_state;
	void nse1pipe(machine_config &config);
	void nse1plg(machine_config &config);
};

// Explicit laboratory attachment, not recovered COBBA clock-enable wiring.
// Separate machines leave ordinary product execution unchanged.
class dct3_pcm_fixture_state : public nokia_dct3_state
{
public:
	using nokia_dct3_state::nokia_dct3_state;
	void nsm1pcm(machine_config &config);
	void nse1pcm(machine_config &config);
	void nse1obs(machine_config &config);
	void nse1bit(machine_config &config);
	void nse1pin(machine_config &config);
protected:
	virtual void machine_start() override;
	virtual void machine_reset() override;
	virtual void device_stop() override;
private:
	u16 m_wire_word = 0;
	u8 m_wire_bits = 0;
	bool m_clocked_loopback = false;
	bool m_execution_demand_observer = false;
	// Diagnostic sequence, intentionally not rewound by architectural save/load.
	unsigned m_demand_entries = 0;
	u64 m_clocked_echo_words = 0;
	void instruction_w(offs_t address, u16 word);
	void bit_w(int state);
	void frame_w(int state);
};

// ADC-pin experiment only: no over-the-air source or camping qualification.
class dct3_rf_adc_fixture_state : public nokia_dct3_state
{
public:
	using nokia_dct3_state::nokia_dct3_state;
	void nsm3adc(machine_config &config);
	void nsm3ad0(machine_config &config);
	void nsm3afb(machine_config &config);
	void nsm3afs(machine_config &config);
	void nsm3ap5(machine_config &config);
	void npe3afs(machine_config &config);
	void npe3ad0(machine_config &config);
	void nse1ad0(machine_config &config);
	void nse1adc(machine_config &config);
	void nse1afs(machine_config &config);
	void nse1cp9(machine_config &config);
	void nse1sp9(machine_config &config);
	void nse1tp5(machine_config &config);
	void nse1ap5(machine_config &config);
	void nse2ap5(machine_config &config);
	void nsk1ap5(machine_config &config);
	void nsb1ap5(machine_config &config);
	void nsm1ap5(machine_config &config);
	void nsk3ap5(machine_config &config);
	void nsb3ap5(machine_config &config);
	void npe3cp9(machine_config &config);
	void npe3zp9(machine_config &config);
	void npe3bp9(machine_config &config);
	void npe3sp9(machine_config &config);
	void npe3tp5(machine_config &config);
	void npe3ap5(machine_config &config);
	void nsm2ap5(machine_config &config);
	void nhm3ap5(machine_config &config);
	void nsb6ap5(machine_config &config);
	void nsm3dap5(machine_config &config);
	void nhm9ap5(machine_config &config);
	void nmp5ap5(machine_config &config);
	void nhm5ap5(machine_config &config);
	void nhm6ap5(machine_config &config);
	void nhm2ap5(machine_config &config);
	void nsm5ap5(machine_config &config);
	void nsb7ap5(machine_config &config);
	void nsm4ap5(machine_config &config);
	DECLARE_INPUT_CHANGED_MEMBER(bts_page_w);
protected:
	void machine_start() override;
	void machine_reset() override;
private:
	void configure_adc_lab(machine_config &config);
	void configure_rom6_lab_bts(machine_config &config);
	void configure_rx_gain_model(machine_config &config);
	enum class lab_band { gsm900, dcs1800, pcs1900 };
	void configure_nse1_lab_bts(machine_config &config, lab_band band = lab_band::gsm900);
	void configure_charged_vbatt();
	void control_w(offs_t port, u16 data);
	void synth_compare_w(u64 tuple);
	void tune(u32 word);
	void transmit_word_w(u16 data);
	void rf_reset_w(int released);
	bool out_of_range();
	u16 sample_r(offs_t component);
	u16 noise_sample(float scale);
	u16 air_sample_r(offs_t component);
	float rx_gain_scale();
	void fault_observe_w(int state);
	TIMER_CALLBACK_MEMBER(candidate_receive_start);
	TIMER_CALLBACK_MEMBER(candidate_transmit_start);
	TIMER_CALLBACK_MEMBER(codec_frame);
	void arm_transmit_candidate();
	void receive_normal_uplink(std::array<u16,15> const &words,u64 frame);
	void start_traffic_channel(u64 frame);
	void set_tch_speech_source();
	void stop_traffic_channel();
	void end_call_dialogue();
	bool page_subscriber();
	// Radio link supervision of the assigned channel, one SACCH period at a
	// time, and the release or re-establishment of a call that loses it.
	enum : u8 { CHANNEL_NONE, CHANNEL_SDCCH, CHANNEL_TCH };
	enum : u8 { REESTABLISH_NONE, REESTABLISH_ACCEPTED, REESTABLISH_REJECTED };
	static constexpr int radio_link_timeout=4,t3109_periods=20;
	void supervise_channel(u8 channel);
	void release_lost_channel(u64 frame);
	void drop_held_call();
	void answer_reestablishment(u64 frame);
	bool advance_reestablishment(gsm::tch_f::packed_control_block const &block,u64 frame);
	TIMER_CALLBACK_MEMBER(radio_link_period);
	TIMER_CALLBACK_MEMBER(page_expired);
	emu_timer *m_radio_link_timer=nullptr,*m_page_timer=nullptr;
	u8 m_radio_channel=CHANNEL_NONE,m_radio_link_counter=0,m_radio_link_release=0;
	bool m_radio_link_heard=false;
	u8 m_reestablish=REESTABLISH_NONE;
	// Session-driven SDCCH (LAB_BTS 0x4000): the GSM session and LAPDm link
	// own the dialogue, one downlink block per 51-multiframe, in order.
	bool session_mode();
	void receive_session_uplink(gsm::tch_f::packed_control_block const &block,u64 frame);
	void queue_session_frame(std::array<u8,24> const &lapdm,char const *kind,u64 frame);
	void queue_session_downlink(u64 frame);
	void end_session_dialogue(u64 frame);
	struct session_block { u64 start; std::array<std::array<std::array<s16,2>,148*4>,4> samples; };
	std::deque<session_block> m_session_blocks;
	u64 m_session_last_start=0;
	unsigned m_session_offset=0;
	bool m_session_sms_page=false;
	// Host telephony (-http): incoming calls with GSM-FR media both ways.
	TIMER_CALLBACK_MEMBER(poll_call_host);
	// Registered once Location Updating completes; later accesses keep it.
	bool host_registered() const { return m_lu_completed && m_page_identity_valid; }
	void host_call_phase(char const *phase);
	void offer_host_outgoing(u8 const *setup,unsigned length);
	void send_host_connect();
	void stop_call_host();
	template <typename F> void visit_tch_state(F &&field);
	void save_tch_state();
	void load_tch_state();
	void receive_traffic_uplink(std::array<u16,15> const &words,u64 frame);
	void receive_facch(gsm::tch_f::packed_control_block const &block,u64 frame);
	void send_facch(char const *kind,gsm::tch_f::packed_control_block const &lapdm,u64 frame);
	// Plain data, so the outstanding window can be saved.
	struct facch_information { u8 sequence,kind,length; std::array<u8,20> layer3; };
	static constexpr char const *facch_kinds[]={"connect_acknowledge","cc_release","channel_release","cc_disconnect","cc_release_complete","cc_alerting","cc_connect"};
	void queue_facch_information(u8 kind,u8 const *layer3,unsigned length,u64 frame);
	void send_facch_information(facch_information const &information,u64 frame);
	void acknowledge_facch(u8 received);
	void resend_facch(char const *cause,u64 frame);
	emu_timer *m_candidate_timer=nullptr;
	emu_timer *m_transmit_timer=nullptr;
	bool m_p05_transmit=false, m_transmit_compare_written=false;
	bool m_raw_agch=false;
	// ROM6 lab: scale the air by the HAGAR receive gain in effect, so the
	// phone's AGC sees its own gain changes (a closed loop, as on air).
	bool m_rx_gain_model=false;
	nokia_hagar_device *m_hagar=nullptr;
	u16 m_rx_gain_word=0, m_rx_gain_table=0;
	address_space *m_dsp_data=nullptr;
	float m_rx_gain_scale=1;
	u64 m_agch_start_frame=~u64(0);
	std::array<u8,23> m_agch_octets{};
	std::array<std::array<std::array<s16,2>,148*4>,4> m_agch_samples{};
	u64 m_normal_start_frame=~u64(0),m_ua_start_frame=~u64(0);
	unsigned m_normal_count=0;
	std::array<std::array<u8,114>,4> m_normal_bits{};
	std::array<u8,23> m_contention_sabm{};
	bool m_contention_active=false;
	std::array<std::array<std::array<s16,2>,148*4>,4> m_ua_samples{};
	u64 m_lu_start_frame=~u64(0);
	std::array<std::array<std::array<s16,2>,148*4>,4> m_lu_samples{};
	u64 m_setup_start_frame=~u64(0);
	u64 m_service_accept_start_frame=~u64(0);
	u64 m_call_proceeding_start_frame=~u64(0);
	std::array<std::array<std::array<s16,2>,148*4>,4> m_service_accept_samples{};
	std::array<std::array<std::array<s16,2>,148*4>,4> m_setup_samples{};
	u64 m_assignment_start_frame=~u64(0);
	std::array<std::array<std::array<s16,2>,148*4>,4> m_assignment_samples{};
	u64 m_call_rr_start_frame=~u64(0);
	u8 m_call_rr_sequence=0xff;
	std::array<std::array<std::array<s16,2>,148*4>,4> m_call_rr_samples{};
	u64 m_call_release_start_frame=~u64(0);
	bool m_call_channel_release_sent=false;
	std::array<std::array<std::array<std::array<s16,2>,148*4>,4>,2> m_sacch_samples{};
	bool m_lu_acknowledged=false,m_lu_completed=false;
	// TCH/F on TS1 after the Assignment Command, with the network side of
	// its FACCH LAPDm link (V(S), V(R)). Saved as one serialized block.
	std::array<gsm::tch_f::packed_control_block,2> m_sacch_blocks{};
	nokia_rf_lab::traffic_channel m_tch;
	u8 m_facch_send=0,m_facch_receive=0;
	std::vector<facch_information> m_facch_outstanding;
	u64 m_facch_t200=~u64(0);
	u64 m_tch_stop_frame=~u64(0),m_tch_samples_frame=~u64(0);
	// Traffic-channel impairment window [first,last): speech/FACCH bursts
	// both ways take bit errors; SACCH is left intact.
	u64 m_impair_first=~u64(0),m_impair_last=~u64(0);
	bool tch_impaired(u64 frame) const;
	std::array<std::array<s16,2>,148*4> m_tch_samples{};
	// Downlink speech: a continuous 1 kHz tone, GSM 06.10-encoded per block.
	nokia_gsm_fr_codec m_tch_codec,m_tch_uplink_codec;
	bool m_tch_speech_enabled=false;
	unsigned m_tch_tone_phase=0,m_tch_speech_frames=0;
	unsigned m_tch_speech=0,m_tch_bad_speech=0,m_tch_unreadable=0;
	// The lab drives the DSP codec port at 8 kHz during the call: earpiece
	// words go to COBBA, the microphone carries a 500 Hz tone with speech.
	struct tone_meter { unsigned blocks=0,tone_blocks=0; s32 peak=0; }; // peak tone amplitude
	void measure_tone(tone_meter &meter,nokia_gsm_fr_codec::pcm_block const &block,double hz);
	emu_timer *m_codec_timer=nullptr;
	nokia_gsm_fr_codec::pcm_block m_earpiece{};
	nokia_cobba_device::pcm_block m_microphone{};
	bool m_host_microphone=false;
	unsigned m_earpiece_at=0,m_microphone_phase=0;
	tone_meter m_earpiece_meter,m_uplink_meter;
	// Snapshot staging for the serialized block.
	std::array<facch_information,7> m_facch_window{};
	u8 m_facch_window_count=0;
	std::array<nokia_gsm_fr_codec::state,2> m_tch_codec_state{};
	std::vector<u8> m_tch_state;
	// The phone's CC transaction byte, for network-initiated clearing.
	u8 m_tch_cc_ti=0;
	bool m_tch_cc_ti_valid=false,m_facch_channel_release_after_ack=false;
	// The channel's SAPI0 link is up; the call has been answered.
	bool m_facch_established=false,m_call_connected=false;
	nokia_lab_call_host m_call_host;
	emu_timer *m_call_host_timer=nullptr;
	// Host state is outside the machine image: a load ends host ownership.
	u32 m_host_request=0;
	std::array<u8,20> m_host_digits{};
	unsigned m_host_digit_count=0;
	bool m_host_published_registered=false,m_host_connected=false,m_host_page_pending=false;
	// A call the handset dials: MAME owns its request identity; the host
	// decides it, and the lab alerts after assignment and connects on demand.
	bool m_host_outgoing=false,m_host_alerted=false,m_host_connect_pending=false;
	int m_host_terminate_cause=-1;
	bool m_host_clearing=false;
	u32 m_host_uplink_sequence=0,m_host_downlink_sequence=0;
	std::deque<nokia_lab_call_host::speech_frame> m_host_downlink;
	u64 m_release_start_frame=~u64(0);
	std::array<std::array<std::array<s16,2>,148*4>,4> m_release_samples{};
	// Default fill and separate diagnostic pages for unassigned TMSIs.
	std::array<std::array<std::array<s16,2>,148*4>,4> m_paging_samples{};
	std::array<std::array<std::array<s16,2>,148*4>,4> m_frame_paging_samples{};
	u64 m_frame_page_block=~u64(0);
	// External BTS state, populated only from an actual decoded uplink IMSI.
	std::array<u8,8> m_page_identity{};
	bool m_page_identity_valid=false,m_page_pending=false;
	unsigned m_page_phase=0,m_page_offset=0;
	u64 m_page_not_before=~u64(0),m_page_last_block=~u64(0);
	std::array<std::array<std::array<s16,2>,148*4>,4> m_addressed_page_samples{};
	bool m_compare_start=false, m_candidate_active=false;
	// NSE-1 UHF synthesizer word (tag 3, M = N*64 + A at 200 kHz) selects
	// which channel the lab cell is heard on; -1 is untuned. ROM4 programs
	// the next window's channel during the current capture, so the lab
	// latches the programmed channel when a capture window opens.
	// m_compare_tuning applies a word when its port-4 compare shifts it out.
	bool m_tuned_air=false, m_compare_tuning=false;
	lab_band m_band=lab_band::gsm900;
	u16 m_lab_arfcn=35;
	u16 m_synth_low=0;
	s32 m_rx_arfcn=-1, m_capture_arfcn=-1;
	std::array<std::array<s16,2>,148*4> m_dummy_samples{};
	u16 m_candidate_target=0;
	bool m_tone = true;
	bool m_burst = false;
	bool m_sch = false;
	bool m_bcch = false;
	bool m_full_broadcast = false;
	std::array<std::array<std::array<s16, 2>, 148 * 4>, 4> m_bcch_samples{};
	std::array<std::array<std::array<std::array<s16, 2>, 148 * 4>, 4>, 4> m_broadcast_samples{};
	// Pure FN-derived memoization, not independent emulated state. Never
	// restore its key separately from its table; a time rewind misses/rebuilds it.
	u32 m_sch_cache_frame = ~u32(0);
	std::array<std::array<s16, 2>, 148 * 4> m_sch_cache{};
	s16 m_q_latch = 0;
	u16 m_adc_receive_control = 0, m_adc_mfi_control = 0;
	std::array<u16,4> m_lab_tx_compares{};
	nokia_rf_lab_tx m_lab_tx;
	// Diagnostic counters are not rewound; they never select firmware work.
	unsigned m_observed_tx_windows=0, m_transmit_releases=0;
};

INPUT_PORTS_EXTERN(nmp5stage);
INPUT_PORTS_EXTERN(nmp5n6);
INPUT_PORTS_EXTERN(nsb1r4t);
INPUT_PORTS_EXTERN(nsb3r4t);
INPUT_PORTS_EXTERN(nse1hs);
INPUT_PORTS_EXTERN(nse2r4v);
INPUT_PORTS_EXTERN(nsk1r4t);
INPUT_PORTS_EXTERN(nsk3r4t);
INPUT_PORTS_EXTERN(nsm1r4t);

} // namespace nokia_dct3

#endif // MAME_NOKIA_NOKIA_DCT3_RESEARCH_H
