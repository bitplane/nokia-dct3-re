# GSM Supplementary Services

## Validated call-divert boundary

NSE-8 v6.00 organically interprets the physical MMI sequence `*#21#` as an
unconditional-call-forwarding status request. It establishes a dedicated RR
connection with CM service type `0x08`, then sends this call-independent GSM
04.80 REGISTER message:

```
1b 7b 1c 0d a1 0b 02 01 01 02 01 0e 30 03 04 01 21 7f 01 00
```

The Facility IE contains Invoke id 1, operation `InterrogateSS` (`0x0e`) and
SS-Code `0x21`. `gsm_supplementary` owns the bounded BER-TLV decode and result
encoding. The laboratory network returns a transaction-correlated
`InterrogateSS-Res` inside RELEASE COMPLETE. An absent or registered-inactive
subscription uses its `ss-Status` choice (`0x00` or `0x04` respectively); an
active subscription uses `forwardedToNumber [1]` and
contains the destination retained by the network. Firmware renders **Service
not active** for the first form and the decoded destination for the second. The
ordinary RR release path returns to the serving BCCH. No UI event or firmware
state is synthesized.

`make verify-radio-call-divert` requires the exact NSE-8 handset request, decoded
operation and identifiers, response boundary, subsequent RR release and exact
firmware-rendered result frame. Codec unit tests reject malformed BER lengths.
`make verify-5210-radio-supplementary` independently requires NSM-5 v5.40 to
emit the same semantic transaction after physical `*#21#` plus Send input.

The Nokia single-Star registration form `*21*5551234#` produces `RegisterSS`
(`0x0a`) for service `0x21` with a tagged BCD forwarded-to number. Registration
creates an active subscription. `#21#` produces `DeactivateSS` (`0x0d`), which
preserves the registered destination but makes it inactive. `ActivateSS`
(`0x0c`) reactivates a registered destination; activating an absent
subscription returns GSM error `0x11`. `EraseSS` (`0x0b`) removes both state and
destination. Unsupported SS operations receive error `0x10`, and malformed BER
is rejected without changing network state.

