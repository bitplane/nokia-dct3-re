import unittest
from unittest.mock import patch
from tools.npe3_raw_call_setup_check import check,check_assignment,check_call_rr,check_call_clearing,check_outgoing,check_outgoing_progress,check_traffic_channel,check_traffic_clearing,incoming_setup


class RawCallSetupTest(unittest.TestCase):
    def test_traffic_channel_requires_sabm_assignment_complete_and_reports(self):
        def uplink(kind,frame,octets,exact=1):
            return (f'npe3_tch_uplink: channel={kind} start_frame={frame} octets={octets} exact_code={exact} '
                    'speech_blocks=0 bad_speech_blocks=0 unreadable_bursts=0 downlink_speech_blocks=0 port_bits_only=1 physical_claim=0')
        report='0500010349061500400000000000000000000000000000'
        rows=['npe3_tch_start: first_frame=6248 timeslot=1 tsc=2 sacch=si5,si6 speech=empty codec=gsm_06_10 raw_adc_only=1 physical_claim=0',
              uplink('facch',6266,'013f01'+'2b'*20),
              'npe3_tch_facch: kind=ua uplink_start_frame=6266 octets=017301'+'2b'*20+' raw_adc_only=1 physical_claim=0',
              uplink('facch',6287,'01000d062900'+'2b'*17),
              'npe3_tch_facch: kind=rr uplink_start_frame=6287 octets=012101'+'2b'*20+' raw_adc_only=1 physical_claim=0']
        rows+=[uplink('sacch',6265+104*n,report) for n in range(4)]
        text='\n'.join(rows)
        result=check_traffic_channel(text,6244)
        self.assertTrue(result['assignment_complete_qualified'])
        self.assertFalse(result['speech_transport_qualified'])
        # A host-answered dialled call acknowledges it with ALERTING's N(R).
        self.assertTrue(check_traffic_channel(text.replace('kind=rr','kind=cc_alerting'),6244)['traffic_channel_qualified'])
        for bad in (text.replace('timeslot=1','timeslot=2'),text.replace('kind=rr','kind=cc_connect'),text.replace('062900','062901'),
                    text.replace('kind=rr','kind=ua'),text.replace('exact_code=1','exact_code=0',1),
                    '\n'.join(rows[:-1]),text+'\nnative_dsp_reset_line: released=0',
                    text.replace('first_frame=6248','first_frame=6246')):
            with self.assertRaises(ValueError):check_traffic_channel(bad,6244)
        # Only a SACCH block begun before the first FACCH block may be undecoded.
        late=lambda kind,frame: text+'\n'+uplink(kind,frame,'00'*23,0)
        self.assertTrue(check_traffic_channel(late('sacch',6261),6244)['traffic_channel_qualified'])
        for kind,frame in (('sacch',6266),('sacch',6681),('facch',6300)):
            with self.assertRaisesRegex(ValueError,'exact convolutional'):check_traffic_channel(late(kind,frame),6244)

    def test_incoming_setup_encodes_the_caller(self):
        self.assertEqual(incoming_setup('5551234').hex(),'030045030504046002008134015c0581551532f4'+'2b'*3)
        # The host's even-length caller has no f filler nibble.
        self.assertEqual(incoming_setup('4420').hex(),'03003d030504046002008134015c03814402'+'2b'*5)

    def test_traffic_clearing_requires_timed_end_bound_replies_and_tones(self):
        def uplink(frame,octets):
            return (f'npe3_tch_uplink: channel=facch start_frame={frame} octets={octets} exact_code=1 '
                    'speech_blocks=0 bad_speech_blocks=0 unreadable_bursts=0 downlink_speech_blocks=0 port_bits_only=1 physical_claim=0')
        def reply(kind,frame):
            return f'npe3_tch_facch: kind={kind} uplink_start_frame={frame} octets=01 raw_adc_only=1 physical_claim=0'
        rows=['npe3_tch_start: first_frame=4415 timeslot=1 tsc=2 sacch=si5,si6 speech=tone_1000hz codec=gsm_06_10 raw_adc_only=1 physical_claim=0',
              '[luaengine] npe3_native_physical: key=End t=30.000000000 observer_writes=0',
              uplink(6508,'010215836502e090'+'2b'*15),reply('cc_release',6508),
              uplink(6530,'012409832a'+'2b'*18),reply('channel_release',6530),
              uplink(6552,'015301'+'2b'*20),reply('disc_ua',6552),
              'npe3_tch_audio: earpiece_hz=1000 earpiece_blocks=501 earpiece_tone_blocks=475 earpiece_tone_amplitude=1853 '
              'microphone_hz=500 uplink_blocks=492 uplink_tone_blocks=475 uplink_tone_amplitude=38874 physical_claim=0']
        text='\n'.join(rows)
        result=check_traffic_clearing(text,30)
        self.assertTrue(result['traffic_clearing_qualified'])
        self.assertTrue(result['speech_transport_qualified'])
        self.assertEqual(result['tch_disconnect_frame'],6508)
        for bad in (text.replace('t=30.0','t=31.0'),text.replace('kind=cc_release','kind=rr'),
                    text.replace('836502','836102'),text.replace('6508','6800'),
                    text.replace('uplink_start_frame=6552','uplink_start_frame=6530'),
                    text.replace('uplink_tone_blocks=475','uplink_tone_blocks=40'),
                    text.replace('earpiece_tone_blocks=475','earpiece_tone_blocks=200'),
                    '\n'.join(rows[:-1])):
            with self.assertRaises(ValueError):check_traffic_clearing(bad,30)
        silent=text.replace('speech=tone_1000hz','speech=empty')
        self.assertNotIn('speech_transport_qualified',check_traffic_clearing(silent,30))

    def test_outgoing_progress_requires_setup_real_ack_and_native_downlinks(self):
        proceeding='0322098302'+'2b'*18
        assignment='032421062e094023006301'+'2b'*12
        text=f'npe3_raw_call_proceeding: setup_start_frame=6157 start_frame=6193 octets={proceeding} raw_adc_only=1 physical_claim=0\n'
        extra=f'npe3_raw_mo_assignment: ack_start_frame=6208 start_frame=6244 octets={assignment} raw_adc_only=1 physical_claim=0'
        blocks=[dict(start_frame=6208,octets='034101'+'2b'*20)]
        native=[dict(type=128,payload='802a00'+(frame+3).to_bytes(3,'big').hex()+'00230001'+octets,time=str(t))
                for frame,octets,t in ((6193,proceeding,28.60),(6244,assignment,28.84))]
        with patch('tools.npe3_raw_call_setup_check.check_outgoing',return_value=dict(setup_frames=[6157])), \
                patch('tools.npe3_raw_call_setup_check.check_rx_publications',return_value=dict(packets=native)):
            self.assertTrue(check_outgoing_progress(text,blocks)['native_call_proceeding_decode_qualified'])
            result=check_outgoing_progress(text+extra,blocks,assignment=True)
            self.assertTrue(result['native_assignment_decode_qualified'])
            self.assertFalse(result['traffic_channel_qualified'])
            for bad in ('',text+text,text.replace('6157','6158'),text.replace('032209','030209')):
                with self.assertRaises(ValueError):check_outgoing_progress(bad,blocks)
            for bad in (text,text+extra.replace('032421','032221'),text+extra.replace('6208','6207')):
                with self.assertRaises(ValueError):check_outgoing_progress(bad,blocks,assignment=True)
            with self.assertRaises(ValueError):check_outgoing_progress(text,[])
            with patch('tools.npe3_raw_call_setup_check.check_rx_publications',return_value=dict(packets=native[:1])):
                with self.assertRaises(ValueError):check_outgoing_progress(text+extra,blocks,assignment=True)

    def test_outgoing_service_requires_physical_input_identity_native_accept_and_number(self):
        physical='\n'.join(f'npe3_native_physical: key={name} t={20+i} observer_writes=0\n'
            f'npe3_native_key: value={i+1 if i<7 else 14:02x} observer_writes=0'
            for i,name in enumerate([f'Digit{j}' for j in range(1,8)]+['Send']))
        blocks=[dict(start_frame=2740,octets='013f4905087000f000fffe330809101010325476982b2b'),
                dict(start_frame=6004,octets='013f41052471033319810809101010325476982b2b2b2b')]
        accept='0300090521'+'2b'*18
        text=(physical+'\n'+'npe3_raw_ua: uplink_start_frame=6004 start_frame=6040 octets='
              '017341052471033319810809101010325476982b2b2b2b raw_adc_only=1 physical_claim=0\n'
              f'npe3_raw_cm_service_accept: uplink_start_frame=6004 start_frame=6091 octets={accept} policy=plain_test_cell raw_adc_only=1 physical_claim=0')
        native=[dict(type=128,payload='802a00'+(6094).to_bytes(3,'big').hex()+'00230001'+accept,time='28.13')]
        setup=dict(start_frame=6157,octets='01204903450404600200815e0581214365f71501012b2b')
        with patch('tools.npe3_raw_ua_check.check',return_value={}), \
                patch('tools.npe3_raw_call_setup_check.check_rx_publications',return_value=dict(packets=native)):
            self.assertFalse(check_outgoing(physical,blocks)['native_outgoing_setup_qualified'])
            result=check_outgoing(text,blocks+[setup],admitted=True)
            self.assertEqual(result['called_number'],'1234567')
            self.assertTrue(result['native_outgoing_setup_qualified'])
            self.assertFalse(result['connected_call_qualified'])
            for bad in (text.replace('key=Send','key=Menu'),text.replace('value=0e','value=0f'),
                        text.replace('start_frame=6091','start_frame=6092'),text.replace('0300090521','0300090522')):
                with self.assertRaises(ValueError):check_outgoing(bad,blocks+[setup],admitted=True)
            for changed in ([blocks[0],dict(blocks[1],octets=blocks[1]['octets'].replace('052471','052472')),setup],
                            [*blocks,dict(setup,octets=setup['octets'].replace('81214365','81224365'))],blocks):
                with self.assertRaises(ValueError):check_outgoing(text,changed,admitted=True)
            with self.assertRaises(ValueError):check_outgoing(text,blocks)
            with patch('tools.npe3_raw_call_setup_check.check_rx_publications',return_value=dict(packets=[])):
                with self.assertRaises(ValueError):check_outgoing(text,blocks+[setup],admitted=True)

    def test_late_assignment_requires_native_connect_and_its_acknowledgement(self):
        octets='036221062e094023006301'+'2b'*12
        text=f'npe3_raw_late_assignment: connect_start_frame=4372 start_frame=4408 octets={octets} raw_adc_only=1 physical_claim=0'
        packets=[dict(type=128,payload='802a00'+(4411).to_bytes(3,'big').hex()+'00230001'+octets,time='20.37')]
        with patch('tools.npe3_raw_call_setup_check.check',return_value=dict(native_connect_frames=[4372],native_call_confirmed_frames=[4219])), \
                patch('tools.npe3_raw_call_setup_check.check_rx_publications',return_value=dict(packets=packets)):
            self.assertTrue(check_assignment(text,[],after_connect=True)['after_connect'])
            with self.assertRaises(ValueError):check_assignment(text,[])
            for bad in ('',text+text,text.replace('036221','032221'),text.replace('4372','4219'),text.replace('4408','4409')):
                with self.assertRaises(ValueError):check_assignment(bad,[],after_connect=True)
            with patch('tools.npe3_raw_call_setup_check.check_rx_publications',return_value=dict(packets=[])):
                with self.assertRaises(ValueError):check_assignment(text,[],after_connect=True)

    def test_call_clearing_requires_air_complete_and_return_to_common(self):
        release='036209032d'+'2b'*18
        channel='03840d060d00'+'2b'*17
        ua='017301'+'2b'*20
        text=(f'npe3_raw_cc_release: disconnect_start_frame=4372 start_frame=4408 octets={release} raw_adc_only=1 physical_claim=0\n'
              f'npe3_raw_call_channel_release: complete_start_frame=4423 start_frame=4459 octets={channel} raw_adc_only=1 physical_claim=0\n'
              f'npe3_raw_disc_ua: disc_start_frame=4525 start_frame=4561 octets={ua} raw_adc_only=1 physical_claim=0\n')
        blocks=[dict(start_frame=4372,octets='012415832502e091'+'2b'*15),
                dict(start_frame=4423,octets='014609832a'+'2b'*18),
                dict(start_frame=4474,octets='036101'+'2b'*20),
                dict(start_frame=4525,octets='015301'+'2b'*20)]
        rr=dict(native_disconnect_frames=[4372],acknowledgements=[
            dict(source_frame=4372,start_frame=4408),dict(source_frame=4423,start_frame=4459)])
        packets=[dict(type=128,payload='802a00'+(frame+3).to_bytes(3,'big').hex()+'00230001'+octets,time=str(t))
                 for frame,octets,t in ((4408,release,20.37),(4459,channel,20.60),(4561,ua,21.07))]
        body=bytearray(24);body[8]=0x60
        common=[dict(time=21.08,kind=2,body=body)]
        with patch('tools.npe3_raw_call_setup_check.check_call_rr',return_value=rr), \
                patch('tools.npe3_raw_call_setup_check.check_rx_publications',return_value=dict(packets=packets)), \
                patch('tools.npe3_dedicated_check.packets',return_value=common):
            result=check_call_clearing(text,blocks)
            self.assertTrue(result['native_call_clearing_qualified'])
            self.assertFalse(result['connected_call_qualified'])
            for bad in ('',text+text,text.replace('036209','034209'),text.replace('4408','4409'),
                        text.replace('complete_start_frame=4423','complete_start_frame=4424'),
                        text.replace('017301','017201')):
                with self.assertRaises(ValueError):check_call_clearing(bad,blocks)
            with self.assertRaises(ValueError):check_call_clearing(text,blocks[:-1])
            with self.assertRaises(ValueError):check_call_clearing(text,[blocks[0],dict(blocks[1],octets='0146098308'+'2b'*18),*blocks[2:]])
            with patch('tools.npe3_dedicated_check.packets',return_value=[]):
                with self.assertRaises(ValueError):check_call_clearing(text,blocks)
            with patch('tools.npe3_raw_call_setup_check.check_rx_publications',return_value=dict(packets=packets[:-1])):
                with self.assertRaises(ValueError):check_call_clearing(text,blocks)

    def test_standalone_rr_requires_confirmation_and_native_receive(self):
        octets='032101'+'2b'*20
        text=f'npe3_raw_call_rr: uplink_start_frame=4219 start_frame=4255 octets={octets} raw_adc_only=1 physical_claim=0'
        confirmed=dict(start_frame=4219,octets='0120098308'+'2b'*18)
        packets=[dict(type=128,payload='802a00'+(4258).to_bytes(3,'big').hex()+'00230001'+octets,time='19.7')]
        with patch('tools.npe3_raw_call_setup_check.check',return_value=dict(native_call_confirmed_frames=[4219])), \
                patch('tools.npe3_raw_call_setup_check.check_rx_publications',return_value=dict(packets=packets)):
            result=check_call_rr(text,[confirmed])
            self.assertTrue(result['native_call_rr_decode_qualified'])
            self.assertFalse(result['native_disconnect_qualified'])
            blocks=[confirmed,dict(start_frame=4423,octets='0140158325028095'+'2b'*15)]
            self.assertTrue(check_call_rr(text,blocks)['native_disconnect_qualified'])
            self.assertFalse(check_call_rr(text,[confirmed,dict(blocks[1],octets='0140118325028095'+'2b'*15)])['native_disconnect_qualified'])
            second='npe3_raw_call_rr: uplink_start_frame=4270 start_frame=4306 octets=034101'+'2b'*20+' raw_adc_only=1 physical_claim=0'
            alerting=dict(start_frame=4270,octets='0122098341'+'2b'*18)
            packets.append(dict(type=128,payload='802a00'+(4309).to_bytes(3,'big').hex()+'00230001'+'034101'+'2b'*20,time='19.9'))
            self.assertEqual([r['ns'] for r in check_call_rr(text+'\n'+second,[confirmed,alerting])['acknowledgements']],[0,1])
            with self.assertRaises(ValueError):check_call_rr(text+'\n'+second.replace('034101','032101'),[confirmed,alerting])
            third='npe3_raw_cc_release: disconnect_start_frame=4372 start_frame=4408 octets=036209032d'+'2b'*18+' raw_adc_only=1 physical_claim=0'
            fourth='npe3_raw_call_channel_release: complete_start_frame=4423 start_frame=4459 octets=03840d060d00'+'2b'*17+' raw_adc_only=1 physical_claim=0'
            packets.extend(dict(type=128,payload='802a00'+(frame+3).to_bytes(3,'big').hex()+'00230001'+octets,time=str(t))
                           for frame,octets,t in ((4408,'036209032d'+'2b'*18,20.37),(4459,'03840d060d00'+'2b'*17,20.60)))
            clearing_blocks=[confirmed,alerting,dict(start_frame=4372,octets='012415832502e091'+'2b'*15),
                             dict(start_frame=4423,octets='014609832a'+'2b'*18)]
            clearing_text='\n'.join((text,second,third,fourth))
            self.assertEqual([r['kind'] for r in check_call_rr(clearing_text,clearing_blocks)['acknowledgements']],
                             ['call_rr','call_rr','cc_release','call_channel_release'])
            with self.assertRaises(ValueError):check_call_rr(clearing_text.replace('03840d','03640d'),clearing_blocks)
            del packets[-2:]
            packets.pop()
            for bad in ('',text+text,text.replace('4255','4256'),text.replace('032101','034101'),text.replace('4219','4218')):
                with self.assertRaises(ValueError):check_call_rr(bad,blocks)
        for bad in ([],packets*2,[dict(packets[0],time='18.0')]):
            with patch('tools.npe3_raw_call_setup_check.check',return_value=dict(native_call_confirmed_frames=[4219])), \
                    patch('tools.npe3_raw_call_setup_check.check_rx_publications',return_value=dict(packets=bad)):
                with self.assertRaises(ValueError):check_call_rr(text,[confirmed])

    def test_assignment_requires_real_confirmation_and_exact_native_decode(self):
        octets='032221062e094023006301'+'2b'*12
        text=f'npe3_raw_assignment: confirmed_start_frame=4219 start_frame=4255 octets={octets} raw_adc_only=1 physical_claim=0'
        packets=[dict(type=128,payload='802a00'+(4258).to_bytes(3,'big').hex()+'00230001'+octets,time='19.7')]
        with patch('tools.npe3_raw_call_setup_check.check',return_value=dict(native_call_confirmed_frames=[4219])), \
                patch('tools.npe3_raw_call_setup_check.check_rx_publications',return_value=dict(packets=packets)):
            result=check_assignment(text,[])
            self.assertTrue(result['native_assignment_decode_qualified'])
            self.assertFalse(result['traffic_channel_qualified'])
            for bad in ('',text+text,text.replace('4255','4256'),text.replace('032221','030221'),text.replace('4219','4218')):
                with self.assertRaises(ValueError):check_assignment(bad,[])
        for bad in ([],packets*2,[dict(packets[0],time='18.0')]):
            with patch('tools.npe3_raw_call_setup_check.check',return_value=dict(native_call_confirmed_frames=[4219])), \
                    patch('tools.npe3_raw_call_setup_check.check_rx_publications',return_value=dict(packets=bad)):
                with self.assertRaises(ValueError):check_assignment(text,[])

    def fixture(self):
        octets='030045030504046002008134015c0581551532f4'+'2b'*3
        text=f'npe3_raw_call_setup: uplink_start_frame=4066 start_frame=4153 octets={octets} policy=plain_test_cell raw_adc_only=1 physical_claim=0'
        blocks=[dict(start_frame=4066,octets='013f41062707033319810809101010325476982b2b2b2b')]
        packets=[dict(type=128,payload='802a00'+(4156).to_bytes(3,'big').hex()+'00230001'+octets,time='19.2')]
        return text,blocks,packets

    def test_native_decode_does_not_imply_call_confirmation_or_speech(self):
        text,blocks,packets=self.fixture()
        with patch('tools.npe3_raw_call_setup_check.check_rx_publications',return_value=dict(packets=packets)):
            result=check(text,blocks)
            self.assertTrue(result['native_setup_decode_qualified'])
            self.assertFalse(result['native_call_confirmed_qualified'])
            self.assertFalse(result['native_connect_emission_qualified'])
            self.assertFalse(result['speech_transport_qualified'])
            blocks+= [dict(start_frame=4219,octets='0120098308'+'2b'*18),
                      dict(start_frame=4270,octets='0140098301'+'2b'*18)]
            result=check(text,blocks)
            self.assertTrue(result['native_call_confirmed_qualified'])
            self.assertTrue(result['native_alerting_qualified'])
            blocks.append(dict(start_frame=4372,octets='0124098307'+'2b'*18))
            self.assertTrue(check(text,blocks)['native_connect_emission_qualified'])
            for bad in ('',text+text,text.replace('4153','4154'),text.replace('81551532f4','81551532f5')):
                with self.assertRaises(ValueError):check(bad,blocks)
            with self.assertRaises(ValueError):check(text,blocks[1:])
        for bad in ([],packets*2,[dict(packets[0],payload=packets[0]['payload'].replace('802a00','802a01'))],
                    [dict(packets[0],time='18.0')]):
            with patch('tools.npe3_raw_call_setup_check.check_rx_publications',return_value=dict(packets=bad)):
                with self.assertRaises(ValueError):check(text,blocks)


if __name__=='__main__':unittest.main()
