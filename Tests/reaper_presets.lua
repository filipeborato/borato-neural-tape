-- Create a project with Warm Reel parameters, render, and save RPP for restore verification.
local root = os.getenv("NT1_TEST_ROOT")
if not root or reaper.CountTracks(0) ~= 0 then return end
local log = assert(io.open(root .. "/validation/reaper_presets_save.txt", "w"))
local function write(line) log:write(line .. "\n") log:flush() end

reaper.GetSetProjectInfo(0, "PROJECT_SRATE", 48000, true)
reaper.GetSetProjectInfo(0, "PROJECT_SRATE_USE", 1, true)
reaper.InsertMedia(root .. "/validation/audio/dry.wav", 0)
local track = reaper.GetTrack(0, 0)
local fx = reaper.TrackFX_AddByName(track, "VST3: Borato NT-1 (Borato Company)", false, -1)
write("index " .. fx)
if fx >= 0 then
    local _, path = reaper.TrackFX_GetNamedConfigParm(track, fx, "fx_ident")
    if path:sub(1, #root):lower() == root:lower() then
        write("binary " .. path:sub(#root + 2):gsub("\\", "/"))
    else
        write("binary outside build")
    end
    local count = reaper.TrackFX_GetNumParams(track, fx)
    write("num_params " .. count)
    -- Apply Warm Reel: inputDb=+2.0, driveDb=+4.8, bias=0.60, mix=1.0, outputDb=-0.22, wow=0.14, flutter=0.06, hiss=0.08, tapeSpeed=0 (3.75 IPS)
    local normTargets = {
        ["INPUT"] = (2.0 + 12.0) / 24.0,
        ["DRIVE"] = (4.8 + 12.0) / 24.0,
        ["BIAS"] = 0.60,
        ["MIX"] = 1.0,
        ["OUTPUT"] = (-0.22 + 12.0) / 24.0,
        ["WOW"] = 0.14,
        ["FLUTTER"] = 0.06,
        ["HISS"] = 0.08,
        ["Tape Speed"] = 0.0,
    }
    for i = 0, count - 1 do
        local _, label = reaper.TrackFX_GetParamName(track, fx, i, "")
        if normTargets[label] ~= nil then
            reaper.TrackFX_SetParamNormalized(track, fx, i, normTargets[label])
        end
        local val = reaper.TrackFX_GetParamNormalized(track, fx, i)
        write(string.format("%d %s %.6f", i, label, val))
    end
    reaper.GetSetProjectInfo_String(0, "RENDER_FILE", root .. "/build/host", true)
    reaper.GetSetProjectInfo_String(0, "RENDER_PATTERN", "warm_saved", true)
    reaper.GetSetProjectInfo(0, "RENDER_BOUNDSFLAG", 1, true)
    reaper.GetSetProjectInfo(0, "RENDER_SRATE", 48000, true)
    reaper.GetSetProjectInfo(0, "RENDER_TAILFLAG", 0, true)
end
reaper.Main_SaveProjectEx(0, root .. "/build/host/preset_warm.RPP", 8)
log:close()
reaper.Main_OnCommand(40004, 0)
