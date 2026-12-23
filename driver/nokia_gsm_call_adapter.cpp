// license:BSD-3-Clause
// copyright-holders:Gaz

#include "emu.h"
#include "http.h"
#include "main.h"
#include "nokia_gsm_call_adapter.h"
#include "nokia_radio_peer.h"

#include <rapidjson/document.h>
#include <rapidjson/stringbuffer.h>
#include <rapidjson/writer.h>

#include <deque>
#include <mutex>
#include <set>
#include <string>

#define LOG_CALL_ADAPTER (1U << 0)
#define VERBOSE (LOG_CALL_ADAPTER)
#include "logmacro.h"

DEFINE_DEVICE_TYPE(NOKIA_GSM_CALL_ADAPTER, nokia_gsm_call_adapter_device,
		"nokia_gsm_call_adapter", "Nokia DCT3 GSM host telephony adapter")

namespace {

constexpr char ENDPOINT[] = "/nokia/dct3/calls";
// A maximum-length SMS carries 280 hexadecimal characters plus JSON framing.
constexpr unsigned MAXIMUM_HOST_MESSAGE = 512;
constexpr unsigned MAXIMUM_QUEUED_EVENTS = 16;

int hex_nibble(char value)
{
	if (value >= '0' && value <= '9')
		return value - '0';
	if (value >= 'a' && value <= 'f')
		return value - 'a' + 10;
	if (value >= 'A' && value <= 'F')
		return value - 'A' + 10;
	return -1;
}

}

struct nokia_gsm_call_adapter_device::host_state
{
	struct queued_decision
	{
		u32 epoch = 0;
		u32 request_id = 0;
		nokia_gsm_network_device::outgoing_call_outcome outcome =
				nokia_gsm_network_device::outgoing_call_outcome::connect;
	};
	struct queued_termination
	{
		u32 epoch = 0;
		u32 request_id = 0;
		u8 cause = 0x10;
		bool incoming = false;
	};
	struct queued_sms_decision
	{
		u32 epoch = 0;
		u32 request_id = 0;
		nokia_gsm_network_device::outgoing_sms_outcome outcome =
				nokia_gsm_network_device::outgoing_sms_outcome::accept;
	};
	struct queued_ussd_response
	{
		u32 epoch = 0;
		u32 request_id = 0;
		nokia_gsm_session_device::host_ussd_outcome outcome =
				nokia_gsm_session_device::host_ussd_outcome::success;
		u8 data_coding_scheme = 0x0f;
		std::array<u8, gsm::ss::maximum_ussd_length> data{};
		u8 length = 0;
		u8 error_code = 0x22;
	};
	struct queued_incoming
	{
		u32 epoch = 0;
		u32 request_id = 0;
		std::array<u8, 20> digits{};
		unsigned length = 0;
	};
	struct queued_incoming_sms
	{
		u32 epoch = 0;
		u32 request_id = 0;
		std::array<u8, 20> sender{};
		u8 sender_length = 0;
		gsm::sms::alphabet alphabet = gsm::sms::alphabet::gsm_7bit;
		std::array<u8, nokia_gsm_session_device::maximum_layer3_length> data{};
		u8 data_octets = 0;
		u8 data_length = 0;
	};
	struct queued_incoming_ussd
	{
		u32 epoch = 0;
		u32 request_id = 0;
		bool terminate = false;
		bool request = false;
		u8 data_coding_scheme = 0x0f;
		std::array<u8, gsm::ss::maximum_ussd_length> data{};
		u8 length = 0;
	};
	struct queued_media
	{
		u32 epoch = 0;
		u32 request_id = 0;
		u32 sequence = 0;
		u64 source_time_us = 0;
		nokia_gsm_voice_peer_device::speech_frame frame{};
		bool incoming = false;
	};

	std::mutex mutex;
	std::set<
			http_manager::websocket_connection_ptr,
			std::owner_less<http_manager::websocket_connection_ptr>>
			connections;
	std::deque<queued_decision> decisions;
	std::deque<queued_sms_decision> sms_decisions;
	std::deque<queued_ussd_response> ussd_responses;
	std::deque<queued_termination> terminations;
	std::deque<queued_media> media;
	std::deque<queued_incoming> incoming;
	std::deque<queued_incoming_sms> incoming_sms;
	std::deque<queued_incoming_ussd> incoming_ussd;
	bool republish = false;
	bool ready_pending = false;
	unsigned dropped_events = 0;

	unsigned queued_events() const
	{
		return decisions.size() + sms_decisions.size() +
				ussd_responses.size() + terminations.size() + media.size() +
				incoming.size() + incoming_sms.size() + incoming_ussd.size();
	}
};

nokia_gsm_call_adapter_device::~nokia_gsm_call_adapter_device() = default;

nokia_gsm_call_adapter_device::nokia_gsm_call_adapter_device(
		const machine_config &mconfig, const char *tag,
		device_t *owner, u32 clock) :
	device_t(mconfig, NOKIA_GSM_CALL_ADAPTER, tag, owner, clock),
	m_session(*this, "^gsm_session"),
	m_network(*this, "^gsm_network"),
	m_voice_peer(*this, "^gsm_voice_peer"),
	m_radio_peer(*this, "^radio_peer")
{
}

