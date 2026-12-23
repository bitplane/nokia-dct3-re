-- Cold-process physical search of preserved SIM storage.
local source = debug.getinfo(1, 'S').source:sub(2)
dofile(assert(source:match('^(.*[/])')) .. 'noki6210_staged_observe.lua')
if os.getenv('NOKIA_DCT3_6210_PIN_ENTRY') == '1' then
    dofile(assert(source:match('^(.*[/])')) .. 'noki6210_security_input.lua')
end
local machine = manager.machine
local sequence = {
    {1, 'Right Softkey / C', 'names'},
    {1, 'Left Softkey / Menu', 'search_editor'},
    {1, 'Left Softkey / Menu', 'search_results'},
    {1, 'Left Softkey / Menu', 'contact'},
}
local input = coroutine.create(function()
    if os.getenv('NOKIA_DCT3_6210_PIN_ENTRY') == '1' then
        local schedule = dofile(assert(source:match('^(.*[/])')) .. 'sim_loading_schedule.lua')
        if not schedule.wait(_G.noki6210_phonebook_start or 20) then return end
    elseif not emu.wait(_G.noki6210_phonebook_start or 20) then return end
    for _, step in ipairs(sequence) do
        local key = assert(machine.ioport.ports[':COL.' .. step[1]].fields[step[2]])
        machine:logerror(string.format('6210_phonebook_read_physical: action=%s t=%.6f\n',step[3],machine.time:as_double()))
        key:set_value(1)
        if not emu.wait(0.15) then key:set_value(0); return end
        key:set_value(0)
        if not emu.wait(0.85) then return end
        machine.screens[':screen']:snapshot('6210_phonebook_read_' .. step[3] .. '.png')
    end
end)
_G.noki6210_phonebook_read = input
assert(coroutine.resume(input))
