-- Own base-record startup and physical dismissal; no firmware-state writes.
local source = debug.getinfo(1, 'S').source:sub(2)
_G.noki8210_security_only = true
dofile(assert(source:match('^(.*[/])')) .. 'noki8210_security_input.lua')
local machine = manager.machine
dofile(assert(debug.getinfo(1, 'S').source:sub(2):match('^(.*[/])')) .. 'toolkit_anchor.lua')
local input = coroutine.create(function()
    assert(toolkit_wait(33))
    machine.screens[':screen']:snapshot('8210_toolkit_display.png')
    assert(emu.wait(1))
    local key = assert(machine.ioport.ports[':COL.1'].fields['Menu'])
    machine:logerror('8210_toolkit_physical: action=dismiss\n')
    key:set_value(1)
    if not emu.wait(0.15) then key:set_value(0); return end
    key:set_value(0)
    assert(emu.wait(1.85))
    machine.screens[':screen']:snapshot('8210_toolkit_after_dismiss.png')
end)
_G.noki8210_toolkit_input = input
assert(coroutine.resume(input))