void nokia_gsm_call_adapter_device::device_start()
{
	m_host = std::make_unique<host_state>();
	m_poll_timer = timer_alloc(
			FUNC(nokia_gsm_call_adapter_device::poll_host), this);
	m_poll_timer->adjust(attotime::never);
	save_item(NAME(m_enabled));
	save_item(NAME(m_last_published_request_id));
	save_item(NAME(m_last_published_sms_request_id));
	save_item(NAME(m_last_published_ussd_request_id));
	save_item(NAME(m_incoming_sms_request_id));
	save_item(NAME(m_incoming_ussd_request_id));
	save_item(NAME(m_incoming_call_queue_ticks));
	save_item(NAME(m_incoming_sms_queue_ticks));
	save_item(NAME(m_incoming_ussd_queue_ticks));
	save_item(NAME(m_last_network_registered));
	save_item(NAME(m_last_network_arfcn));
	save_item(NAME(m_last_published_connected));
	save_item(NAME(m_last_published_alerting));
	save_item(NAME(m_incoming_request_id));
	save_item(NAME(m_incoming_digits));
	save_item(NAME(m_incoming_digits_length));
	save_item(NAME(m_incoming_page_accepted));
	save_item(NAME(m_last_incoming_connected));
	save_item(NAME(m_last_incoming_alerting));
	save_item(NAME(m_incoming_started));
	save_item(NAME(m_incoming_connected_once));
	machine().save().register_postload(
			save_prepost_delegate(
				FUNC(nokia_gsm_call_adapter_device::postload), this));

	http_manager *const server = machine().manager().http();
	if (!server->is_active())
		return;
	using namespace std::placeholders;
	server->add_endpoint(
			ENDPOINT,
			[this](http_manager::websocket_connection_ptr connection)
			{
				std::lock_guard<std::mutex> lock(m_host->mutex);
				m_host->connections.insert(connection);
				m_host->republish = true;
				m_host->ready_pending = true;
			},
			[this](http_manager::websocket_connection_ptr,
					const std::string &payload, int opcode)
			{
				if (opcode != 1 || payload.empty() ||
						payload.size() > MAXIMUM_HOST_MESSAGE)
					return;
				rapidjson::Document message;
				message.Parse(payload.data(), payload.size());
				if (!message.IsObject() ||
						!message.HasMember("type") ||
						!message["type"].IsString() ||
						!message.HasMember("epoch") ||
						!message["epoch"].IsUint() ||
						!message.HasMember("request_id") ||
						!message["request_id"].IsUint())
					return;
				const std::string_view type(
						message["type"].GetString(),
						message["type"].GetStringLength());
				if (type == "incoming_call")
				{
					if (!message.HasMember("caller") ||
							!message["caller"].IsString())
						return;
					host_state::queued_incoming item;
					item.epoch = message["epoch"].GetUint();
					item.request_id = message["request_id"].GetUint();
					const std::string_view caller(
							message["caller"].GetString(),
							message["caller"].GetStringLength());
					if (item.request_id == 0 || caller.empty() ||
							caller.size() > item.digits.size())
						return;
					for (char digit : caller)
					{
						if (digit < '0' || digit > '9')
							return;
						item.digits[item.length++] = u8(digit - '0');
					}
					std::lock_guard<std::mutex> lock(m_host->mutex);
					if (m_host->queued_events() < MAXIMUM_QUEUED_EVENTS)
						m_host->incoming.push_back(item);
					else
						++m_host->dropped_events;
					return;
				}
				if (type == "incoming_sms")
				{
					if (!message.HasMember("sender") || !message["sender"].IsString() ||
							!message.HasMember("alphabet") || !message["alphabet"].IsString() ||
							!message.HasMember("user_data_length") ||
							!message["user_data_length"].IsUint() ||
							!message.HasMember("user_data") || !message["user_data"].IsString())
						return;
					host_state::queued_incoming_sms item;
					item.epoch = message["epoch"].GetUint();
					item.request_id = message["request_id"].GetUint();
					const std::string_view sender(message["sender"].GetString(),
							message["sender"].GetStringLength());
					if (!item.request_id || sender.empty() || sender.size() > item.sender.size())
						return;
					for (char digit : sender)
					{
						if (digit < '0' || digit > '9')
							return;
						item.sender[item.sender_length++] = u8(digit - '0');
					}
					const std::string_view alphabet(message["alphabet"].GetString(),
							message["alphabet"].GetStringLength());
					if (alphabet == "gsm7") item.alphabet = gsm::sms::alphabet::gsm_7bit;
					else if (alphabet == "8bit") item.alphabet = gsm::sms::alphabet::eight_bit;
					else if (alphabet == "ucs2") item.alphabet = gsm::sms::alphabet::ucs2;
					else return;
					const std::string_view encoded(message["user_data"].GetString(),
							message["user_data"].GetStringLength());
					if (encoded.empty() || (encoded.size() & 1) ||
							encoded.size() / 2 > item.data.size() ||
							message["user_data_length"].GetUint() > 255)
						return;
					for (unsigned index = 0; index < encoded.size() / 2; ++index)
					{
						const int high = hex_nibble(encoded[2 * index]);
						const int low = hex_nibble(encoded[2 * index + 1]);
						if (high < 0 || low < 0) return;
						item.data[item.data_octets++] = u8((high << 4) | low);
					}
					item.data_length = u8(message["user_data_length"].GetUint());
					std::lock_guard<std::mutex> lock(m_host->mutex);
					if (m_host->queued_events() < MAXIMUM_QUEUED_EVENTS)
						m_host->incoming_sms.push_back(item);
					else
						++m_host->dropped_events;
					return;
				}
				if (type == "outgoing_ussd_response")
				{
					if (!message.HasMember("outcome") || !message["outcome"].IsString())
						return;
					host_state::queued_ussd_response item;
					item.epoch = message["epoch"].GetUint();
					item.request_id = message["request_id"].GetUint();
					const std::string_view outcome(message["outcome"].GetString(),
							message["outcome"].GetStringLength());
					if (outcome == "success")
					{
						if (!message.HasMember("dcs") || !message["dcs"].IsUint() ||
								message["dcs"].GetUint() > 0xff ||
								!message.HasMember("data") || !message["data"].IsString())
							return;
						item.data_coding_scheme = u8(message["dcs"].GetUint());
						const std::string_view encoded(message["data"].GetString(),
								message["data"].GetStringLength());
						if (encoded.empty() || (encoded.size() & 1) ||
								encoded.size() / 2 > item.data.size())
							return;
						for (unsigned index = 0; index < encoded.size() / 2; ++index)
						{
							const int high = hex_nibble(encoded[2 * index]);
							const int low = hex_nibble(encoded[2 * index + 1]);
							if (high < 0 || low < 0) return;
							item.data[item.length++] = u8((high << 4) | low);
						}
					}
					else if (outcome == "return_error" || outcome == "reject")
					{
						item.outcome = outcome == "return_error" ?
								nokia_gsm_session_device::host_ussd_outcome::return_error :
								nokia_gsm_session_device::host_ussd_outcome::reject;
						if (message.HasMember("error_code"))
						{
							if (!message["error_code"].IsUint() ||
									message["error_code"].GetUint() > 0xff)
								return;
							item.error_code = u8(message["error_code"].GetUint());
						}
					}
					else return;
					std::lock_guard<std::mutex> lock(m_host->mutex);
					if (m_host->queued_events() < MAXIMUM_QUEUED_EVENTS)
						m_host->ussd_responses.push_back(item);
					else
						++m_host->dropped_events;
					return;
				}
				if (type == "incoming_ussd_terminate")
				{
					host_state::queued_incoming_ussd item;
					item.epoch = message["epoch"].GetUint();
					item.request_id = message["request_id"].GetUint();
					item.terminate = true;
					if (!item.request_id) return;
					std::lock_guard<std::mutex> lock(m_host->mutex);
					if (m_host->queued_events() < MAXIMUM_QUEUED_EVENTS)
						m_host->incoming_ussd.push_back(item);
					else
						++m_host->dropped_events;
					return;
				}
				if (type == "incoming_ussd")
				{
					if (!message.HasMember("dcs") || !message["dcs"].IsUint() ||
							message["dcs"].GetUint() > 0xff ||
							!message.HasMember("data") || !message["data"].IsString())
						return;
					host_state::queued_incoming_ussd item;
					if (message.HasMember("operation"))
					{
						if (!message["operation"].IsString()) return;
						const std::string_view operation(message["operation"].GetString(), message["operation"].GetStringLength());
						if (operation != "request" && operation != "notify") return;
						item.request = operation == "request";
					}
					item.epoch = message["epoch"].GetUint();
					item.request_id = message["request_id"].GetUint();
					item.data_coding_scheme = u8(message["dcs"].GetUint());
					const std::string_view encoded(message["data"].GetString(),
							message["data"].GetStringLength());
					if (!item.request_id || encoded.empty() || (encoded.size() & 1) ||
							encoded.size() / 2 > item.data.size())
						return;
					for (unsigned index = 0; index < encoded.size() / 2; ++index)
					{
						const int high = hex_nibble(encoded[2 * index]);
						const int low = hex_nibble(encoded[2 * index + 1]);
						if (high < 0 || low < 0) return;
						item.data[item.length++] = u8((high << 4) | low);
					}
					std::lock_guard<std::mutex> lock(m_host->mutex);
					if (m_host->queued_events() < MAXIMUM_QUEUED_EVENTS)
						m_host->incoming_ussd.push_back(item);
					else
						++m_host->dropped_events;
					return;
				}
				if (type == "outgoing_call_terminate" ||
						type == "incoming_call_terminate")
				{
					if (message.HasMember("cause") &&
							(!message["cause"].IsUint() ||
								message["cause"].GetUint() == 0 ||
								message["cause"].GetUint() > 0x7f))
						return;
					const u8 cause = message.HasMember("cause") ?
							u8(message["cause"].GetUint()) : u8(0x10);
					std::lock_guard<std::mutex> lock(m_host->mutex);
					if (m_host->queued_events() < MAXIMUM_QUEUED_EVENTS)
						m_host->terminations.push_back(
								{ message["epoch"].GetUint(),
									message["request_id"].GetUint(), cause,
									type == "incoming_call_terminate" });
					else
						++m_host->dropped_events;
					return;
				}
				if (type == "outgoing_call_media_downlink" ||
						type == "incoming_call_media_downlink")
				{
					if (!message.HasMember("sequence") ||
							!message["sequence"].IsUint() ||
							!message.HasMember("source_time_us") ||
							!message["source_time_us"].IsUint64() ||
							!message.HasMember("frame") ||
							!message["frame"].IsString() ||
							message["frame"].GetStringLength() !=
									2 * nokia_gsm_voice_peer_device::
											speech_frame{}.size())
						return;
					host_state::queued_media media;
					media.epoch = message["epoch"].GetUint();
					media.request_id = message["request_id"].GetUint();
					media.sequence = message["sequence"].GetUint();
					media.source_time_us =
							message["source_time_us"].GetUint64();
					media.incoming = type == "incoming_call_media_downlink";
					const char *const encoded = message["frame"].GetString();
					for (unsigned index = 0; index < media.frame.size(); ++index)
					{
						const int high = hex_nibble(encoded[2 * index]);
						const int low = hex_nibble(encoded[2 * index + 1]);
						if (high < 0 || low < 0)
							return;
						media.frame[index] = u8((high << 4) | low);
					}
					std::lock_guard<std::mutex> lock(m_host->mutex);
					if (m_host->queued_events() < MAXIMUM_QUEUED_EVENTS)
						m_host->media.push_back(media);
					else
						++m_host->dropped_events;
					return;
				}
				if ((type != "outgoing_call_decision" &&
						type != "outgoing_sms_decision") ||
						!message.HasMember("decision") ||
						!message["decision"].IsString())
					return;
				const std::string_view decision(
						message["decision"].GetString(),
						message["decision"].GetStringLength());
				if (type == "outgoing_sms_decision")
				{
					nokia_gsm_network_device::outgoing_sms_outcome outcome;
					if (decision == "accept")
						outcome = nokia_gsm_network_device::outgoing_sms_outcome::accept;
					else if (decision == "rp_error")
						outcome = nokia_gsm_network_device::outgoing_sms_outcome::rp_error;
					else if (decision == "rp_silence")
						outcome = nokia_gsm_network_device::outgoing_sms_outcome::rp_silence;
					else
						return;
					std::lock_guard<std::mutex> lock(m_host->mutex);
					if (m_host->queued_events() < MAXIMUM_QUEUED_EVENTS)
						m_host->sms_decisions.push_back({
								message["epoch"].GetUint(),
								message["request_id"].GetUint(), outcome });
					else
						++m_host->dropped_events;
					return;
				}
				nokia_gsm_network_device::outgoing_call_outcome outcome;
				if (decision == "connect")
					outcome =
							nokia_gsm_network_device::outgoing_call_outcome::
									connect;
				else if (decision == "busy")
					outcome =
							nokia_gsm_network_device::outgoing_call_outcome::
									busy;
				else if (decision == "no_answer")
					outcome =
							nokia_gsm_network_device::outgoing_call_outcome::
									no_answer;
				else
					return;
				std::lock_guard<std::mutex> lock(m_host->mutex);
				if (m_host->queued_events() < MAXIMUM_QUEUED_EVENTS)
					m_host->decisions.push_back(
							{ message["epoch"].GetUint(),
								message["request_id"].GetUint(), outcome });
				else
					++m_host->dropped_events;
			},
			[this](http_manager::websocket_connection_ptr connection,
					int, const std::string &)
			{
				std::lock_guard<std::mutex> lock(m_host->mutex);
				m_host->connections.erase(connection);
			},
			[this](http_manager::websocket_connection_ptr connection,
					const std::error_code &)
			{
				std::lock_guard<std::mutex> lock(m_host->mutex);
				m_host->connections.erase(connection);
			});
}

