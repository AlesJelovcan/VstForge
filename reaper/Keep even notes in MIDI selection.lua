-- Keep only the even notes (1st, 3rd, 5th... = odd / 2nd, 4th... = even) of the current
-- selection in the active MIDI editor. The other notes are just deselected, nothing is deleted.
-- Run it again to keep thinning: odd of odd = every 4th note, and so on.

local KEEP = "even"          -- "odd" or "even"
local GROUP_CHORDS = true       -- true: notes starting at the same time (chords, kick+hat) count as one step

local editor = reaper.MIDIEditor_GetActive()
if not editor then return end
local take = reaper.MIDIEditor_GetTake(editor)
if not take then return end

local _, noteCount = reaper.MIDI_CountEvts(take)
local selected = {}
for i = 0, noteCount - 1 do
  local _, sel, _, startppq = reaper.MIDI_GetNote(take, i)
  if sel then selected[#selected + 1] = { idx = i, pos = startppq } end
end
table.sort(selected, function(a, b) if a.pos == b.pos then return a.idx < b.idx end return a.pos < b.pos end)

reaper.Undo_BeginBlock()
reaper.MIDI_DisableSort(take)
local step, lastPos = 0, nil
for _, n in ipairs(selected) do
  if not (GROUP_CHORDS and n.pos == lastPos) then step = step + 1 end
  lastPos = n.pos
  local isOdd = (step % 2 == 1)
  local keep = (KEEP == "odd" and isOdd) or (KEEP == "even" and not isOdd)
  if not keep then
    reaper.MIDI_SetNote(take, n.idx, false, nil, nil, nil, nil, nil, nil, true)
  end
end
reaper.MIDI_Sort(take)
reaper.Undo_EndBlock("Keep " .. KEEP .. " notes in MIDI selection", -1)
