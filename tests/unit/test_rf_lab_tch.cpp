// license:BSD-3-Clause
// copyright-holders:Gaz
#include "nokia_rf_lab_tch.h"
#include <cassert>
#include <cstring>
#include <iostream>
#include <type_traits>

namespace {
using nokia_rf_lab::traffic_channel;

traffic_channel::block octets(std::initializer_list<std::uint8_t> head)
{
	traffic_channel::block result{};
	result.fill(0x2b);
	std::copy(head.begin(),head.end(),result.begin());
	return result;
}

std::vector<unsigned char> save(traffic_channel &channel)
{
	std::vector<unsigned char> bytes;
	channel.visit_state([&](auto &field) {
		static_assert(std::is_trivially_copyable_v<std::remove_reference_t<decltype(field)>>);
		auto const *at=reinterpret_cast<unsigned char const *>(&field);
		bytes.insert(bytes.end(),at,at+sizeof(field));
	});
	return bytes;
}

void load(traffic_channel &channel,std::vector<unsigned char> const &bytes)
{
	std::size_t at=0;
	channel.visit_state([&](auto &field) { std::memcpy(&field,bytes.data()+at,sizeof(field));at+=sizeof(field); });
}

gsm::tch_f::burst_payload payload(traffic_channel::bits const &bits)
{
	gsm::tch_f::normal_burst burst{};
	std::copy(bits.begin(),bits.end(),burst.bits.begin());
	return gsm::tch_f::unpack_normal_burst(burst);
}
}

int main()
{
	auto const si5=octets({0,0,3,3,0x49,6,0x1d}),si6=octets({0,0,3,3,0x2d,6,0x1e});
	traffic_channel bts,ms;
	// Frame 4718 is position 12 (TS1 idle); the first block starts at B0 of 13.
	bts.start(4718,1,2,{si5,si6});
	ms.start(4718,1,2,{si5,si6});
	assert(bts.first_frame()==4719 && 4719%26==13);
	assert(!bts.downlink(4718));
	gsm::tch_f::packed_speech_frame speech{};
	speech[0]=0xd0;speech[1]=0x12;speech[20]=0x5a;
	bts.set_speech_source([&] { return speech; });
	bts.send_facch(octets({1,0x73,1}));
	unsigned facch=0,sacch=0,good_speech=0,idle=0;
	std::uint64_t facch_frame=0;
	for (std::uint64_t frame=4719;frame<4719+312;++frame)
	{
		auto const bits=bts.downlink(frame);
		// A repeated request in the same frame returns the same burst.
		assert(bits==bts.downlink(frame));
		if (!bits) { assert(frame%26==12);++idle;continue; }
		// Every other frame is skipped by the handset; the receiver must still step.
		if (frame%26==3) continue;
		for (auto const &event:ms.uplink(frame,payload(*bits)))
		{
			switch (event.kind)
			{
			case traffic_channel::uplink_kind::facch:
				assert(event.octets==octets({1,0x73,1}));
				facch_frame=event.frame;++facch;
				break;
			case traffic_channel::uplink_kind::sacch:
				// SACCH/TF on TS1 alternates SI5 and SI6 per 104-frame block.
				assert(event.frame%104==25);
				assert(event.octets==((event.frame/104)&1 ? si6 : si5));
				++sacch;
				break;
			case traffic_channel::uplink_kind::speech:
				assert(event.speech==speech);
				++good_speech;
				break;
			default:
				break;
			}
		}
	}
	assert(idle==12 && facch==1 && facch_frame==4719 && sacch==2);
	// Skipped bursts corrupt some speech blocks; most still decode exactly.
	assert(good_speech>=50);
	std::cout<<"tch_lab facch="<<facch<<" sacch="<<sacch<<" speech="<<good_speech<<'\n';
	// After a radio link failure the SACCH stops; the traffic bursts go on.
	traffic_channel silent,plain;
	silent.start(4718,1,2,{si5,si6});plain.start(4718,1,2,{si5,si6});
	silent.stop_sacch();
	for (std::uint64_t frame=4719;frame<4719+104;++frame)
	{
		auto const bits=silent.downlink(frame),expected=plain.downlink(frame);
		assert(frame%26==25 ? expected && !bits : bits==expected);
	}
	// The next call's channel starts with its SACCH.
	silent.start(4718,1,2,{si5,si6});
	assert(silent.downlink(4719+(25-4719%26)));
	// A restored channel continues exactly, with a FACCH block in flight.
	traffic_channel original,copy;
	original.start(4718,1,2,{si5,si6});original.set_speech_source([&] { return speech; });
	for (std::uint64_t frame=4719;frame<4800;++frame) original.downlink(frame);
	original.send_facch(octets({1,0x73,1}));
	original.downlink(4801);
	copy.set_speech_source([&] { return speech; });
	load(copy,save(original));
	for (std::uint64_t frame=4802;frame<4900;++frame) assert(original.downlink(frame)==copy.downlink(frame));
	assert(save(original)==save(copy));
	std::cout<<"tch_lab restore=exact\n";
	// Traffic uplink keeps cleared stealing flags; SDCCH decode rejects them.
	gsm::tch_f::burst_payload clear{};
	clear.data[0]=1;
	auto const packed=gsm::tch_f::pack_normal_burst(clear,gsm::tch_f::training_sequence(2));
	std::array<std::uint16_t,15> words{};
	for (unsigned bit=0;bit<148;++bit) words[(bit+5)/12]|=packed.bits[bit]<<((bit+5)%12);
	auto const traffic=gsm::normal::decode_p27_traffic(words,2);
	assert(traffic && !traffic->hl && !traffic->hu && traffic->data==clear.data);
	assert(!gsm::normal::decode_p27(words,2));
	return 0;
}