void nokia_gsm_call_adapter_device::set_enabled(bool enabled)
{
	m_enabled = enabled;
	m_poll_timer->adjust(
			enabled ? attotime::from_msec(10) : attotime::never,
			0,
			enabled ? attotime::from_msec(10) : attotime::never);
}

void nokia_gsm_call_adapter_device::session_reset_w(int state)
{
	// A global MAME reset resets this device separately. Only session-local
	// resets need forwarding, avoiding double-counting the initial reset wave.
	if (state && machine().phase() == machine_phase::RUNNING)
		device_reset();
}

void nokia_gsm_call_adapter_device::device_reset()
{
	m_last_published_request_id = 0;
	m_last_published_sms_request_id = 0;
	m_last_published_ussd_request_id = 0;
	m_incoming_sms_request_id = 0;
	m_incoming_ussd_request_id = 0;
	m_incoming_call_queue_ticks = 0;
	m_incoming_sms_queue_ticks = 0;
	m_incoming_ussd_queue_ticks = 0;
	m_last_network_registered = false;
	m_last_network_arfcn = 0xffff;
	m_last_published_connected = false;
	m_last_published_alerting = false;
	m_incoming_request_id = 0;
	m_incoming_digits.fill(0);
	m_incoming_digits_length = 0;
	m_incoming_page_accepted = false;
	m_last_incoming_connected = false;
	m_last_incoming_alerting = false;
	m_incoming_started = false;
	m_incoming_connected_once = false;
	// Connections outlive both handset and radio-session resets. Never reuse
	// their old correlation epoch when request counters restart at zero.
	if (m_transport_initialized)
		m_transport_epoch.fetch_add(1);
	m_transport_initialized = true;
	std::lock_guard<std::mutex> lock(m_host->mutex);
	m_host->decisions.clear();
	m_host->sms_decisions.clear();
	m_host->ussd_responses.clear();
	m_host->terminations.clear();
	m_host->media.clear();
	m_host->incoming.clear();
	m_host->incoming_sms.clear();
	m_host->incoming_ussd.clear();
	// HTTP clients can attach before the first machine reset.  They survive
	// reset, so announce the reset epoch instead of losing their handshake.
	m_host->republish = !m_host->connections.empty();
	m_host->ready_pending = !m_host->connections.empty();
	m_host->dropped_events = 0;
}

void nokia_gsm_call_adapter_device::postload()
{
	m_transport_epoch.fetch_add(1);
	m_last_published_request_id = 0;
	m_last_published_sms_request_id = 0;
	m_last_published_ussd_request_id = 0;
	m_last_published_connected = false;
	m_last_published_alerting = false;
	m_last_incoming_connected = false;
	m_last_incoming_alerting = false;
	std::lock_guard<std::mutex> lock(m_host->mutex);
	m_host->decisions.clear();
	m_host->sms_decisions.clear();
	m_host->ussd_responses.clear();
	m_host->terminations.clear();
	m_host->media.clear();
	m_host->incoming.clear();
	m_host->incoming_sms.clear();
	m_host->incoming_ussd.clear();
	m_host->republish = true;
	m_host->ready_pending = true;
	m_host->dropped_events = 0;
}

