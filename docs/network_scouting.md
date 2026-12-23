# GSM network and registration contract

This document defines the retained lower-radio model and its verified boundary.
The current checkpoint includes organic cell selection, Location Updating,
acceptance, SIM persistence, dedicated-channel release, return to serving-cell
monitoring, PCH fill, one bounded paging/Paging Response lifecycle, one
bounded mobile-terminated call lifecycle with physical Answer/End and
bidirectional GSM-FR, one persistently delivered ordinary mobile-terminated
SMS, plus a completely closed two-transaction port-addressed Nokia ringtone
delivery. Media coverage
includes FACCH substitution, degraded-frame handling, SACCH coexistence,
save-state replay and isolated physical microphone/playback paths.

## Ownership

- The SIM card supplies subscriber identity, location cache, preferred PLMN and
  service-provider files through SIMI/FIQ6.
- MCU tasks 10--17 own search policy, candidate selection, system-information
  parsing, RR/LAPDm, Mobility Management and operator-resource publication.
- `nokia_gsm_network_device` owns immutable standards-shaped GSM cell and MM
  data: ARFCN, signal level, BSIC, PLMN/LAC/cell identity, SI1--SI4, Immediate
  Assignment, Location Updating Accept, TCH/F Assignment Command and RR
  Channel Release.
- `nokia_gsm_session_device` recognizes the complete Layer-3 Location Updating
  Request and owns the per-handset MM progression from contention-resolution
  delivery through acknowledgement of Location Updating Accept and Channel
  Release. It queues typed downlink actions without owning LAPDm sequence
  numbers or Nokia scheduling.
- After registration it retains the organically supplied IMSI mobile identity.
  Named network-event fixtures may move the idle session through Paging
  Response into bounded RR release, explicit A5/0, or authenticated A5/1
  cipher-mode activation followed by a ciphered MM connection,
  deterministic MM Information, mobile-terminated call control or SAPI-3 SMS.
- `nokia_lapdm_link_device` owns the decoded dedicated-link boundary: SABM
  validation, contention-resolution identity, UA/DISC release and downlink
  I-frame sequence state. Its current organic coverage is the registration
  exchange on SAPI 0 plus independent SAPI-3 establishment and two-frame
  downlink segmentation for the SMS fixture. Wider supervisory/reassembly
  behavior remains a deliberate extension.
- `nokia_radio_peer_device` translates between that network and the recovered
  Nokia DSP/L1 packet protocol. Packets cross the DSPIF shared rings and FIQ0.
- `nokia_dsp_hle_device` owns only DSP bootstrap and service-transport timing;
  it forwards radio packets without owning radio phases or GSM payloads.
- No peer writes firmware RAM, posts an RTOS message, selects an MMI callback or
  renders content.

The validated 3210 product configuration enables one deterministic laboratory
cell. It remains explicitly an HLE test network, not a complete configurable
GSM system; a named negative fixture can disable it.

NHM-6 v4.50E independently exercises the candidate-window acquisition grammar:
its firmware publishes an eighty-entry type-`0x56` list whose first real
candidate is `0x0337`, accepts the correlated SCH/channel-change sequence and
parses the paced SI1--SI4 set. Physical completion of the fresh-PMM security,
time and date editors then leads to automatic CHANNEL REQUEST, Immediate
Assignment and Location Updating on the assigned SDCCH. The peer retains the
generic repeated assigned-uplink schedule used by this grammar.

That DCS candidate also exposed a generic network-fixture defect. SI1 formerly
used only the GSM-900 bitmap-0 Cell Channel Description, leaving an empty
allocation for ARFCN 823. The network now encodes a single non-GSM-900 carrier
with the TS 44.018 variable-bitmap format and includes the mandatory SI1 Rest
Octets byte whose band indicator identifies DCS 1800. NHM-6 receives the
resulting origin `0x0337` description organically.

`make verify-3330-radio-boundary` proved the corrected positive boundary
(retired 2026-12-10: the multi-cell peer no longer serves the stored carrier
823, so the 3330 now acquires the lab cell and the registration, paging and
reselection gates cover this path).
The peer preserves successive 51-frame BCCH multiframe numbers and completes
the in-progress eight-multiframe acquisition schedule before confirming the
first idle common-control activation. This lets the firmware's already queued
SI4 publication precede `CHANNEL_CHANGED_CNF`; NHM-6 then selects its `0x03ec`
node and organically emits type `0x46`. The former type-`0x57` path remains a
negative regression signature and still receives no fabricated reply.

The assigned-channel confirmation is independently product-evidenced.
NHM-6 handler `0x320be0` is instruction-identical to NHM-5's correlation
check: it masks body byte `+4` bit zero and compares it with byte `+2` of the
pending channel-change context. The organic NHM-6 SDCCH transition requires
one; zero reproducibly leaves the ROM transmitting only UI/fill frames. With
the correlated value, `make verify-3330-radio-registration` proves automatic
CHANNEL REQUEST, Immediate Assignment, LAPDm Location Updating Request and
Accept, both receive-sequence acknowledgements, EF_LOCI writes, release
deconfiguration and steady camp on ARFCN 823. No NHM-5 payload or firmware
state is injected.

`make verify-3330-radio-registration-preserved` reuses the first run's NVRAM
and proves that a cold boot issues the persisted LAI/TMSI form of Location
Updating, accepts it, preserves the already-current EF_LOCI status and returns
to camp. `make verify-3330-radio-registration-state` restores during the same
organic lifecycle and requires an identical replay after the save-state
boundary.

Cell suitability is a separate, typed laboratory-network policy rather than a
product branch. `make verify-3330-radio-unsuitable-cells` broadcasts two
standards-shaped negative cells: one sets CELL_BAR_ACCESS consistently in SI3
and SI4, and one advertises an RXLEV_ACCESS_MIN above the measured serving
level. NHM-6 parses both sets but remains on its own incomplete-cell path,
without automatic-access publication, CHANNEL REQUEST, Location Updating or
EF_LOCI writes.

NHM-2 v5.46E independently exposes a third acquisition grammar. Its autonomous
band-scan request receives one standards-shaped GSM-900 RSSI result; firmware
then organically publishes the ARFCN-1 candidate list consumed by the shared
candidate-window SCH/SI path. Its product contract declares assigned-channel
confirmation value one and no candidate-report repetition or inherited NHM-6
settle delay. Its external-service application separately declares the
firmware-acknowledged `0x41`/`0x42` sequences.

`make verify-3410-radio-registration-preserved` proves fresh-PMM and retained
LAI/TMSI Location Updating through EF_LOCI handling, RR release and steady
camp. `make verify-3410-radio-registration-state` restores before acquisition
and after SDCCH assignment while requiring byte-identical protocol records and
completion of registration. `make verify-3410-radio-unsuitable-cells` reuses
the generic barred and RXLEV_ACCESS_MIN cell profiles and adds a typed network
assignment profile whose Immediate Assignment deliberately echoes the wrong
random-access octet. The firmware rejects all three organically without
Location Updating or subscriber-state mutation.

NHM-2 paging requires no product branch. `make verify-3410-radio-paging`
continues from organic registration through no-identity PCH fill in the
IMSI-derived TS 45.002 group, one Paging Request Type 1, automatic CHANNEL
REQUEST, correlated Immediate Assignment, LAPDm Paging Response, bounded RR
release and return to fill. The preserved-PMM gate repeats the lifecycle after
the retained LAI/TMSI Location Updating form. Save/load gates cover the
pre-page interval and the assigned-SDCCH response exchange.

