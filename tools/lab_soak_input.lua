-- Inputs for a long laboratory soak session. No observers.
-- LAB_SOAK_SETUP is "time|field|seconds;..." in emulated time: the product's
-- start-up keys (security code, clock prompts). LAB_SOAK_COMMANDS names a file
-- the controller appends lines to, run in order as they arrive:
--   "key FIELD SECONDS"  hold an input ("A+B" holds A while B is pressed)
--   "snap NAME"          LCD snapshot NAME.png
--   "save NAME"          save state NAME (in the state directory)
--   "wait SECONDS"       pause before the next command
-- Every LAB_SOAK_TICK emulated seconds (default 5) the script logs
-- "lab_soak_tick: t=..." so the controller can measure emulation speed.
-- LAB_SOAK_KEYTRACE=1 logs MCU accesses to the keypad and IRQ registers.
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
if os.getenv('LAB_SOAK_KEYTRACE')=='1' then
    -- ROM4 KBGPIO: row direction 2f, columns 30, rows 31, column IRQ mask 33;
    -- MAD2 IRQ status 09 writes that touch the keypad line (bit 0). The 32-bit
    -- bus is big-endian, so byte 0 of a word is the top lane.
    local cpu=machine.devices[':maincpu']
    local space=cpu.spaces['program']
    local names={[0x09]='irqst',[0x2f]='rowdir',[0x30]='col',[0x31]='row',[0x33]='colmask'}
    local function tap(kind)
        return function(offset,data,mask)
            for byte=0,3 do
                local shift=8*(3-byte)
                local reg=(offset&0xfc)+byte
                local value=(data>>shift)&0xff
                if (mask>>shift)&0xff~=0 and names[reg] and (reg~=0x09 or value&1~=0) then
                    machine:logerror(string.format('keytrace: %s %s=%02x pc=%08x t=%.6f\n',kind,names[reg],value,
                        cpu.state['PC'].value,machine.time:as_double()))
                end
            end
        end
    end
    _G.lab_soak_keytaps={
        space:install_write_tap(0x20008,0x2000b,'kt_w1',tap('W')),
        space:install_write_tap(0x2002c,0x20033,'kt_w2',tap('W')),
        space:install_read_tap(0x20030,0x20033,'kt_r2',tap('R')),
    }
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
                elseif kind=='save' then
                    machine:save(rest)
                elseif kind=='wait' then
                    if not emu.wait(assert(tonumber(rest))) then return end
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
