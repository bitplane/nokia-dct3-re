-- Print the save image layout: one line per save item, in image order,
-- "save_layout: <offset> <bytes> <name>". Device items are named from
-- device.items; others (scheduler timers, root items) print as "?<index>".
local machine=manager.machine
local names={}
for tag,device in pairs(machine.devices) do
    for name,index in pairs(device.items) do names[index]=tag..'/'..name end
end
local out=assert(io.open(assert(os.getenv('SAVE_LAYOUT')),'w'))
local offset,index=0,0
while true do
    local item=emu.item(index)
    if item.size==0 and item.count==0 then break end
    local bytes=item.size*item.count
    out:write(string.format('%d %d %s\n',offset,bytes,names[index] or ('?'..index)))
    offset=offset+bytes
    index=index+1
end
out:close()
machine:exit()