void nokia_gsm_call_adapter_device::device_stop()
{
	http_manager *const server = machine().manager().http();
	if (server->is_active())
		server->remove_endpoint(ENDPOINT);
	m_host.reset();
}

TIMER_CALLBACK_MEMBER(nokia_gsm_call_adapter_device::poll_host)
{
	if (!m_enabled)
		return;
	std::deque<host_state::queued_decision> decisions;
	std::deque<host_state::queued_sms_decision> sms_decisions;
	std::deque<host_state::queued_ussd_response> ussd_responses;
	std::deque<host_state::queued_termination> terminations;
	std::deque<host_state::queued_media> media;
	std::deque<host_state::queued_incoming> incoming;
	std::deque<host_state::queued_incoming_sms> incoming_sms;
	std::deque<host_state::queued_incoming_ussd> incoming_ussd;
	bool republish;
	bool ready_pending;
	unsigned dropped_events;
	{
		std::lock_guard<std::mutex> lock(m_host->mutex);
		decisions.swap(m_host->decisions);
		sms_decisions.swap(m_host->sms_decisions);
		ussd_responses.swap(m_host->ussd_responses);
		terminations.swap(m_host->terminations);
		media.swap(m_host->media);
		incoming.swap(m_host->incoming);
		incoming_sms.swap(m_host->incoming_sms);
		incoming_ussd.swap(m_host->incoming_ussd);
		republish = m_host->republish;
		ready_pending = m_host->ready_pending;
		m_host->republish = false;
		m_host->ready_pending = false;
		dropped_events = m_host->dropped_events;
		m_host->dropped_events = 0;
	}
	if (dropped_events)
		LOGMASKED(LOG_CALL_ADAPTER,
				"gsm_call_adapter: queue overflow dropped=%u t=%.6f\n",
				dropped_events, machine().time().as_double());
	if (ready_pending)
		publish_ready();
	const bool network_registered = m_radio_peer->registered();
	const u16 network_arfcn = m_radio_peer->serving_arfcn();
	if (republish || network_registered != m_last_network_registered ||
			(network_registered && network_arfcn != m_last_network_arfcn))
		publish_network_state();
	if (republish && m_incoming_sms_request_id)
		publish_incoming_sms_state("queued");
	if (republish && m_incoming_ussd_request_id)
		publish_incoming_ussd_state("queued");
	for (const auto &item : incoming_ussd)
	{
		if (item.terminate)
		{
			const bool accepted = item.epoch == m_transport_epoch.load() &&
					item.request_id == m_incoming_ussd_request_id &&
					m_radio_peer->terminate_host_incoming_ussd();
			LOGMASKED(LOG_CALL_ADAPTER,
					"gsm_call_adapter: incoming ussd termination id=%u result=%s t=%.6f\n",
					item.request_id, accepted ? "accepted" : "rejected",
					machine().time().as_double());
			continue;
		}
		const bool accepted = item.epoch == m_transport_epoch.load() &&
				m_incoming_ussd_request_id == 0 &&
				m_radio_peer->queue_host_incoming_ussd(
						item.data_coding_scheme, item.data.data(), item.length, item.request);
		LOGMASKED(LOG_CALL_ADAPTER,
				"gsm_call_adapter: incoming ussd id=%u result=%s t=%.6f\n",
				item.request_id, accepted ? "accepted" : "rejected",
				machine().time().as_double());
		if (accepted)
		{
			m_incoming_ussd_request_id = item.request_id;
			m_incoming_ussd_queue_ticks = 0;
			publish_incoming_ussd_state("queued");
		}
	}
	if (m_incoming_ussd_request_id &&
			!m_radio_peer->host_incoming_ussd_pending())
	{
		if (m_radio_peer->host_incoming_ussd_is_request())
		{
			const bool answered = m_radio_peer->host_incoming_ussd_reply().valid;
			if (answered) publish_incoming_ussd_reply();
			publish_incoming_ussd_state(answered ? "answered" : "cancelled");
		}
		else
			publish_incoming_ussd_state("delivered");
		m_incoming_ussd_request_id = 0;
		m_incoming_ussd_queue_ticks = 0;
	}
	else if (m_incoming_ussd_request_id &&
			m_radio_peer->host_incoming_ussd_queued() &&
			++m_incoming_ussd_queue_ticks >= host_queue_deadline_ticks)
	{
		m_radio_peer->cancel_host_incoming_ussd();
		publish_incoming_ussd_state("expired");
		m_incoming_ussd_request_id = 0;
		m_incoming_ussd_queue_ticks = 0;
	}
	for (const auto &item : incoming_sms)
	{
		const bool accepted = item.epoch == m_transport_epoch.load() &&
				m_incoming_sms_request_id == 0 &&
				m_radio_peer->queue_host_incoming_sms(
						item.sender.data(), item.sender_length, item.alphabet,
						item.data.data(), item.data_octets, item.data_length);
		LOGMASKED(LOG_CALL_ADAPTER,
				"gsm_call_adapter: incoming sms id=%u result=%s t=%.6f\n",
				item.request_id, accepted ? "accepted" : "rejected",
				machine().time().as_double());
		if (accepted)
		{
			m_incoming_sms_request_id = item.request_id;
			m_incoming_sms_queue_ticks = 0;
			publish_incoming_sms_state("queued");
		}
	}
	if (m_incoming_sms_request_id && !m_radio_peer->host_incoming_sms_pending())
	{
		publish_incoming_sms_state(
				m_radio_peer->host_incoming_sms_refused() ? "rejected" : "delivered");
		m_incoming_sms_request_id = 0;
		m_incoming_sms_queue_ticks = 0;
	}
	else if (m_incoming_sms_request_id &&
			m_radio_peer->host_incoming_sms_queued() &&
			++m_incoming_sms_queue_ticks >= host_queue_deadline_ticks)
	{
		m_radio_peer->cancel_host_incoming_sms();
		publish_incoming_sms_state("expired");
		m_incoming_sms_request_id = 0;
		m_incoming_sms_queue_ticks = 0;
	}
	for (const auto &item : incoming)
	{
		const bool busy_forwarding =
				m_session->outgoing_request_pending() &&
				m_network->speech_forwarding_active(
					nokia_gsm_network_device::forwarding_condition::busy);
		const bool accepted = item.epoch == m_transport_epoch.load() &&
				m_incoming_request_id == 0 &&
				(!m_session->outgoing_request_pending() || busy_forwarding);
		LOGMASKED(LOG_CALL_ADAPTER,
				"gsm_call_adapter: incoming id=%u result=%s t=%.6f\n",
				item.request_id, accepted ? "accepted" : "rejected",
				machine().time().as_double());
		if (accepted)
		{
			m_incoming_request_id = item.request_id;
			m_incoming_digits = item.digits;
			m_incoming_digits_length = item.length;
			m_incoming_page_accepted = false;
			m_incoming_started = false;
			m_incoming_connected_once = false;
			m_incoming_call_queue_ticks = 0;
			publish_incoming_state("queued");
		}
	}
	if (m_incoming_request_id && !m_incoming_page_accepted)
	{
		if (++m_incoming_call_queue_ticks >= host_queue_deadline_ticks)
		{
			m_radio_peer->cancel_host_incoming_call();
			publish_incoming_state("expired");
			m_incoming_request_id = 0;
			m_incoming_digits_length = 0;
			m_incoming_call_queue_ticks = 0;
		}
		else
		{
			const auto result = m_radio_peer->queue_host_incoming_call(
					m_incoming_digits.data(), m_incoming_digits_length);
			if (result == nokia_radio_peer_device::host_incoming_result::paging)
			{
				m_incoming_page_accepted = true;
				m_incoming_call_queue_ticks = 0;
				publish_incoming_state("paging");
			}
			else if (result ==
					nokia_radio_peer_device::host_incoming_result::forwarded)
			{
				publish_incoming_state("forwarded",
						m_radio_peer->last_host_forwarding_condition());
				m_incoming_request_id = 0;
				m_incoming_digits_length = 0;
				m_incoming_started = false;
				m_incoming_connected_once = false;
				m_incoming_call_queue_ticks = 0;
			}
		}
	}
	if (republish && m_incoming_request_id && !m_incoming_started)
		publish_incoming_state(
				m_incoming_page_accepted ? "paging" : "queued");
	for (const auto &decision : decisions)
	{
		if (decision.epoch != m_transport_epoch.load())
		{
			LOGMASKED(LOG_CALL_ADAPTER,
					"gsm_call_adapter: stale epoch=%u current=%u type=decision "
					"id=%u result=rejected t=%.6f\n",
					decision.epoch, m_transport_epoch.load(),
					decision.request_id, machine().time().as_double());
			continue;
		}
		const bool accepted = m_session->submit_outgoing_decision(
				decision.request_id, decision.outcome);
		LOGMASKED(LOG_CALL_ADAPTER,
				"gsm_call_adapter: decision id=%u outcome=%u result=%s t=%.6f\n",
				decision.request_id, unsigned(decision.outcome),
				accepted ? "accepted" : "rejected",
				machine().time().as_double());
	}
	for (const auto &decision : sms_decisions)
	{
		const u32 epoch = m_transport_epoch.load();
		if (decision.epoch != epoch)
			LOGMASKED(LOG_CALL_ADAPTER,
					"gsm_call_adapter: stale epoch=%u current=%u type=outgoing_sms_decision "
					"id=%u result=rejected t=%.6f\n",
					decision.epoch, epoch, decision.request_id, machine().time().as_double());
		const bool accepted = decision.epoch == epoch &&
				m_session->submit_outgoing_sms_decision(
						decision.request_id, decision.outcome);
		LOGMASKED(LOG_CALL_ADAPTER,
				"gsm_call_adapter: sms decision id=%u outcome=%u result=%s t=%.6f\n",
				decision.request_id, unsigned(decision.outcome),
				accepted ? "accepted" : "rejected", machine().time().as_double());
		if (accepted)
			publish_sms_state(decision.outcome ==
					nokia_gsm_network_device::outgoing_sms_outcome::accept ?
						"accepted" : "rejected");
	}
	for (const auto &response : ussd_responses)
	{
		const bool accepted = response.epoch == m_transport_epoch.load() &&
				m_session->submit_ussd_response(response.request_id,
						response.outcome, response.data_coding_scheme,
						response.data.data(), response.length,
						response.error_code);
		LOGMASKED(LOG_CALL_ADAPTER,
				"gsm_call_adapter: ussd response id=%u outcome=%u result=%s t=%.6f\n",
				response.request_id, unsigned(response.outcome),
				accepted ? "accepted" : "rejected",
				machine().time().as_double());
		if (accepted)
			publish_ussd_state("accepted");
	}
	const bool connected = m_session->outgoing_call_connected();
	const bool alerting = m_session->outgoing_call_alerting();
	const bool incoming_connected =
			m_incoming_request_id && m_session->incoming_call_connected();
	const bool incoming_alerting =
			m_incoming_request_id && m_session->incoming_call_alerting();
	const bool incoming_forwarded =
			m_incoming_request_id && m_session->take_incoming_forwarded();
	if (m_incoming_request_id && m_incoming_page_accepted &&
			!m_session->idle())
		m_incoming_started = true;
	if (incoming_connected)
		m_incoming_connected_once = true;
	if (connected || incoming_connected)
		m_voice_peer->begin_host_media(connected ?
				m_session->outgoing_request_id() : m_incoming_request_id);
	else
		m_voice_peer->end_host_media();
	if (!connected && m_last_published_connected)
		publish_state("media_closed");
	if (!incoming_connected && m_last_incoming_connected)
		publish_incoming_state("media_closed");
	for (const auto &item : media)
	{
		if (item.epoch != m_transport_epoch.load())
		{
			LOGMASKED(LOG_CALL_ADAPTER,
					"gsm_call_adapter: stale epoch=%u current=%u type=media "
					"id=%u result=rejected t=%.6f\n",
					item.epoch, m_transport_epoch.load(), item.request_id,
					machine().time().as_double());
			continue;
		}
		const bool direction_matches = item.incoming ?
				item.request_id == m_incoming_request_id :
				item.request_id == m_session->outgoing_request_id();
		const bool session_connected = item.incoming ? incoming_connected : connected;
		const bool accepted = direction_matches &&
				m_voice_peer->submit_host_downlink(
						item.request_id, item.sequence, item.frame);
		LOGMASKED(LOG_CALL_ADAPTER,
				"gsm_call_adapter: media direction=downlink id=%u sequence=%u "
				"result=%s source_time_us=%llu t=%.6f reason=%s\n",
				item.request_id, item.sequence,
				accepted ? "accepted" : "rejected",
				item.source_time_us,
				machine().time().as_double(),
				accepted ? "accepted" : !direction_matches ? "wrong_request" :
				!session_connected ? "session_closed" : "media_validation");
	}
	for (const auto &termination : terminations)
	{
		if (termination.epoch != m_transport_epoch.load())
		{
			LOGMASKED(LOG_CALL_ADAPTER,
					"gsm_call_adapter: stale epoch=%u current=%u "
					"type=termination id=%u result=rejected t=%.6f\n",
					termination.epoch, m_transport_epoch.load(),
					termination.request_id, machine().time().as_double());
			continue;
		}
		const bool accepted = termination.incoming ?
				termination.request_id == m_incoming_request_id &&
				m_session->submit_incoming_termination(termination.cause) :
				m_session->submit_outgoing_termination(
						termination.request_id, termination.cause);
		LOGMASKED(LOG_CALL_ADAPTER,
				"gsm_call_adapter: termination id=%u cause=%u result=%s t=%.6f\n",
				termination.request_id, termination.cause,
				accepted ? "accepted" : "rejected",
				machine().time().as_double());
	}
	if (m_session->outgoing_request_pending() &&
			(republish ||
				m_session->outgoing_request_id() !=
						m_last_published_request_id))
		publish_request();
	if (m_session->outgoing_sms_request_pending() &&
			(republish || m_session->outgoing_sms_request_id() !=
					m_last_published_sms_request_id))
		publish_sms_request();
	else if (m_last_published_sms_request_id &&
			!m_session->outgoing_sms_request_pending())
	{
		publish_sms_state("ended");
		m_last_published_sms_request_id = 0;
	}
	if (m_session->ussd_request_pending() &&
			(republish || m_session->ussd_request_id() !=
					m_last_published_ussd_request_id))
		publish_ussd_request();
	else if (m_last_published_ussd_request_id &&
			!m_session->ussd_request_pending())
	{
		publish_ussd_state("ended");
		m_last_published_ussd_request_id = 0;
	}
	if (connected && (!m_last_published_connected || republish))
		publish_state("connected");
	else if (alerting && (!m_last_published_alerting || republish))
		publish_state("alerting");
	else if (m_last_published_request_id &&
			!m_session->outgoing_request_pending() &&
			!connected && !alerting)
	{
		// A host must not infer physical End or remote release from a gap in
		// the 20 ms media stream.  Publish closure after the firmware-owned
		// CC/RR lifecycle has actually returned the session to idle.
		publish_state("ended");
		m_last_published_request_id = 0;
	}
	m_last_published_connected = connected;
	m_last_published_alerting = alerting;
	if (incoming_connected && (!m_last_incoming_connected || republish))
		publish_incoming_state("connected");
	else if (incoming_alerting && (!m_last_incoming_alerting || republish))
		publish_incoming_state("alerting");
	else if (incoming_forwarded)
	{
		publish_incoming_state("forwarded",
				nokia_gsm_network_device::forwarding_condition::no_reply);
		m_incoming_request_id = 0;
		m_incoming_digits_length = 0;
		m_incoming_page_accepted = false;
		m_incoming_started = false;
		m_incoming_connected_once = false;
	}
	else if (m_incoming_request_id && m_incoming_started && !incoming_connected &&
			!incoming_alerting &&
			(m_session->idle() ||
			 (m_incoming_connected_once &&
			  !m_radio_peer->traffic_channel_active())))
	{
		publish_incoming_state("ended");
		m_incoming_request_id = 0;
		m_incoming_digits_length = 0;
		m_incoming_page_accepted = false;
		m_incoming_started = false;
		m_incoming_connected_once = false;
	}
	m_last_incoming_connected = incoming_connected;
	m_last_incoming_alerting = incoming_alerting;
	u32 media_request_id;
	u32 media_sequence;
	u64 media_time_us;
	bool media_good;
	nokia_gsm_voice_peer_device::speech_frame media_frame{};
	while (m_voice_peer->take_host_uplink(
			media_request_id, media_sequence, media_time_us,
			media_good, media_frame))
		publish_uplink_media(
				media_request_id, media_sequence, media_time_us,
				media_good, media_frame);
}