The generic paging-negative profiles also pass unchanged on NHM-2. A page in
another DRX group is not exposed at the decoded-PCH boundary; unmatched and
malformed identities produce no CHANNEL REQUEST or subscriber mutation; and a
barred cell cannot reach paging. These gates establish paging only. Ringing,
physical Answer/End and call teardown remain the separate promotion boundary
for Call control.

NHM-6 paging reuses the same network/session/LAPDm implementation proven by
NSE-8 and NHM-5. `make verify-3330-radio-paging` starts after organic
registration release, requires a no-identity fill in the IMSI-derived TS 45.002
paging group, transmits exactly one Paging Request Type 1 for the registered
identity, and observes the firmware's CHANNEL REQUEST, Immediate Assignment,
Paging Response, release acknowledgement and return to PCH fill. The preserved
cold-boot gate repeats the transaction after the LAI/TMSI-form Location
Updating request. Two save-state gates replay identically immediately before
page delivery and during the assigned-SDCCH exchange.

The paging pass added no NHM-6 behavior branch. The post-registration PCH-fill
latch, paging-group calculation, on-air/monitored DRX distinction, page
construction and negative profiles are generic network or radio contracts.
NHM-5 and NHM-6 continue to differ only through their existing typed acquisition
and channel-confirmation contracts. `make verify-3330-radio-paging-negatives`
proves that a page sent in another DRX group is not exposed at the handset's
decoded-PCH boundary, and that a valid page for another IMSI or an invalid
Mobile Identity LV cannot trigger RR access. A barred cell cannot reach paging
at all.
The 5210 negative gate independently exercises the same three paging profiles
after NSM-5 registration, confirming that the rejection behavior is shared
network/session logic rather than an NHM-5/NHM-6 artifact.

The subsequent cleanup made that distinction structural: the radio peer asks
for explicitly named monitored or transmitted schedules, and derives page
visibility by comparing the two network-computed groups. Acceptance tooling
extracts the subscriber identity from the organic Location Updating Request and
derives its group rather than embedding the laboratory IMSI or frame offset.
The historical `nhm5_terminal_control` phase name is now the neutral
`candidate_terminal_control`; it belongs to the candidate-window acquisition
strategy used by both NHM-5 and NHM-6.

## Verified sequence

`make verify-radio-camp` proved serving-cell acquisition until its retirement
(2026-12-10; see structural_regression.md). The stronger
`make verify-radio-registration` for NSE-8 and
`make verify-3310-radio-registration` for NHM-5 prove the following ordered
firmware-owned sequence:

```text
SEARCH_LIST (0x1a)
  -> ALL_RSSI_RESULTS (0x8b)
  -> firmware publishes usable ARFCN-1 candidate 0x0447
  -> SCH RECEIVED_BLOCK (0x80, channel 0x40)
  -> CHANNEL_CONFIGURE (0x02)
  -> NO_PSW_LEFT (0x8f) -> CHANNEL_CHANGED_CNF (0x89)
  -> IDLE_RA (0x0c)
  -> task-11 acquisition action 1
  -> paced BCCH SI1, SI2, SI3 and SI4
  -> random access and Immediate Assignment to SDCCH
  -> assigned-channel CHANNEL_CHANGED_CNF
  -> LAPDm SABM carrying GSM MM Location Updating Request
  -> contention-resolution UA echo
  -> GSM MM Location Updating Accept
  -> dedicated-channel BLOCK_REQUEST
  -> handset LAPDm SAPI-0 RR acknowledging N(R)=1
  -> RR Channel Release
  -> dedicated-channel BLOCK_REQUEST
  -> handset LAPDm SAPI-0 RR acknowledging N(R)=2
  -> EF_LOCI update through the SIM T=0 path
  -> channel-0x60 deconfiguration
  -> return to paced serving-cell BCCH
  -> no-identity PCH fill on common channel 0x60
```

The verifier requires exactly one Location Updating Request and at least four
serving BCCH blocks after release. This excludes a registration retry loop.
Parser result `0x48`, the card-side `UPDATE BINARY`, and the channel-release
transaction prove acceptance at three independent subsystem boundaries.

`make verify-radio-paging` selects a named external network-event fixture and
continues:

```text
no-identity PCH fill
  -> one IMSI Paging Request Type 1 requesting SDCCH
  -> organic CHANNEL REQUEST and correlated Immediate Assignment
  -> assigned-channel configuration
  -> LAPDm SABM carrying RR Paging Response
  -> contention-resolution UA echo
  -> bounded RR Channel Release and handset N(R)=1 acknowledgement
  -> physical deconfiguration
  -> return to no-identity PCH fill
```

The page is emitted exactly once. No call or SMS result is synthesized.

`make verify-radio-incoming-call` selects the call fixture instead. After the
same organic Paging Response and contention-resolution UA, the network sends
an acknowledgement-gated SC=0 Cipher Mode Command, then time-only MM
Information, and waits for each LAPDm acknowledgement before SETUP.
The v6.00 firmware then organically sends MM STATUS, Call Confirmed and
Alerting. The network assigns TCH/F timeslot 1 on ARFCN 1 with GSM full-rate
speech mode. The ROM publishes Nokia `CHANNEL_CONFIGURE` for channel `0xc1`,
accepts its correlated `CHANNEL_CHANGED_CNF`, establishes the new FACCH link
with an empty SABM/UA exchange and sends RR Assignment Complete. The default
erased-identity UI then disconnects; Release Complete, LAPDm DISC/UA, physical
deconfiguration and return to PCH fill are all organic. This proves TCH/F
control, not answered speech or codec data.

`make verify-radio-incoming-call-answered` uses a separate named fixture with
the generated erased-identity security verifier. Physical `12345` input lets
the ROM leave its security editor; the already queued page is then processed
organically. The input harness observes only the mapped PUP buzzer gate before
pressing physical Answer. The ROM stops the ringtone, emits CC Connect, accepts
Connect Acknowledge and remains on TCH/F. The independently recovered
command-`0x08` lifecycle and product PCM profile then gate the generic speech
pipeline; neither the call-control state nor empty packet-ring polls start
media by themselves.

`make verify-radio-incoming-call-lifecycle` presses the context-sensitive Navi
key again after the stable answered interval. The resulting Disconnect,
network Release, Release Complete and release channel change are organic.
Across that sequence the firmware-owned DSP desired word moves from idle
`0x0002` to answered `0x060b`, post-release `0x040a`, and back to idle
`0x0002`. The media gates carry GSM-FR through channel coding, interleaving,
burst transport, FACCH substitution, degraded-frame handling and SACCH
reservation before this organic teardown. The physical gate admits host audio
only through the configured MIC2/EAR board endpoints. Exact COBBA mux/gain
semantics and the individual command-bit meanings remain unassigned.

`make verify-3330-radio-incoming-call-lifecycle` applies the same standards-
level network/session path to NHM-6 without borrowing NHM-5 packet grammar.
After a validated fresh-PMM provisioning run, a preserved-PMM cold boot clears
the firmware security and unbacked clock editors with physical keys, waits on
the read-only CC Alerting publication, and uses ordinary Navi matrix presses
for Answer and End. The firmware emits Connect, Disconnect and Release
Complete, the radio uses NHM-6's `0x14` release transaction, and the DSP
independently publishes `0x860b` then `0x840a`.

