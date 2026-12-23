// license:BSD-3-Clause
// copyright-holders:Sandro Ronco, Gaz

#ifndef MAME_NOKIA_NOKIA_GSM_SESSION_H
#define MAME_NOKIA_NOKIA_GSM_SESSION_H

#include "gsm_sms_transport.h"
#include "gsm_supplementary.h"
#include "nokia_gsm_network.h"

#include <array>

class nokia_gsm_session_device : public device_t
{
public:
	// Invalidate host-side transactions whenever the session lifecycle resets.
	auto reset_cb() { return m_reset_cb.bind(); }

	static constexpr unsigned maximum_layer3_length =
			nokia_gsm_network_device::maximum_layer3_length;

	enum class incoming_service : u8
	{
		none,
		call,
		sms,
		smart_message,
		status_report,
		ussd_request,
		ussd_notification
	};

	enum class downlink_kind : u8
	{
		none,
		authentication_request,
		authentication_reject,
		location_update_accept,
		channel_release,
		cm_service_accept,
		cm_service_reject,
		cipher_mode_command,
		mm_information,
		incoming_call_setup,
		call_proceeding,
		call_alerting,
		call_connect,
		call_disconnect,
		traffic_assignment,
		sapi3_establishment,
		incoming_sms_cp_data,
		sms_cp_ack,
		outgoing_sms_rp_ack,
		outgoing_sms_rp_error,
		connect_acknowledge,
		start_dtmf_acknowledge,
		stop_dtmf_acknowledge,
		call_hold_acknowledge,
		call_retrieve_acknowledge,
		call_release,
		release_complete,
		supplementary_release_complete,
		handover_command,
		physical_information,
		multiparty_facility_result,
		supplementary_facility,
		supplementary_register,
		location_update_reject
	};
	enum class host_ussd_outcome : u8
	{
		success,
		return_error,
		reject
	};

	struct downlink_message
	{
		u8 kind = u8(downlink_kind::none);
		u8 sapi = 0;
		unsigned length = 0;
		std::array<u8, maximum_layer3_length> data{};
	};

	nokia_gsm_session_device(const machine_config &mconfig, const char *tag,
			device_t *owner, u32 clock = 0);

	void set_authentication_required(bool required)
	{
		m_authentication_required = required;
	}
	void set_outgoing_decision_delay_ms(unsigned delay)
	{
		m_outgoing_decision_delay_ms = delay;
	}
	void set_outgoing_fallback_enabled(bool enabled)
	{
		m_outgoing_fallback_enabled = enabled;
	}
	void set_outgoing_sms_fallback_enabled(bool enabled)
	{
		m_outgoing_sms_fallback_enabled = enabled;
	}
	void set_ussd_fallback_enabled(bool enabled)
	{
		m_ussd_fallback_enabled = enabled;
	}
	bool submit_outgoing_decision(
			u32 request_id,
			nokia_gsm_network_device::outgoing_call_outcome outcome);
	bool submit_outgoing_termination(u32 request_id, u8 cause = 0x10);
	bool submit_outgoing_sms_decision(
			u32 request_id,
			nokia_gsm_network_device::outgoing_sms_outcome outcome);
	bool submit_ussd_response(u32 request_id, host_ussd_outcome outcome,
			u8 data_coding_scheme, const u8 *data, unsigned length,
			u8 error_code = 0x22);
	bool ussd_request_pending() const { return m_ussd_request_pending; }
	u32 ussd_request_id() const { return m_ussd_request_id; }
	u8 ussd_data_coding_scheme() const { return m_ussd_data_coding_scheme; }
	const std::array<u8, gsm::ss::maximum_ussd_length> &ussd_data() const
	{
		return m_ussd_data;
	}
	u8 ussd_data_length() const { return m_ussd_data_length; }
	bool submit_incoming_termination(u8 cause = 0x10);
	bool set_incoming_caller(const u8 *digits, unsigned length);
	void cancel_queued_incoming_service();
	bool queue_waiting_call(
			const u8 *digits, unsigned length,
			bool malformed_bearer = false, bool duplicate = false);
	bool establish_layer3(
			const u8 *information, unsigned length, u16 serving_arfcn);
	bool queue_incoming_page(incoming_service service = incoming_service::none);
	bool incoming_service_admissible(incoming_service service) const;
	bool incoming_service_diverted(incoming_service service) const;
	downlink_kind contention_resolution_delivered();
	downlink_kind downlink_acknowledged();
	downlink_kind receive_layer3(
			u8 sapi, const u8 *information, unsigned length);
	bool begin_traffic_assignment();
	bool terminate_network_ussd();
	void radio_link_failed();
	bool begin_handover(u16 target_arfcn, u8 target_bsic, u8 reference);
	bool handover_channel_configured(u16 target_arfcn, u8 reference);
	bool handover_rollback_completed(u16 restored_arfcn);
	downlink_kind handover_access_received();

