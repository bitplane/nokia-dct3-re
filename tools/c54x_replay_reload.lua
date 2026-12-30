-- Runs a short loop in the DSP's program RAM until replay has recorded it, then
-- changes one word, as a phone does when it loads other code there.
local cpu = manager.machine.devices[':dsp_c54x:cpu']
local data, state = cpu.spaces['data'], cpu.state
local LOOP = 0x2000

local function passes()
	local a, b = state['A'].value, state['B'].value
	emu.wait(0.02)
	return state['A'].value - a, state['B'].value - b
end

coroutine.resume(coroutine.create(function()
	emu.wait(1)
	-- loop: ADD #1, A; ADD #1, B; B loop
	for offset, word in ipairs({0xf000, 1, 0xf300, 1, 0xf073, LOOP}) do data:write_u16(LOOP + offset - 1, word) end
	state['IMR'].value = 0
	state['PMST'].value = state['PMST'].value | 0x20 -- RAM in program space
	state['A'].value = 0
	state['B'].value = 0
	state['IDLE'].value = 0
	state['PC'].value = LOOP
	emu.wait(0.05)
	local before, count = passes()
	data:write_u16(LOOP + 1, 3)
	emu.wait(0.001)
	local after, recount = passes()
	print(string.format('c54x_replay_reload: before=%d/%d after=%d/%d', before, count, after, recount))
	manager.machine:exit()
end))