The lifecycle now also requires sustained bidirectional GSM-FR across NHM-6's
own COBBA-GJP PCM declaration. `make verify-3330-radio-media-resilience`
repeats the preserved-PMM call with independent uplink/downlink burst
impairments and an active-call save/load replay. It requires exact replay of
the digital speech records, handset and network concealment, FACCH stealing in
both directions, four-phase SACCH/TF reservation, subsequent good-frame
recovery, physical End and clean PCH return.

Nokia's combined NHM-2/5/6 repair guide independently assigns NHM-6 the
common N100 microphone chain through `L402/C120` and receiver chain through
`R119/R120`; the matching COBBA schematic identifies MIC2 and EAR endpoints.
`make verify-3330-radio-physical-duplex` and
`make verify-3330-radio-outgoing-physical-duplex` provision the ordinary PMM,
cold-boot it, and then prove isolated host microphone and receiver audio in
both call directions. Pulse-paced execution organically selects channel-change
prefixes `04 00`/`04 00 00 00` where the unthrottled lifecycle selects
`04 12`/`04 12 02 00`; the complete descriptors and peer-consumed channel ID
remain invariant, and the checker accepts only those two observed forms.
Analogue gains remain neutral rather than guessed.

`make verify-3410-radio-incoming-call-lifecycle` applies the same standards-
level session and LAPDm owners to NHM-2 while retaining its packet grammar and
ordering. With the virgin-PMM editor dismissed before paging, NHM-2 publishes
one Call Confirmed and completes one RR assignment. Firmware then drives the MAD2 buzzer, physical Send
produces Connect, and physical End produces Disconnect. NHM-2 confirms its
independently observed `0x14` release transaction and returns to PCH.

The same run independently observes command-`0x08` values `0x060b` and
`0x040a`, sustains bidirectional GSM-FR across its typed 1 MHz/8 kHz
COBBA-GJP link, and carries non-silent downlink PCM. NHM-2 removes the active
TCH before its later `0x040a` publication, so the generic media gate accepts
channel-owned shutdown only after physical End and before route clearing.
This ordering does not weaken the requirement that both release boundaries
occur. Nokia's combined NHM-2/5/6 level-3/4 repair guide assigns the common
N100 microphone chain through `L402/C120` and receiver chain through
`R119/R120`; the matching COBBA schematic identifies the endpoints as
MIC2P/MIC2N and EARP/EARN. `make verify-3410-radio-physical-duplex` proves
isolated host microphone and receiver audio through those routes during the
incoming lifecycle. `make verify-3410-radio-outgoing-physical-duplex` repeats
the proof after physical dialling and Send. Gains remain neutral rather than
being inherited from another product.

`make verify-radio-outgoing-call-lifecycle` proves the complementary mobile-
originated path from physical number entry. The handset issues its own random
access and an SDCCH SABM carrying CM Service Request; the generic session
accepts only the mobile-originating-call service type with a bounded Classmark
and Mobile Identity. After acknowledgement-gated CM Service Accept, firmware
emits SETUP containing its speech bearer and the physically entered called
number `5551234`. The network preserves firmware's transaction identifier
through Call Proceeding, one TCH/F Assignment, Alerting and Connect. Firmware
then sends Assignment Complete and Connect Acknowledge, carries bidirectional
GSM-FR, and physical End produces Disconnect, Release/Release Complete where
the product publishes it, RR release, route clearing and a newly observed PCH
fill. The post-release PCH marker deliberately clears the prior idle-fill
cache, preventing a later page from bypassing the restored paging cadence.

The corresponding NHM-5, NHM-6 and NHM-2 targets reuse only that standards-
level lifecycle. They retain their independent Nokia radio grammar, traffic
release transactions, speech-control contracts and PCM profiles. NHM-6 runs
from preserved PMM; NHM-2 uses physical Send/End and its evidenced release
tail, which does not publish the same CC Release Complete sequence as the
other products. Each gate sustains at least 250 encoded and 244 decoded
non-silent frames. `make verify-radio-outgoing-call-state` additionally
replays an active NSE-8 call exactly through save/load before physical End.

The NSE-8 outcome gates separate deterministic network policy from the
firmware-owned request and CC/RR lifecycle. A valid SETUP creates one saved,
monotonic request identifier and retains the decoded digits. `busy` returns
Disconnect with GSM cause 17 before any TCH assignment, then accepts the
handset Release and supplies Release Complete. `no-answer` performs the single
assignment and Alerting but never sends Connect; physical End still closes CC,
RR and the speech route, including across an alerting save/load roundtrip.
`service-reject` sends CM Service Reject before SETUP and releases the SDCCH,
so it creates neither a call request nor traffic/media state. These are
standards-level laboratory outcomes, not an asynchronous host-call backend.
`make verify-radio-outgoing-call-delayed-decision-state` additionally holds the
post-SETUP session after Call Proceeding, crosses save/load, and accepts a
decision three emulated seconds after the saved request was created. The
decision is correlated by request ID, accepted once, queued as an ordinary
session downlink and transported by the existing LAPDm scheduler. Stale,
duplicate and MM-service-reject values fail the public post-SETUP submission
contract. This establishes the scheduler/save-state seam for a future host
adapter without making host wall-clock time part of GSM behavior.

A queued session downlink remains pending until LAPDm acknowledges it. The
radio scheduler must preserve the handset's uplink opportunity while that
SAPI has an outstanding I frame or SABM, rather than promoting the same
message again. Retransmission belongs to LAPDm's T200/N200 lifecycle, not to
the host-policy polling cadence.

The optional host binding is `nokia_gsm_call_adapter_device`, enabled
independently of the laboratory fallback. With MAME's HTTP server enabled it
registers `/nokia/dct3/calls` and publishes one text WebSocket event:
`{"type":"outgoing_call","request_id":1,"epoch":1,"digits":"5551234"}`. A host may
return `outgoing_call_decision` with the same ID and `connect`, `busy` or
`no_answer`; every inbound event must echo the current epoch. The HTTP thread
validates a maximum 256-byte JSON message and
places it in a bounded 16-entry queue; only a device timer on the emulation
thread calls the session submission interface. MM service rejection is
deliberately absent because it precedes the post-SETUP host request.

The adapter publishes `outgoing_call_state` phase `ended` only after the
firmware-owned CC/RR release has returned the generic session to idle. This
lets an external endpoint distinguish physical End from media starvation; the
endpoint does not infer handset state from host time. The standalone
`tools/dct3_call_bridge.py` reference endpoint answers an organic request and
loops valid GSM-FR frames without owning MAME's process or radio clock. Its
operator contract is documented in `external_call_bridge.md`.

After a decision has been accepted, the host may submit
`{"type":"outgoing_call_terminate","request_id":1,"epoch":1,"cause":16}`. Cause is
optional and defaults to GSM normal clearing (`0x10`); zero and values outside
the seven-bit GSM cause domain are rejected. The session saves the accepted
termination identity and cause. If it arrives while assignment or connection
is still progressing, it remains pending until the ordinary firmware-owned
Alerting or connected boundary, then enters the same network Disconnect,
handset Release, network Release Complete and RR release path used by other
network-originated clears. It cannot terminate an incoming call, a request
before its post-SETUP decision, a different request or a call already being
cleared.