	const downlink_message &pending_downlink() const { return m_pending_downlink; }
	downlink_kind pending_downlink_kind() const
	{
		return downlink_kind(m_pending_downlink.kind);
	}
	std::array<u8, 24> paging_request() const;
	const std::array<u8, 8> &registered_mobile_identity() const
	{
		return m_registered_mobile_identity;
	}
	unsigned registered_mobile_identity_length() const
	{
		return m_registered_mobile_identity_length;
	}
	bool outgoing_request_pending() const { return m_outgoing_request_pending; }
	bool outgoing_decision_pending() const
	{
		return m_outgoing_request_pending && !m_outgoing_decision_accepted;
	}
	u32 outgoing_request_id() const { return m_outgoing_request_id; }
	const std::array<u8, 32> &outgoing_called_digits() const
	{
		return m_outgoing_called_digits;
	}
	unsigned outgoing_called_digits_length() const
	{
		return m_outgoing_called_digits_length;
	}
	bool outgoing_sms_request_pending() const
	{
		return m_outgoing_sms_request_pending;
	}
	u32 outgoing_sms_request_id() const { return m_outgoing_sms_request_id; }
	const std::array<u8, 20> &outgoing_sms_recipient() const
	{
		return m_sms_submit_recipient;
	}
	unsigned outgoing_sms_recipient_length() const
	{
		return m_sms_submit_recipient_length;
	}
	gsm::sms::alphabet outgoing_sms_alphabet() const
	{
		return gsm::sms::alphabet(m_outgoing_sms_alphabet);
	}
	const std::array<u8, maximum_layer3_length> &outgoing_sms_user_data() const
	{
		return m_outgoing_sms_user_data;
	}
	unsigned outgoing_sms_user_data_octets() const
	{
		return m_outgoing_sms_user_data_octets;
	}
	unsigned outgoing_sms_user_data_length() const
	{
		return m_outgoing_sms_user_data_length;
	}
	bool idle() const { return m_state == u8(state::idle); }
	// The handset answered the last network-originated message with RP-ERROR.
	bool incoming_sms_refused() const { return m_incoming_sms_refused; }
	u8 incoming_sms_refusal_cause() const { return m_incoming_sms_refusal_cause; }
	bool incoming_service_queued() const
	{
		return m_state == u8(state::idle) &&
				m_incoming_service != u8(incoming_service::none);
	}
	bool incoming_service_completed() const
	{
		return m_incoming_service_completed;
	}
	bool delivery_report_pending() const
	{
		return m_state == u8(state::idle) &&
				m_incoming_service == u8(incoming_service::status_report);
	}
	bool awaiting_traffic_assignment() const
	{
		return m_state == u8(state::awaiting_traffic_assignment);
	}
	bool awaiting_mobile_sms_sapi3() const
	{
		return m_state == u8(state::awaiting_mobile_sms_sapi3_establishment);
	}
	void mobile_sms_sapi3_established();
	bool mobile_link_release_acknowledged(u8 sapi);
	bool call_connected() const
	{
		return m_state == u8(state::incoming_call_active);
	}
	bool outgoing_call_connected() const
	{
		return m_mobile_originated_call &&
				m_state == u8(state::incoming_call_active);
	}
	bool outgoing_call_alerting() const
	{
		return m_mobile_originated_call &&
				m_state == u8(state::outgoing_call_alerting);
	}
	bool incoming_call_connected() const
	{
		return !m_mobile_originated_call && m_incoming_call_answered &&
				m_state == u8(state::incoming_call_active);
	}
	bool incoming_call_alerting() const
	{
		return !m_mobile_originated_call && m_call_alerting;
	}
	bool take_incoming_forwarded()
	{
		const bool forwarded = m_incoming_call_forwarded;
		m_incoming_call_forwarded = false;
		return forwarded;
	}
	gsm::a5::algorithm cipher_algorithm() const
	{
		return gsm::a5::algorithm(m_cipher_algorithm);
	}
	const gsm::a5::key &cipher_key() const { return m_cipher_key; }
	bool cipher_active() const { return m_cipher_active; }
	bool cipher_command_pending() const { return m_cipher_command_pending; }
	bool handover_pending() const
	{
		return m_state == u8(state::awaiting_handover_result);
	}
	bool multiparty_active() const { return m_multiparty_active; }

protected:
	virtual void device_start() override;
	virtual void device_reset() override;

private:
	static constexpr unsigned maximum_call_legs = 2;
	enum class call_leg_state : u8
	{
		inactive,
		alerting,
		active,
		held
	};
	int call_leg_index(u8 transaction) const;
	unsigned live_call_leg_count() const;
	void set_call_leg_state(unsigned index, call_leg_state state);

