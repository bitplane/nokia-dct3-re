-- Inputs for a long laboratory soak session. No observers.
-- LAB_SOAK_SETUP is "time|field|seconds;..." in emulated time: the product's
-- start-up keys (security code, clock prompts). LAB_SOAK_COMMANDS names a file
-- the controller appends lines to, run in order as they arrive:
--   "key FIELD SECONDS"  hold an input ("A+B" holds A while B is pressed)
--   "snap NAME"          LCD snapshot NAME.png
-- Every LAB_SOAK_TICK emulated seconds (default 5) the script logs
-- "lab_soak_tick: t=..." so the controller can measure emulation speed.
local machine=manager.machine
local path=assert(os.getenv('LAB_SOAK_COMMANDS'))
local tick=tonumber(os.getenv('LAB_SOAK_TICK') or '5')
local function field(name)
    for tag,port in pairs(machine.ioport.ports) do
        if tag:match('^:COL') or tag==':LAB_BTS' or tag==':MU4' or tag==':MU4_LETTERS' then
            for key,value in pairs(port.fields) do if key==name then return value end end
        end
    end
    error('no input field '..name)
end
local function press(name,seconds)
    local inputs={}
    for part in name:gmatch('[^+]+') do inputs[#inputs+1]=field(part) end
    machine:logerror(string.format('lab_soak_input: key=%s t=%.3f\n',name,machine.time:as_double()))
    local function release() for n=#inputs,1,-1 do inputs[n]:set_value(0) end end
    for _,input in ipairs(inputs) do input:set_value(1); if #inputs>1 and not emu.wait(0.05) then release();return false end end
    if not emu.wait(seconds) then release();return false end
    release()
    return emu.wait(0.15)
end
local setup={}
for time,name,seconds in (os.getenv('LAB_SOAK_SETUP') or ''):gmatch('([%d.]+)|([^|;]+)|([%d.]+)') do
    setup[#setup+1]={assert(tonumber(time)),name,assert(tonumber(seconds))}
end
_G.lab_soak_ticks=coroutine.create(function()
    while emu.wait(tick) do
        machine:logerror(string.format('lab_soak_tick: t=%.3f\n',machine.time:as_double()))
    end
end)
assert(coroutine.resume(_G.lab_soak_ticks))
_G.lab_soak_inputs=coroutine.create(function()
    for _,event in ipairs(setup) do
        local now=machine.time:as_double()
        if event[1]>now and not emu.wait(event[1]-now) then return end
        if not press(event[2],event[3]) then return end
    end
    machine:logerror(string.format('lab_soak_setup: done t=%.3f\n',machine.time:as_double()))
    local offset=0
    while emu.wait(0.05) do
        local file=io.open(path,'r')
        if file then
            file:seek('set',offset)
            local text=file:read('a')
            file:close()
            -- Only whole lines; a partly written one waits for the next poll.
            local complete=text:match('^(.*\n)') or ''
            offset=offset+#complete
            for line in complete:gmatch('([^\n]*)\n') do
                local kind,rest=line:match('^(%S+) (.*)$')
                if kind=='snap' then
                    machine.screens[':screen']:snapshot(rest..'.png')
                elseif kind=='key' then
                    local name,seconds=rest:match('^(.-) ([%d.]+)$')
                    if not press(name,tonumber(seconds)) then return end
                else
                    error('bad soak command '..line)
                end
            end
        end
    end
end)
assert(coroutine.resume(_G.lab_soak_inputs))