`make verify-radio-outgoing-call-host-adapter` runs both sides over loopback.
It rejects malformed JSON, a stale request ID and an unsupported MM decision,
accepts one matching busy decision, rejects its duplicate, sends the ordinary
cause-17 Disconnect and returns through CC/RR to PCH. No fallback decision may
appear while host mode is selected.

`make verify-radio-outgoing-call-host-termination` proves connected remote
clearing after handset Connect Acknowledge, including save/load after
termination acceptance but before the connected boundary. The replay consumes
the saved event again at the same emulated timestamp and repeats the same
standards-shaped clearing; no host event is resent.
`make verify-radio-outgoing-call-host-alerting-termination` independently
proves remote clearing while the call remains at network Alerting. Each live
gate sends a wrong request ID, one matching event and its duplicate, and
requires exactly one accepted and consumed cause-16 termination followed by a
fresh PCH fill.

Connected host media uses the conventional 33-octet GSM 06.10 full-rate frame
at the network side of the air interface. The emulator publishes
`outgoing_call_media_uplink` with request ID, monotonically increasing
sequence, saved `emulation_time_us`, good/BFI status and 66 lowercase
hexadecimal digits. A host returns
`outgoing_call_media_downlink` with the matching request ID, its own contiguous
sequence starting at zero, `source_time_us` copied or assigned by the host, and
the same 33-octet representation. Timestamps are correlation metadata only:
they never schedule a burst or change the independent 20 ms air clock. These frames
are downstream of independent TCH/F burst reception and upstream of downlink
channel coding, diagonal interleaving, normal-burst packing and FACCH
substitution. They do not enter COBBA PCM, DSP speech control or UI state
directly.

The emulation-owned uplink and downlink queues each hold eight frames and are
included in save states. Uplink backpressure drops the newest frame and counts
an overrun; a full downlink queue rejects the input without advancing its
expected sequence, allowing retry. Missing host downlink produces an encoded
silence frame and counts an underrun, keeping the 20 ms air clock independent
of host scheduling. FACCH/BFI uplink opportunities are published with
`good=false`. Ending or changing the correlated call clears both queues and
sequence spaces, so late media cannot enter a later call.

`make verify-radio-outgoing-call-host-media` returns 200 organically decoded
uplink frames over the live WebSocket, requires all 200 downlink frames to be
accepted contiguously, transports them through downlink TCH/F and then clears
the call remotely. Its current source is handset silence; it proves the
encoded-media transport boundary, sequencing and teardown, not non-silent
host audio. `make verify-radio-outgoing-call-host-physical-media` supplies the
separate non-silent proof: an isolated physical microphone source crosses the
handset PCM and uplink air path, 200 decoded GSM-FR frames are echoed through
the typed host boundary, and the returned frames cross downlink TCH/F and the
physical playback endpoint. GSM-FR is a lossy speech codec, so this gate
requires sustained correlated non-silent playback rather than reusing the
synthetic network source's pure-tone spectral oracle.

Every adapter message also carries a transport `epoch`. Ordinary disconnect
and reconnect retains the epoch and republishes the current outgoing request,
followed by connected state when applicable. Sockets, HTTP-thread queues and
callbacks are not serialized. Loading a state discards queued external input,
advances the non-serialized epoch and republishes the restored request/state.
Connected state includes `media_uplink_sequence` and
`media_downlink_sequence`: the first queued uplink frame that will be
published and the next downlink frame the emulator will accept. These are
emulator-owned saved cursors, so a post-restore host does not infer continuity
from transport history.
Messages from the prior epoch are rejected before reaching the session or
voice peer. `make verify-radio-outgoing-call-host-reconnect` proves
pre-decision and in-traffic reconnect, in-traffic save/load, epoch advancement,
stale-epoch rejection and ordinary clearing under the restored epoch.
`make verify-radio-outgoing-call-host-two-calls` additionally proves that
request, decision and release state cannot leak across sequential calls: the
second organic SETUP receives a new ID only after the first returns to PCH,
an old-ID decision is rejected, and the second call has its own complete
CC/RR teardown. `make verify-radio-a5-1-host-two-calls` additionally requires
each call to activate and clear its own A5/1 dedicated-channel context.

`make verify-radio-outgoing-call-host-hostile` holds execution to realtime so
the client is connected before firmware SETUP. Malformed JSON and an
unsupported event are ignored, all validly shaped pre-SETUP terminations are
rejected by the generic session, and a burst beyond the aggregate 16-event
callback bound produces an explicit overflow count without CC, RR, radio or
subscriber mutation. The subsequent organic request still accepts its own
correlated busy decision and clears normally.

`make verify-radio-outgoing-call-host-local-end` completes physical handset
Disconnect, network Release, RR release and PCH before submitting stale
termination and media; both are rejected without a network-originated
Disconnect. `make verify-radio-outgoing-call-host-alerting-reconnect`
republishes the request and Alerting snapshot under the unchanged epoch before
a fresh remote clear.

`make verify-radio-outgoing-call-host-media-restore` rejects an old-epoch
media frame after save/load, then accepts 80 frames contiguously from the
restored cursor. `make verify-radio-outgoing-call-host-release-restore`
snapshots after the generic session has acknowledged network Disconnect and
entered `awaiting_handset_release`. A saved diagnostic output exposes only
that predicate to the harness; reference and restored CC/RR tails must match
exactly and both return to PCH.
`make verify-radio-a5-1-host-release-restore` runs the same invariant after
organic authentication and A5/1 activation while retaining the socket-free
save image.

`make verify-radio-incoming-sms` selects the ordinary-text fixture. It reuses
the same page, SC=0 cipher-control and unciphered MM entrance, establishes
LAPDm SAPI 3 exactly
once, and delivers a standards-shaped SMS-DELIVER for `hello` in two I frames.
The firmware acknowledges SAPI 3, selects `EF_SMS`, writes a complete 176-byte
record through SIMI/FIQ6, and card NVRAM contains the exact unread record.
That independently proves transport acceptance, firmware SMS parsing and
persistent delivery. The handset then emits CP-ACK and correlated RP-ACK,
the network returns CP-ACK, LAPDm/RR release completes and the firmware
publishes `1 message received`. Physical read, erase/cancel, preserved cold
boot, save-state, malformed/duplicate, capacity and two-message isolation are
gated separately and normalized in `ordinary_sms.md`.

`make verify-radio-incoming-smart-message` substitutes a Nokia ringtone TPDU
above that same transport. The codec builds a complete 251-byte RTPL tone as
two 128-byte-capacity parts with shared concatenation reference `7a`. The
first part carries TP-UDHI, 8-bit DCS `f5`, the 16-bit application-port UDH for
destination `1581`, and concatenation IE `00 03 7a 02 01`. It crosses SAPI 3
as eight 20-byte I frames plus an 11-byte tail; every frame waits for its
matching handset N(R), including sequence wrap. Firmware then emits CP-ACK and
a five-byte CP-DATA/RP-ACK (`89 01 02 02 40`). The network answers CP-ACK,
acknowledges that I frame, releases RR and returns to PCH before admitting
part 2 through a fresh page, SDCCH and SAPI-3 sequence. Part 2 uses independent
RP reference `41`, completes the same closing exchange and returns to steady
PCH. Exactly two pages are permitted. Firmware does not issue an `EF_SMS`
update and record 1 remains free, so transport completion does not claim
SIM storage. Application-layer gates now continue beyond that transport
boundary. On NSE-8 v6.00, part 1 closes silently and survives the intervening
RR release in firmware RAM. A matched part 2 produces the firmware-rendered
`1 Ringing tone received` screen; changing only its concatenation reference or
declared total suppresses that transition. Reversing the arrival order remains
silent until both sequence numbers exist and then succeeds. Wrong destination
port and a missing successor neither enter the ringtone service nor alter
`EF_SMS`. Flash and EEPROM are bit-identical to the ordinary-SMS control, while
the ordinary control alone changes its SIM record, excluding host-side,
flash-, PMM- and SIM-owned reassembly for this run.