Register, activate, deactivate and erase results use the GSM 04.80 `SS-Info`
choice `forwardingInfo [0]`: SS-Code `0x21`, a `ForwardingFeatureList`, status
bits, and the forwarded number while it remains registered. This differs from
the `InterrogateSS-Res` choice above. The codec follows the ASN.1 in
[ETSI GSM 04.80 v5.0.0](https://www.etsi.org/deliver/etsi_gts/04/0480/05.00.00_60/gsmts_0480v050000p.pdf).

`make verify-radio-call-divert-lifecycle` performs register, active
interrogation, deactivate and inactive interrogation in one firmware session.
It saves and reloads MAME after registration, then requires correlated invoke
ids, exact response shapes, five RR releases, the stored-number frame and the
inactive frame. Network subscription state deliberately survives a digital
baseband reset and participates in MAME save state.

An active unconditional subscription is also a routing decision. The network
rejects an incoming speech page before caller state is installed in the handset.
`make verify-radio-call-divert-incoming` registers organically, originates a
call through the host adapter, requires its external state to be exactly
`queued -> forwarded`, and rejects any handset page, alerting, connection or
buzzer activation. The terminal host event identifies the routing reason as
`unconditional` and carries the decoded forwarding destination.

The ROM's dial editor converts a second Star to `+` even after a two-second
physical-key pause, and the tested double-Hash sequence produces no SS
transaction. The organic gates therefore use the Nokia single-symbol aliases.
The parser and unit tests still cover standardized `ActivateSS` and `EraseSS`
requests and their success/error encodings without claiming this firmware UI
can originate `**` or `##`.

The network subscription is indexed independently for unconditional, busy,
no-reply and not-reachable forwarding. Each condition saves registration and
activation state, the destination, optional bearer/teleservice scope and the
optional no-reply duration. The shared lifecycle implementation accepts
RegisterSS, InterrogateSS, DeactivateSS, ActivateSS and EraseSS for every one
of those service codes. NSE-8 organically exposes the single-Star registration
forms used by the routing gates; the other operation/condition combinations
remain protocol-conformance support unless an organic product route is named.

### Subscription lifetime

Forwarding records currently belong to `nokia_gsm_network_device` and are
registered with `save_item`: register/active flags, destination and length,
BasicService kind/code and no-reply duration for each condition. They are
not handset EEPROM or SIM files. The network now stores these records in its
own `gsm_network` NVRAM file. Version 1 is a fixed 108-byte record: an eight-byte
magic/version/geometry header, nine EF_IMSI bytes and three home-PLMN bytes,
four 21-byte forwarding records and a little-endian CRC-32. Invalid sizes,
trailing bytes, identity mismatch, checksum failure, out-of-range lengths or
service kinds and inconsistent active/registered flags are rejected before
publishing any state. Fresh Make runs clear this file; explicit preserved
storage retains it. Neither live calls nor pending host requests are persisted.
Save/load acceptance remains separate from cold-process acceptance.

Executable codec tests cover all four forwarding conditions, identity
mismatch, every single-bit corruption of the stored image, checksum-valid
invalid fields and atomic rejection. A two-process NHM-3 research capture
physically registers forwarding before normal exit, then retains its own
storage and physically interrogates after restart: the fresh transaction
returns active status and the 21-byte forwardingInfo result, followed by
RR deconfiguration. The existing four-transaction lifecycle also passes.
`make verify-6250-call-divert-cold RUN_DIR=run_6250_divert_cold` now checks
three separate processes: physical registration, retained cold interrogation
with a host-originated forwarded call, and independently fresh inactive
interrogation. The retained process preserves the store byte-for-byte,
returns the reviewed active-result pixels and registered idle with forwarding
indicator. The host result must be `queued -> forwarded`, with unconditional
reason and destination `5551234`, and no handset paging, alerting or buzzer
activation. The fresh process retains the existing inactive-result and idle
oracles. Each process owns its working directory and logs; no runtime
subscription is injected. This promotes NHM-3 research-HLE persistence,
not native speech, RF or another product's UI acceptance.
`make verify-6210-call-divert-cold RUN_DIR=run_6210_divert_cold` independently
passes the same three-process contract with unchanged NPE-3 provisioning,
its own physical-input fixture and separately reviewed active-idle frame.
The shared runner retains product-specific preparation and frame acceptance;
only the established subscription/query/routing checks are shared.
The NPE-3 gate additionally requires actual MAME loader rejection of a copied,
checksum-damaged network store and an inactive physical query afterward.
Do not reconstruct registration from handset UI state, inject
supplementary results, or change SIM files to make a query pass.

The acceptance contract registers forwarding through physical input in one process,
exit normally, then cold-start a second process retaining only its own
storage and physically interrogate the service. Require the actual
RegisterSS/InterrogateSS exchange, returned destination/status, registered
idle recovery and normal incoming-call routing. A third fresh-storage run
must report inactive; save-state replay is an independent gate.

Speech routing honors an omitted BasicService, all-speech teleservice `0x10`
and telephony `0x11`. Other teleservices and all bearer-service selectors do
not divert a speech call. This applicability rule is an isolated, exhaustively
tested GSM contract; NSE-8 did not emit a supplementary transaction for the
attempted `*13` dial-editor selector, so that failed UI probe is not promoted
to product behavior.

`make verify-radio-call-divert-no-reply` is the first organic conditional
acceptance gate. Physical MMI input `*61*5551234*11*5#` makes NSE-8 emit
RegisterSS for service `0x2a`, teleservice selector `0x10`, and a five-second
timer. An external incoming call then progresses through paging and handset
alerting. The saved session timer starts at the firmware's ALERTING message;
expiry sends ordinary CC disconnect/release traffic and the host lifecycle
ends as `forwarded`, never `connected`. This follows the GSM requirement that
CFNRy is invoked only after the served subscriber fails to answer, rather than
turning it into a pre-paging decision. Its host event identifies `no-reply`
and the registered destination, so an eventual external telephony bridge can
route the forwarded leg without reconstructing state from emulator logs.

`make verify-radio-call-divert-busy` registers speech CFB with physical
`*67*5551234*11#`, connects an outgoing host-adapter call, then requires a
second incoming host call to finish as `queued -> forwarded` without paging.
The host event identifies `busy` and carries the registered destination.

`make verify-radio-call-divert-unreachable` registers speech CFNRc with
physical `*62*5551234*11#`, then uses a deterministic laboratory RF profile
which removes both configured cells at 32 seconds. The firmware detects the
loss through its normal measurements and publishes `DOWNLINK_SIGNALLING_FAIL`;
only then is the host call submitted. It must finish as `queued -> forwarded`
with reason `not-reachable` and destination `5551234`, without handset paging.
The timed topology change sequences provisioning before loss; it does not
write firmware state or declare a physical network's loss timing.

Collective
service codes (`0x20`/`0x28`), multiple basic-service records in one result,
and a backend which actually originates a new call to the stored destination
remain unsupported. The stage-1 behavior and no-reply semantics follow
[ETSI GSM 02.82](https://www.etsi.org/deliver/etsi_gts/02/0282/05.00.00_60/gsmts_0282v050000p.pdf);
the BER fields follow
[ETSI GSM 04.80](https://www.etsi.org/deliver/etsi_gts/04/0480/05.00.00_60/gsmts_0480v050000p.pdf).

## Validated USSD boundary

The physical MMI sequence `*123#` opens the same call-independent connection
and sends `processUnstructuredSS-Request` (`0x3b`):

```
1b 7b 1c 14 a1 12 02 01 01 02 01 3b 30 0a 04 01 0f
04 05 aa 98 6c 36 02 7f 01 00
```

The parameter sequence contains DCS `0x0f` and the GSM-7 packed `*123#` text.
The laboratory network returns a correlated `ReturnResult` containing DCS
`0x0f` and GSM-7 packed `Nokia test network`. Firmware renders that text with a
Back softkey, acknowledges the release and returns to the serving BCCH. The
codec bounds both the Layer-3 and USSD payloads and rejects malformed or trailing
BER parameter data.

`make verify-radio-ussd` requires the exact NSE-8 organic request, semantic decode,
response, RR release, and exact firmware-rendered response frame. Other data
coding schemes remain separate contracts.
The 5210 supplementary gate independently pins NSM-5's rendering of the same
network result; product-specific UI pixels are not treated as protocol data.

The laboratory network also exposes three deterministic terminal outcomes for
the same organic request. It can return a correlated `ReturnError` with GSM
error `0x22` (system failure), return a BER `Reject` with general-problem code
`0x00`, or remain silent. Error and Reject are carried in RELEASE COMPLETE and
the handset performs the ordinary RR release. Silence deliberately sends no
Layer-3 response: the handset retains the dedicated connection and the
supplementary session remains pending for at least the 38-second acceptance
window. No emulator timeout is invented where the firmware has not yet shown
one.

The network can also issue a phase-2 continuation: a FACILITY message
containing an `UnstructuredSS-Request` (`0x3c`) Invoke in the still-active
mobile-originated transaction. The mandatory Facility field is **LV**, not
TLV: [ETSI TS 124 080 table 2.2](https://www.etsi.org/deliver/etsi_TS/124000_124099/124080/04.00.00_60/ts_124080v040000p.pdf).
REGISTER and RELEASE COMPLETE retain their tagged Facility fields. The old
tagged-FACILITY rejection was an encoder defect, not handset-capability evidence.
Correct framing is accepted on both NSE-8 v6.00 and NSB-7 v5.22.
Physical NSE-8 Back sends RELEASE COMPLETE `1b2a` and releases the channel.
NSB-7 additionally proves physical Answer, numeric reply `2`, Send, correlated
ReturnResult Invoke 2, the network's final result for original Invoke 1,
RR release and idle/menu recovery. See `8290_bringup.md` for product acceptance.

`make verify-radio-ussd-outcomes` validates the exact ReturnError and Reject
components and their releases, physical continued-request cancellation and
release, then saves and reloads MAME in the silent active dialogue and requires
that neither a response nor a release appears after restore. These remain
terminal-response, cancellation, and no-response contracts. The separate
NSB-7 continued-dialogue gate requires the organic typed FACILITY response;
arbitrary multi-turn menus and host-controlled continuation remain unclaimed.

## Network-initiated USSD

`make verify-radio-network-ussd` starts from the registered idle phone and uses
the ordinary IMSI paging, Paging Response and dedicated SAPI-0 path. It covers
the two network-originated operations separately:

- An `UnstructuredSS-Request` (`0x3c`) REGISTER presents `Enter reply` on
  NSE-8 v6.00. Physical Read, Answer, numeric `2` and Send produce the typed
  ReturnResult `8b7a12a210020101300b02013c300604010f040132`. The session checks
  transaction `8b` and invoke `1`, sends RELEASE COMPLETE and releases RR.
- An `UnstructuredSS-Notify` (`0x3d`) REGISTER
  is accepted. Firmware displays `01 Message: Nokia test network`, sends the
  empty ReturnResult FACILITY `8b 7a 05 a2 03 02 01 01`, accepts the network's
  RELEASE COMPLETE and returns to the idle common-control channel.

Network-to-mobile REGISTER has no SS-version IE; that optional field belongs
to the mobile-to-network form ([ETSI TS 124 080, tables 2.3 and 2.4](https://www.etsi.org/deliver/etsi_TS/124000_124099/124080/04.00.00_60/ts_124080v040000p.pdf)).
The former cause-`0x60` request rejection used the wrong direction's field and
does not establish a handset limitation. This gate qualifies one laboratory
request/reply, not arbitrary host-controlled multi-turn dialogue.

The gate enters the security code early enough for the request to arrive after
the blank 3210's welcome note has gone. A request that lands while the note is
on screen still opens the reply editor, but the firmware then beeps for digits
without inserting them (2026-12-23). `a7bf985f` had brought the request 0.2 s
forward, into that window. The result's message type reads `3a` or `7a`: bit 6
is the handset's own send number.

The notification result and transaction ownership match the network-initiated
procedure in [ETSI TS 124 090](https://www.etsi.org/deliver/etsi_ts/124000_124099/124090/10.00.00_60/ts_124090v100000p.pdf).
The exact displayed frame, request/reply bytes, paging order and RR release are
all acceptance predicates. The laboratory network constructs Layer 3 messages;
it does not post firmware messages or write handset state.

## Host boundary

When the optional host telephony adapter is enabled, an organic mobile request
is published with its transaction identity, DCS and unchanged packed data. A
correlated host success, ReturnError or Reject is converted into the same GSM
04.80 component used by the deterministic profiles; stale identities and
pre-restore epochs cannot mutate the session. Save/load republishes the pending
request under a new transport epoch.

The reverse direction accepts a packed host notification only while registered
and idle. The radio peer then owns paging and dedicated-channel admission, and
the host sees `delivered` only after the firmware ReturnResult and ordinary
channel release. An explicit `operation: request` instead opens the handset's
reply editor. After a validated handset ReturnResult and RR release, the host
receives `incoming_ussd_response` with the unchanged DCS/packed reply and then
`answered`; handset cancellation reports `cancelled` without a fabricated reply.
The authenticated NSB-7 physical reply and pending-editor restoration are
independently qualified, including new-epoch host reply ownership. Arbitrary
multi-turn continuation remains unqualified.
The complete wire contract is in `external_call_bridge.md`.