void nokia_gsm_call_adapter_device::publish_state(const char *phase)
{
	rapidjson::StringBuffer buffer;
	rapidjson::Writer<rapidjson::StringBuffer> writer(buffer);
	writer.StartObject();
	writer.Key("type");
	writer.String("outgoing_call_state");
	writer.Key("request_id");
	writer.Uint(m_session->outgoing_request_id());
	writer.Key("epoch");
	writer.Uint(m_transport_epoch.load());
	writer.Key("phase");
	writer.String(phase);
	if (!strcmp(phase, "connected"))
	{
		writer.Key("media_uplink_sequence");
		writer.Uint(m_voice_peer->host_next_uplink_sequence());
		writer.Key("media_downlink_sequence");
		writer.Uint(m_voice_peer->host_next_downlink_sequence());
	}
	writer.EndObject();
	std::lock_guard<std::mutex> lock(m_host->mutex);
	for (const auto &connection : m_host->connections)
		connection->send_message(buffer.GetString(), 1);
	LOGMASKED(LOG_CALL_ADAPTER,
			"gsm_call_adapter: state id=%u epoch=%u phase=%s "
			"media_uplink_sequence=%u media_downlink_sequence=%u t=%.6f\n",
			m_session->outgoing_request_id(), m_transport_epoch.load(), phase,
			m_voice_peer->host_next_uplink_sequence(),
			m_voice_peer->host_next_downlink_sequence(),
			machine().time().as_double());
}