A three-delivery contamination control closes an incomplete reference-`7a`
part 1, then sends a complete reference-`7b` pair. Neither the stale part nor
the fresh pair's first part causes completion; exactly one notification follows
the fresh sequence-2 part. Firmware therefore keys retained state by the
concatenation tuple rather than letting a stale payload satisfy the next
transaction.

`make verify-radio-smart-message-application` physically clears the security
editor, selects Options and Play, requires the firmware's named
`Playing tone / Test for bhiram / Quit` frame and a long note-varying PUP
sequence. A commandless but correctly ported and concatenated control still
reaches the ringtone notification and untitled Playing-tone frame, but emits no
playback sequence. Port dispatch therefore precedes RTPL validation; actual
acceptance is proved at the Play/parser boundary, not by the arrival buzzer.
The observed stream remains playable when its final zero is replaced, so a
terminal zero is not a required predicate for this bounded v6.00 parser path.
Likewise, two independently closed SMS transactions both labelled sequence 1
produce a named, playable tone from the duplicated bytes. This is an observed
NSE-8 application behavior, not a duplicate LAPDm retransmission: Layer 2
duplicates remain idempotent. The acceptance gate records the quirk instead of
inventing host-side sequence rejection. The separately referenced
stale-then-valid case proves it does not contaminate another tuple.
The malformed-envelope suite separately preserves missing, mismatched,
out-of-order, duplicate, wrong-port, truncated-UDH and stale-then-valid
outcomes without normalizing them into one generic rejection.

NHM-2 v5.46E independently renders `Ringing tone received`, and physical
Options/Playback produces the same note-varying payload through its own UI and
PUP path. NHM-5 v6.39 independently reaches its localized receive menu and
plays the tone. Preserved-PMM NHM-6 produces its distinct completion tone and
its physical Options -> Save path selects and confirms a PMM-backed user slot.
An ordinary cold process then lists `Test for Dhiram` at Tones 5-4-1 and
Options -> Play replays the reconstructed note stream through PUP. The gate
compares a no-save reference and confines durable changes to NHM-6's
product-management flash region while requiring SIM and EEPROM equality with
the no-save reference. Fresh provisioning completes the setup editors
physically. Cold receipt and playback retain RTC/date, enter the phone code
and acknowledge Code accepted before opening Menu; replaying first-boot
time/date digits into the settled UI is not a valid cold fixture. This lifecycle is gated by
`make verify-3330-radio-smart-message-persistence`.

The NSE-8 persistence continuation is now independently gated by `make
verify-radio-smart-message-persistence`. Physical Options → Save immediately
uses the RTPL-carried title, emits `Ringing tone saved`, and stores the command
stream plus `Test for Dhiram` in the fitted 24C128 at product-local range
`0x0b24..0x0c5f`. It does not touch flash or SIM. After a preserved-NVRAM cold
boot, physical Menu 9-2 and the short reverse list path render
`9-2-39 Test for Dhiram` and automatically drive a varied PUP melody, proving
ordinary listing and payload-correlated playback rather than byte retention
alone. Options → Discard is terminal and promptless on this ROM; it returns to
idle with that EEPROM slot still erased. There is consequently no NSE-8
received-tone name-entry or Save/Discard confirmation state to emulate.
`make verify-radio-smart-message-persistence-state` restores immediately before
the promptless Save action and after completion; both paths produce one exact
EEPROM object and the ordinary terminal screen without duplication.
`make verify-radio-smart-message-persistence-negatives` proves that physical C
from Options retains no object and that a second organically transported Save
of the same title after cold boot replaces the one received-tone slot without
creating a second title or list entry. These are observed NSE-8 policies, not a
generic queue or filename policy.

NHM-2 does not inherit that menu or storage contract. Its independently gated
physical Save path renders three `(empty)` locations, waits for a selection,
asks `Replace tone? (empty)`, and only then emits `Ringing tone saved`.
Comparison with a delivered-but-unsaved run attributes the resulting changes
to the PMM-backed part of NHM-2's flash; EEPROM and SIM remain unchanged.
After preserved-NVRAM cold boot, the ordinary Profiles → General → Personalise
→ Ringing tone path lists `Test for Dhiram` at option 36 and replays varied PUP
notes. This is gated by
`make verify-3410-radio-smart-message-persistence`.

NHM-5 independently uses its localized three-position chooser and writes only
its own PMM-backed flash. Preserved-NVRAM boot exposes the retained entry
through Menu 5 → Ringing tone and selecting it drives sustained DSP audio.
That comparison is gated by
`make verify-3310-radio-smart-message-persistence`, but it is deliberately not
called payload-pitch-correlated. The MCU repeatedly publishes oscillator word
`0x0e10` through the independently recovered ROM4 mailbox, which the typed DSP
HLE correctly renders as 900 Hz. The saved payload's pitch sequence is therefore
DSP-owned and absent from the MCU-visible trace, rather than a driver-side fixed
frequency. The durable object, menu grammar and audio limitation are recorded
without borrowing NHM-2 or NSE-8 semantics.

The CP parser derives both its expected CP transaction and RP reference from
the CP-DATA actually queued. Wrong references, malformed lengths and trailing
bytes cannot advance the session, and a terminal RP response is accepted only
after CP-ACK. Duplicate or late responses are inert once the saved transaction
phase moves forward. RP-ERROR receives its required network CP-ACK and clean
release but does not admit a queued successor. Multipart capacity is bounded
at three parts and invalid part indices produce no payload. No artificial
CP/RP timeout is installed: Layer 2 owns retransmission, while network expiry
remains a future policy requiring an evidenced timer. `make
verify-radio-incoming-smart-message-state` restores before the first close,
while the successor is queued and during the second close, comparing the
reference and restored LAPDm/radio records exactly. `make
verify-radio-smart-message-application-state` additionally restores after part
1 has closed and in the short post-part-2/pre-notification interval; the
firmware-owned retained segment and pending dispatch survive in ordinary
emulated RAM and still produce exactly one matched completion transition.
The same target restores after named playback acceptance and after commandless
rejection; both retain their exact UI and playback/no-playback outcome. There
is no separately observable interval inside the parser call itself, so no
synthetic parser state is serialized.

Ordinary text uses the same generic CP/RP phase ownership but a distinct
application outcome. Its network ingress validator rejects malformed OA/DCS/
UDL envelopes before paging; a terminally consumed RP reference cannot enqueue
a duplicate handset delivery. Ten normal firmware transactions fill all ten
SIM records, while the eleventh produces handset RP-ERROR cause `16` and still
closes through network CP-ACK and RR release. See `ordinary_sms.md` for the
authoritative lifecycle and product matrix.

