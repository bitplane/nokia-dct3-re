-- Switch the lab cell's coverage and page the phone at set times
-- (LAB_COVERAGE, emulated time): "80|off;180|on;285|page". Any other name is
-- a keypad field, pressed for 0.15 s: "48|Send". "@name" takes a snapshot.
-- It writes only the lab cell's option, its page input and the keypad.
local machine=manager.machine
local field=assert(machine.ioport.ports[':LAB_BTS'].fields['Laboratory BTS coverage'])
local page=assert(machine.ioport.ports[':LAB_BTS'].fields['Laboratory BTS page'])
local events={}
local function key(name)
    for tag,port in pairs(machine.ioport.ports) do
        if tag:match('^:COL') or tag==':MU4' then
            if port.fields[name] then return port.fields[name] end
        end
    end
    error('no keypad field '..name)
end
for time,state in assert(os.getenv('LAB_COVERAGE')):gmatch('([%d.]+)|([^|;]+)') do
    if state~='on' and state~='off' and state~='page' and state:sub(1,1)~='@' then key(state) end
    events[#events+1]={assert(tonumber(time)),state}
end
assert(#events>0)
assert(coroutine.resume(coroutine.create(function()
    for _,event in ipairs(events) do
        local now=machine.time:as_double()
        if event[1]>now and not emu.wait(event[1]-now) then return end
        if event[2]=='page' then
            page:set_value(1)
            if not emu.wait(0.85) then return end
            page:set_value(0)
        elseif event[2]:sub(1,1)=='@' then
            machine.screens[':screen']:snapshot(event[2]:sub(2)..'.png')
        elseif event[2]~='on' and event[2]~='off' then
            local input=key(event[2])
            input:set_value(1)
            if not emu.wait(0.15) then return end
            input:set_value(0)
        else field.user_value=event[2]=='off' and 0x8000 or 0 end
        machine:logerror(string.format('lab_coverage: state=%s t=%.3f\n',event[2],machine.time:as_double()))
    end
    if not emu.wait(1e9) then return end
end)))
