"""Bounded native 6210 compatibility checks, not fitted-mask qualification."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[1]
# Reviewed Messages envelope animation phase under finite ADC stimulation.
# Keep the ordinary native Menu oracle unchanged.
ADC_SCH_MENU_SHA256 = '81b207e77820f80f4844daeeebdbd260c1f2590888de1d0274ac67f7d036b586'
ADC_P09_MENU_SHA256 = '748bea6093d040edebd9141c371983ad858fe1744d6f28403bb6605b79cd8638'
# Full-SI acquisition changes the envelope animation phase, not menu text.
ADC_BROADCAST_MENU_SHA256 = '8c7650fdb0514ec34c85b89795e529de062e6f141268a507bafc7eb77370df65'
# Reviewed raw LU-Accept run. It was 5adef936... (only envelope animation
# pixels25..48,33..39 differ from the preceding raw-UA oracle) until ffb4d1b6
# forwarded READA's RAM write per SPRU131G 7.3.2; that DSP correction moves
# the envelope to the phase already reviewed for the frame-page experiment
# below (pixels25..47,29..35 only). Bisected 2026-11-20 from d755dd86.
ADC_LU_MENU_SHA256 = '1c3932a7ea93beb30fa751369fa457c164e6605fda68ab3f904ce4cb6ea84fa2'
# Reviewed frame-page experiment: only envelope animation pixels25..47,29..35
# differed from the pre-ffb4d1b6 LU menu. Do not replace its baseline oracle.
ADC_FRAME_PAGE_MENU_SHA256 = '1c3932a7ea93beb30fa751369fa457c164e6605fda68ab3f904ce4cb6ea84fa2'


# The outgoing scenario's physical digits, and the host's caller number.
DIALLED='1234567'
HOST_CALLER='4420'


def configure_cell_power(directory,model,policy,*,incoming_call=False,
                         traffic_assignment=False,call_ack=False,clear_call=False,
                         sacch=False,assignment_after_connect=False,
                         accept_outgoing_service=False,proceed_outgoing_call=False,frame_pages=False,
                         speech=False,host_microphone=False,impair_traffic=False,sms=False,
                         approximate_dsp=False):
    if policy=='legacy39':return
    if policy!='handset33':raise ValueError('unsupported cell power policy')
    config=ET.Element('mameconfig',version='10')
    system=ET.SubElement(config,'system',name=model)
    ports=ET.SubElement(system,'input')
    ET.SubElement(ports,'port',tag=':LAB_BTS',type='CONFIG',mask='2',defvalue='0',value='2')
    if incoming_call:
        ET.SubElement(ports,'port',tag=':LAB_BTS',type='CONFIG',mask='4',defvalue='0',value='4')
    if traffic_assignment:
        ET.SubElement(ports,'port',tag=':LAB_BTS',type='CONFIG',mask='8',defvalue='0',value='8')
    if call_ack:
        ET.SubElement(ports,'port',tag=':LAB_BTS',type='CONFIG',mask='16',defvalue='0',value='16')
    if clear_call:
        ET.SubElement(ports,'port',tag=':LAB_BTS',type='CONFIG',mask='32',defvalue='0',value='32')
    if sacch:
        ET.SubElement(ports,'port',tag=':LAB_BTS',type='CONFIG',mask='64',defvalue='0',value='64')
    if assignment_after_connect:
        ET.SubElement(ports,'port',tag=':LAB_BTS',type='CONFIG',mask='128',defvalue='0',value='128')
    if accept_outgoing_service:
        ET.SubElement(ports,'port',tag=':LAB_BTS',type='CONFIG',mask='256',defvalue='0',value='256')
    if proceed_outgoing_call:
        ET.SubElement(ports,'port',tag=':LAB_BTS',type='CONFIG',mask='512',defvalue='0',value='512')
    if frame_pages:
        ET.SubElement(ports,'port',tag=':LAB_BTS',type='CONFIG',mask='1024',defvalue='0',value='1024')
    if speech:
        ET.SubElement(ports,'port',tag=':LAB_BTS',type='CONFIG',mask='2048',defvalue='0',value='2048')
    if host_microphone:
        ET.SubElement(ports,'port',tag=':LAB_BTS',type='CONFIG',mask='4096',defvalue='0',value='4096')
    if impair_traffic:
        ET.SubElement(ports,'port',tag=':LAB_BTS',type='CONFIG',mask='8192',defvalue='0',value='8192')
    if sms:
        ET.SubElement(ports,'port',tag=':LAB_BTS',type='CONFIG',mask='16384',defvalue='0',value='16384')
    if approximate_dsp:
        ET.SubElement(ports,'port',tag=':dsp_c54x:TIMING',type='CONFIG',mask='1',defvalue='0',value='1')
    destination=directory/'cfg';destination.mkdir()
    ET.ElementTree(config).write(destination/f'{model}.cfg',encoding='utf-8',xml_declaration=True)


def check_cell_power(text,policy):
    level,dbm={'legacy39':(0,39),'handset33':(5,33)}[policy]
    if text.count(f'npe3_bts_initial_ms_power: level={level} gsm900_dbm={dbm} external_cell_policy=1 firmware_writes=0')!=1:
        raise ValueError('missing explicit external cell power policy')
    for index,offset,message in ((2,14,0x1b),(3,8,0x1c)):
        rows=re.findall(rf'rf_adc_broadcast_si: index={index} arfcn=35 octets=([0-9a-f]{{46}}) physical_claim=0',text)
        if len(rows)!=1:raise ValueError('missing unique SI3/SI4 cell power broadcast')
        octets=bytes.fromhex(rows[0])
        if octets[2]!=message or octets[offset]&31!=level:
            raise ValueError('SI3/SI4 initial MS power ceiling differs from the declared policy')
    return dict(policy=policy,ms_txpwr_max_cch=level,gsm900_dbm=dbm,
                external_network_input=True,firmware_state_writes=False)


def expected_menu_digest(adc_source, capture_start, native_lu=False):
    from tools.run_noki6210_acceptance import MENU_SHA256
    if native_lu:
        if adc_source!='fcch-sch-broadcast' or capture_start!='p09':
            raise ValueError('LU Menu oracle requires the explicit full-SI P09 fixture')
        return ADC_LU_MENU_SHA256
    if adc_source and adc_source != 'silence' and capture_start == 'p09':
        return ADC_BROADCAST_MENU_SHA256 if adc_source == 'fcch-sch-broadcast' else ADC_P09_MENU_SHA256
    return ADC_SCH_MENU_SHA256 if adc_source == 'fcch-sch' else MENU_SHA256
if __package__ in (None, ''):
    sys.path.insert(0, str(ROOT))


def check_input_start(text, marker, expected):
    times = re.findall(re.escape(marker) + r' t=([\d.]+)', text)
    if len(times) != 1 or abs(float(times[0]) - expected) > 0.02:
        raise ValueError('native 6210 physical input did not start at the requested horizon')


def check_execution(text, loader, program, flash, *, reference=False, minimum_seconds=0):
    """Reject incomplete initialization, restarts and unacquired low ROM reads."""
    clock = 45_500_000 if reference else 13_000_000
    required = {
        f'npe3_native_composition: hle=0 staged=0 clock_policy={clock} fitted_mask_claim=0 observer_writes=0': 1,
        'npe3_native_control_contract: status=10 release=04 execution=01 readback=05 observer_writes=0': 1,
        'npe3_native_verifier: result0=0000 result1=0006': 1,
        'npe3_native_entry: kind=reset': 2,
        'npe3_native_entry: kind=loader': 2,
        'npe3_native_entry: kind=resident': 1,
        'npe3_native_selftest: command=0d faults=00 flag=c4': 1,
        'c54x_program_coverage: unacquired_reads=0 escapes=0': 1,
    }
    if reference:
        required['npe3_native_reference_clock: source=8210_documented_rate fitted_clock_claim=0 experiment=1 observer_writes=0'] = 1
    for marker, count in required.items():
        if text.count(marker) != count:
            raise ValueError(f'native 6210 marker count changed: {marker}')
    terminals = re.findall(r'npe3_native_terminal: t=([\d.]+) arm=[\da-f]+ dsp=[\da-f]+ illegal=(\d+) idle=[01] pmst=[\da-f]+ observer_writes=0', text)
    if (len(terminals) != 1 or terminals[0][1] != '0' or 'Lua error' in text
            or re.search(r'staged.*unsupported|unsupported.*staged|unmapped program memory read|c54x_program_escape:', text)):
        raise ValueError('native 6210 terminal execution is incomplete or illegal')
    if float(terminals[0][0]) < minimum_seconds:
        raise ValueError('native 6210 ended before the required horizon')
    clocks = re.findall(r'native_dsp_terminal_timing: released=1 clock=(\d+)', text)
    if clocks != [str(clock)]:
        raise ValueError('native 6210 terminal clock or reset-release state changed')
    if (loader != flash[0x24b7c:0x24b7c + 1258]
            or len(program) != 0x20000
            or program[0x590 * 2:0x736 * 2] != flash[0x1eac4:0x1eac4 + 844]):
        raise ValueError('native uploads do not match own 6210 MCU bytes')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--seconds', type=int, default=30)
    parser.add_argument('--scenario', choices=('menu', 'phonebook', 'outgoing'), default='menu')
    parser.add_argument('--input-at', type=int, default=20,
                        help='physical input start in emulated seconds (20..100)')
    parser.add_argument('--reference-clock', action='store_true',
                        help='select the separate 45.5MHz reference-DSP experiment, not a fitted 6210 clock')
    parser.add_argument('--reset-policy', action='store_true',
                        help='add passive reset-policy and native ring observations')
    parser.add_argument('--radio', action='store_true',
                        help='capture complete passive DSP I/O writes and bounded read summaries')
    parser.add_argument('--adc-source', choices=('silence', 'fcch-sch', 'fcch-sch-bcch', 'fcch-sch-broadcast'),
                        help='explicit raw ADC laboratory source; requires --reference-clock')
    parser.add_argument('--capture-start', choices=('immediate', 'p09'), default='immediate',
                        help='explicit laboratory capture-edge hypothesis, not fitted hardware')
    parser.add_argument('--tx-release', choices=('p05',),
                        help='separate timed native-buffer candidate; no network reply')
    parser.add_argument('--raw-agch', action='store_true',
                        help='separate external access decoder and raw AGCH waveform experiment')
    parser.add_argument('--frame-pages',action='store_true',
                        help='valid nonmatching TMSI pages identify source blocks; no clock adjustment')
    parser.add_argument('--page-at', type=int,
                        help='bounded external BTS page at16..20 seconds in a24s raw-AGCH run')
    parser.add_argument('--cell-power-policy',choices=('legacy39','handset33'),default='legacy39',
                        help='separate standards-owned33dBm cell experiment; no firmware/clock/ADC change')
    parser.add_argument('--incoming-call',action='store_true',
                        help='external BTS sends plain CC SETUP only after actual native Paging Response')
    parser.add_argument('--reject-call',action='store_true',
                        help='press physical Right Softkey instead of Left Softkey in the incoming-call fixture')
    parser.add_argument('--answer-call',action='store_true',
                        help='press physical Send, not the options softkey, in the incoming-call fixture')
    parser.add_argument('--ack-call-control',action='store_true',
                        help='separate raw RR acknowledgements of CC I-frames, without traffic assignment')
    parser.add_argument('--clear-rejected-call',action='store_true',
                        help='raw RELEASE and CHANNEL RELEASE only after actual native clearing responses')
    parser.add_argument('--sacch',action='store_true',
                        help='separate raw SDCCH/4-associated SI5/SI6 source; no radio-link counter changes')
    parser.add_argument('--traffic-assignment',action='store_true',
                        help='separate external TCH/F assignment after actual Call Confirmed')
    parser.add_argument('--assignment-after-connect',action='store_true',
                        help='separate late assignment after actual physical Answer/CONNECT')
    parser.add_argument('--accept-outgoing-service',action='store_true',
                        help='raw CM SERVICE ACCEPT only after actual identity-matched call service request')
    parser.add_argument('--proceed-outgoing-call',action='store_true',
                        help='raw CALL PROCEEDING after actual native outgoing SETUP')
    parser.add_argument('--speech',action='store_true',
                        help='1 kHz downlink and 500 Hz microphone tones on the late-assigned TCH/F')
    parser.add_argument('--host-audio',action='store_true',
                        help='with --speech, MIC2 takes host input instead of the lab tone and EAR plays to the host; '
                             'MAME is throttled with -sound pulse (see run_npe3_physical_duplex.py)')
    parser.add_argument('--impair-traffic',action='store_true',
                        help='with --speech, the lab BTS gives speech/FACCH bursts both ways 1/3 bit errors '
                             'for 208 frames mid-call (SACCH intact)')
    parser.add_argument('--wavwrite',type=Path,help='with --host-audio, also record the speaker mix in emulated time')
    parser.add_argument('--end-call-at',type=int,metavar='SECONDS',
                        help='physical End on the late-assigned TCH/F; the lab answers its clearing')
    parser.add_argument('--host-call',type=int,metavar='HTTP_PORT',
                        help='a synthetic host answers the dialled call (End clears it), or with --incoming-call places the call and hangs up')
    parser.add_argument('--sip-pjsua',type=Path,metavar='PJSUA',
                        help='with --host-call, a real SIP party (this pjsua) through dct3_sip_bridge.py replaces the synthetic host; MAME is throttled')
    parser.add_argument('--sip-pjsua2',metavar='PYTHONPATH',help='PYTHONPATH entries for the bridge\'s pjsua2 binding')
    parser.add_argument('--sip-port',type=int,default=25190,help='the remote\'s SIP port; the bridge takes the next one')
    # The 6210 runs at about 50% of real time in a call: 10 s of wall-clock
    # talk carries about 250 uplink frames (the bridge needs 100), and even at
    # full speed the hang-up (by 30 s) leaves the 36 s run time to clear.
    parser.add_argument('--sip-talk',type=int,default=10,help='wall-clock seconds the SIP remote talks after the handset answers')
    parser.add_argument('--provision-records', action='store_true',
                        help='explicit synthetic record fixture; acquired PMM remains unchanged')
    args = parser.parse_args()
    sip=args.sip_pjsua is not None
    if sip and (args.host_call is None or not args.sip_pjsua2):
        parser.error('the SIP call takes the host endpoint port (--host-call) and --sip-pjsua2')
    # The traffic call with speech or End runs on to 36 s; the host-placed
    # call, which the host hangs up 3 s after it connects, to 30 s (36 s for
    # a SIP remote, whose wall-clock talk varies with emulation speed); the
    # host-answered dialled call, assigned at about 29 s, to 44 s.
    host_incoming=args.host_call is not None and args.incoming_call
    page_seconds=36 if args.end_call_at is not None or host_incoming and args.sip_pjsua else 30 if host_incoming else 24
    outgoing_seconds=44 if args.host_call is not None else 36
    if host_incoming:
        # The host's own page replaces the scripted one; its 1 kHz tone, the
        # lab's microphone tone and network clearing need these fixtures.
        if not (args.traffic_assignment and not args.assignment_after_connect and args.answer_call and
                args.ack_call_control and args.sacch and args.page_at is None and args.end_call_at is None):
            parser.error('the host-placed call is the early-assigned answered call, paged and cleared by the host')
        args.speech=True;args.clear_rejected_call=False
    elif args.host_call is not None:
        if not (args.scenario=='outgoing' and args.traffic_assignment and args.end_call_at is not None):
            parser.error('the host call is the assigned dialled call, cleared by End')
        # The microphone tone, and the lab answering the handset's clearing.
        args.speech=True
    if args.accept_outgoing_service and args.scenario!='outgoing':
        parser.error('outgoing service admission requires the bounded outgoing scenario')
    if args.proceed_outgoing_call and not args.accept_outgoing_service:
        parser.error('outgoing CALL PROCEEDING requires explicit CM admission')
    if args.scenario=='outgoing' and (args.cell_power_policy!='handset33' or
            args.seconds!=outgoing_seconds or args.input_at!=20 or not args.sacch or
            args.incoming_call or args.page_at is not None):
        parser.error('outgoing scout requires the separate36s 33dBm/SACCH cell,no page,and physical input at20s')
    if args.reject_call and (not args.incoming_call or args.traffic_assignment):
        parser.error('call rejection requires incoming SETUP without traffic assignment')
    if args.answer_call and (not args.incoming_call or args.reject_call):
        parser.error('physical Answer requires incoming SETUP and excludes Reject')
    if args.ack_call_control and not args.incoming_call:
        parser.error('standalone CC acknowledgement requires SETUP without assignment')
    if args.assignment_after_connect and not (args.traffic_assignment and args.answer_call and args.ack_call_control and args.sacch):
        parser.error('late assignment requires traffic assignment,physical Answer,CC acknowledgement and SACCH')
    if (args.speech or args.end_call_at is not None) and not (args.traffic_assignment and (args.answer_call or args.host_call is not None)):
        parser.error('speech and End are defined for the assigned answered call')
    if args.impair_traffic and not (args.speech and args.end_call_at is not None):
        parser.error('traffic impairment needs the connected speech call cleared by End')
    if args.wavwrite and not args.host_audio:
        parser.error('--wavwrite records the host-audio speaker mix')
    if args.host_audio and not (args.speech and args.page_at is not None and args.host_call is None):
        parser.error('host audio replaces the lab tones on the scripted early incoming call with --speech')
    if args.speech and args.end_call_at is None and not host_incoming:
        parser.error('the tone summary needs the traffic channel cleared by End')
    if args.end_call_at is not None and not args.input_at+6<=args.end_call_at<=args.seconds-4:
        parser.error('End must follow Answer by 6 s and leave 4 s for clearing')
    if args.clear_rejected_call and not (args.reject_call and args.ack_call_control):
        parser.error('call clearing requires explicit physical Reject and CC acknowledgement')
    if args.sacch and (not args.raw_agch or args.cell_power_policy!='handset33'):
        parser.error('SACCH source requires the separate 33dBm raw BTS fixture')
    if args.traffic_assignment and not (args.incoming_call or args.scenario=='outgoing' and args.proceed_outgoing_call):
        parser.error('traffic assignment requires incoming call or admitted outgoing CALL PROCEEDING')
    if args.incoming_call and (args.cell_power_policy!='handset33' or (args.page_at is None and not host_incoming)):
        parser.error('raw incoming call requires the separate33dBm addressed-page fixture')
    if args.cell_power_policy!='legacy39' and (not args.raw_agch or not args.provision_records or
            not (args.scenario=='menu' and args.seconds==(page_seconds if args.page_at is not None or host_incoming else 24) or args.scenario=='outgoing' and args.seconds==outgoing_seconds)):
        parser.error('33dBm cell experiment requires the explicit24s menu or36s outgoing raw-AGCH record fixture')
    if args.page_at is not None and (not args.raw_agch or not 16<=args.page_at<=20 or args.seconds!=page_seconds):
        parser.error(f'addressed-page observation requires raw AGCH,16..20s input and the bounded {page_seconds}s run')
    if args.frame_pages and (args.cell_power_policy!='handset33' or args.page_at is not None or
                             args.scenario!='menu' or args.seconds!=24):
        parser.error('frame pages require the separate 24s 33dBm menu fixture without addressed paging')
    if args.provision_records and not args.raw_agch:
        parser.error('synthetic record fixture requires the separate raw AGCH experiment')
    if args.raw_agch and args.tx_release!='p05':
        parser.error('raw AGCH requires the explicit P05 transmit candidate')
    if args.tx_release and (args.adc_source!='fcch-sch-broadcast' or args.capture_start!='p09'):
        parser.error('P05 transmit candidate requires full-SI P09 laboratory source')
    if args.capture_start != 'immediate' and not args.adc_source:
        parser.error('capture-edge candidates require an explicit ADC laboratory source')
    if args.adc_source in ('fcch-sch-bcch','fcch-sch-broadcast') and args.capture_start != 'p09':
        parser.error('the raw BCCH candidate requires explicit P09 laboratory capture')
    if args.adc_source:
        if not args.reference_clock:
            parser.error('ADC experiments require the explicitly labelled reference clock')
        args.radio = True
    if not 24 <= args.seconds <= 120:
        parser.error('native check duration must be 24..120 seconds')
    if not 20 <= args.input_at <= 100:
        parser.error('physical input start must be 20..100 seconds')
    flash = (ROOT / 'roms/noki6210/6210_556c.fls').read_bytes()
    pmm = (ROOT / 'roms/noki6210/6210 virgin eeprom 005fa000.fls').read_bytes()
    if (hashlib.sha1(flash).hexdigest() != '3d9ea319503e78ec69b60d72cda23e461e118ea9'
            or hashlib.sha1(pmm).hexdigest() != 'b3a527ede1be87bd715fb3741a81eef5bd422efa'):
        raise ValueError('NPE-3 scout requires pinned own MCU/PMM inputs')
    run = Path(tempfile.mkdtemp(prefix='npe3-native-', dir=ROOT / 'tmp'))
    print(f'Native6210 evidence: {run}', flush=True)
    model = 'npe3ref' if args.reference_clock else 'npe3r6'
    if args.adc_source:
        model = 'npe3ad0' if args.adc_source == 'silence' else 'npe3afs'
        if args.capture_start == 'p09':
            model = 'npe3zp9' if args.adc_source == 'silence' else 'npe3cp9'
            if args.adc_source == 'fcch-sch-bcch': model = 'npe3bp9'
            if args.adc_source == 'fcch-sch-broadcast': model = 'npe3sp9'
    if args.tx_release:model='npe3tp5'
    if args.raw_agch:model='npe3ap5'
    if args.provision_records:
        from tools.make_npe3_record_profile import make_profile,EXAMPLE_IMEI14,OBSERVED_CHIP
        pmm=make_profile(flash,pmm,(ROOT/'roms/nsm3r6/nsm3_rom6_data.be16').read_bytes())
        (run/'record-profile.json').write_text(json.dumps(dict(
            synthetic=True,source_pmm_sha1='b3a527ede1be87bd715fb3741a81eef5bd422efa',
            fixture_pmm_sha1=hashlib.sha1(pmm).hexdigest(),example_imei14=EXAMPLE_IMEI14,
            modeled_chip=OBSERVED_CHIP.hex(),uniform_unlocked_slots=10,
            fitted_identity_claim=False),indent=2)+'\n')
    storage = run / 'nvram' / model
    storage.mkdir(parents=True)
    (storage / 'flash').write_bytes(flash.ljust(0x3fa000, b'\xff') + pmm)
    roms = run / 'roms'
    roms.mkdir()
    (roms / model).symlink_to(ROOT / 'roms/nsm3r6', target_is_directory=True)
    observer = ('rom6_adc_lab.lua' if args.adc_source else 'rom6_native_radio.lua' if args.radio else
                'rom6_reset_policy_observe.lua' if args.reset_policy else 'npe3_native_observe.lua')
    command=[str(ROOT/'mame/mame'),model,'-rompath',str(roms)+';'+str(ROOT/'roms'),
        '-nvram_directory',str(run/'nvram'),'-cfg_directory','cfg','-snapshot_directory','snap',
        '-noreadconfig','-joystickprovider','none','-midiprovider','none','-keyboardprovider','none',
        '-mouseprovider','none','-lightgunprovider','none','-video','none','-sound','none','-nothrottle',
        '-debug','-debugger','none','-log','-autoboot_delay','0',
        '-autoboot_script',str(ROOT/'tools'/observer),'-seconds_to_run',str(args.seconds)]
    (run/'command.json').write_text(json.dumps(command,indent=2)+'\n')
    def check_remote_party(text,directory,outgoing):
        """The synthetic host's own account of the call, or the SIP bridge's and remote's."""
        from tools.rom4_lab_registration_check import (HANDSET_CLEARING,OUTGOING_PHASES,check_host_call,
                                                       check_host_lab)
        if not sip:
            return check_host_call(text,execute.host,outgoing=outgoing,digits=DIALLED)
        from tools.run_rom4_lab_sip_call import check_sip_call
        result=(check_host_lab(text,OUTGOING_PHASES,HANDSET_CLEARING,'phase=connected') if outgoing
                else check_host_lab(text))
        result.update(check_sip_call(directory,outgoing,digits=DIALLED))
        return result
    def execute(phase, scenario, seconds, persist=False):
        directory = run / phase
        directory.mkdir()
        configure_cell_power(directory,model,args.cell_power_policy,incoming_call=args.incoming_call,
                             traffic_assignment=args.traffic_assignment,call_ack=args.ack_call_control,
                             clear_call=args.clear_rejected_call or args.end_call_at is not None or host_incoming,sacch=args.sacch,
                             assignment_after_connect=args.assignment_after_connect,
                             accept_outgoing_service=args.accept_outgoing_service,
                             proceed_outgoing_call=args.proceed_outgoing_call,frame_pages=args.frame_pages,
                             speech=args.speech,host_microphone=args.host_audio,
                             impair_traffic=args.impair_traffic)
        cmd = command.copy()
        if args.host_audio:
            # Host audio runs in real time: throttle, and open PulseAudio.
            cmd=[part for part in cmd if part!='-nothrottle']
            cmd[cmd.index('-sound')+1]='pulse'
        cmd[-1] = str(seconds)
        if args.wavwrite:
            cmd+=['-wavwrite',str(args.wavwrite.resolve())]
        if not persist:
            cmd.append('-nonvram_save')
        if scenario != 'menu':
            cmd.append('-verbose')
        env = {k: v for k, v in os.environ.items() if not k.startswith('NOKIA_DCT3_')}
        env['NPE3_NATIVE_SCENARIO'] = scenario
        env['NPE3_NATIVE_INPUT_AT'] = str(args.input_at)
        env['NPE3_NATIVE_CALL_KEY'] = 'Send' if args.answer_call else 'RightSoftkey' if args.reject_call else 'Menu'
        env['NPE3_NATIVE_SECONDS'] = str(seconds)
        env.pop('NPE3_NATIVE_PAGE_AT',None)
        if args.page_at is not None:env['NPE3_NATIVE_PAGE_AT']=str(args.page_at)
        env.pop('NPE3_NATIVE_END_AT',None)
        if args.end_call_at is not None:env['NPE3_NATIVE_END_AT']=str(args.end_call_at)
        client=None
        if sip:
            import asyncio
            from tools.run_rom4_lab_sip_call import run_sip_call
            # SIP media runs in real time, so MAME is throttled.
            cmd=[part for part in cmd if part!='-nothrottle']+['-http','-http_port',str(args.host_call)]
            try:
                asyncio.run(run_sip_call(cmd,directory,root=ROOT,pjsua=args.sip_pjsua,pjsua2=args.sip_pjsua2,
                                         http_port=args.host_call,sip_port=args.sip_port,outgoing=not host_incoming,
                                         talk=args.sip_talk,handset_env=env,handset_timeout=300))
            except RuntimeError as error:
                raise ValueError(f'SIP call: {error}')
        elif args.host_call is not None:
            from tools.lab_host_call_client import HostCallClient
            cmd+=['-http','-http_port',str(args.host_call)]
            # The client's timeout is wall time; the run is slower than real time.
            client=HostCallClient(f'ws://127.0.0.1:{args.host_call}/nokia/dct3/calls',
                                  hangup_after=150 if host_incoming else None,outgoing=not host_incoming,timeout=900)
            client.start()
        if not sip:
            with (directory / 'console.log').open('w') as output:
                subprocess.run(cmd, cwd=directory, env=env, stdout=output,
                               stderr=subprocess.STDOUT, check=True, timeout=900)
        if client is not None:
            client.join(10)
            (directory/'host_call.json').write_text(json.dumps(client.result(),indent=2)+'\n')
            if client.error is not None:
                raise ValueError(f'host client: {client.error!r}')
            execute.host=client.result()
        text = (directory / 'error.log').read_text(errors='replace')
        check_execution(text, (directory/'npe3_loader2.be16').read_bytes(),
                        (directory/'npe3_terminal_program.be16').read_bytes(), flash,
                        reference=args.reference_clock, minimum_seconds=seconds)
        for line in text.splitlines():
            if 'npe3_native_' in line:
                print(line)
        return directory, text
    first, text = execute('primary', args.scenario,
                          args.input_at + 10 if args.scenario == 'phonebook' else max(args.seconds, args.input_at + 4),
                          args.scenario == 'phonebook' or args.provision_records)
    if args.cell_power_policy!='legacy39':
        report=check_cell_power(text,args.cell_power_policy)
        report['boot_execution_checked']=True
        report['native_radio_outcome_qualified']=False
        if args.frame_pages:
            from PIL import Image
            from tools.run_noki6210_acceptance import check_frame
            from tools.npe3_rach_transmit_check import check as check_access
            from tools.npe3_raw_ua_check import check_release,check_frame_pages,check_page_confidence
            access=check_access(text,(first/'rom6_radio_writes.tsv').read_text(),
                                require_windows=True,require_releases=True,allow_normal=True)
            release=check_release(text,access['normal_control_blocks'])
            report['frame_pages']=check_frame_pages(text,release['common_configuration_time'])
            report['page_confidence']=check_page_confidence(text,report['frame_pages'],
                (first/'npe3_terminal_program.be16').read_bytes())
            report['raw_release']=release
            check_input_start(text,'npe3_native_physical: key=Menu',args.input_at)
            if 'npe3_native_key: value=19' not in text:
                raise ValueError('frame-page fixture did not decode physical Menu')
            with Image.open(first/'snap/npe3_after_menu.png') as frame:
                check_frame(frame,ADC_FRAME_PAGE_MENU_SHA256,'native Messages menu with frame pages')
            report['physical_menu_qualified']=True
        if args.sacch:
            from tools.npe3_dedicated_check import check_sacch
            report['sacch']=check_sacch(text,5 if args.cell_power_policy=='handset33' else 0)
        if args.scenario=='outgoing':
            from tools.npe3_rach_transmit_check import check as check_access
            from tools.npe3_raw_call_setup_check import check_outgoing
            # Control transmissions end where the assigned traffic channel starts.
            access=check_access(text,(first/'rom6_radio_writes.tsv').read_text(),
                                require_windows=True,require_releases=True,allow_normal=True)
            report['outgoing']=check_outgoing(text,access['normal_control_blocks'],admitted=args.accept_outgoing_service)
            if args.proceed_outgoing_call:
                from tools.npe3_raw_call_setup_check import check_outgoing_progress
                report['outgoing_progress']=check_outgoing_progress(text,access['normal_control_blocks'],assignment=args.traffic_assignment)
            if args.traffic_assignment:
                from tools.npe3_raw_call_setup_check import check_traffic_channel
                report['traffic_channel']=check_traffic_channel(text,report['outgoing_progress']['assignment_start_frame'])
            if args.host_call is not None:
                from tools.npe3_raw_call_setup_check import check_traffic_clearing
                report['traffic_clearing']=check_traffic_clearing(text,args.end_call_at)
                report['sip_call' if sip else 'host_call']=check_remote_party(text,first,True)
        if args.page_at is not None or host_incoming:
            from tools.npe3_native_paging_response_check import check as check_native_page_response
            report['paging_response']=check_native_page_response(text,(first/'rom6_radio_writes.tsv').read_text())
            from tools.npe3_rach_transmit_check import check as check_access
            from tools.npe3_raw_ua_check import check as check_ua
            access=check_access(text,(first/'rom6_radio_writes.tsv').read_text(),
                                require_windows=True,require_releases=True,allow_normal=True)
            report['raw_ua']=check_ua(text,access['normal_control_blocks'])
            if args.incoming_call:
                from tools.npe3_raw_call_setup_check import check as check_call_setup
                report['call_setup']=check_call_setup(text,access['normal_control_blocks'],
                                                      caller=HOST_CALLER if host_incoming else '5551234')
            if args.traffic_assignment:
                from tools.npe3_raw_call_setup_check import check_assignment
                report['traffic_assignment']=check_assignment(text,access['normal_control_blocks'],after_connect=args.assignment_after_connect,
                                                              caller=HOST_CALLER if host_incoming else '5551234')
                from tools.npe3_raw_call_setup_check import check_traffic_channel
                report['traffic_channel']=check_traffic_channel(text,report['traffic_assignment']['start_frame'])
                early=not args.assignment_after_connect
                if host_incoming:
                    report['sip_call' if sip else 'host_call']=check_remote_party(text,first,False)
                elif early and args.end_call_at is not None:
                    # ALERTING, CONNECT and clearing all on FACCH, as on the 5110.
                    from tools.rom4_lab_registration_check import check_traffic_call
                    report['traffic_call']=check_traffic_call(text)
                elif args.end_call_at is not None:
                    from tools.npe3_raw_call_setup_check import check_traffic_clearing
                    report['traffic_clearing']=check_traffic_clearing(text,args.end_call_at)
            if args.impair_traffic:
                from tools.npe3_tch_impairment_check import check as check_impairment
                report['degraded_frames']=check_impairment(text)
                print('Native6210 degraded frames: PASS',report['degraded_frames'])
            # Early assignment acknowledges Call Confirmed itself; no standalone RR.
            if args.ack_call_control and not (args.traffic_assignment and not args.assignment_after_connect):
                from tools.npe3_raw_call_setup_check import check_call_rr
                report['call_rr']=check_call_rr(text,access['normal_control_blocks'])
            if args.reject_call:
                marker='npe3_native_physical: key=RightSoftkey'
                check_input_start(text,marker,args.input_at)
                if 'npe3_native_key: value=1a' not in text.split(marker,1)[1]:
                    raise ValueError('physical Right Softkey was not decoded after input')
                report['physical_reject_key_decoded']=True
                if args.ack_call_control and not any(
                        frame*60000/13000000>args.input_at
                        for frame in report['call_rr']['native_disconnect_frames']):
                    raise ValueError('no timed native DISCONNECT followed physical Reject')
            if args.answer_call:
                marker='npe3_native_physical: key=Send'
                check_input_start(text,marker,args.input_at)
                if 'npe3_native_key: value=0e' not in text.split(marker,1)[1]:
                    raise ValueError('physical Send was not decoded after input')
                report['physical_answer_key_decoded']=True
                if args.ack_call_control and args.sacch:
                    early_connect=args.traffic_assignment and not args.assignment_after_connect
                    if early_connect:
                        from tools.rom4_lab_registration_check import TCH_UPLINK
                        sources=[int(frame) for kind,frame,octets,exact in TCH_UPLINK.findall(text)
                                 if kind=='facch' and exact=='1' and octets[6:8]=='83' and int(octets[8:10],16)&0x3f==7]
                    else:
                        sources=report['call_setup']['native_connect_frames']
                    connects=[frame for frame in sources if frame*60000/13000000>args.input_at]
                    # LAPDm may repeat CONNECT on FACCH; every copy must follow Send.
                    if early_connect:connects=connects[:1] if len(connects)==len(sources) else []
                    if len(connects)!=1:
                        raise ValueError('missing unique timed CONNECT after physical Send')
                    report['native_answer_to_connect_qualified']=True
            if args.clear_rejected_call:
                from tools.npe3_raw_call_setup_check import check_call_clearing
                report['call_clearing']=check_call_clearing(text,access['normal_control_blocks'])
            print('Native6210 cell33: PASS native Paging Response from timed port bits; stable_camping=0')
        (run/'cell-power-experiment.json').write_text(json.dumps(report,indent=2)+'\n')
        print('Native6210 cell-power experiment captured; other radio/UI outcomes remain unqualified')
        return
    if args.scenario == 'phonebook':
        from PIL import Image
        from tools.run_noki6210_acceptance import check_phonebook
        card = storage / 'sim_card'
        before = card.read_bytes()
        cold, read_text = execute('cold', 'read', args.input_at + 7)
        check_input_start(text, '6210_phonebook_physical: action=names', args.input_at)
        check_input_start(read_text, '6210_phonebook_read_physical: action=names', args.input_at)
        with Image.open(cold / 'snap/6210_phonebook_read_contact.png') as frame:
            check_phonebook(text, read_text, before, frame)
        if before != card.read_bytes():
            raise ValueError('cold read changed retained SIM bytes')
        print('Native6210 phonebook: PASS bounded own uploads, physical save, cold readback')
    else:
        from PIL import Image
        from tools.run_noki6210_acceptance import check_frame
        if ('npe3_native_physical: key=Menu' not in text
                or 'npe3_native_key: value=19' not in text):
            raise ValueError('native 6210 physical Menu was not decoded')
        check_input_start(text, 'npe3_native_physical: key=Menu', args.input_at)
        with Image.open(first/'snap/npe3_after_menu.png') as frame:
            digest = expected_menu_digest(args.adc_source, args.capture_start,args.provision_records)
            check_frame(frame, digest, 'native 6210 Messages menu')
        print('Native6210 Menu: PASS bounded native boot and physical input')
    if args.radio:
        from tools.rom6_radio_census import census, find_output_source
        with (first / 'rom6_radio_writes.tsv').open('rb') as stream:
            report = census(text, stream)
        overlay = (first / 'rom6_radio_first_output.be16').read_bytes()
        report['own_output_writer'] = find_output_source(flash, overlay)
        report['fitted_clock_claim'] = False
        report['rf_acquisition_claim'] = False
        (run / 'radio-census.json').write_text(json.dumps(report, indent=2) + '\n')
        print(f"Native6210 radio census: PASS writes={report['write_records']} own_writer={report['own_output_writer']['mcu_offset']} acquisition_claim=0")
    if args.adc_source:
        from tools.rom6_adc_lab_check import check as check_adc
        from tools.rom6_adc_filter_check import check as check_filter, check_mixer
        from tools.rom6_adc_measure_check import check_rx_publications
        broadcast=args.adc_source=='fcch-sch-broadcast'
        bcch=args.adc_source in ('fcch-sch-bcch','fcch-sch-broadcast')
        report = check_adc(text, args.adc_source != 'silence', burst=True, sch=True, bcch=bcch,broadcast=broadcast)
        processing_program = (first / 'rom6_adc_processing_program.be16').read_bytes()
        report['native_filter'] = check_filter(text,
            processing_program, flash,
            (ROOT / 'roms/nsm3r6/nsm3_rom6_program.be16').read_bytes(), product='6210')
        report['native_mixer'] = check_mixer(text)
        report['native_rx'] = check_rx_publications(text)
        if args.capture_start == 'p09':
            from tools.npe3_sch_receive_check import check_compare_edges
            report['candidate_compare_edges'] = check_compare_edges(text)
            if args.adc_source == 'silence':
                if any(packet['type'] == 0x80 and packet['payload'].startswith('400000')
                       for packet in report['native_rx']['packets']):
                    raise ValueError('zero-source control unexpectedly published successful SCH')
                report['zero_source_no_successful_sch'] = True
        if args.adc_source != 'silence':
            from tools.rom6_adc_lab_check import check_active_burst_window
            from tools.npe3_sch_provenance_check import check as check_sch_provenance, check_capture_compare
            from tools.rom6_adc_detect_check import (check_finite_search_acceptance,
                check_finite_peak_accumulation, check_peak_clock)
            report['active_source_window'] = check_active_burst_window(text, sch=True, bcch=bcch,broadcast=broadcast)
            report['sch_sample_provenance'] = check_sch_provenance(text,
                receive_words=992 if args.capture_start == 'p09' else 960)
            if args.capture_start == 'immediate':
                report['capture_compare_hypotheses'] = check_capture_compare(text, report['sch_sample_provenance'])
            else:
                from tools.npe3_sch_receive_check import check as check_sch_result
                report['sch_result'] = check_sch_result(text, report['sch_sample_provenance'],
                    (first / 'npe3_terminal_program.be16').read_bytes(),
                    (first / 'npe3_terminal_data.be16').read_bytes(),
                    (ROOT / 'roms/nsm3r6/nsm3_rom6_program.be16').read_bytes(),
                    (ROOT / 'roms/nsm3r6/nsm3_rom6_data.be16').read_bytes(),
                    allow_reacquisition=broadcast)
            # The later receiver overlay replaces the search upload. Bind its
            # read-only trace to the snapshot taken at the first ADC read.
            report['finite_search'] = check_finite_search_acceptance(text, processing_program, flash, product='6210')
            report['finite_residual'] = check_finite_peak_accumulation(text, processing_program, flash, product='6210')
            report['peak_source_clock'] = check_peak_clock(text,
                index_bias=0 if args.capture_start == 'p09' else 1)
            if report['native_filter']['nonzero_output_words'] == 0:
                # Complete record processing changes acquisition chronology.
                # Qualify the empty initial prefix separately; only the later
                # fully source-correlated native SCH result can establish progress.
                sch=report.get('sch_result',{})
                if not (args.provision_records and sch.get('native_sch_crc_qualified') and
                        sch.get('complete_source_burst_observed')):
                    raise ValueError('coded raw source has not reached the qualified FIR output prefix')
                report['initial_filter_prefix_empty_before_qualified_sch']=True
        (run / 'adc-source.json').write_text(json.dumps(report, indent=2) + '\n')
        if not report['transport_fault_free']:
            raise ValueError('raw ADC transport fault; no decoder/acquisition qualification')
        if bcch:
            from tools.npe3_bcch_receive_check import check as check_bcch,check_broadcast
            journal=(first/'rom6_radio_writes.tsv').read_text()
            report['bcch_result']=(check_broadcast(text,journal,dynamic_frames=args.provision_records,
                                                  combined_ccch=args.raw_agch)
                                   if broadcast else check_bcch(text,journal))
            if broadcast:
                from tools.npe3_rach_transmit_check import check as check_access
                report['native_access']=check_access(text,(first/'rom6_radio_writes.tsv').read_text(),
                    require_windows=True,require_releases=bool(args.tx_release),allow_normal=args.provision_records)
                if args.raw_agch:
                    from tools.npe3_rf_config_check import check as check_rf_config,check_formatter
                    report['rf_configuration']=check_rf_config(text,
                        (first/'npe3_rf_config_prefix.be16').read_bytes(),flash,
                        (first/'rom6_radio_writes.tsv').read_text().splitlines())
                    report['rf_formatter']=check_formatter(text,processing_program,
                        (first/'npe3_rf_config_prefix.be16').read_bytes(),
                        (first/'rom6_radio_writes.tsv').read_text().splitlines())
                    from tools.rom6_receive_contract import check_npe3_stop_polls
                    report['capture_stop']=check_npe3_stop_polls(text,
                        (first/'rom6_radio_writes.tsv').read_bytes().splitlines(keepends=True),
                        (first/'npe3_terminal_program.be16').read_bytes(),flash,
                        (ROOT/'roms/nsm3r6/nsm3_rom6_program.be16').read_bytes())
                    from tools.npe3_rach_transmit_check import check_agch
                    report['raw_agch']=check_agch(text,allow_normal=args.provision_records)
                    from tools.npe3_dedicated_check import check as check_dedicated
                    report['dedicated_submission']=check_dedicated(text,allow_normal=args.provision_records)
                    if args.provision_records and report['native_access']['normal_control_blocks'][0]['octets']!=report['dedicated_submission']['lapdm']:
                        raise ValueError('native port xCCH differs from the MCU initial SABM')
                    if args.provision_records:
                        from tools.make_npe3_record_profile import assess_runtime
                        report['record_profile']=assess_runtime(text)
                        print('Native6210 synthetic records: PASS initial validators; complete_record_family='+
                              str(int(report['record_profile']['complete_record_family_qualified'])))
                        print(f"Native6210 port xCCH: PASS blocks={len(report['native_access']['normal_control_blocks'])}; exact convolution/FIRE; physical_transmission=0 registration=0")
                        from tools.npe3_raw_ua_check import check as check_ua
                        report['raw_ua']=check_ua(text,report['native_access']['normal_control_blocks'])
                        print('Native6210 raw UA: PASS native dedicated decode; registration=0')
                        from tools.npe3_raw_ua_check import check_location_update
                        report['raw_lu_accept']=check_location_update(text,report['native_access']['normal_control_blocks'])
                        from tools.sim_phonebook_check import ADN_LENGTH
                        card=(storage/'sim_card').read_bytes()
                        if len(card)<ADN_LENGTH+11:raise ValueError('missing complete retained SIM location record')
                        report['sim_location_after_lu']=card[ADN_LENGTH:ADN_LENGTH+11].hex()
                        if report['sim_location_after_lu']!='ffffffff00f1100001ff00':
                            raise ValueError('native MM did not persist updated test-cell EF_LOCI')
                        report['raw_lu_accept']['native_mm_acceptance_qualified']=True
                        print('Native6210 raw LU Accept: PASS native decode, timed uplink RR and updated SIM_LOCI='+report['sim_location_after_lu']+'; stable_camping=0')
                        from tools.npe3_raw_ua_check import check_release
                        report['raw_release']=check_release(text,report['native_access']['normal_control_blocks'])
                        print('Native6210 raw release: PASS RR Channel Release, native DISC/UA and MCU common RX; stable_camping=0')
                        from tools.npe3_raw_ua_check import check_paging_fill
                        addressed=None
                        if args.page_at is not None:
                            from tools.npe3_addressed_page_check import check as check_page,check_mcu_admission,check_rr_delivery,check_controller,check_controller_lifecycle,check_reentry_source,check_candidate_snapshot
                            report['addressed_page']=check_page(text,args.page_at)
                            report['paging_admission']=check_mcu_admission(text,report['addressed_page'])
                            report['paging_delivery']=check_rr_delivery(text,report['addressed_page'])
                            report['paging_controller']=check_controller(text,report['addressed_page'],flash)
                            report['paging_controller_lifecycle']=check_controller_lifecycle(text,report['addressed_page'],flash)
                            report['paging_reentry_source']=check_reentry_source(text,flash)
                            report['paging_candidate_snapshot']=check_candidate_snapshot(text,
                                (first/'npe3_candidate_result4.ram').read_bytes(),flash,
                                (first/'npe3_candidate_result2.ram').read_bytes())
                            addressed=bytes.fromhex(report['addressed_page']['octets'])
                            print(f"Native6210 addressed page: air_blocks={report['addressed_page']['observed_air_blocks']} native_decodes={report['addressed_page']['native_publications']}; stable_camping=0")
                        report['paging_fill']=check_paging_fill(text,report['raw_release']['common_configuration_time'],addressed_octets=addressed)
                        print(f"Native6210 PCH fill: PASS native_blocks={report['paging_fill']['blocks']} last_time={report['paging_fill']['last_time']:.9f}; stable_camping=0")
                        from tools.rom6_idle_contract import check as check_idle
                        report['idle_contract']=check_idle(text,(first/'npe3_terminal_program.be16').read_bytes(),
                            (ROOT/'roms/nsm3r6/nsm3_rom6_data.be16').read_bytes())
                        print(f"Native6210 idle contract: PASS adjustments={report['idle_contract']['frame_adjustments']} filtered_fill={report['idle_contract']['filtered_valid_fill']} scalar_commands={report['idle_contract']['scalar_commands']}; stable_camping=0")
                    print(f"Native6210 raw AGCH: PASS native_decodes={report['raw_agch']['responses']}; tuned_air_source=0 registration=0")
                    print('Native6210 assigned SDCCH: PASS MCU SABM/Location Updating submission; native_transmission=0 registration=0')
                elif 'npe3_raw_agch:' in text:
                    raise ValueError('no-reply control unexpectedly enabled raw AGCH')
                print(f"Native6210 access serialization: PASS attempts={report['native_access']['attempts']}; physical_release=0 registration=0")
            (run/'adc-source.json').write_text(json.dumps(report,indent=2)+'\n')
            print('Native6210 BCCH: PASS '+('complete SI set and MCU acquisition return' if broadcast else 'three raw SI3 blocks')+'; camping=0 registration=0')
        print('Native6210 ADC source: PASS independently checked raw prefix; acquisition_claim=0')
        if 'sch_result' in report:
            result = report['sch_result']
            print(f"Native6210 SCH: PASS FN={result['decoded_frame']} BSIC={result['decoded_bsic']} laboratory_capture=1 physical_claim=0 camping=0")


if __name__ == '__main__':
    try:
        main()
    except (OSError, ValueError, subprocess.SubprocessError) as error:
        raise SystemExit(f'Native6210 scout failed: {error}')