void nokia_gsm_call_adapter_device::publish_ready()
{
	rapidjson::StringBuffer buffer;
	rapidjson::Writer<rapidjson::StringBuffer> writer(buffer);
	writer.StartObject();
	writer.Key("type");
	writer.String("call_adapter_ready");
	writer.Key("protocol_version");
	writer.Uint(1);
	// Snapshot call ownership before republishing individual transactions.
	// An external backend cannot distinguish idle restoration from a pending
	// call merely by waiting for an event that idle deliberately never emits.
	writer.Key("calls_idle");
	writer.Bool(!m_incoming_request_id &&
			!m_session->outgoing_request_pending() &&
			!m_session->outgoing_call_connected() &&
			!m_session->outgoing_call_alerting());
	writer.Key("epoch");
	writer.Uint(m_transport_epoch.load());
	writer.Key("capabilities");
	writer.StartArray();
	writer.String("network_state");
	writer.String("calls");
	writer.String("gsm_fr_media");
	writer.String("sms");
	writer.String("ussd");
	writer.EndArray();
	writer.EndObject();
	std::lock_guard<std::mutex> lock(m_host->mutex);
	for (const auto &connection : m_host->connections)
		connection->send_message(buffer.GetString(), 1);
}

void nokia_gsm_call_adapter_device::publish_sms_state(const char *phase)
{
	rapidjson::StringBuffer buffer;
	rapidjson::Writer<rapidjson::StringBuffer> writer(buffer);
	writer.StartObject();
	writer.Key("type");
	writer.String("outgoing_sms_state");
	writer.Key("request_id");
	writer.Uint(m_session->outgoing_sms_request_id());
	writer.Key("epoch");
	writer.Uint(m_transport_epoch.load());
	writer.Key("phase");
	writer.String(phase);
	writer.EndObject();
	std::lock_guard<std::mutex> lock(m_host->mutex);
	for (const auto &connection : m_host->connections)
		connection->send_message(buffer.GetString(), 1);
	LOGMASKED(LOG_CALL_ADAPTER,
			"gsm_call_adapter: sms state id=%u epoch=%u phase=%s t=%.6f\n",
			m_session->outgoing_sms_request_id(), m_transport_epoch.load(),
			phase, machine().time().as_double());
}

void nokia_gsm_call_adapter_device::publish_incoming_sms_state(const char *phase)
{
	rapidjson::StringBuffer buffer;
	rapidjson::Writer<rapidjson::StringBuffer> writer(buffer);
	writer.StartObject();
	writer.Key("type");
	writer.String("incoming_sms_state");
	writer.Key("request_id");
	writer.Uint(m_incoming_sms_request_id);
	writer.Key("epoch");
	writer.Uint(m_transport_epoch.load());
	writer.Key("phase");
	writer.String(phase);
	writer.EndObject();
	std::lock_guard<std::mutex> lock(m_host->mutex);
	for (const auto &connection : m_host->connections)
		connection->send_message(buffer.GetString(), 1);
	LOGMASKED(LOG_CALL_ADAPTER,
			"gsm_call_adapter: incoming sms state id=%u epoch=%u phase=%s t=%.6f\n",
			m_incoming_sms_request_id, m_transport_epoch.load(), phase,
			machine().time().as_double());
}