The laboratory cell is GSM 900 ARFCN 1, BSIC `0x12`, reserved test PLMN
001-01, LAC 1 and cell ID 1. The SIM IMSI and preferred-PLMN file use the same
home PLMN. A reserved PLMN avoids coupling the network model to handset-specific
EEPROM network-lock provisioning.

## Operator presentation

Task 11 passes live record `00 f1 10 01` to resource `0x5031` and posts event
`0x1399`; the peer never supplies a display string. The SIM advertises GSM
11.11 service 17, and firmware selects and reads its standards-shaped `EF_SPN`,
but v6.00's idle resource retains its PLMN lookup result. Reserved 001-01 has no
ROM operator-name entry, so firmware renders numeric operator `01`.

`make verify-radio-operator` runs the unobscured provisioned lifecycle, applies
the full registration trace checker, and verifies the stable 12x7 operator
glyph crop. A trial with ROM-known PLMN 234-15 reached Location Updating but
activated the synthetic EEPROM's unmodeled network-lock policy and displayed
`SIM card not accepted`; that identity was not retained.

## Nokia DSP/L1 packet contracts

| Direction/type | Recovered role | Contract used here |
| --- | --- | --- |
| MCU `0x1a` | SEARCH_LIST | four-byte control plus 512-bit ARFCN set |
| RX `0x8b` | ALL_RSSI_RESULTS | header plus forty `(ARFCN, flags, signed RSSI)` records |
| RX `0x80` | RECEIVED_BLOCK | channel, BSIC/error, frame number, ARFCN and 24-byte L2 block |
| RX `0x83` | serving-channel level | correlated RSSI between paced BCCH blocks |
| RX `0x84` | RA_INFO | timing input used by the access controller |
| RX `0x87` | NO_BCCH_LEFT | finite search terminal only when no usable cell remains |
| RX `0x89` | CHANNEL_CHANGED_CNF | response to an organic channel-configure request; NHM-5 correlates body bit 0 with its pending context: assigned SDCCH requires one and release requires zero |
| RX `0x8c` | DOWNLINK_SIGNALLING_FAIL | bodyless DSP indication after the TS 45.008 paging-block failure counter reaches zero; it is not an IDLE_RA acknowledgement |
| RX `0x8f` | NO_PSW_LEFT | closes the initial power-scan work list |
| MCU `0x0c` | IDLE_RA/random access | form 0 carries the CHANNEL REQUEST octet |
| MCU `0x1b` | SEND_BLOCK | two-byte DSP channel header followed by LAPDm; TCH/F FACCH uses active selector `0xb0` and empty polling reports `0xf0` |
| MCU `0x02` | CHANNEL_CONFIGURE | establishes or releases the recovered logical channel; accepted TCH/F configuration exposes channel code `0xc1` |

RSSI results report two -109 dBm baselines followed by ARFCN 1 at -60 dBm.
This multistage form is used by the 3210 alone. Its firmware needs the repeated
scans: reporting -60 dBm from the first one still ends in DEACTIVATE and a
back-off, and no candidate is chosen. The 3210 posts its second SEARCH_LIST and
the DEACTIVATE from different tasks about 10 ms apart, in either order depending
on SIM traffic. The peer therefore answers that SEARCH_LIST as a scan whichever
arrives first; treating it as a second terminal report lost one scan and delayed
registration from about 15 to 26 seconds.
Firmware reconciles the request table, applies its -108 dBm threshold and
constructs the usable candidate itself. SI blocks are paced at a 51-frame
multiframe cadence rather than queued behind one interrupt edge.

The channel-access model preserves request correlation. Random access produces
an Immediate Assignment only after the firmware requests it. A SABM with an
information field receives a UA echo of that exact field. The session parses
the resulting Location Updating Request before selecting a standards-shaped Accept;
it does not post the firmware's internal MM result. The link records the
Accept's next receive sequence, requests another dedicated uplink block and
accepts only the handset's matching SAPI-0 RR acknowledgement before the peer
queues Channel Release. The link then requires the handset's second SAPI-0 RR,
acknowledging N(R)=2, before physical teardown. A focused registration
extra-uplink probe after that acknowledgement returned only the firmware's
ordinary `01 03 01` UI/fill frame, so the SDCCH registration path still does
not invent DISC. Empty assigned-SDCCH uplinks retain the real multiframe
cadence: a decoded downlink fill opportunity alternates with the next uplink
`BLOCK_REQUEST`. This lets asynchronous upper-layer work, including SIM
authentication, publish an organic response without stopping the DSP schedule
or fabricating a Layer-3 message. In contrast, the assigned
TCH/F call organically exposes an
empty new-link SABM, Assignment Complete and a final DISC. The peer returns
standards-shaped UA frames only for those observed transactions, then confirms
the ROM's own deconfiguration request.

NHM-5 v6.39 independently checks the `CHANNEL_CHANGED_CNF` body before arming
its assigned-channel link. Handler `0x2c4c28` compares payload bit 0 with byte 2
of the pending channel-change context, which is one for the successful SDCCH
transition. An NSE-8-compatible all-zero body is therefore not a generic
success response: NHM-5 discards it and continues returning UI/fill frames.
The product-typed peer supplies value one, after which the ROM itself exposes
the same standards-shaped Location Updating lifecycle and updates `EF_LOCI`.
The later release context is independently `0x0409/01/00`, and the reproduced
confirmation carries zero. The ROM recognizes `0x0409` before comparing the
body bit and takes a dedicated release-completion branch for either value;
zero is therefore observed rather than proved mandatory. A fixed
“success=one” interpretation is still invalid for the assigned-channel
transaction, whose non-`0x0409` context does perform the correlation.

After registration, channel `0x50` continues to carry BCCH while channel
`0x60` carries the decoded PCH/AGCH blocks already associated with the
firmware's common-control configuration. The session derives the two-multiframe
paging phase and one of the nine CCCH block offsets from the registered IMSI
under the cell's `BS_PA_MFRMS=2` configuration. Ordinary idle blocks contain a
no-identity Paging Request Type 1. The named fixture substitutes one
standards-shaped IMSI request, after which the existing RACH/assignment path is
reused unchanged.

## Lifecycle rules

- A valid selected-cell SI sequence ends after its final correlated SI/RSSI
  pair. It must not also emit `NO_BCCH_LEFT`; that contradictory terminal can be
  consumed by the next firmware transaction.
- An explicit SEARCH_LIST preempts the periodic serving-cell stream. Delaying
  it behind a complete BCCH batch leaves a stale terminal for a later search.
- DEACTIVATE is one-way and cancels queued work for the retired receiver.
- Channel confirmations answer specific requests; unsolicited or replayed
  confirmations are forbidden.
- Serving BCCH resumes only after RR release and deconfiguration complete.

These rules are modeled as a Nokia L1 transaction state machine in
`nokia_radio_peer`, with decoded link state delegated to
`nokia_lapdm_link_device` and Layer-3 transaction state delegated to
`nokia_gsm_session_device`. The state numbers are implementation details;
packet type, request correlation and observable firmware transitions are the
contract.

## Closed alternatives

The evidence ledger retains the detailed falsifications. The following must not
be reintroduced as peer behavior:

- repeated SI, invented neighbors or raw RSSI records as direct PLMN commits;
- cached EF_LOCI or EF_PLMNsel as commands to select a visible cell;
- type `0x88` timing-offset or types `0x83`/`0x86`/`0x99` as undocumented
  identity transports;
