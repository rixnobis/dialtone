-- Drives dialtone's pad from a script (SEQ, DIAL, HOLD below); nothing is pressed unless asked.
-- Screenshots at the vsyncs listed in SHOTS (comma separated) into SHOTDIR, quits at QUIT_AT.
-- SHOT_EVERY=N adds a screenshot every N vsyncs.
-- pcsx-redux -run -lua_stdout -dofile tools/autoplay.lua -loadexe dialtone.ps-exe
local B = { Select = 0, Start = 3, Up = 4, Right = 5, Down = 6, Left = 7, L2 = 8, R2 = 9, L1 = 10, R1 = 11, Tri = 12, Circle = 13, Cross = 14, Square = 15 }
local shotdir = os.getenv('SHOTDIR') or '.'
local quitAt = tonumber(os.getenv('QUIT_AT') or '18000')
local shotEvery = tonumber(os.getenv('SHOT_EVERY') or '0')
local shots = {}
for s in string.gmatch(os.getenv('SHOTS') or '', '[^,]+') do shots[tonumber(s)] = true end

-- SEQ="400:Start,430:Cross": press these buttons at these vsyncs (held 6 frames)
local seq = {}
for v, b in string.gmatch(os.getenv('SEQ') or '', '(%d+):(%a+%d?)') do seq[tonumber(v)] = b end

-- the title screen waits for X at TITLE_AT (MODE_AT, its old name, still works)
local titleAt = tonumber(os.getenv('TITLE_AT') or os.getenv('MODE_AT') or '70')
seq[titleAt] = 'Cross'

-- DIAL="900:5550142,1500:5551234": dial these numbers by hand from these vsyncs, one press every
-- 10 frames, walking the keypad cursor from where the last DIAL left it (it starts on '1')
local keyAt = { ['1'] = { 0, 0 }, ['2'] = { 0, 1 }, ['3'] = { 0, 2 }, ['4'] = { 1, 0 }, ['5'] = { 1, 1 },
  ['6'] = { 1, 2 }, ['7'] = { 2, 0 }, ['8'] = { 2, 1 }, ['9'] = { 2, 2 }, ['*'] = { 3, 0 }, ['0'] = { 3, 1 },
  ['#'] = { 3, 2 } }
local cy, cx = 0, 0
for v, digits in string.gmatch(os.getenv('DIAL') or '', '(%d+):([%d%*#]+)') do
  local t = tonumber(v)
  for d in string.gmatch(digits, '.') do
    local ty, tx = keyAt[d][1], keyAt[d][2]
    while cy < ty do seq[t] = 'Down'; cy = cy + 1; t = t + 10 end
    while cy > ty do seq[t] = 'Up'; cy = cy - 1; t = t + 10 end
    while cx < tx do seq[t] = 'Right'; cx = cx + 1; t = t + 10 end
    while cx > tx do seq[t] = 'Left'; cx = cx - 1; t = t + 10 end
    seq[t] = 'Cross'; t = t + 10
  end
end
local seqHeld = {}
local holdFor = {}
-- HOLD="11700:Square:90": press a button at a vsync and keep it down for that many frames
for v, b, f in string.gmatch(os.getenv('HOLD') or '', '(%d+):(%a+%d?):(%d+)') do
  seq[tonumber(v)] = b
  holdFor[tonumber(v)] = tonumber(f)
end

local introAt = tonumber(os.getenv('INTRO_AT') or '100')
local n = 0
listener = PCSX.Events.createEventListener('GPU::Vsync', function()
  n = n + 1
  local pad = PCSX.SIO0.slots[1].pads[1]
  -- START dismisses the how-to-play card (INTRO_AT=vsync moves it, to catch the blinking prompt lit)
  if n == introAt then pad.setOverride(B.Start) elseif n == introAt + 6 then pad.clearOverride(B.Start) end
  if seq[n] then pad.setOverride(B[seq[n]]); seqHeld[n + (holdFor[n] or 6)] = seq[n]; print('PRESS ' .. n .. ' ' .. seq[n]) end
  if seqHeld[n] then pad.clearOverride(B[seqHeld[n]]); seqHeld[n] = nil end
  if shots[n] or (shotEvery > 0 and n % shotEvery == 0) then
    local ss = PCSX.GPU.takeScreenShot()
    local fh = Support.File.open(string.format('%s/v%05d.raw', shotdir, n), 'TRUNCATE')
    fh:writeMoveSlice(ss.data); fh:close()
    print(string.format('SHOT %d %dx%d bpp=%s', n, tonumber(ss.width), tonumber(ss.height), tostring(ss.bpp)))
  end
  if n == quitAt then PCSX.quit(0) end
end)
