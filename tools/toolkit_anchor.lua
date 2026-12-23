-- Anchor physical Toolkit input to the handset's first accepted FETCH.
--
-- The card is discovered on whichever SIM command follows its request, often
-- an idle STATUS on the firmware's 31-second grid, so the FETCH time depends on
-- how long start-up SIM traffic takes. Scripts state times on a timeline where
-- that FETCH is at 31 seconds; this maps them onto the actual one. The card's
-- saved transaction flag is read, never written. A handset that is still busy
-- refuses within a quarter second and the card offers the command again, so a
-- FETCH counts once it has stayed open for a second. Scripts that want the
-- refusal itself set toolkit_anchor_refusal first.
local machine = manager.machine
local REFERENCE = 31
local OPEN = _G.toolkit_anchor_refusal and 0 or 1
local anchor, fetched
local item = emu.item(assert(assert(machine.devices[':sim_card'],
    'Toolkit input requires the laboratory card').items['0/m_proactive_fetched']))

local function toolkit_wait(when)
    while not anchor do
        local now = machine.time:as_double()
        fetched = item:read(0) ~= 0 and (fetched or now) or nil
        if fetched and now - fetched >= OPEN then anchor = fetched; break end
        if not emu.wait(0.02) then return false end
    end
    local delay = anchor + (when - REFERENCE) - machine.time:as_double()
    return delay <= 0 or emu.wait(delay)
end
_G.toolkit_wait = toolkit_wait
return toolkit_wait