	enum class state : u8
	{
		idle,
		awaiting_paging_response,
		awaiting_contention_resolution,
		awaiting_paging_contention_resolution,
		awaiting_authentication_request_acknowledgement,
		awaiting_authentication_response,
		awaiting_authentication_reject_acknowledgement,
		awaiting_location_update_accept_acknowledgement,
		awaiting_channel_release_acknowledgement,
		awaiting_cm_service_accept_acknowledgement,
		awaiting_second_cm_service_accept_acknowledgement,
		awaiting_cm_service_reject_acknowledgement,
		awaiting_outgoing_call_setup,
		awaiting_second_outgoing_call_setup,
		awaiting_supplementary_request,
		awaiting_supplementary_release_acknowledgement,
		awaiting_call_proceeding_acknowledgement,
		awaiting_outgoing_decision,
		awaiting_call_alerting_acknowledgement,
		awaiting_outgoing_connect_acknowledgement,
		outgoing_call_alerting,
		awaiting_network_disconnect_acknowledgement,
		awaiting_handset_release,
		awaiting_cipher_mode_command_acknowledgement,
		awaiting_mm_information_acknowledgement,
		awaiting_incoming_call_setup_acknowledgement,
		incoming_call_active,
		awaiting_traffic_assignment,
		awaiting_assignment_complete,
		awaiting_connect_acknowledgement,
		awaiting_call_release_acknowledgement,
		awaiting_release_complete,
		awaiting_sms_sapi3_establishment,
		awaiting_sms_cp_data_acknowledgement,
		awaiting_sms_handset_response,
		awaiting_sms_cp_ack_acknowledgement,
		awaiting_mobile_sms_sapi3_establishment,
		awaiting_mobile_sms_submit,
		awaiting_mobile_sms_cp_ack_acknowledgement,
		awaiting_mobile_sms_host_decision,
		awaiting_mobile_sms_final_cp_ack,
		awaiting_mobile_sms_timeout,
		awaiting_handover_result,
		awaiting_supplementary_facility_acknowledgement,
		awaiting_supplementary_response,
		awaiting_mobile_ussd_host_response,
		awaiting_network_ussd_register_acknowledgement,
		awaiting_network_ussd_response,
		awaiting_network_ussd_release_acknowledgement,
		awaiting_location_update_reject_acknowledgement,
		awaiting_registration_mm_information_acknowledgement
	};

	void clear_pending_downlink();
	downlink_kind location_update_reply();
	downlink_kind continue_mm_connection();
	// Close the dedicated channel: every transaction that finishes on a
	// dedicated channel ends this way, so the ordering of the state change
	// against the queued release lives in one place.
	downlink_kind begin_channel_release();
	// Discard mobile-originated call state. Reached both by reset and by the
	// end of a call, so a field added here cannot be missed at one site.
	void clear_outgoing_call_state();
	downlink_kind apply_outgoing_decision();
	downlink_kind apply_outgoing_termination();
	void publish_call_alerting_output();
	void publish_call_active_output();
	void publish_handover_output();
	void publish_location_update_output();
	void publish_release_waiting_output();
	void clear_dedicated_cipher();
	downlink_kind queue_downlink(
			downlink_kind kind, const u8 *information, unsigned length,
			u8 sapi = 0);
	TIMER_CALLBACK_MEMBER(outgoing_decision_timer);
	TIMER_CALLBACK_MEMBER(no_reply_timer);

