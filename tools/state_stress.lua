-- Save-state stress driver. One absolute-time timeline, identical in every
-- run, so a run restored from any of its saves meets the same inputs and
-- saves at the same emulated instants as the reference run:
--   STRESS_KEYS  "time|field|hold;..."  key presses at absolute emulated times
--   STRESS_EVERY seconds between saves (named s%06d by tenths of a second)
--   STRESS_END   emulated time to exit at
-- A fork (STRESS_STATE, STRESS_START) loads that save and picks the timeline
-- up at its loaded time.
--
-- Events run from the per-frame periodic callback, at the first frame at or
-- after their time. emu.wait() would add Lua timers to the scheduler, and its
-- timer table is part of every save: a restored run creates them at other
-- instants than the reference, so its saves would differ there.
local machine=manager.machine
local function field(name)
    for _,port in pairs(machine.ioport.ports) do
        for key,value in pairs(port.fields) do if key==name then return value end end
    end
    error('no field '..name)
end
local events={}
-- Input levels are not in a save image: they are the user's. A fork
-- (STRESS_START, its save's time) holds the keys the timeline holds then,
-- set before its state loads, as the reference held them through the save.
local fork_at=tonumber(os.getenv('STRESS_START') or '')
for t,name,hold in (os.getenv('STRESS_KEYS') or ''):gmatch('([%d.]+)|([^|;]+)|([%d.]+)') do
    local f=field(name)
    t,hold=tonumber(t),tonumber(hold)
    events[#events+1]={t,function() f:set_value(1) end}
    events[#events+1]={t+hold,function() f:set_value(0) end}
    if fork_at and t<=fork_at and fork_at<t+hold then
        f:set_value(1)
        machine:logerror(string.format('state_stress: held %s at %.3f\n',name,fork_at))
    end
end
local every=assert(tonumber(os.getenv('STRESS_EVERY')))
local stop=assert(tonumber(os.getenv('STRESS_END')))
-- Each save is loaded back on the following frame (a pending save and load
-- share one slot, so not in the same frame). The reference run thereby
-- passes through every load the forks start with: MAME's Lua engine resets
-- its own timer, which is in the image, on each load. Lua state is not in
-- the image, so the event pointer does not rewind and each load runs once.
for k=1,math.floor(stop/every+1e-9) do
    local t=k*every
    local name=string.format('s%06d',math.floor(t*10+0.5))
    events[#events+1]={t,function() machine:save(name) end,true}
    events[#events+1]={t+1e-4,function() machine:load(name) end,true}
end
-- Saves after keys at the same instant, so a save holds the key's new level.
table.sort(events,function(a,b)
    if a[1]~=b[1] then return a[1]<b[1] end
    return (a[3] and 1 or 0)<(b[3] and 1 or 0)
end)
local next_event,start=1,nil
-- A fork (STRESS_STATE) loads its save itself, two frames in: the keys held
-- above must pass one input update first, or a key with a change callback
-- (the 5510's MU-4 keyboard) would see a fresh press after the load.
local fork_state,frames=os.getenv('STRESS_STATE'),0
emu.register_periodic(function()
    local now=machine.time:as_double()
    if fork_state then
        frames=frames+1
        if frames==2 then machine:load(fork_state) end
        if frames<=2 or now<fork_at then return end
    end
    if not start then
        -- The first frame of this run (a fork's first after its load): skip
        -- what the save already holds, everything due before the loaded time.
        start=now
        while events[next_event] and events[next_event][1]<start do next_event=next_event+1 end
        machine:logerror(string.format('state_stress: start t=%.9f\n',start))
    end
    while events[next_event] and events[next_event][1]<=now do
        events[next_event][2]()
        next_event=next_event+1
    end
    if now>=stop and not _G.state_stress_done then
        _G.state_stress_done=true
        machine:logerror(string.format('state_stress: end t=%.9f\n',now))
        machine:exit()
    end
end)
