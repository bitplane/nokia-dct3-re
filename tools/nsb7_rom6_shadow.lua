-- Copy the 32 KiB logical EEPROM shadow (10d5c8) at SHADOW_AT seconds, then exit. Read-only.
-- A cold phone journals its last SIM-derived records between 6 and 7 s.
local machine=manager.machine
local memory=machine.devices[':maincpu'].spaces.program
local capture=coroutine.create(function()
  emu.wait(tonumber(os.getenv('SHADOW_AT') or '12'))
  local bytes={}
  for offset=0,0x7fff do bytes[#bytes+1]=string.char(memory:read_u8(0x10d5c8+offset)) end
  local f=assert(io.open('nsb7_nv_shadow.bin','wb')); f:write(table.concat(bytes)); f:close()
  machine:exit()
end)
_G.keep=capture
coroutine.resume(capture)
