-- Verify restored Warm Reel parameters inside a freshly launched REAPER instance.
local root = os.getenv("NT1_TEST_ROOT")
if not root or reaper.CountTracks(0) == 0 then return end
local log = assert(io.open(root .. "/validation/reaper_presets_restore.txt", "w"))
local function write(line) log:write(line .. "\n") log:flush() end

local track = reaper.GetTrack(0, 0)
local fx = 0
local _, name = reaper.TrackFX_GetFXName(track, fx, "")
write(name)
local _, pdc = reaper.TrackFX_GetNamedConfigParm(track, fx, "pdc")
write("PDC " .. pdc)
local count = reaper.TrackFX_GetNumParams(track, fx)
write("num_params " .. count)
for i = 0, count - 1 do
    local _, label = reaper.TrackFX_GetParamName(track, fx, i, "")
    local val = reaper.TrackFX_GetParamNormalized(track, fx, i)
    write(string.format("%d %s %.6f", i, label, val))
end
reaper.GetSetProjectInfo_String(0, "RENDER_PATTERN", "warm_restored", true)
reaper.Main_SaveProjectEx(0, root .. "/build/host/preset_warm_restored.RPP", 8)
log:close()
reaper.Main_OnCommand(40004, 0)
