-- Set the DSP core's development switches before it runs its first clock.
-- C54X_DEBUG_STATE is a comma-separated list such as TRACE=1 or NATIVELOOPS=2
-- (tms320c54x_device::state_import); unset, this changes nothing.
for name, value in (os.getenv('C54X_DEBUG_STATE') or ''):gmatch('(%w+)=(%d+)') do
    local cpu = assert(manager.machine.devices[':dsp_c54x:cpu'], 'no C54x DSP in this machine')
    assert(cpu.state[name], 'the DSP core has no switch ' .. name).value = tonumber(value)
end