	required_device<nokia_gsm_network_device> m_network;
	output_finder<> m_call_alerting_output;
	output_finder<> m_call_active_output;
	output_finder<> m_release_waiting_output;
	output_finder<> m_handover_output;
	output_finder<> m_location_update_output;
	devcb_write_line m_reset_cb;
	bool m_authentication_required = false;
	bool m_authentication_for_service = false;
	u8 m_cipher_algorithm = u8(gsm::a5::algorithm::a5_0);
	gsm::a5::key m_cipher_key{};
	bool m_cipher_key_valid = false;
	bool m_cipher_command_pending = false;
	bool m_cipher_active = false;
	u8 m_state = u8(state::idle);
	std::array<u8, maximum_layer3_length> m_established_layer3{};
	unsigned m_established_layer3_length = 0;
	u16 m_serving_arfcn = 1;
	std::array<u8, 8> m_registered_mobile_identity{};
	unsigned m_registered_mobile_identity_length = 0;
	bool m_release_completes_registration = false;
	bool m_call_alerting = false;
	bool m_release_waiting = false;
	bool m_release_complete_received = false;
	bool m_traffic_assignment_issued = false;
	bool m_mobile_originated_call = false;
	bool m_second_mobile_originated_call = false;
	bool m_mobile_originated_sms = false;
	bool m_mobile_originated_supplementary = false;
	bool m_incoming_call_answered = false;
	bool m_dtmf_active = false;
	u8 m_dtmf_digit = 0;
	u32 m_dtmf_start_count = 0;
	u32 m_dtmf_stop_count = 0;
	bool m_call_held = false;
	u32 m_call_hold_count = 0;
	u32 m_call_retrieve_count = 0;
	bool m_multiparty_active = false;
	bool m_multiparty_held = false;
	u32 m_multiparty_operation_count = 0;
	bool m_waiting_call_queued = false;
	std::array<u8, maximum_call_legs> m_call_leg_transactions{};
	std::array<u8, maximum_call_legs> m_call_leg_states{};
	u8 m_releasing_call_leg = 0xff;
	u8 m_call_transaction = 0;
	bool m_outgoing_request_pending = false;
	u32 m_outgoing_request_id = 0;
	std::array<u8, 32> m_outgoing_called_digits{};
	unsigned m_outgoing_called_digits_length = 0;
	std::array<u8, 20> m_incoming_call_digits{};
	unsigned m_incoming_call_digits_length = 0;
	bool m_outgoing_decision_accepted = false;
	u8 m_outgoing_decision =
			u8(nokia_gsm_network_device::outgoing_call_outcome::connect);
	u32 m_outgoing_decision_request_id = 0;
	u32 m_outgoing_policy_request_id = 0;
	bool m_outgoing_termination_accepted = false;
	u32 m_outgoing_termination_request_id = 0;
	u8 m_outgoing_termination_cause = 0x10;
	unsigned m_outgoing_decision_delay_ms = 0;
	bool m_outgoing_fallback_enabled = true;
	bool m_outgoing_sms_fallback_enabled = true;
	bool m_ussd_fallback_enabled = true;
	emu_timer *m_outgoing_decision_timer = nullptr;
	emu_timer *m_no_reply_timer = nullptr;
	bool m_incoming_call_forwarded = false;
	u8 m_incoming_service = u8(incoming_service::none);
	u8 m_sms_delivery_index = 0;
	u8 m_sms_cp_transaction = 0;
	u8 m_sms_rp_reference = 0;
	bool m_sms_cp_data_acknowledged = false;
	bool m_sms_rp_acknowledged = false;
	bool m_incoming_sms_refused = false;
	u8 m_incoming_sms_refusal_cause = 0;
	bool m_sms_status_report_requested = false;
	u8 m_sms_submit_message_reference = 0;
	std::array<u8, 20> m_sms_submit_recipient{};
	u8 m_sms_submit_recipient_length = 0;
	bool m_outgoing_sms_request_pending = false;
	u32 m_outgoing_sms_request_id = 0;
	bool m_outgoing_sms_decision_accepted = false;
	u8 m_outgoing_sms_decision =
			u8(nokia_gsm_network_device::outgoing_sms_outcome::accept);
	u8 m_outgoing_sms_alphabet = u8(gsm::sms::alphabet::gsm_7bit);
	std::array<u8, maximum_layer3_length> m_outgoing_sms_user_data{};
	u8 m_outgoing_sms_user_data_octets = 0;
	u8 m_outgoing_sms_user_data_length = 0;
	bool m_ussd_request_pending = false;
	u32 m_ussd_request_id = 0;
	u32 m_ussd_policy_request_id = 0;
	u8 m_ussd_transaction = 0;
	u8 m_ussd_invoke_id = 0;
	u8 m_ussd_data_coding_scheme = 0;
	std::array<u8, gsm::ss::maximum_ussd_length> m_ussd_data{};
	u8 m_ussd_data_length = 0;
	bool m_incoming_service_completed = false;
	u16 m_handover_target_arfcn = 0;
	u8 m_handover_reference = 0;
	downlink_message m_pending_downlink;
};

DECLARE_DEVICE_TYPE(NOKIA_GSM_SESSION, nokia_gsm_session_device)

#endif // MAME_NOKIA_NOKIA_GSM_SESSION_H
