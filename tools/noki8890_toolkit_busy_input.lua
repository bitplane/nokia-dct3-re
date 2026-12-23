-- Own-product startup stays interactive while rejecting a busy DISPLAY TEXT.
local source = debug.getinfo(1, 'S').source:sub(2)
_G.noki8890_clock_settlement_only = true
-- Hold the date editor open until the card's command has been refused.
_G.toolkit_anchor_refusal = true
dofile(assert(source:match('^(.*[/])')) .. 'toolkit_anchor.lua')
_G.noki8890_date_hold = function() return toolkit_wait(33) end
dofile(assert(source:match('^(.*[/])')) .. 'noki8890_clock_input.lua')