- a second unsolicited SCH or CHANNEL_CHANGED_CNF;
- task-internal statuses `0x1397`, `0x13b3`, `0x09d6` or `0x07dd` synthesized at
  the DSP boundary;
- guessed SI3, timing, CHANNEL_CHANGED_CNF or MM payload scenarios;
- direct writes to selection, registration, SIM or display state.

## Remaining fidelity

The checkpoint includes authenticated registration, bounded MT call control
and bidirectional full-rate speech, but it is not a complete cellular network.
Periodic Location Updating is now standards-shaped at the network boundary and
firmware-owned at the handset boundary.  The laboratory network broadcasts the
typed TS 44.018 `T3212` value in SI3; zero disables the procedure and one means
six minutes.  With `T3212=1`, Nokia 3210 v6.00 first completes its ordinary
fresh-SIM update (`0x70`), remains on PCH, and then organically originates a new
CHANNEL REQUEST and periodic Location Updating Request (`0x71`) at 403.123 s,
386.606 s after the first request.  The unchanged generic random-access,
Immediate Assignment, LAPDm, MM acceptance and RR-release path returns it to
PCH.  No emulator timer or forced firmware event initiates the update.

`make verify-radio-periodic-location-update` requires the delivered SI3 value,
normal-then-periodic update types, an interval consistent with the six-minute
timer, a fresh random-access transaction, acceptance, clean release and steady
PCH.  `make verify-gsm-mobility` independently checks the encoded timer
contract.  The network setting is immutable configuration; the countdown and
expiry remain entirely in saved handset firmware/MAD2 state.

`make verify-radio-periodic-location-update-state` saves the running handset at
398 seconds and replays twelve seconds across the observed expiry.  Reference
and restored branches must carry identical TDMA frame numbers, broadcast and
dedicated blocks, CHANNEL REQUEST, LAPDm payloads, acknowledgements and release.
After discarding the intentionally speculative reference branch, the canonical
timeline must still contain exactly one periodic update and return to PCH.  The
comparison excludes empty DSP transport polls at the save-callback boundaries;
they carry no radio payload or mutable GSM state.

NHM-2 v5.46 independently passes the same standards-level lifecycle through
`make verify-3410-radio-periodic-location-update`.  Its normal request occurs
at 10.104 seconds and its periodic request at 372.175 seconds, a 362.071-second
interval.  The gate additionally protects the product's finite DSP code-block
bootstrap: one initial selector publication, 151 completions, firmware-owned
terminal state, continued CCONT watchdog reloads and no invalid fetch.  This
fixes a pre-existing long-idle failure at 111 seconds which reproduced with
T3212 disabled; periodic mobility did not cause that divergence.

### Multi-cell/reselection frontier

Idle-mode two-cell mobility is now an acceptance boundary.  The generic
topology stores each cell's ARFCN, band, BSIC, PLMN, LAC, identity, signal
condition, access minimum, barred/access-class state and availability.
SI1--SI4 and control-channel scheduling are generated for the addressed cell;
GSM-900 bitmap-0 and DCS variable-bitmap frequency lists are standards-shaped.
Decoded BCCH state, measurement history, receiver selection, paging and
dedicated-channel state remain separate.

Firmware still owns candidate ranking and selection.  The peer reports signed
serving and neighbour measurements, applies the TS 45.008 downlink-signalling
counter to lost PCH blocks, observes the handset's product-typed neighbour
grammar, and supplies SCH/BCCH only for a receivable configured carrier with a
stable matching BSIC.  NSE-8 uses its evidenced reversed bitmap publication;
NHM-5, NHM-6 and NHM-2 retain their independently recovered packet contracts.
Matching outcomes do not merge those Nokia grammars.

`verify-radio-reselection-same-lac` and its 3310/3330/3410 counterparts prove
organic loss of cell A, measurement and synchronization of cell B, SI1--SI4
decode, selection and resumed PCH.  The same-LAC gate requires no second
CHANNEL REQUEST or MM transaction and no EF_LOCI mutation.  The paging variants
then schedule a page in the replacement cell's paging group, receive the
organic Paging Response and release cleanly back to PCH.

The corresponding `different-lac` gates require a second firmware-originated
Location Updating transaction on cell B, ordinary Immediate Assignment and
LAPDm, Location Updating Accept, the cell-B LAI write to EF_LOCI, RR release
and stable PCH.  Preserved-NVRAM cold boots prove that the retained old LAI is
carried into the first organic update.  NSE-8, NHM-2, NHM-5 and NHM-6 retain
cell A as the old LAI for the post-reselection request.  The NHM-2 and NHM-5
reselect through a validation pass on the new cell, and their CHANNEL REQUEST
falls inside it.  Until 2026-12-10 the radio peer dropped that request: the
handset backed off, invalidated EF_LOCI and repeated the update with the GSM
invalid-location value some 34 s later.  That behaviour was recorded here as
NHM-2 firmware.  A channel request now ends the validation and the update
follows at once.  The 3410 gate still accepts a firmware-owned invalidation
(`--allow-pre-update-invalidation`) but no longer sees one.

Loss/recovery gates remove all usable carriers, require the firmware-owned
loss/search lifecycle, then restore a valid cell and recover PCH without
subscriber-state fabrication.  Persistent-loss gates require no false camp or
location mutation while no carrier is usable.  Save-state gates compare exact
reference/restored radio records while camped, during degradation/search,
during candidate acquisition and across post-reselection Location Updating.
Topology, decoded-cell state, measurement counters, TDMA context and pending
RR/MM work are emulation-owned saved state; empty bodyless DSP polls are not
radio events and sockets or other external transports are never serialized.

Negative fixtures cover barred cells, unattainable `RXLEV_ACCESS_MIN`,
malformed SI, unstable BSIC, forbidden PLMN, access-class exclusion, stale
measurements and unsupported neighbour bands.  A receiver commit used to read
candidate BCCH is not called stable camp: the RXLEV gate specifically requires
that no PCH follows the decoded unsuitable threshold.  Access-class barring may
permit cell selection but must block MM access.  No negative case may originate
a second Location Updating transaction or mutate EF_LOCI.

### Dedicated-mode handover

NSE-8, NHM-5, NHM-6 and NHM-2 cross the two-cell dedicated-mode boundary without firmware-
state injection.  During an organic active call on cell A, the laboratory network
sends a GSM 04.08 Handover Command over FACCH naming cell B, its channel and a
handover reference.  Firmware acknowledges that frame at LAPDm, issues its own
Nokia `CHANNEL_CONFIGURE` transaction containing cell B's ARFCN and reference,
and consumes the DSP `CHANNEL_CHANGED_CNF`.  The DSP HLE owns only behavior
that does not cross the MCU mailbox: target-channel retuning and repeated
Handover Access bursts.  The target network answers those bursts with an
unacknowledged-mode Physical Information message.  Firmware then establishes
the target main DCCH with SABM/UA and organically sends RR Handover Complete;
only that completion commits cell B as the serving carrier.  Bidirectional
GSM-FR and subsequent physical call teardown continue on the new cell.

