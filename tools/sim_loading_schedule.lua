-- Keep a physical key schedule clear of the handset's post-PIN SIM loading.
--
-- Loading ends when firmware has read the whole card, so its length follows
-- the card's character rate. Slots from 20 seconds on are therefore counted
-- from the moment the card falls quiet, never earlier than 20 seconds itself.
-- Scripts log a key's slot as t= and its emulated time as at=. The card's saved
-- command registers are read, never written.
local machine = manager.machine
local FIRST_SLOT = 20
-- Pauses inside loading reach 0.95 seconds. After the last read the handset can
-- still ignore Menu: a 6210 with fixed dialling on took between 1.2 and 3.3.
local QUIET = 3.5
local card = assert(machine.devices[':sim_card'], 'schedule requires the laboratory card')
local registers = {}
for _, name in ipairs({'m_ins', 'm_p1', 'm_p2', 'm_selected_file'}) do
    registers[#registers + 1] = emu.item((assert(card.items['0/' .. name], name)))
end
local offset = 0
local settled = false

local function command()
    local values = {}
    for _, item in ipairs(registers) do values[#values + 1] = item:read(0) end
    return table.concat(values, ':')
end

local schedule = {}
function schedule.wait(when)
    if when >= FIRST_SLOT and not settled then
        local last, since = command(), machine.time:as_double()
        while machine.time:as_double() < FIRST_SLOT or machine.time:as_double() - since < QUIET do
            if not emu.wait(0.02) then return false end
            local current = command()
            if current ~= last then last, since = current, machine.time:as_double() end
        end
        settled = true
        offset = machine.time:as_double() - FIRST_SLOT
    end
    local delay = when + offset - machine.time:as_double()
    return delay <= 0 or emu.wait(delay)
end
function schedule.stamp()
    local now = machine.time:as_double()
    return string.format('t=%.9f at=%.9f', now - offset, now)
end
return schedule