void nokia_gsm_call_adapter_device::publish_incoming_ussd_reply()
{
	const auto &reply = m_radio_peer->host_incoming_ussd_reply();
	std::string data;
	for (unsigned index = 0; index < reply.ussd_length; ++index)
		data += util::string_format("%02x", reply.ussd[index]);
	rapidjson::StringBuffer buffer;
	rapidjson::Writer<rapidjson::StringBuffer> writer(buffer);
	writer.StartObject();
	writer.Key("type"); writer.String("incoming_ussd_response");
	writer.Key("request_id"); writer.Uint(m_incoming_ussd_request_id);
	writer.Key("epoch"); writer.Uint(m_transport_epoch.load());
	writer.Key("dcs"); writer.Uint(reply.data_coding_scheme);
	writer.Key("data"); writer.String(data.c_str());
	writer.Key("empty"); writer.Bool(!reply.has_parameters);
	writer.EndObject();
	std::lock_guard<std::mutex> lock(m_host->mutex);
	for (const auto &connection : m_host->connections)
		connection->send_message(buffer.GetString(), 1);
	LOGMASKED(LOG_CALL_ADAPTER,
			"gsm_call_adapter: incoming ussd reply id=%u epoch=%u dcs=%02x data=%s empty=%u t=%.6f\n",
			m_incoming_ussd_request_id, m_transport_epoch.load(), reply.data_coding_scheme,
			data.c_str(), reply.has_parameters ? 0 : 1, machine().time().as_double());
}

void nokia_gsm_call_adapter_device::publish_incoming_ussd_state(const char *phase)
{
	rapidjson::StringBuffer buffer;
	rapidjson::Writer<rapidjson::StringBuffer> writer(buffer);
	writer.StartObject();
	writer.Key("type");
	writer.String("incoming_ussd_state");
	writer.Key("request_id");
	writer.Uint(m_incoming_ussd_request_id);
	writer.Key("epoch");
	writer.Uint(m_transport_epoch.load());
	writer.Key("phase");
	writer.String(phase);
	writer.EndObject();
	std::lock_guard<std::mutex> lock(m_host->mutex);
	for (const auto &connection : m_host->connections)
		connection->send_message(buffer.GetString(), 1);
	LOGMASKED(LOG_CALL_ADAPTER,
			"gsm_call_adapter: incoming ussd state id=%u epoch=%u phase=%s t=%.6f\n",
			m_incoming_ussd_request_id, m_transport_epoch.load(), phase,
			machine().time().as_double());
}

void nokia_gsm_call_adapter_device::publish_ussd_state(const char *phase)
{
	rapidjson::StringBuffer buffer;
	rapidjson::Writer<rapidjson::StringBuffer> writer(buffer);
	writer.StartObject();
	writer.Key("type");
	writer.String("outgoing_ussd_state");
	writer.Key("request_id");
	writer.Uint(m_session->ussd_request_id());
	writer.Key("epoch");
	writer.Uint(m_transport_epoch.load());
	writer.Key("phase");
	writer.String(phase);
	writer.EndObject();
	std::lock_guard<std::mutex> lock(m_host->mutex);
	for (const auto &connection : m_host->connections)
		connection->send_message(buffer.GetString(), 1);
	LOGMASKED(LOG_CALL_ADAPTER,
			"gsm_call_adapter: ussd state id=%u epoch=%u phase=%s t=%.6f\n",
			m_session->ussd_request_id(), m_transport_epoch.load(), phase,
			machine().time().as_double());
}

void nokia_gsm_call_adapter_device::publish_ussd_request()
{
	static constexpr char HEX[] = "0123456789abcdef";
	std::string data;
	for (unsigned index = 0; index < m_session->ussd_data_length(); ++index)
	{
		const u8 value = m_session->ussd_data()[index];
		data += HEX[value >> 4];
		data += HEX[value & 0x0f];
	}
	rapidjson::StringBuffer buffer;
	rapidjson::Writer<rapidjson::StringBuffer> writer(buffer);
	writer.StartObject();
	writer.Key("type");
	writer.String("outgoing_ussd");
	writer.Key("request_id");
	writer.Uint(m_session->ussd_request_id());
	writer.Key("epoch");
	writer.Uint(m_transport_epoch.load());
	writer.Key("dcs");
	writer.Uint(m_session->ussd_data_coding_scheme());
	writer.Key("data");
	writer.String(data.data(), data.size());
	writer.EndObject();
	{
		std::lock_guard<std::mutex> lock(m_host->mutex);
		for (const auto &connection : m_host->connections)
			connection->send_message(buffer.GetString(), 1);
	}
	m_last_published_ussd_request_id = m_session->ussd_request_id();
	LOGMASKED(LOG_CALL_ADAPTER,
			"gsm_call_adapter: ussd request id=%u epoch=%u dcs=%02x packed_length=%u t=%.6f\n",
			m_last_published_ussd_request_id, m_transport_epoch.load(),
			m_session->ussd_data_coding_scheme(), m_session->ussd_data_length(),
			machine().time().as_double());
}

void nokia_gsm_call_adapter_device::publish_network_state()
{
	const bool registered = m_radio_peer->registered();
	const u16 arfcn = m_radio_peer->serving_arfcn();
	const gsm::mobility::cell *const cell = registered ?
			m_network->cell_by_arfcn(arfcn) : nullptr;
	rapidjson::StringBuffer buffer;
	rapidjson::Writer<rapidjson::StringBuffer> writer(buffer);
	writer.StartObject();
	writer.Key("type");
	writer.String("network_state");
	writer.Key("epoch");
	writer.Uint(m_transport_epoch.load());
	writer.Key("registered");
	writer.Bool(registered);
	if (cell)
	{
		const auto &plmn = cell->location.plmn;
		const std::array<char, 4> mcc = {
				char('0' + (plmn[0] & 0x0f)),
				char('0' + (plmn[0] >> 4)),
				char('0' + (plmn[1] & 0x0f)), 0 };
		std::array<char, 4> mnc = {
				char('0' + (plmn[2] & 0x0f)),
				char('0' + (plmn[2] >> 4)), 0, 0 };
		if ((plmn[1] >> 4) != 0x0f)
		{
			mnc[2] = char('0' + (plmn[1] >> 4));
			mnc[3] = 0;
		}
		writer.Key("mcc");
		writer.String(mcc.data());
		writer.Key("mnc");
		writer.String(mnc.data());
		writer.Key("arfcn");
		writer.Uint(cell->arfcn);
		writer.Key("bsic");
		writer.Uint(cell->bsic);
		writer.Key("lac");
		writer.Uint(cell->location.lac);
		writer.Key("cell_id");
		writer.Uint(cell->identity);
		writer.Key("rxlev_dbm");
		writer.Int(cell->rxlev_dbm);
	}
	writer.EndObject();
	{
		std::lock_guard<std::mutex> lock(m_host->mutex);
		for (const auto &connection : m_host->connections)
			connection->send_message(buffer.GetString(), 1);
	}
	m_last_network_registered = registered;
	m_last_network_arfcn = registered ? arfcn : 0xffff;
	LOGMASKED(LOG_CALL_ADAPTER,
			"gsm_call_adapter: network registered=%u arfcn=%u t=%.6f\n",
			registered, registered ? arfcn : 0xffff,
			machine().time().as_double());
}

