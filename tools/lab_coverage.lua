-- Switch the lab cell's coverage and page the phone at set times
-- (LAB_COVERAGE, emulated time): "80|off;180|on;285|page". It writes only the
-- lab cell's machine-configuration option and page input.
local machine=manager.machine
local field=assert(machine.ioport.ports[':LAB_BTS'].fields['Laboratory BTS coverage'])
local page=assert(machine.ioport.ports[':LAB_BTS'].fields['Laboratory BTS page'])
local events={}
for time,state in assert(os.getenv('LAB_COVERAGE')):gmatch('([%d.]+)|(%a+)') do
    assert(state=='on' or state=='off' or state=='page')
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
        else field.user_value=event[2]=='off' and 0x8000 or 0 end
        machine:logerror(string.format('lab_coverage: state=%s t=%.3f\n',event[2],machine.time:as_double()))
    end
    if not emu.wait(1e9) then return end
end)))