The negative composition withholds Physical Information.  The ROM's own
roughly 315 ms timer emits a type-`0x1f` lower-control transaction and a second
`CHANNEL_CONFIGURE` returning from cell B to cell A.  The session records
failure only after the corresponding `CHANNEL_CHANGED_CNF`; speech continues
after that rollback.  This ROM did not emit RR Handover Failure in the observed
window, although the standards-shaped message remains accepted if another ROM
does.  A save/load taken after the target retune and before rollback preserves
the pending procedure, receiver ownership and timer outcome.

The standards-level procedure is shared, while the recovered Nokia L1 contract
remains product-specific.  NSE-8 accepts `0x00` in the handover channel-change
confirmation; NHM-5, NHM-6 and NHM-2 require `0x01`, matching their
assigned-channel confirmation. NHM-5 uses the already-validated ARFCN 88/89
candidate-window grammar, NHM-6 uses DCS 1800 ARFCN 823/824, and NSE-8 and
NHM-2 use ARFCN 1/2. The stable two-cell fixture keeps the target
weaker than the serving carrier so idle reselection does not pre-empt handover.

`make verify-radio-handover` protects command, retune, Physical Information,
SABM/UA, organic Handover Complete, continued media and call teardown.
`make verify-radio-handover-failure-state` protects the timed cell-B-to-cell-A
rollback and a mid-procedure machine-state round trip.  The round trip runs
150 ms after the lab network's `nokia_gsm_handover_on_target` output rises
(the handset configured the target channel; it falls at completion or
rollback), selected by `NOKIA_DCT3_STATE_ROUNDTRIP_EVENT=handover` and
`NOKIA_DCT3_STATE_ROUNDTRIP_EVENT_DELAY_MS`, so registration timing changes
cannot move it out of the procedure.  `alerting` and `active` select the call
outputs the same way.  These fixtures are a
bounded laboratory-network composition, not a general RF propagation model.
The corresponding NHM-5 gates are `make verify-3310-radio-handover` and
`make verify-3310-radio-handover-failure-state`.
NHM-6 is protected by `make verify-3330-radio-handover` and
`make verify-3330-radio-handover-failure-state`.
NHM-2 is protected by `make verify-3410-radio-handover` and
`make verify-3410-radio-handover-failure-state`; its positive gate additionally
requires physical Answer/End and sustained COBBA-GJP media across the retune.

The parallel `radio_a5_1_handover` fixtures prove that cipher ownership
survives the same procedure on all four products. A5/1 activates before the
Handover Command, both directions carry FACCH during the transition, and
speech continues after success or rollback. The negative gates save and load
while the receiver is waiting on the silent target cell, then require the
firmware-owned return to the original carrier without losing cipher state.
These are composition tests of the existing A5, RR and radio boundaries; they
add no product-specific cipher or handover behavior.

Other known extensions include rejected registration and broader RF
propagation.
Each extension must begin with an organic MCU request or a standards-defined
network event and retain the same request-correlation rule.

`gsm_a5_ciphering.md` records the implemented A5/0/A5/1 policy, organic
authentication and Cipher Mode transition, SDCCH/TCH burst boundaries,
save-state contract and the evidence-based decision to reject A5/2 for now.

`grey_salamander_integration.md` catalogues the external compatibility
knowledge available for those extensions, the local ownership boundary, and
the order in which each item can enter the validated model.

The checkpoint is accepted when:

NHM-5 encrypted-call fixtures must align the external laboratory cell with
the handset's ARFCN-88 acquisition request (`NEIGHBORCFG`, mask 12, value 4).
The default ARFCN-1 composition produces zero channel headers and fails the
strict lifecycle contract; it must not be accepted by relaxing `041202` to
`040000`. The carrier-aligned impaired run passes that unchanged contract,
A5, NHM-5 speech control, PCM/concealment, FACCH and SACCH checks: 500 encoded
microphone frames, 467 decoded earpiece frames, 68 impaired bursts per
direction, 32 impairment-induced bad blocks and clean physical End. These
are HLE media results, not native DSP speech validation. The permanent
`make verify-3310-radio-a5-1-degraded` gate requires all six independent
checks from fresh storage and physical Navi Answer/End.
`make verify-3310-radio-a5-1-degraded-state` additionally saves at 21 seconds
inside encrypted speech and compares a two-second restored interval exactly
against its reference (50 digital speech records). Physical Navi End after
restoration must release CC/RR and return to idle; the same impaired-media,
FACCH and SACCH predicates remain required. This proves saved HLE protocol
and digital-media continuity, not persistence of an external SIP dialog.
Cipher-burst observation samples the first and every 104th burst in each
direction, without keys or payloads. A rebuilt NHM-5 run passes the replay
checker's `--require-cipher` option: repeated uplink/downlink A5 frame/count
observations occur inside the two-second reference interval and match exactly
after restoration (56 total selected replay records). The option rejects
media-only intervals and divergent cipher records. This verifies observed
frame/count progression, not ciphertext equality or native DSP execution.
The encrypted degraded-state gates for 3310, 3330, 3410 and 5210 now require
`--require-cipher`; each passes an independent fresh run with repeated
observations in both directions. Their exact selected replay record counts
are 56, 58, 52 and 47 respectively. These counts describe the accepted runs,
not protocol constants or fixed checker thresholds.
The strict checker also validates each observed GSM frame-to-COUNT mapping
and requires forward frame progression per direction, with hyperframe wrap
allowed. Identical invalid COUNT values or a stalled frame number cannot
satisfy restoration acceptance merely by repeating in both intervals.

NHM-6 v4.50E also independently carries an encrypted impaired incoming call
after its own physical first-boot PMM provisioning and cold phone-code entry.
The product-local degraded fixture passes A5 and the unchanged NHM-6 physical
Answer/End lifecycle: 500 microphone frames, 471 earpiece frames, 60 impaired
bursts per direction, 28 impairment-induced bad blocks, FACCH 3/2 uplink/
downlink and 83 SACCH/TF slots. The permanent
`make verify-3330-radio-a5-1-degraded-state` gate independently provisions
fresh own PMM, cold-boots with physical phone-code entry, saves during
encrypted impaired speech at 15 seconds, and requires exact two-second
speech/radio replay plus physical End to idle. Its fresh-provisioning run
replayed 50 digital speech records exactly. Existing NHM-6 A5/0 resilience
and clean A5/1 gates remain separate. No external dialog or native DSP state
is claimed by this HLE restoration gate.

1. `make verify-radio-camp` passes (retired 2026-12-10);
2. `make verify-radio-registration` proves one accepted update and steady camp;
3. `make verify-radio-authentication-boundary` and its 3310 counterpart prove
   organic handset-to-SIM authentication and authenticated registration;
4. `make verify-radio-paging` proves the one-page bounded entrance;
5. the 3210 and 3310 lifecycle/media gates prove physical Answer/End,
   bidirectional speech, FACCH/BFI/SACCH coexistence and clean teardown;
6. `make verify-radio-incoming-sms` proves segmented MT text delivery and the
   exact persistent unread SIM record;
7. `make verify-radio-incoming-smart-message` proves both independently paged
   parts of a port-addressed Nokia ringtone across stop-and-wait LAPDm,
   handset CP/RP responses, network CP acknowledgements and clean RR releases,
   while remaining distinct from ordinary `EF_SMS` filing;
8. `make verify-radio-operator` proves the unobscured operator frame;
9. the default coherent frontier and tool/evidence suites remain green; and
10. no diagnostic packet scenario or firmware-state force is retained.