void nokia_gsm_call_adapter_device::publish_sms_request()
{
	static constexpr char HEX[] = "0123456789abcdef";
	static constexpr const char *ALPHABETS[] = { "gsm7", "8bit", "ucs2" };
	std::string recipient;
	for (unsigned index = 0; index < m_session->outgoing_sms_recipient_length(); ++index)
		recipient += char('0' + m_session->outgoing_sms_recipient()[index]);
	std::string data;
	for (unsigned index = 0; index < m_session->outgoing_sms_user_data_octets(); ++index)
	{
		const u8 value = m_session->outgoing_sms_user_data()[index];
		data += HEX[value >> 4];
		data += HEX[value & 0x0f];
	}
	const char *const alphabet =
			ALPHABETS[unsigned(m_session->outgoing_sms_alphabet())];
	rapidjson::StringBuffer buffer;
	rapidjson::Writer<rapidjson::StringBuffer> writer(buffer);
	writer.StartObject();
	writer.Key("type");
	writer.String("outgoing_sms");
	writer.Key("request_id");
	writer.Uint(m_session->outgoing_sms_request_id());
	writer.Key("epoch");
	writer.Uint(m_transport_epoch.load());
	writer.Key("recipient");
	writer.String(recipient.data(), recipient.size());
	writer.Key("alphabet");
	writer.String(alphabet);
	writer.Key("user_data_length");
	writer.Uint(m_session->outgoing_sms_user_data_length());
	writer.Key("user_data");
	writer.String(data.data(), data.size());
	writer.EndObject();
	{
		std::lock_guard<std::mutex> lock(m_host->mutex);
		for (const auto &connection : m_host->connections)
			connection->send_message(buffer.GetString(), 1);
	}
	m_last_published_sms_request_id = m_session->outgoing_sms_request_id();
	LOGMASKED(LOG_CALL_ADAPTER,
			"gsm_call_adapter: sms request id=%u epoch=%u recipient=%s alphabet=%s octets=%u t=%.6f\n",
			m_last_published_sms_request_id, m_transport_epoch.load(),
			recipient.c_str(), alphabet,
			m_session->outgoing_sms_user_data_octets(), machine().time().as_double());
}

void nokia_gsm_call_adapter_device::publish_incoming_state(const char *phase,
		nokia_gsm_network_device::forwarding_condition condition)
{
	rapidjson::StringBuffer buffer;
	rapidjson::Writer<rapidjson::StringBuffer> writer(buffer);
	writer.StartObject();
	writer.Key("type");
	writer.String("incoming_call_state");
	writer.Key("request_id");
	writer.Uint(m_incoming_request_id);
	writer.Key("epoch");
	writer.Uint(m_transport_epoch.load());
	writer.Key("phase");
	writer.String(phase);
	if (!strcmp(phase, "forwarded") &&
			condition != nokia_gsm_network_device::forwarding_condition::count)
	{
		static constexpr const char *reason[] = {
			"unconditional", "busy", "no-reply", "not-reachable"
		};
		writer.Key("forwarding_reason");
		writer.String(reason[unsigned(condition)]);
		std::string destination;
		const auto &number = m_network->forwarding_number(condition);
		const unsigned length = m_network->forwarding_number_length(condition);
		for (unsigned index = 1; index < length; ++index)
		{
			const u8 octet = number[index];
			for (unsigned shift : { 0U, 4U })
			{
				const u8 digit = (octet >> shift) & 0x0f;
				if (digit <= 9)
					destination.push_back(char('0' + digit));
			}
		}
		writer.Key("forwarding_destination");
		writer.String(destination.data(), destination.size());
	}
	if (!strcmp(phase, "connected"))
	{
		writer.Key("media_uplink_sequence");
		writer.Uint(m_voice_peer->host_next_uplink_sequence());
		writer.Key("media_downlink_sequence");
		writer.Uint(m_voice_peer->host_next_downlink_sequence());
	}
	writer.EndObject();
	std::lock_guard<std::mutex> lock(m_host->mutex);
	for (const auto &connection : m_host->connections)
		connection->send_message(buffer.GetString(), 1);
	if (!strcmp(phase, "forwarded") &&
			condition != nokia_gsm_network_device::forwarding_condition::count)
	{
		static constexpr const char *reason[] = {
			"unconditional", "busy", "no-reply", "not-reachable"
		};
		LOGMASKED(LOG_CALL_ADAPTER,
				"gsm_call_adapter: incoming state id=%u epoch=%u phase=%s "
				"reason=%s destination_length=%u t=%.6f\n",
				m_incoming_request_id, m_transport_epoch.load(), phase,
				reason[unsigned(condition)],
				m_network->forwarding_number_length(condition),
				machine().time().as_double());
	}
	else
		LOGMASKED(LOG_CALL_ADAPTER,
				"gsm_call_adapter: incoming state id=%u epoch=%u phase=%s t=%.6f\n",
				m_incoming_request_id, m_transport_epoch.load(), phase,
				machine().time().as_double());
}

void nokia_gsm_call_adapter_device::publish_uplink_media(
		u32 request_id, u32 sequence, u64 time_us, bool good,
		const nokia_gsm_voice_peer_device::speech_frame &frame)
{
	static constexpr char HEX[] = "0123456789abcdef";
	std::array<char, 2 * nokia_gsm_voice_peer_device::speech_frame{}.size() + 1>
			encoded{};
	for (unsigned index = 0; index < frame.size(); ++index)
	{
		encoded[2 * index] = HEX[frame[index] >> 4];
		encoded[2 * index + 1] = HEX[frame[index] & 0x0f];
	}
	rapidjson::StringBuffer buffer;
	rapidjson::Writer<rapidjson::StringBuffer> writer(buffer);
	writer.StartObject();
	writer.Key("type");
	writer.String(request_id == m_incoming_request_id ?
			"incoming_call_media_uplink" : "outgoing_call_media_uplink");
	writer.Key("request_id");
	writer.Uint(request_id);
	writer.Key("epoch");
	writer.Uint(m_transport_epoch.load());
	writer.Key("sequence");
	writer.Uint(sequence);
	writer.Key("emulation_time_us");
	writer.Uint64(time_us);
	writer.Key("good");
	writer.Bool(good);
	writer.Key("frame");
	writer.String(encoded.data(), encoded.size() - 1);
	writer.EndObject();
	std::lock_guard<std::mutex> lock(m_host->mutex);
	for (const auto &connection : m_host->connections)
		connection->send_message(buffer.GetString(), 1);
	if (sequence < 12 || (sequence % 50) == 0)
		LOGMASKED(LOG_CALL_ADAPTER,
				"gsm_call_adapter: media direction=uplink id=%u sequence=%u "
				"good=%u t=%.6f\n",
				request_id, sequence, good, machine().time().as_double());
}

void nokia_gsm_call_adapter_device::publish_request()
{
	rapidjson::StringBuffer buffer;
	rapidjson::Writer<rapidjson::StringBuffer> writer(buffer);
	writer.StartObject();
	writer.Key("type");
	writer.String("outgoing_call");
	writer.Key("request_id");
	writer.Uint(m_session->outgoing_request_id());
	writer.Key("epoch");
	writer.Uint(m_transport_epoch.load());
	writer.Key("digits");
	std::string digits;
	for (unsigned index = 0;
			index < m_session->outgoing_called_digits_length(); ++index)
		digits += char('0' + m_session->outgoing_called_digits()[index]);
	writer.String(digits.c_str(), digits.size());
	writer.Key("decision_pending");
	writer.Bool(m_session->outgoing_decision_pending());
	writer.EndObject();

	unsigned clients = 0;
	{
		std::lock_guard<std::mutex> lock(m_host->mutex);
		for (const auto &connection : m_host->connections)
		{
			connection->send_message(buffer.GetString(), 1);
			++clients;
		}
	}
	m_last_published_request_id = m_session->outgoing_request_id();
	LOGMASKED(LOG_CALL_ADAPTER,
			"gsm_call_adapter: request id=%u epoch=%u digits=%s clients=%u t=%.6f\n",
			m_last_published_request_id, m_transport_epoch.load(),
			digits.c_str(), clients,
			machine().time().as_double());
}
