-- Physical PIN, phone code and time setting on the registered PIN card. Ends
-- 45 one-second ticks after 13:47 is confirmed, so the retained clock is the
-- 13:47:45 the service gates start from.
_G.nsb7_security_with_pin=true
_G.nsb7_menu_steps={
    {34,'Left Softkey / Menu'},
    {37,'Scroll Down'}, {40,'Scroll Down'}, {43,'Scroll Down'},
    {46,'Left Softkey / Menu'}, {49,'Scroll Down'},
    {52,'Left Softkey / Menu'}, {55,'Scroll Down'},
    {58,'Left Softkey / Menu'},
    {61,'Keypad 1'}, {64,'Keypad 3'}, {67,'Keypad 4'}, {70,'Keypad 7'},
    {73,'Left Softkey / Menu'},
    {76,'Right Softkey / C'}, {79,'Right Softkey / C'}, {82,'Right Softkey / C'},
    {117,'End'},
}
local source=debug.getinfo(1,'S').source:sub(2)
dofile(source:match('^(.*[/\\])')..'nsb7_menu_observe.lua')
